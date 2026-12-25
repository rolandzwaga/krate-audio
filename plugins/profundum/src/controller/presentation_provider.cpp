// ==============================================================================
// Profundum - the Presentation API's provider (Krate Demo Phase 11, plan section 3.5)
// ==============================================================================

#include "controller/presentation_provider.h"

#if KRATE_PRESENTATION_API

#include "ui/presentation_editor.h"

#include "base/source/updatehandler.h"

#include <algorithm>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace Profundum {

namespace {

namespace Limits = Presentation::PresentationLimits;
using Presentation::ActionType;
using Presentation::ChangeOutcome;
using Presentation::ChangeResult;
using Presentation::CheckStep;
using Presentation::ElementState;
using Presentation::ElementType;
using Presentation::ErrorCode;
using Presentation::EventType;
using Presentation::OperationId;
using Presentation::OperationKind;
using Presentation::OperationRecord;
using Presentation::OperationStatus;
using Presentation::PresentationError;
using Presentation::PresentationEvent;
using Presentation::StateProperty;

/// The body of every operation. No exception leaves the provider (the comment above IPresentationProvider).
template <typename Response, typename Body>
[[nodiscard]] Response answer(const Body& body) noexcept {
    try {
        return body();
    } catch (...) {
        Response response;
        if constexpr (requires { response.status; }) {
            response.status = OperationStatus::Failed;
        }
        response.error.emplace();
        response.error->code = ErrorCode::ActionExecutionFailed;
        response.error->message = "Internal error.";  // short enough to need no memory
        return response;
    }
}

// ------------------------------------------------------------------------------
// Errors: fixed sentences; an element identifier goes into its own member (FR-053)
// ------------------------------------------------------------------------------

[[nodiscard]] PresentationError makeError(ErrorCode code, std::string_view message,
                                          std::optional<std::string_view> reason = std::nullopt) {
    PresentationError error;
    error.code = code;
    error.message = message;
    if (reason.has_value()) {
        error.reason = std::string(*reason);
    }
    return error;
}

[[nodiscard]] PresentationError stepError(CheckStep step, std::string_view message,
                                          std::optional<std::string_view> reason = std::nullopt) {
    return makeError(Presentation::errorCodeForCheckStep(step), message, reason);
}

[[nodiscard]] PresentationError malformedError(std::string_view reason) {
    return stepError(CheckStep::ShapeAndBounds, "The request is malformed or outside a bound.", reason);
}

[[nodiscard]] PresentationError noEditorError() { return stepError(CheckStep::EditorExists, "No editor is open."); }

[[nodiscard]] PresentationError unknownElementError(const std::string& elementId) {
    PresentationError error = stepError(CheckStep::ElementKnown, "The element is not in the schema.");
    error.elementId = elementId;
    return error;
}

[[nodiscard]] PresentationError unknownOperationError(OperationId id) {
    PresentationError error =
        makeError(ErrorCode::InvalidActionArguments, "No operation with this identifier is known.");
    error.operationId = id;
    return error;
}

[[nodiscard]] PresentationError tooManyHighlightsError() {
    return stepError(CheckStep::Capacity, "No more highlights can be shown.", "too_many_highlights");
}

[[nodiscard]] PresentationError popupNotClosedError() {
    return makeError(ErrorCode::ActionExecutionFailed, "The open popup did not close.", "popup_not_closed");
}

[[nodiscard]] PresentationError timeoutError() {
    return makeError(ErrorCode::OperationTimeout, "The operation did not complete in time.");
}

[[nodiscard]] PresentationError supersededError() {
    return makeError(ErrorCode::OperationCancelled, "Another operation closed the menu before it was fully drawn.",
                     "superseded");
}

[[nodiscard]] PresentationError closedByUserError() {
    return makeError(ErrorCode::ActionExecutionFailed, "The user closed the menu before it was fully drawn.",
                     "closed_by_user");
}

/// How an operation ends with this error.
[[nodiscard]] OperationStatus statusFor(const PresentationError& error) noexcept {
    return error.code == ErrorCode::OperationCancelled ? OperationStatus::Cancelled : OperationStatus::Failed;
}

/// Step 3. Each guard that differs is reported with both values.
[[nodiscard]] std::optional<PresentationError> guardError(std::optional<std::int64_t> revision,
                                                          std::optional<std::int64_t> generation,
                                                          std::int64_t actualGeneration) {
    const bool revisionDiffers = revision.has_value() && *revision != kPresentationSchemaRevision;
    const bool generationDiffers = generation.has_value() && *generation != actualGeneration;
    if (!revisionDiffers && !generationDiffers) {
        return std::nullopt;
    }
    PresentationError error = stepError(CheckStep::SchemaGuards, "The request was made for another schema.");
    if (revisionDiffers) {
        error.expectedSchemaRevision = revision;
        error.actualSchemaRevision = kPresentationSchemaRevision;
    }
    if (generationDiffers) {
        error.expectedSchemaGeneration = generation;
        error.actualSchemaGeneration = actualGeneration;
    }
    return error;
}

// ------------------------------------------------------------------------------
// Requests
// ------------------------------------------------------------------------------

/// The action that a change of set_presentation_state stands for.
[[nodiscard]] ActionType actionOf(StateProperty property, bool value) noexcept {
    switch (property) {
    case StateProperty::Selected:
        return ActionType::Select;
    case StateProperty::Open:
        return value ? ActionType::Open : ActionType::Close;
    case StateProperty::Expanded:
        return value ? ActionType::Expand : ActionType::Collapse;
    case StateProperty::Highlighted:
        return value ? ActionType::Highlight : ActionType::ClearHighlight;
    case StateProperty::TooltipVisible:
        return value ? ActionType::ShowTooltip : ActionType::HideTooltip;
    }
    return ActionType::Select;  // not reached: step 1 has refused a value outside the enum
}

[[nodiscard]] std::vector<ChangeResult> notAppliedResults(const Presentation::StateChangeRequest& request) {
    std::vector<ChangeResult> results;
    results.reserve(request.changes.size());
    for (const Presentation::StateChange& change : request.changes) {
        results.push_back({.elementId = change.elementId,
                           .property = change.property,
                           .outcome = ChangeOutcome::NotApplied,
                           .error = std::nullopt});
    }
    return results;
}

/// The results of an operation that ends before it is applied; only set_presentation_state has any.
[[nodiscard]] std::vector<ChangeResult> notAppliedResults(const PresentationRequest& request) {
    const auto* const changes = std::get_if<Presentation::StateChangeRequest>(&request);
    return changes == nullptr ? std::vector<ChangeResult>{} : notAppliedResults(*changes);
}

[[nodiscard]] bool isOutside(std::optional<std::int64_t> value, std::int64_t low, std::int64_t high) noexcept {
    return value.has_value() && (*value < low || *value > high);
}

/// True for the 13 menus, which fade in; the preset browser does not.
[[nodiscard]] bool isOptionMenu(std::size_t element) noexcept {
    if (element >= kNumPresentationRows) {
        return false;
    }
    const PresentationRow& row = presentationRows()[element];
    return row.type == ElementType::Popup && row.key.viewClass == ViewClass::OptionMenu;
}

// ------------------------------------------------------------------------------
// Elements and their states
// ------------------------------------------------------------------------------

[[nodiscard]] ElementType typeOf(std::size_t element) noexcept {
    return element < kNumPresentationRows ? presentationRows()[element].type : ElementType::Tooltip;
}

[[nodiscard]] std::string identifierOf(std::size_t element) {
    std::string id(presentationRows()[presentation_state_detail::rowOfElement(element)].id);
    if (element >= kNumPresentationRows) {
        id += ".tooltip";
    }
    return id;
}

/// The selected tab of the top-level group.
[[nodiscard]] std::optional<std::string> selectedPage(const PresentationViewState& view) {
    const std::span<const PresentationRow> rows = presentationRows();
    const auto page = std::ranges::find_if(rows, [&view](const PresentationRow& row) {
        return row.type == ElementType::Tab && row.parent.empty() &&
               presentation_state_detail::isTabSelected(row, view);
    });
    return page == rows.end() ? std::nullopt : std::optional<std::string>(page->id);
}

/// A row that is highlighted already needs no more room.
[[nodiscard]] bool hasRoomForHighlight(std::size_t row, const PresentationViewState& view,
                                       std::int64_t maxHighlights) noexcept {
    const auto shown = std::ranges::count_if(view.highlights,
                                             [](HighlightMark mark) { return mark != HighlightMark::None; });
    return view.highlights[row] != HighlightMark::None || shown < maxHighlights;
}

[[nodiscard]] bool sameHighlight(const std::optional<Presentation::HighlightState>& a,
                                 const std::optional<Presentation::HighlightState>& b) noexcept {
    if (!a.has_value() || !b.has_value()) {
        return a.has_value() == b.has_value();
    }
    return a->style == b->style && a->persistent == b->persistent;
}

/// Over the properties that elementState can set.
[[nodiscard]] bool sameState(const ElementState& a, const ElementState& b) noexcept {
    return a.selected == b.selected && a.open == b.open && a.visible == b.visible && a.available == b.available &&
           a.tooltipVisible == b.tooltipVisible && sameHighlight(a.highlighted, b.highlighted);
}

}  // namespace

PresentationProvider::PresentationProvider(std::thread::id uiThread, OperationId firstOperationId,
                                           const PresentationTestSeams& seams) noexcept
    : uiThread_(uiThread),
      seams_(&seams),
      capabilities_(presentationCapabilities()),
      operations_(firstOperationId, seams) {}

// ==============================================================================
// Queries, on the calling thread
// ==============================================================================

Presentation::NegotiateResponse PresentationProvider::negotiatePresentationVersion(
    const Presentation::VersionRange& offered) noexcept {
    return answer<Presentation::NegotiateResponse>([&offered] {
        const Presentation::NegotiationOutcome outcome =
            Presentation::negotiateVersion(offered, Presentation::kApiVersion);
        Presentation::NegotiateResponse response;
        response.result = outcome.agreed;
        if (outcome.error.has_value()) {
            response.error = makeError(*outcome.error, "The offered range holds no version that this plugin has.");
        }
        return response;
    });
}

Presentation::CapabilitiesResponse PresentationProvider::getPresentationCapabilities() noexcept {
    return answer<Presentation::CapabilitiesResponse>([this] {
        Presentation::CapabilitiesResponse response;
        response.result = capabilities_;
        return response;
    });
}

Presentation::LifecycleResponse PresentationProvider::getLifecycleStatus() noexcept {
    return answer<Presentation::LifecycleResponse>([this] {
        const std::scoped_lock lock(operationsMutex_);
        const bool editorOpen = snapshot().editorOpen;  // false from the start of a close and of terminate (FR-052)
        Presentation::LifecycleResponse response;
        response.result = Presentation::LifecycleStatus{
            .editorExists = editorOpen,
            .editorVisible = editorOpen,
            .operationsAvailable = editorOpen,
            .nonTerminalOperations = static_cast<std::int64_t>(operations_.notEnded())};
        return response;
    });
}

Presentation::SchemaResponse PresentationProvider::getPresentationSchema() noexcept {
    return answer<Presentation::SchemaResponse>([this] {
        Presentation::SchemaResponse response;
        response.result = buildPresentationSchema(snapshot().schemaGeneration);
        return response;
    });
}

Presentation::StateResponse PresentationProvider::getPresentationState(const Presentation::StateQuery& query) noexcept {
    return answer<Presentation::StateResponse>([this, &query] {
        Presentation::StateResponse response;
        if (const auto failure = Presentation::validateStateQuery(query)) {
            response.error = malformedError(failure->reason);
            return response;
        }
        const Snapshot current = snapshot();
        if (!current.editorOpen) {
            response.error = noEditorError();
            return response;
        }

        std::array<bool, kNumPresentationElements> wanted{};
        if (query.elementIds.has_value()) {
            for (const std::string& id : *query.elementIds) {
                const std::optional<std::size_t> element = findPresentationElement(id);
                if (!element.has_value()) {
                    response.error = unknownElementError(id);
                    return response;
                }
                wanted[*element] = true;
            }
        } else {
            wanted.fill(true);
        }

        Presentation::StateReport report;
        report.schemaRevision = kPresentationSchemaRevision;
        report.schemaGeneration = current.schemaGeneration;
        report.state.selectedTab = selectedPage(current.view);
        for (std::size_t element = 0; element < wanted.size(); ++element) {
            if (wanted[element]) {
                report.state.elements.push_back(
                    {.elementId = identifierOf(element), .state = elementState(element, current.view)});
            }
        }
        response.result = std::move(report);
        return response;
    });
}

Presentation::OperationStatusResponse PresentationProvider::getOperationStatus(OperationId operationId) noexcept {
    return answer<Presentation::OperationStatusResponse>([this, operationId] {
        Presentation::OperationStatusResponse response;
        const std::scoped_lock lock(operationsMutex_);
        response.result = operations_.find(operationId);
        if (!response.result.has_value()) {
            response.error = unknownOperationError(operationId);
        }
        return response;
    });
}

// ==============================================================================
// Mutating operations, on the calling thread: check, record, queue
// ==============================================================================
// A mutating call from inside the event sink does not arrive here: the contract has the transport adapter answer it with
// reentrant_call ("Re-entry from the event sink").

Presentation::ActionResponse PresentationProvider::performPresentationAction(
    const Presentation::ActionRequest& request) noexcept {
    return answer<Presentation::ActionResponse>([this, &request] {
        OperationRecord record;
        record.operation = OperationKind::PerformPresentationAction;
        const std::scoped_lock lock(operationsMutex_);
        std::optional<PresentationError> error = checkAction(request);
        if (Presentation::isValidElementId(request.elementId)) {  // a malformed one is not repeated
            record.elementId = request.elementId;
            record.action = request.action;
        }
        if (!error.has_value() && request.action == ActionType::Open) {
            const std::optional<std::size_t> element = findPresentationElement(request.elementId);
            if (element.has_value() && isOptionMenu(*element)) {
                record.status = OperationStatus::Pending;  // a menu is complete at a later tick at the earliest
            }
        }
        return admit(std::move(record), request, request.timeoutMs, std::move(error));
    });
}

Presentation::StateChangeResponse PresentationProvider::setPresentationState(
    const Presentation::StateChangeRequest& request) noexcept {
    return answer<Presentation::StateChangeResponse>([this, &request] {
        OperationRecord record;
        record.operation = OperationKind::SetPresentationState;
        std::vector<ChangeResult> results;
        const std::scoped_lock lock(operationsMutex_);
        std::optional<PresentationError> error = checkStateChanges(request, results);
        Presentation::ActionResponse admitted =
            admit(std::move(record), request, request.timeoutMs, std::move(error), results);

        Presentation::StateChangeResponse response;
        response.operationId = admitted.operationId;
        response.status = admitted.status;
        response.error = std::move(admitted.error);
        if (response.error.has_value()) {  // an admitted request has its results when it has ended
            response.results = std::move(results);
        }
        return response;
    });
}

Presentation::CancelResponse PresentationProvider::cancelOperation(OperationId operationId) noexcept {
    return answer<Presentation::CancelResponse>([this, operationId] {
        Presentation::CancelResponse response;
        const std::scoped_lock lock(operationsMutex_);
        response.result = operations_.requestCancel(operationId);
        if (!response.result.has_value()) {
            response.error = unknownOperationError(operationId);
        }
        return response;
    });
}

Presentation::ActionResponse PresentationProvider::clearAllHighlights(
    const Presentation::OperationOptions& options) noexcept {
    return answer<Presentation::ActionResponse>([this, &options] {
        return admitWithoutElement(OperationKind::ClearAllHighlights, ClearAllHighlightsRequest{}, options);
    });
}

Presentation::ActionResponse PresentationProvider::resetPresentationState(
    const Presentation::OperationOptions& options) noexcept {
    return answer<Presentation::ActionResponse>([this, &options] {
        return admitWithoutElement(OperationKind::ResetPresentationState, ResetPresentationRequest{}, options);
    });
}

PresentationProvider::Clock::time_point PresentationProvider::now() const {
    return seams_->clock ? seams_->clock() : Clock::now();
}

PresentationProvider::Snapshot PresentationProvider::snapshot() const {
    const std::scoped_lock lock(snapshotMutex_);
    return snapshot_;
}

/// FR-011 to FR-015: an element offers what its type allows and the plugin is capable of.
bool PresentationProvider::offersAction(ElementType type, ActionType action) const noexcept {
    const std::optional<Presentation::Capability> capability = Presentation::capabilityForAction(type, action);
    return capability.has_value() && capabilities_.capabilities.hasCapability(*capability);
}

std::optional<PresentationError> PresentationProvider::checkAction(const Presentation::ActionRequest& request) const {
    // 1: shape and bounds.
    if (const auto failure = Presentation::validateActionRequest(request)) {
        return malformedError(failure->reason);
    }
    // 2: an editor.
    const Snapshot current = snapshot();
    if (!current.editorOpen) {
        return noEditorError();
    }
    // 3: the guards.
    if (auto error = guardError(request.schemaRevision, request.schemaGeneration, current.schemaGeneration)) {
        return error;
    }
    // 4: the element.
    const std::optional<std::size_t> element = findPresentationElement(request.elementId);
    if (!element.has_value()) {
        return unknownElementError(request.elementId);
    }

    const auto elementError = [&request](CheckStep step, std::string_view message,
                                         std::optional<std::string_view> reason) {
        PresentationError error = stepError(step, message, reason);
        error.elementId = request.elementId;
        error.action = request.action;
        return error;
    };
    // 5: the action.
    if (!offersAction(typeOf(*element), request.action)) {
        return elementError(CheckStep::ActionAdvertised, "The element does not offer the action.", std::nullopt);
    }
    // 6: the argument values. Only `highlight` has arguments.
    if (request.arguments.has_value() && request.arguments->style.has_value() &&
        std::ranges::find(capabilities_.highlightStyles, *request.arguments->style) ==
            capabilities_.highlightStyles.end()) {
        return elementError(CheckStep::ArgumentValues, "The highlight style is not declared.", "undeclared_style");
    }
    // 7: availability. Checked again when the request's turn comes.
    if (!elementAvailableFor(*element, request.action, current.view)) {
        return elementError(CheckStep::ElementAvailable, "The element is not available.", std::nullopt);
    }
    // 8: capacity for one more highlight; admit() checks the number of operations.
    if (request.action == ActionType::Highlight &&
        !hasRoomForHighlight(*element, current.view, capabilities_.maxHighlights)) {
        PresentationError error = tooManyHighlightsError();
        error.elementId = request.elementId;
        error.action = request.action;
        return error;
    }
    return std::nullopt;
}

std::optional<PresentationError> PresentationProvider::checkStateChanges(
    const Presentation::StateChangeRequest& request, std::vector<ChangeResult>& results) const {
    if (request.changes.size() < Limits::kMinChangesPerRequest) {
        return malformedError("too_few");
    }
    if (request.changes.size() > Limits::kMaxChangesPerRequest) {
        return malformedError("too_many");
    }

    // Steps 1 to 3 of the request itself.
    std::optional<CheckFailure> ofRequest;
    const Snapshot current = snapshot();
    if (isOutside(request.schemaRevision, Limits::kMinSchemaNumber, Limits::kMaxSchemaNumber) ||
        isOutside(request.schemaGeneration, Limits::kMinSchemaNumber, Limits::kMaxSchemaNumber) ||
        isOutside(request.timeoutMs, Limits::kMinTimeoutMs, Limits::kMaxTimeoutMs)) {
        ofRequest = CheckFailure{.step = CheckStep::ShapeAndBounds, .error = malformedError("out_of_range")};
    } else if (!current.editorOpen) {
        ofRequest = CheckFailure{.step = CheckStep::EditorExists, .error = noEditorError()};
    } else if (auto error = guardError(request.schemaRevision, request.schemaGeneration, current.schemaGeneration)) {
        ofRequest = CheckFailure{.step = CheckStep::SchemaGuards, .error = std::move(*error)};
    }

    // Steps 1 and 4 to 6 of every change. The first one with the lowest step is the answer.
    std::optional<CheckFailure> ofChanges;
    results = notAppliedResults(request);
    for (std::size_t i = 0; i < request.changes.size(); ++i) {
        std::optional<CheckFailure> failure = checkChange(request.changes[i]);
        if (!failure.has_value()) {
            continue;
        }
        results[i].outcome = ChangeOutcome::Failed;
        results[i].error = failure->error;
        if (!ofChanges.has_value() || failure->step < ofChanges->step) {
            ofChanges = std::move(failure);
        }
    }

    if (ofRequest.has_value() && (!ofChanges.has_value() || ofRequest->step <= ofChanges->step)) {
        results = notAppliedResults(request);  // R-1: the request failed, not one of its changes
        return std::move(ofRequest->error);
    }
    if (ofChanges.has_value()) {
        return std::move(ofChanges->error);
    }
    return std::nullopt;
}

std::optional<PresentationProvider::CheckFailure> PresentationProvider::checkChange(
    const Presentation::StateChange& change) const {
    const auto failed = [&change](CheckStep step, PresentationError error) {
        error.property = change.property;
        return CheckFailure{.step = step, .error = std::move(error)};
    };
    if (!Presentation::isValidElementId(change.elementId)) {
        return failed(CheckStep::ShapeAndBounds, malformedError("bad_grammar"));
    }
    if (Presentation::toWireName(change.property).empty()) {
        return CheckFailure{.step = CheckStep::ShapeAndBounds, .error = malformedError("out_of_range")};
    }
    if (change.property == StateProperty::Selected && !change.value) {
        return failed(CheckStep::ShapeAndBounds, malformedError("selected_only_true"));
    }
    const std::optional<std::size_t> element = findPresentationElement(change.elementId);
    if (!element.has_value()) {
        return failed(CheckStep::ElementKnown, unknownElementError(change.elementId));
    }

    // A property that the type does not carry is a wrong argument (step 6); one that the type carries and this element
    // does not offer is an unsupported action (step 5).
    const ActionType action = actionOf(change.property, change.value);
    if (!Presentation::isActionAllowedForType(typeOf(*element), action)) {
        PresentationError error = stepError(CheckStep::ArgumentValues, "The element does not have the property.",
                                            "property_not_applicable");
        error.elementId = change.elementId;
        return failed(CheckStep::ArgumentValues, std::move(error));
    }
    if (!offersAction(typeOf(*element), action)) {
        PresentationError error = stepError(CheckStep::ActionAdvertised, "The element does not offer the action.");
        error.elementId = change.elementId;
        error.action = action;
        return failed(CheckStep::ActionAdvertised, std::move(error));
    }
    return std::nullopt;
}

Presentation::ActionResponse PresentationProvider::admitWithoutElement(OperationKind kind,
                                                                       const PresentationRequest& request,
                                                                       const Presentation::OperationOptions& options) {
    OperationRecord record;
    record.operation = kind;
    const std::scoped_lock lock(operationsMutex_);
    std::optional<PresentationError> error;
    if (const auto failure = Presentation::validateOperationOptions(options)) {
        error = malformedError(failure->reason);
    } else if (!snapshot().editorOpen) {
        error = noEditorError();
    }
    return admit(std::move(record), request, options.timeoutMs, std::move(error));
}

Presentation::ActionResponse PresentationProvider::admit(OperationRecord record, const PresentationRequest& request,
                                                         std::optional<std::int64_t> timeoutMs,
                                                         std::optional<PresentationError> error,
                                                         const std::vector<ChangeResult>& results) {
    Presentation::ActionResponse response;
    if (!error.has_value()) {
        QueuedOperation operation{.id = 0, .request = request, .deadline = std::nullopt};
        if (timeoutMs.has_value()) {
            operation.deadline = now() + std::chrono::milliseconds(*timeoutMs);
        }
        if (const std::optional<OperationId> id = operations_.begin(record)) {
            operation.id = *id;
            operations_.enqueue(std::move(operation));
            response.operationId = *id;
            response.status = record.status;
            return response;
        }
        error = stepError(CheckStep::Capacity, "Too many operations have not ended yet.",
                          "too_many_pending_operations");
    }
    record.results = results;
    record.error = error;
    response.operationId = operations_.recordFailed(std::move(record));
    response.status = OperationStatus::Failed;
    response.error = std::move(error);
    return response;
}

OperationId PresentationProvider::nextOperationId() const noexcept {
    const std::scoped_lock lock(operationsMutex_);
    return operations_.nextId();
}

// ==============================================================================
// Editor lifecycle, on the UI thread
// ==============================================================================

void PresentationProvider::setPresentationEventSink(Presentation::IPresentationEventSink* sink) noexcept {
    sink_ = sink;
}

void PresentationProvider::onEditorOpened(UI::PresentationEditor& editor) noexcept {
    try {
        // The editor fills a second menu of the same parameter with a deferred update, up to 33 ms from now. Until then it
        // has no rows and could not open, so the update runs before a request can find the editor.
        Steinberg::UpdateHandler::instance()->triggerDeferedUpdates();
        described_ = editor.readState();
        editor_ = &editor;
        const std::scoped_lock lock(operationsMutex_, snapshotMutex_);
        snapshot_.view = described_;
        snapshot_.editorOpen = true;
    } catch (...) {
        editor_ = nullptr;  // no tick runs and every request is answered with editor_unavailable
    }
}

/// The editor object is already gone (PresentationService::releaseEditor). Sends no event (PD9).
void PresentationProvider::onEditorClosing() noexcept {
    editor_ = nullptr;
    try {
        const std::scoped_lock lock(operationsMutex_, snapshotMutex_);
        snapshot_.editorOpen = false;
        const PresentationError error =
            makeError(ErrorCode::OperationCancelled, "The editor was closed.", "editor_closed");
        for (PendingOpen& open : waiting_) {  // their changes were made, so they keep their own results
            operations_.end(open.id, OperationStatus::Cancelled, error, std::move(open.results));
        }
        operations_.cancelAll(error);
    } catch (...) {  // NOLINT(bugprone-empty-catch): out of memory; the editor is closed and requests are refused
    }
    waiting_.clear();
}

void PresentationProvider::shutdown() noexcept {
    onEditorClosing();  // also without an editor: no request is admitted from here on
    sink_ = nullptr;
}

void PresentationProvider::raiseSchemaGeneration() {
    PresentationEvent event;
    event.type = EventType::SchemaChanged;
    event.schemaRevision = kPresentationSchemaRevision;
    {
        const std::scoped_lock lock(snapshotMutex_);
        event.schemaGeneration = ++snapshot_.schemaGeneration;
    }
    send({std::move(event)});
}

// ==============================================================================
// The tick, on the UI thread
// ==============================================================================

void PresentationProvider::onUiTick() noexcept {
    if (inTick_ || editor_ == nullptr) {
        return;  // a nested message loop, for example a file dialog of the preset browser
    }
    inTick_ = true;
    try {
        runTick();
    } catch (...) {  // NOLINT(bugprone-empty-catch): out of memory; the next tick goes on with what is left
    }
    inTick_ = false;
}

/// Plan section 2.4, in its order.
void PresentationProvider::runTick() {
    sendWaitingTerminals();
    if (editor_ == nullptr) {
        return;  // the receiver of an event has closed the editor
    }
    editor_->refresh();
    reportOutsideChanges();
    stopWaitingOpens();
    completeDrawnOpens();
    applyQueued();
    if (editor_ != nullptr) {
        expireHighlights();
    }
}

/// FR-058: the menu closes first, then the operation ends. The other operations that wait for the menu end superseded
/// (PD8). A receiver that closes the editor empties waiting_, which ends this loop and the one in completeDrawnOpens.
void PresentationProvider::stopWaitingOpens() {
    for (std::size_t i = 0; i < waiting_.size();) {
        std::optional<PresentationError> error = stopReason(waiting_[i]);
        if (!error.has_value()) {
            ++i;
            continue;
        }
        EventList events;
        if (editor_->closePopup() == UI::MenuCloseResult::NotClosed) {
            error = popupNotClosedError();
            error->elementId = identifierOf(waiting_[i].row);
        } else {
            describe(events, editor_->readState(), waiting_[i].id);
        }
        PendingOpen open = std::move(waiting_[i]);
        waiting_.erase(waiting_.begin() + static_cast<std::ptrdiff_t>(i));
        const OperationStatus status = statusFor(*error);
        finish(open.id, status, std::move(error), std::move(open.results), std::move(events));
    }
}

/// A cancel request comes before a deadline (plan section 2.4). nullopt = the operation goes on waiting.
std::optional<PresentationError> PresentationProvider::stopReason(const PendingOpen& open) const {
    {
        const std::scoped_lock lock(operationsMutex_);
        if (operations_.cancelRequested(open.id)) {
            return makeError(ErrorCode::OperationCancelled, "The operation was cancelled.");
        }
    }
    if (open.deadline.has_value() && now() >= *open.deadline) {
        return timeoutError();
    }
    return std::nullopt;
}

/// At most one popup is open and an operation whose menu closed has ended, so all that wait, wait for the open menu.
void PresentationProvider::completeDrawnOpens() {
    while (!waiting_.empty() && editor_->openMenuFullyDrawn()) {
        PendingOpen open = std::move(waiting_.front());
        waiting_.erase(waiting_.begin());
        finish(open.id, OperationStatus::Completed, std::nullopt, std::move(open.results), {});
    }
}

void PresentationProvider::applyQueued() {
    std::vector<QueuedOperation> queued;
    {
        const std::scoped_lock lock(operationsMutex_);
        queued = operations_.takeQueued();  // in identifier order: identifiers are given under the same lock
    }
    for (const QueuedOperation& operation : queued) {
        if (editor_ == nullptr) {
            return;  // the receiver of an event has closed the editor, which ended the rest
        }
        try {
            apply(operation);
        } catch (...) {  // out of memory: the operation still ends, and the next ones have their turn
            finish(operation.id, OperationStatus::Failed,
                   makeError(ErrorCode::ActionExecutionFailed, "The operation could not be applied."),
                   notAppliedResults(operation.request), {});
        }
    }
}

void PresentationProvider::apply(const QueuedOperation& operation) {
    if (operation.deadline.has_value() && now() >= *operation.deadline) {
        finish(operation.id, OperationStatus::Failed, timeoutError(), notAppliedResults(operation.request), {});
        return;
    }

    EventList events;
    std::optional<PresentationError> error;
    std::vector<ChangeResult> results = notAppliedResults(operation.request);
    if (const auto* const action = std::get_if<Presentation::ActionRequest>(&operation.request)) {
        const std::optional<std::int64_t> durationMs =
            action->arguments.has_value() ? action->arguments->durationMs : std::nullopt;
        error = applyAction(events, operation.id, action->elementId, action->action, durationMs);
        if (error.has_value()) {
            error->action = action->action;
        }
    } else if (const auto* const changes = std::get_if<Presentation::StateChangeRequest>(&operation.request)) {
        error = applyChanges(events, operation.id, *changes, results);
    } else {
        if (std::holds_alternative<ResetPresentationRequest>(operation.request)) {
            error = resetViews();
        } else {
            clearHighlights();
        }
        describe(events, editor_->readState(), operation.id);
    }

    if (!error.has_value() && waitsForMenu(operation.request)) {
        publish();
        endClosedOpens(supersededError());
        waiting_.push_back({.id = operation.id,
                            .row = static_cast<std::size_t>(described_.openPopup),
                            .deadline = operation.deadline,
                            .results = std::move(results)});
        {
            const std::scoped_lock lock(operationsMutex_);
            operations_.setPending(operation.id);
        }
        send(std::move(events));
        sendWaitingTerminals();
        return;
    }
    const OperationStatus status = error.has_value() ? OperationStatus::Failed : OperationStatus::Completed;
    finish(operation.id, status, std::move(error), std::move(results), std::move(events));
}

/// True when the request opened the option menu that shows now, and that menu still fades in.
bool PresentationProvider::waitsForMenu(const PresentationRequest& request) const {
    if (described_.openPopup < 0 || !isOptionMenu(static_cast<std::size_t>(described_.openPopup)) ||
        editor_->openMenuFullyDrawn()) {
        return false;
    }
    const std::string menu = identifierOf(static_cast<std::size_t>(described_.openPopup));
    if (const auto* const action = std::get_if<Presentation::ActionRequest>(&request)) {
        return action->action == ActionType::Open && action->elementId == menu;
    }
    const auto* const changes = std::get_if<Presentation::StateChangeRequest>(&request);
    return changes != nullptr &&
           std::ranges::any_of(changes->changes, [&menu](const Presentation::StateChange& change) {
               return change.property == StateProperty::Open && change.value && change.elementId == menu;
           });
}

/// In request order, up to the first change that fails (FR-034).
std::optional<PresentationError> PresentationProvider::applyChanges(EventList& events, OperationId operationId,
                                                                    const Presentation::StateChangeRequest& request,
                                                                    std::vector<ChangeResult>& results) {
    for (std::size_t i = 0; i < request.changes.size(); ++i) {
        const Presentation::StateChange& change = request.changes[i];
        std::optional<PresentationError> error = applyAction(events, operationId, change.elementId,
                                                             actionOf(change.property, change.value), std::nullopt);
        if (error.has_value()) {
            error->property = change.property;
            results[i].outcome = ChangeOutcome::Failed;
            results[i].error = error;
            return error;
        }
        results[i].outcome = ChangeOutcome::Applied;
    }
    return std::nullopt;
}

std::optional<PresentationError> PresentationProvider::applyAction(EventList& events, OperationId operationId,
                                                                   const std::string& elementId, ActionType action,
                                                                   std::optional<std::int64_t> durationMs) {
    const std::optional<std::size_t> element = findPresentationElement(elementId);
    if (!element.has_value()) {
        return unknownElementError(elementId);  // not reached: step 4 has refused it
    }
    const std::size_t row = presentation_state_detail::rowOfElement(*element);
    std::optional<PresentationError> error;
    if (!elementAvailableFor(*element, action, described_)) {  // the page may have changed since the request
        error = stepError(CheckStep::ElementAvailable, "The element is not available.");
    } else if (!editor_->isBound(row)) {
        error = makeError(ErrorCode::ActionExecutionFailed, "The editor has no view for the element.",
                          "view_not_bound");
    } else {
        error = changeViews(row, action, durationMs);
        describe(events, editor_->readState(), operationId);  // also after a failure: a part may have changed
    }
    if (error.has_value()) {
        error->elementId = elementId;
    }
    return error;
}

/// A request for what already shows changes nothing, except that a highlight's time starts again.
std::optional<PresentationError> PresentationProvider::changeViews(std::size_t row, ActionType action,
                                                                   std::optional<std::int64_t> durationMs) {
    const bool popupIsOpen = std::cmp_equal(described_.openPopup, row);
    const bool tooltipShows = std::cmp_equal(described_.tooltip, row);
    switch (action) {
    case ActionType::Select: {
        const PresentationRow& tab = presentationRows()[row];
        if (presentation_state_detail::isTabSelected(tab, described_)) {
            break;
        }
        return tab.parent.empty() ? selectTabs(tab.segment, described_.tab) : selectTabs(described_.page, tab.segment);
    }
    case ActionType::Open:
        if (popupIsOpen) {
            break;
        }
        if (editor_->closePopup() == UI::MenuCloseResult::NotClosed) {  // FR-027
            return popupNotClosedError();
        }
        if (!editor_->openPopup(row)) {
            return makeError(ErrorCode::ActionExecutionFailed, "The popup could not be shown.", "popup_not_shown");
        }
        break;
    case ActionType::Close:
        if (popupIsOpen && editor_->closePopup() == UI::MenuCloseResult::NotClosed) {
            return popupNotClosedError();
        }
        break;
    case ActionType::Highlight:
        if (!hasRoomForHighlight(row, described_, capabilities_.maxHighlights)) {
            return tooManyHighlightsError();
        }
        if (durationMs.has_value()) {
            highlightEnds_[row] = now() + std::chrono::milliseconds(*durationMs);
        }
        editor_->setHighlight(row, durationMs.has_value() ? HighlightMark::Timed : HighlightMark::Persistent);
        break;
    case ActionType::ClearHighlight:
        editor_->setHighlight(row, HighlightMark::None);
        break;
    case ActionType::ShowTooltip:
        if (!tooltipShows) {
            editor_->showTooltip(row);
        }
        break;
    case ActionType::HideTooltip:
        if (tooltipShows) {
            editor_->hideTooltip();
        }
        break;
    case ActionType::Expand:
    case ActionType::Collapse:
    case ActionType::ScrollTo:
        break;  // not reached: no element offers them, so step 5 has refused them
    }
    return std::nullopt;
}

/// FR-024: what the change will hide goes first. The page stays when its popup does not close.
std::optional<PresentationError> PresentationProvider::selectTabs(int page, int tab) {
    PresentationViewState next = described_;
    next.page = page;
    next.tab = tab;
    if (!closePopupHiddenIn(next)) {
        return popupNotClosedError();
    }
    removeOverlaysHiddenIn(next);
    editor_->selectPageAndTab(page, tab);
    return std::nullopt;
}

/// FR-031.
std::optional<PresentationError> PresentationProvider::resetViews() {
    if (editor_->closePopup() == UI::MenuCloseResult::NotClosed) {
        return popupNotClosedError();
    }
    editor_->hideTooltip();
    clearHighlights();
    const PresentationViewState initial;  // what a new editor shows
    if (described_.page != initial.page || described_.tab != initial.tab) {
        editor_->selectPageAndTab(initial.page, initial.tab);
    }
    return std::nullopt;
}

void PresentationProvider::clearHighlights() {
    for (std::size_t row = 0; row < kNumPresentationRows; ++row) {
        editor_->setHighlight(row, HighlightMark::None);
    }
}

bool PresentationProvider::closePopupHiddenIn(const PresentationViewState& view) {
    return view.openPopup < 0 || elementVisible(static_cast<std::size_t>(view.openPopup), view) ||
           editor_->closePopup() != UI::MenuCloseResult::NotClosed;
}

void PresentationProvider::removeOverlaysHiddenIn(const PresentationViewState& view) {
    if (view.tooltip >= 0 && !elementVisible(static_cast<std::size_t>(view.tooltip), view)) {
        editor_->hideTooltip();
    }
    for (std::size_t row = 0; row < kNumPresentationRows; ++row) {
        if (view.highlights[row] != HighlightMark::None && !elementVisible(row, view)) {
            editor_->setHighlight(row, HighlightMark::None);
        }
    }
}

void PresentationProvider::expireHighlights() {
    const Clock::time_point time = now();
    bool removed = false;
    for (std::size_t row = 0; row < kNumPresentationRows; ++row) {
        if (described_.highlights[row] == HighlightMark::Timed && highlightEnds_[row] <= time) {
            editor_->setHighlight(row, HighlightMark::None);
            removed = true;
        }
    }
    if (removed) {
        reportOutsideChanges();
    }
}

void PresentationProvider::reportOutsideChanges() {
    const PresentationViewState view = editor_->readState();
    if (view.page != described_.page || view.tab != described_.tab) {
        // The user has left a page: what it showed goes now. The tab change stands even when the popup does not close.
        static_cast<void>(closePopupHiddenIn(view));
        removeOverlaysHiddenIn(view);
    }
    EventList events;
    describe(events, editor_->readState(), std::nullopt);
    if (!events.empty()) {
        publish();
        endClosedOpens(closedByUserError());
        send(std::move(events));
        sendWaitingTerminals();
    }
}

/// One order for every cause (FR-024, FR-027, PD5): the popup that closed, the tooltip that went, the highlights, the
/// tab change, and last a popup or tooltip that shows now. The page that was left stays selected until its own step.
void PresentationProvider::describe(EventList& events, const PresentationViewState& view,
                                    std::optional<OperationId> operationId) {
    PresentationViewState step = described_;
    if (step.openPopup != view.openPopup) {
        step.openPopup = -1;
        describeStep(events, step, operationId);
    }
    if (step.tooltip != view.tooltip) {
        step.tooltip = -1;
        describeStep(events, step, operationId);
    }
    step.highlights = view.highlights;
    describeStep(events, step, operationId);
    step.page = view.page;
    step.tab = view.tab;
    describeStep(events, step, operationId);
    describeStep(events, view, operationId);
}

/// The contract's emission rules 1 and 2, in schema order.
void PresentationProvider::describeStep(EventList& events, const PresentationViewState& view,
                                        std::optional<OperationId> operationId) {
    if (view == described_) {
        return;
    }
    for (std::size_t element = 0; element < kNumPresentationElements; ++element) {
        const ElementState before = elementState(element, described_);
        const ElementState after = elementState(element, view);
        if (sameState(before, after)) {
            continue;
        }
        PresentationEvent event;
        event.type = EventType::PresentationStateChanged;
        event.elementId = identifierOf(element);
        event.state = after;
        event.operationId = operationId;
        events.push_back(event);
        if (after.selected.value_or(false) && !before.selected.value_or(false)) {
            event.type = EventType::SelectedTabChanged;
            events.push_back(event);
        }
        if (after.visible != before.visible || after.available != before.available) {
            event.type = EventType::ElementVisibilityChanged;
            events.push_back(std::move(event));
        }
    }
    if (view.openPopup != described_.openPopup) {
        // Noted here and not from the final state: one request can close a menu and open it again.
        for (PendingOpen& open : waiting_) {
            open.menuClosed = open.menuClosed || std::cmp_equal(described_.openPopup, open.row);
        }
    }
    described_ = view;
}

void PresentationProvider::publish() {
    const std::scoped_lock lock(snapshotMutex_);
    snapshot_.view = described_;
}

void PresentationProvider::endClosedOpens(const PresentationError& error) {
    const std::scoped_lock lock(operationsMutex_);
    for (PendingOpen& open : waiting_) {
        if (open.menuClosed) {
            operations_.end(open.id, statusFor(error), error, std::move(open.results));
        }
    }
    std::erase_if(waiting_, [](const PendingOpen& open) { return open.menuClosed; });
}

void PresentationProvider::finish(OperationId id, OperationStatus status, std::optional<PresentationError> error,
                                  std::vector<ChangeResult> results, EventList events) {
    publish();
    endClosedOpens(supersededError());
    {
        const std::scoped_lock lock(operationsMutex_);
        operations_.end(id, status, std::move(error), std::move(results));
    }
    send(std::move(events));
    sendWaitingTerminals();
}

void PresentationProvider::send(EventList events) {
    for (PresentationEvent& event : events) {
        if (sink_ == nullptr || std::this_thread::get_id() != uiThread_) {
            return;  // read again for every event: a receiver may end the session
        }
        event.sequence = ++lastSequence_;
        sink_->onPresentationEvent(event);
    }
}

void PresentationProvider::sendWaitingTerminals() {
    std::vector<TerminalEvent> ended;
    {
        const std::scoped_lock lock(operationsMutex_);
        ended = operations_.takeUnsentTerminals();
    }
    EventList events;
    events.reserve(ended.size());
    for (TerminalEvent& terminal : ended) {
        PresentationEvent event;
        event.type =
            terminal.status == OperationStatus::Completed ? EventType::ActionCompleted : EventType::ActionFailed;
        event.operationId = terminal.id;
        event.status = terminal.status;
        event.error = std::move(terminal.error);
        events.push_back(std::move(event));
    }
    send(std::move(events));
}

}  // namespace Profundum

#endif  // KRATE_PRESENTATION_API
