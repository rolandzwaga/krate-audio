// ==============================================================================
// Presentation helper - the Presentation API's provider (Krate Demo Phase 17, plan section 3.4)
// ==============================================================================

#include "presentation/helper/presentation_provider.h"

#include "presentation/helper/presentation_editor.h"
#include "presentation/helper/presentation_highlight_styles.h"

#include "base/source/updatehandler.h"

#include <algorithm>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

namespace Krate::Plugins::Presentation {

namespace {

namespace Limits = PresentationLimits;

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
// Errors: fixed sentences; an element identifier goes into its own member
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
    return makeError(errorCodeForCheckStep(step), message, reason);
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

[[nodiscard]] PresentationError notOfferedError() {
    return stepError(CheckStep::ActionAdvertised, "The element does not offer the action.");
}

[[nodiscard]] PresentationError notAvailableError() {
    return stepError(CheckStep::ElementAvailable, "The element is not available.");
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

[[nodiscard]] PresentationError timeoutError() {
    return makeError(ErrorCode::OperationTimeout, "The operation did not complete in time.");
}

[[nodiscard]] PresentationError popupNotClosedError() {
    return makeError(ErrorCode::ActionExecutionFailed, "The open popup did not close.", "popup_not_closed");
}

[[nodiscard]] PresentationError shapeNotServedError() {
    return makeError(ErrorCode::ActionExecutionFailed, "A panel leaves no single rectangle of an element.",
                     "panel_shape_not_served");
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
                                                          std::int64_t actualRevision, std::int64_t actualGeneration) {
    const bool revisionDiffers = revision.has_value() && *revision != actualRevision;
    const bool generationDiffers = generation.has_value() && *generation != actualGeneration;
    if (!revisionDiffers && !generationDiffers) {
        return std::nullopt;
    }
    PresentationError error = stepError(CheckStep::SchemaGuards, "The request was made for another schema.");
    if (revisionDiffers) {
        error.expectedSchemaRevision = revision;
        error.actualSchemaRevision = actualRevision;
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

[[nodiscard]] std::vector<ChangeResult> notAppliedResults(const StateChangeRequest& request) {
    std::vector<ChangeResult> results;
    results.reserve(request.changes.size());
    for (const StateChange& change : request.changes) {
        results.push_back({.elementId = change.elementId,
                           .property = change.property,
                           .outcome = ChangeOutcome::NotApplied,
                           .error = std::nullopt});
    }
    return results;
}

/// The results of an operation that ends before it is applied; only set_presentation_state has any.
[[nodiscard]] std::vector<ChangeResult> notAppliedResults(const PresentationRequest& request) {
    const auto* const changes = std::get_if<StateChangeRequest>(&request);
    return changes == nullptr ? std::vector<ChangeResult>{} : notAppliedResults(*changes);
}

[[nodiscard]] bool isOutside(std::optional<std::int64_t> value, std::int64_t low, std::int64_t high) noexcept {
    return value.has_value() && (*value < low || *value > high);
}

// ------------------------------------------------------------------------------
// Elements and their states
// ------------------------------------------------------------------------------

[[nodiscard]] ElementType typeOf(const ElementModel& model, std::size_t element) noexcept {
    return element < model.rows().size() ? model.rows()[element].type : ElementType::Tooltip;
}

[[nodiscard]] std::string identifierOf(const ElementModel& model, std::size_t element) {
    std::string id(model.rows()[model.rowOfElement(element)].id);
    if (element >= model.rows().size()) {
        id += ".tooltip";
    }
    return id;
}

/// A menu fades in; the preset browser does not.
[[nodiscard]] bool isOptionMenu(const ElementModel& model, std::size_t element) noexcept {
    return typeOf(model, element) == ElementType::Popup && !model.rows()[element].isPresetBrowser;
}

/// The settable properties that the contract gives to the type. A panel has `expanded` and never `open`.
[[nodiscard]] bool hasProperty(ElementType type, StateProperty property) noexcept {
    switch (property) {
    case StateProperty::Selected:
        return type == ElementType::Tab;
    case StateProperty::Open:
        return type == ElementType::Popup;
    case StateProperty::Expanded:
        return type == ElementType::Panel || type == ElementType::Section;
    case StateProperty::Highlighted:
        return type != ElementType::Tooltip;
    case StateProperty::TooltipVisible:
        return type == ElementType::Tooltip;
    }
    return false;  // not reached: step 1 has refused a value outside the enum
}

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

/// What `highlight` asks for; the other actions do not read it. Without a style it is demo_focus, index 0.
struct HighlightOrder {
    std::uint8_t style = 0;  // an index into highlightStyles()
    std::optional<std::int64_t> durationMs;

    [[nodiscard]] HighlightEntry entry() const noexcept {
        return {.mark = durationMs.has_value() ? HighlightMark::Timed : HighlightMark::Persistent, .style = style};
    }
};

/// The request has passed the checks, so its style is declared.
[[nodiscard]] HighlightOrder highlightOrderOf(const ActionRequest& request) noexcept {
    HighlightOrder order;
    if (request.arguments.has_value()) {
        order.durationMs = request.arguments->durationMs;
        if (request.arguments->style.has_value()) {
            order.style = highlightStyleNamed(*request.arguments->style).value_or(std::uint8_t{0});
        }
    }
    return order;
}

/// A row that is highlighted already needs no more room. One that is not drawn at the moment counts too.
[[nodiscard]] bool hasRoomForHighlight(std::size_t row, const PresentationViewState& view,
                                       std::int64_t maxHighlights) noexcept {
    const auto held = std::ranges::count_if(
        view.highlights, [](const HighlightEntry& entry) { return entry.mark != HighlightMark::None; });
    return view.highlights[row].mark != HighlightMark::None || held < maxHighlights;
}

/// The contract's no-op rule. False for `expand` and `collapse`: the adapter moves a panel also when it is already
/// there, because its handle can be wrong (Phase 13 plan, PD5).
[[nodiscard]] bool holdsAlready(std::size_t row, ActionType action, const HighlightOrder& highlight,
                                const PresentationViewState& view) noexcept {
    switch (action) {
    case ActionType::Select:
        return std::ranges::find(view.selectedTabs, row) != view.selectedTabs.end();
    case ActionType::Open:
        return std::cmp_equal(view.openPopup, row);
    case ActionType::Close:
        return !std::cmp_equal(view.openPopup, row);
    case ActionType::Highlight:
        return view.highlights[row] == highlight.entry();
    case ActionType::ClearHighlight:
        return view.highlights[row].mark == HighlightMark::None;
    case ActionType::ShowTooltip:
        return std::cmp_equal(view.tooltip, row);
    case ActionType::HideTooltip:
        return !std::cmp_equal(view.tooltip, row);
    case ActionType::Expand:
    case ActionType::Collapse:
    case ActionType::ScrollTo:
        break;
    }
    return false;
}

/// The three actions that need the element on the screen.
[[nodiscard]] bool needsShownElement(ActionType action) noexcept {
    return action == ActionType::Highlight || action == ActionType::Open || action == ActionType::ShowTooltip;
}

[[nodiscard]] bool sameHighlight(const std::optional<HighlightState>& a,
                                 const std::optional<HighlightState>& b) noexcept {
    if (!a.has_value() || !b.has_value()) {
        return a.has_value() == b.has_value();
    }
    return a->style == b->style && a->persistent == b->persistent;
}

/// Over the properties that elementStateOf can set.
[[nodiscard]] bool sameState(const ElementState& a, const ElementState& b) noexcept {
    return a.selected == b.selected && a.open == b.open && a.expanded == b.expanded && a.visible == b.visible &&
           a.available == b.available && a.tooltipVisible == b.tooltipVisible &&
           sameHighlight(a.highlighted, b.highlighted);
}

}  // namespace

// ==============================================================================
// Private helpers
// ==============================================================================

struct PresentationProvider::Internals {
    using EventList = std::vector<PresentationEvent>;

    /// A failed check, with the step that decides which of several is answered.
    struct CheckFailure {
        CheckStep step = CheckStep::ShapeAndBounds;
        PresentationError error;
    };

    // Any thread.
    [[nodiscard]] static Clock::time_point currentTime(const PresentationProvider& self);
    [[nodiscard]] static Snapshot currentSnapshot(const PresentationProvider& self);
    [[nodiscard]] static bool offersAction(const PresentationProvider& self, ElementType type,
                                           ActionType action) noexcept;
    /// Hands the operations that have ended to the seam onOperationEnded. The caller holds neither operationsMutex_ nor
    /// snapshotMutex_, and calls it after every release of operationsMutex_ under which an operation can have ended.
    static void reportEnded(PresentationProvider& self);

    // A request, on the calling thread. The caller holds operationsMutex_, except for admitWithoutElement, which takes
    // it.
    [[nodiscard]] static std::optional<PresentationError> checkAction(const PresentationProvider& self,
                                                                      const ActionRequest& request);
    /// Steps 1 to 6 of the request and of every change. `results` gets one entry per change, or none when the number of
    /// changes is out of bounds.
    [[nodiscard]] static std::optional<PresentationError> checkStateChanges(const PresentationProvider& self,
                                                                            const StateChangeRequest& request,
                                                                            std::vector<ChangeResult>& results);
    [[nodiscard]] static std::optional<CheckFailure> checkChange(const PresentationProvider& self,
                                                                 const StateChange& change);
    [[nodiscard]] static ActionResponse admitWithoutElement(PresentationProvider& self, OperationKind kind,
                                                            const PresentationRequest& request,
                                                            const OperationOptions& options);
    /// Queues the operation, or records it as failed when `error` is set or 256 have not ended. A refused
    /// set_presentation_state is recorded with `results`.
    [[nodiscard]] static ActionResponse admitRequest(PresentationProvider& self, OperationRecord record,
                                                     const PresentationRequest& request,
                                                     std::optional<std::int64_t> timeoutMs,
                                                     std::optional<PresentationError> error,
                                                     const std::vector<ChangeResult>& results = {});

    // The tick, on the UI thread with a served editor. No lock is held while a view changes or an event is delivered.
    static void runTick(PresentationProvider& self);
    static void expireHighlights(PresentationProvider& self);
    /// Describes and delivers what changed without an operation: by the user, or because a highlight's time was over.
    static void reportOutsideChanges(PresentationProvider& self);
    static void endStoppedOpens(PresentationProvider& self);
    [[nodiscard]] static std::optional<PresentationError> stopReason(const PresentationProvider& self,
                                                                     const PendingOpen& waiting);
    static void completeDrawnOpens(PresentationProvider& self);
    static void applyQueued(PresentationProvider& self);
    static void applyOperation(PresentationProvider& self, const QueuedOperation& operation);
    [[nodiscard]] static bool waitsForMenu(const PresentationProvider& self, const PresentationRequest& request);
    /// `results` has one entry per change, all not_applied.
    [[nodiscard]] static std::optional<PresentationError> applyChanges(PresentationProvider& self, EventList& events,
                                                                       OperationId operationId,
                                                                       const StateChangeRequest& request,
                                                                       std::vector<ChangeResult>& results);
    /// Makes one change and appends its state events, also those of a change that failed half-way.
    [[nodiscard]] static std::optional<PresentationError> applyAction(PresentationProvider& self, EventList& events,
                                                                      OperationId operationId,
                                                                      const std::string& elementId, ActionType action,
                                                                      const HighlightOrder& highlight);

    // Changes of the views, which the caller describes afterwards.
    [[nodiscard]] static std::optional<PresentationError> changeViews(PresentationProvider& self, std::size_t row,
                                                                      ActionType action,
                                                                      const HighlightOrder& highlight);
    [[nodiscard]] static std::optional<PresentationError> resetViews(PresentationProvider& self);
    static void clearHighlights(PresentationProvider& self);
    /// False when a panel would leave no single rectangle of a highlighted element, the tooltip's or the open menu's.
    [[nodiscard]] static bool shapesAreServed(const PresentationProvider& self, const PresentationViewState& view);
    /// The first part of clearHiddenIn. false = the popup did not close.
    [[nodiscard]] static bool closePopupHiddenIn(PresentationProvider& self, const PresentationViewState& view);
    /// The rest of clearHiddenIn.
    static void removeOverlaysHiddenIn(PresentationProvider& self, const PresentationViewState& view);

    /// Appends the state events that lead from described_ to `view`. `view` becomes the new described_.
    static void describeChange(PresentationProvider& self, EventList& events, const PresentationViewState& view,
                               std::optional<OperationId> operationId);
    static void describeStep(PresentationProvider& self, EventList& events, const PresentationViewState& view,
                             std::optional<OperationId> operationId);
    static void publishSnapshot(PresentationProvider& self);  // described_ becomes the snapshot's view
    /// Ends the operations whose menu has closed. Their terminal events wait until the caller has delivered its state
    /// events.
    static void endClosedOpens(PresentationProvider& self, const PresentationError& error);
    /// The contract's order: the snapshot, the status, the state events, the terminal event. An open that this
    /// operation superseded ends just before it.
    static void finishOperation(PresentationProvider& self, OperationId id, OperationStatus status,
                                std::optional<PresentationError> error, std::vector<ChangeResult> results,
                                EventList events);
    static void deliverEvents(PresentationProvider& self, EventList events);
    static void deliverWaitingTerminals(PresentationProvider& self);
};

PresentationProvider::PresentationProvider(const ElementModel& model, std::thread::id uiThread,
                                           OperationId firstOperationId, const PresentationTestSeams& seams)
    : model_(&model),
      uiThread_(uiThread),
      seams_(&seams),
      capabilities_(model.capabilityDocument()),
      schemaRevision_(model.schemaDocument(1).schemaRevision),
      operations_(firstOperationId, seams),
      highlightEnds_(model.rows().size()) {}

// ==============================================================================
// Queries, on the calling thread
// ==============================================================================

NegotiateResponse PresentationProvider::negotiatePresentationVersion(const VersionRange& offered) noexcept {
    return answer<NegotiateResponse>([&offered] {
        const NegotiationOutcome outcome = negotiateVersion(offered, kApiVersion);
        NegotiateResponse response;
        response.result = outcome.agreed;
        if (outcome.error.has_value()) {
            response.error = makeError(*outcome.error, "The offered range holds no version that this plugin has.");
        }
        return response;
    });
}

CapabilitiesResponse PresentationProvider::getPresentationCapabilities() noexcept {
    return answer<CapabilitiesResponse>([this] {
        CapabilitiesResponse response;
        response.result = capabilities_;
        return response;
    });
}

LifecycleResponse PresentationProvider::getLifecycleStatus() noexcept {
    return answer<LifecycleResponse>([this] {
        const std::scoped_lock lock(operationsMutex_);
        // False from the start of a close and of terminate.
        const bool editorOpen = Internals::currentSnapshot(*this).editorOpen;
        LifecycleResponse response;
        response.result =
            LifecycleStatus{.editorExists = editorOpen,
                            .editorVisible = editorOpen,
                            .operationsAvailable = editorOpen,
                            .nonTerminalOperations = static_cast<std::int64_t>(operations_.openCount())};
        return response;
    });
}

SchemaResponse PresentationProvider::getPresentationSchema() noexcept {
    return answer<SchemaResponse>([this] {
        SchemaResponse response;
        response.result = model_->schemaDocument(Internals::currentSnapshot(*this).schemaGeneration);
        return response;
    });
}

StateResponse PresentationProvider::getPresentationState(const StateQuery& query) noexcept {
    return answer<StateResponse>([this, &query] {
        StateResponse response;
        if (const auto failure = validateStateQuery(query)) {
            response.error = malformedError(failure->reason);
            return response;
        }
        const Snapshot current = Internals::currentSnapshot(*this);
        if (!current.editorOpen) {
            response.error = noEditorError();
            return response;
        }
        if (query.elementIds.has_value()) {
            for (const std::string& id : *query.elementIds) {
                if (!model_->elementNamed(id).has_value()) {
                    response.error = unknownElementError(id);
                    return response;
                }
            }
        }
        response.result = StateReport{.schemaRevision = schemaRevision_,
                                      .schemaGeneration = current.schemaGeneration,
                                      .state = stateDocument(*model_, current.view, query)};
        return response;
    });
}

OperationStatusResponse PresentationProvider::getOperationStatus(OperationId operationId) noexcept {
    return answer<OperationStatusResponse>([this, operationId] {
        OperationStatusResponse response;
        const std::scoped_lock lock(operationsMutex_);
        response.result = operations_.recordOf(operationId);
        if (!response.result.has_value()) {
            response.error = unknownOperationError(operationId);
        }
        return response;
    });
}

// ==============================================================================
// Mutating operations, on the calling thread: check, record, queue
// ==============================================================================
// A mutating call from inside the event sink does not arrive here: by the contract the transport adapter answers it
// with reentrant_call ("Re-entry from the event sink").

ActionResponse PresentationProvider::performPresentationAction(const ActionRequest& request) noexcept {
    return answer<ActionResponse>([this, &request] {
        OperationRecord record;
        record.operation = OperationKind::PerformPresentationAction;
        ActionResponse response;
        {
            const std::scoped_lock lock(operationsMutex_);
            std::optional<PresentationError> error = Internals::checkAction(*this, request);
            if (isValidElementId(request.elementId)) {  // a malformed one is not repeated
                record.elementId = request.elementId;
                record.action = request.action;
            }
            if (!error.has_value() && request.action == ActionType::Open) {
                const std::optional<std::size_t> element = model_->elementNamed(request.elementId);
                if (element.has_value() && isOptionMenu(*model_, *element)) {
                    record.status = OperationStatus::Pending;  // a menu is complete at a later tick at the earliest
                }
            }
            response =
                Internals::admitRequest(*this, std::move(record), request, request.timeoutMs, std::move(error));
        }
        Internals::reportEnded(*this);
        return response;
    });
}

StateChangeResponse PresentationProvider::setPresentationState(const StateChangeRequest& request) noexcept {
    return answer<StateChangeResponse>([this, &request] {
        OperationRecord record;
        record.operation = OperationKind::SetPresentationState;
        std::vector<ChangeResult> results;
        ActionResponse admitted;
        {
            const std::scoped_lock lock(operationsMutex_);
            std::optional<PresentationError> error = Internals::checkStateChanges(*this, request, results);
            admitted = Internals::admitRequest(*this, std::move(record), request, request.timeoutMs,
                                               std::move(error), results);
        }
        Internals::reportEnded(*this);

        StateChangeResponse response;
        response.operationId = admitted.operationId;
        response.status = admitted.status;
        response.error = std::move(admitted.error);
        if (response.error.has_value()) {  // an admitted request has its results when it has ended
            response.results = std::move(results);
        }
        return response;
    });
}

CancelResponse PresentationProvider::cancelOperation(OperationId operationId) noexcept {
    return answer<CancelResponse>([this, operationId] {
        CancelResponse response;
        {
            const std::scoped_lock lock(operationsMutex_);
            response.result = operations_.cancelOperationById(operationId);
        }
        Internals::reportEnded(*this);
        if (!response.result.has_value()) {
            response.error = unknownOperationError(operationId);
        }
        return response;
    });
}

ActionResponse PresentationProvider::clearAllHighlights(const OperationOptions& options) noexcept {
    return answer<ActionResponse>([this, &options] {
        return Internals::admitWithoutElement(*this, OperationKind::ClearAllHighlights, ClearAllHighlightsRequest{},
                                              options);
    });
}

ActionResponse PresentationProvider::resetPresentationState(const OperationOptions& options) noexcept {
    return answer<ActionResponse>([this, &options] {
        return Internals::admitWithoutElement(*this, OperationKind::ResetPresentationState, ResetPresentationRequest{},
                                              options);
    });
}

PresentationProvider::Clock::time_point PresentationProvider::Internals::currentTime(
    const PresentationProvider& self) {
    return self.seams_->clock ? self.seams_->clock() : Clock::now();
}

PresentationProvider::Snapshot PresentationProvider::Internals::currentSnapshot(const PresentationProvider& self) {
    const std::scoped_lock lock(self.snapshotMutex_);
    return self.snapshot_;
}

/// An element offers what its type allows and the plugin is capable of. The contract also allows `open` and `close` on
/// a panel and `expand` and `collapse` on a section; the helper serves neither.
bool PresentationProvider::Internals::offersAction(const PresentationProvider& self, ElementType type,
                                                   ActionType action) noexcept {
    if (type == ElementType::Panel && (action == ActionType::Open || action == ActionType::Close)) {
        return false;
    }
    if (type == ElementType::Section && (action == ActionType::Expand || action == ActionType::Collapse)) {
        return false;
    }
    const std::optional<Capability> capability = capabilityForAction(type, action);
    return capability.has_value() && self.capabilities_.capabilities.hasCapability(*capability);
}

void PresentationProvider::Internals::reportEnded(PresentationProvider& self) {
    if (!self.seams_->onOperationEnded) {
        return;
    }
    std::vector<OperationRecord> ended;
    {
        const std::scoped_lock lock(self.operationsMutex_);
        ended = self.operations_.takeEndedRecords();
    }
    for (const OperationRecord& record : ended) {
        self.seams_->onOperationEnded(record);
    }
}

std::optional<PresentationError> PresentationProvider::Internals::checkAction(const PresentationProvider& self,
                                                                              const ActionRequest& request) {
    // 1: shape and bounds.
    if (const auto failure = validateActionRequest(request)) {
        return malformedError(failure->reason);
    }
    // 2: an editor.
    const Snapshot current = currentSnapshot(self);
    if (!current.editorOpen) {
        return noEditorError();
    }
    // 3: the guards.
    if (auto error = guardError(request.schemaRevision, request.schemaGeneration, self.schemaRevision_,
                                current.schemaGeneration)) {
        return error;
    }
    // 4: the element.
    const std::optional<std::size_t> element = self.model_->elementNamed(request.elementId);
    if (!element.has_value()) {
        return unknownElementError(request.elementId);
    }

    const auto ofElement = [&request](PresentationError error) {
        error.elementId = request.elementId;
        error.action = request.action;
        return error;
    };
    // 5: the action.
    if (!offersAction(self, typeOf(*self.model_, *element), request.action)) {
        return ofElement(notOfferedError());
    }
    // 6: the argument values. Only `highlight` has arguments.
    const std::vector<std::string>& styles = self.capabilities_.highlightStyles;
    if (request.arguments.has_value() && request.arguments->style.has_value() &&
        std::ranges::find(styles, *request.arguments->style) == styles.end()) {
        return ofElement(
            stepError(CheckStep::ArgumentValues, "The highlight style is not declared.", "undeclared_style"));
    }
    // 7: availability. Checked again when the request's turn comes. Whether the element shows is judged only then,
    // because a request before this one can still move a panel.
    if (!elementAvailableFor(*self.model_, *element, request.action, current.view)) {
        return ofElement(notAvailableError());
    }
    // 8: capacity for one more highlight; admitRequest() checks the number of operations.
    if (request.action == ActionType::Highlight &&
        !hasRoomForHighlight(*element, current.view, self.capabilities_.maxHighlights)) {
        return ofElement(tooManyHighlightsError());
    }
    return std::nullopt;
}

std::optional<PresentationError> PresentationProvider::Internals::checkStateChanges(
    const PresentationProvider& self, const StateChangeRequest& request, std::vector<ChangeResult>& results) {
    if (request.changes.size() < Limits::kMinChangesPerRequest) {
        return malformedError("too_few");
    }
    if (request.changes.size() > Limits::kMaxChangesPerRequest) {
        return malformedError("too_many");
    }

    // Steps 1 to 3 of the request itself.
    std::optional<CheckFailure> ofRequest;
    const Snapshot current = currentSnapshot(self);
    if (isOutside(request.schemaRevision, Limits::kMinSchemaNumber, Limits::kMaxSchemaNumber) ||
        isOutside(request.schemaGeneration, Limits::kMinSchemaNumber, Limits::kMaxSchemaNumber) ||
        isOutside(request.timeoutMs, Limits::kMinTimeoutMs, Limits::kMaxTimeoutMs)) {
        ofRequest = CheckFailure{.step = CheckStep::ShapeAndBounds, .error = malformedError("out_of_range")};
    } else if (!current.editorOpen) {
        ofRequest = CheckFailure{.step = CheckStep::EditorExists, .error = noEditorError()};
    } else if (auto error = guardError(request.schemaRevision, request.schemaGeneration, self.schemaRevision_,
                                       current.schemaGeneration)) {
        ofRequest = CheckFailure{.step = CheckStep::SchemaGuards, .error = std::move(*error)};
    }

    // Steps 1 and 4 to 6 of every change. The first one with the lowest step is the answer.
    std::optional<CheckFailure> ofChanges;
    results = notAppliedResults(request);
    for (std::size_t i = 0; i < request.changes.size(); ++i) {
        std::optional<CheckFailure> failure = checkChange(self, request.changes[i]);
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
        results = notAppliedResults(request);  // the request failed, not one of its changes
        return std::move(ofRequest->error);
    }
    if (ofChanges.has_value()) {
        return std::move(ofChanges->error);
    }
    return std::nullopt;
}

std::optional<PresentationProvider::Internals::CheckFailure> PresentationProvider::Internals::checkChange(
    const PresentationProvider& self, const StateChange& change) {
    const auto failed = [&change](CheckStep step, PresentationError error) {
        error.property = change.property;
        return CheckFailure{.step = step, .error = std::move(error)};
    };
    if (!isValidElementId(change.elementId)) {
        return failed(CheckStep::ShapeAndBounds, malformedError("bad_grammar"));
    }
    if (toWireName(change.property).empty()) {
        return CheckFailure{.step = CheckStep::ShapeAndBounds, .error = malformedError("out_of_range")};
    }
    if (change.property == StateProperty::Selected && !change.value) {
        return failed(CheckStep::ShapeAndBounds, malformedError("selected_only_true"));
    }
    const std::optional<std::size_t> element = self.model_->elementNamed(change.elementId);
    if (!element.has_value()) {
        return failed(CheckStep::ElementKnown, unknownElementError(change.elementId));
    }

    // A property that the type does not carry is a wrong argument (step 6); one that the type carries and this element
    // does not offer is an unsupported action (step 5).
    const ElementType type = typeOf(*self.model_, *element);
    if (!hasProperty(type, change.property)) {
        PresentationError error = stepError(CheckStep::ArgumentValues, "The element does not have the property.",
                                            "property_not_applicable");
        error.elementId = change.elementId;
        return failed(CheckStep::ArgumentValues, std::move(error));
    }
    const ActionType action = actionOf(change.property, change.value);
    if (!offersAction(self, type, action)) {
        PresentationError error = notOfferedError();
        error.elementId = change.elementId;
        error.action = action;
        return failed(CheckStep::ActionAdvertised, std::move(error));
    }
    return std::nullopt;
}

ActionResponse PresentationProvider::Internals::admitWithoutElement(PresentationProvider& self, OperationKind kind,
                                                                    const PresentationRequest& request,
                                                                    const OperationOptions& options) {
    OperationRecord record;
    record.operation = kind;
    ActionResponse response;
    {
        const std::scoped_lock lock(self.operationsMutex_);
        std::optional<PresentationError> error;
        if (const auto failure = validateOperationOptions(options)) {
            error = malformedError(failure->reason);
        } else if (!currentSnapshot(self).editorOpen) {
            error = noEditorError();
        }
        response = admitRequest(self, std::move(record), request, options.timeoutMs, std::move(error));
    }
    reportEnded(self);
    return response;
}

ActionResponse PresentationProvider::Internals::admitRequest(PresentationProvider& self, OperationRecord record,
                                                             const PresentationRequest& request,
                                                             std::optional<std::int64_t> timeoutMs,
                                                             std::optional<PresentationError> error,
                                                             const std::vector<ChangeResult>& results) {
    ActionResponse response;
    if (!error.has_value()) {
        QueuedOperation operation{.id = 0, .request = request, .deadline = std::nullopt};
        if (timeoutMs.has_value()) {
            operation.deadline = currentTime(self) + std::chrono::milliseconds(*timeoutMs);
        }
        if (const std::optional<OperationId> id = self.operations_.admitOperation(record)) {
            operation.id = *id;
            self.operations_.queueOperation(std::move(operation));
            response.operationId = *id;
            response.status = record.status;
            return response;
        }
        error = stepError(CheckStep::Capacity, "Too many operations have not ended yet.",
                          "too_many_pending_operations");
    }
    record.results = results;
    record.error = error;
    response.operationId = self.operations_.recordFailed(std::move(record));
    response.status = OperationStatus::Failed;
    response.error = std::move(error);
    return response;
}

OperationId PresentationProvider::nextOperationId() const noexcept {
    const std::scoped_lock lock(operationsMutex_);
    return operations_.nextOperationId();
}

// ==============================================================================
// Editor lifecycle, on the UI thread
// ==============================================================================

void PresentationProvider::setPresentationEventSink(IPresentationEventSink* sink) noexcept { sink_ = sink; }

void PresentationProvider::onEditorOpened(PresentationEditor& editor) noexcept {
    try {
        // An editor fills a second menu of the same parameter with a deferred update, up to 33 ms from now. Until then
        // it has no rows and could not open, so the update runs before a request can find the editor.
        Steinberg::UpdateHandler::instance()->triggerDeferedUpdates();
        described_ = editor.readViewState();
        editor_ = &editor;
        const std::scoped_lock lock(operationsMutex_, snapshotMutex_);
        snapshot_.view = described_;
        snapshot_.editorOpen = true;
    } catch (...) {
        editor_ = nullptr;  // no tick runs and every request is answered with editor_unavailable
    }
}

/// The editor object is already gone (the service releases it first). Sends no event.
void PresentationProvider::onEditorClosing() noexcept {
    editor_ = nullptr;
    std::vector<PendingOpen> waiting = std::exchange(waiting_, std::vector<PendingOpen>{});
    try {
        {
            const std::scoped_lock lock(operationsMutex_, snapshotMutex_);
            snapshot_.editorOpen = false;  // first: nothing below may leave it open
            const PresentationError error =
                makeError(ErrorCode::OperationCancelled, "The editor was closed.", "editor_closed");
            for (PendingOpen& pending : waiting) {  // their changes were made, so they keep their own results
                operations_.endOperation(pending.id, statusFor(error), error, std::move(pending.results));
            }
            operations_.cancelAllOperations(error);
        }
        Internals::reportEnded(*this);
    } catch (...) {  // NOLINT(bugprone-empty-catch): out of memory; the editor is closed and requests are refused
    }
}

void PresentationProvider::shutdownProvider() noexcept {
    onEditorClosing();  // also without an editor: no request is admitted from here on
    sink_ = nullptr;
}

void PresentationProvider::raiseSchemaGeneration() {
    PresentationEvent event;
    event.type = EventType::SchemaChanged;
    event.schemaRevision = schemaRevision_;
    {
        const std::scoped_lock lock(snapshotMutex_);
        event.schemaGeneration = ++snapshot_.schemaGeneration;
    }
    Internals::deliverEvents(*this, {std::move(event)});
}

// ==============================================================================
// The tick, on the UI thread
// ==============================================================================

void PresentationProvider::onUiTick() noexcept {
    if (inTick_ || editor_ == nullptr) {
        return;  // inTick_: a nested message loop, for example a file dialog of the preset browser
    }
    inTick_ = true;
    try {
        Internals::runTick(*this);
    } catch (...) {  // NOLINT(bugprone-empty-catch): out of memory; the next tick goes on with what is left
    }
    inTick_ = false;
}

/// Plan section 2.4, in its order. The terminal events that requests left behind go first.
void PresentationProvider::Internals::runTick(PresentationProvider& self) {
    deliverWaitingTerminals(self);
    if (self.editor_ == nullptr) {
        return;  // the receiver of an event has closed the editor
    }
    self.editor_->refreshOverlays();
    expireHighlights(self);
    reportOutsideChanges(self);
    endStoppedOpens(self);
    completeDrawnOpens(self);
    applyQueued(self);
}

/// reportOutsideChanges describes it.
void PresentationProvider::Internals::expireHighlights(PresentationProvider& self) {
    const Clock::time_point time = currentTime(self);
    for (std::size_t row = 0; row < self.described_.highlights.size(); ++row) {
        if (self.described_.highlights[row].mark == HighlightMark::Timed && self.highlightEnds_[row] <= time) {
            self.editor_->setHighlight(row, HighlightEntry{});
        }
    }
}

void PresentationProvider::Internals::reportOutsideChanges(PresentationProvider& self) {
    const PresentationViewState view = self.editor_->readViewState();
    if (view == self.described_) {
        return;
    }
    if (!self.clearHiddenIn(view)) {
        removeOverlaysHiddenIn(self, view);  // the user's change stands even when a menu does not close
    }
    EventList events;
    describeChange(self, events, self.editor_->readViewState(), std::nullopt);
    publishSnapshot(self);
    endClosedOpens(self, closedByUserError());
    deliverEvents(self, std::move(events));
    deliverWaitingTerminals(self);
}

/// The menu closes first, then the operation ends. The others that wait for the same menu end superseded. A receiver
/// that closes the editor empties waiting_, which ends this loop and the one in completeDrawnOpens.
void PresentationProvider::Internals::endStoppedOpens(PresentationProvider& self) {
    for (std::size_t i = 0; i < self.waiting_.size();) {
        std::optional<PresentationError> error = stopReason(self, self.waiting_[i]);
        if (!error.has_value()) {
            ++i;
            continue;
        }
        EventList events;
        if (self.editor_->closeOpenPopup() == MenuCloseResult::NotClosed) {
            error = popupNotClosedError();
            error->elementId = identifierOf(*self.model_, self.waiting_[i].row);
        } else {
            describeChange(self, events, self.editor_->readViewState(), self.waiting_[i].id);
        }
        PendingOpen pending = std::move(self.waiting_[i]);
        self.waiting_.erase(self.waiting_.begin() + static_cast<std::ptrdiff_t>(i));
        const OperationStatus status = statusFor(*error);
        finishOperation(self, pending.id, status, std::move(error), std::move(pending.results), std::move(events));
    }
}

/// A cancel request comes before a deadline. nullopt = the operation goes on waiting.
std::optional<PresentationError> PresentationProvider::Internals::stopReason(const PresentationProvider& self,
                                                                             const PendingOpen& waiting) {
    {
        const std::scoped_lock lock(self.operationsMutex_);
        if (self.operations_.cancelRequested(waiting.id)) {
            return makeError(ErrorCode::OperationCancelled, "The operation was cancelled.");
        }
    }
    if (waiting.deadline.has_value() && currentTime(self) >= *waiting.deadline) {
        return timeoutError();
    }
    return std::nullopt;
}

/// At most one popup is open and an operation whose menu closed has ended, so all that wait, wait for the open menu.
void PresentationProvider::Internals::completeDrawnOpens(PresentationProvider& self) {
    while (!self.waiting_.empty() && self.editor_->openMenuFullyDrawn()) {
        PendingOpen pending = std::move(self.waiting_.front());
        self.waiting_.erase(self.waiting_.begin());
        finishOperation(self, pending.id, OperationStatus::Completed, std::nullopt, std::move(pending.results), {});
    }
}

void PresentationProvider::Internals::applyQueued(PresentationProvider& self) {
    std::vector<QueuedOperation> queued;
    {
        const std::scoped_lock lock(self.operationsMutex_);
        queued = self.operations_.takeQueued();  // in identifier order: identifiers are given under the same lock
    }
    for (const QueuedOperation& operation : queued) {
        if (self.editor_ == nullptr) {
            return;  // the receiver of an event has closed the editor, which ended the rest
        }
        try {
            applyOperation(self, operation);
        } catch (...) {  // out of memory: the operation still ends, and the next ones have their turn
            finishOperation(self, operation.id, OperationStatus::Failed,
                            makeError(ErrorCode::ActionExecutionFailed, "The operation could not be applied."),
                            notAppliedResults(operation.request), {});
        }
    }
}

void PresentationProvider::Internals::applyOperation(PresentationProvider& self, const QueuedOperation& operation) {
    {
        // It has ended already when the receiver of an earlier event closed the editor. Another editor can be open by
        // now, and it must not get this operation.
        const std::scoped_lock lock(self.operationsMutex_);
        if (!self.operations_.isStillOpen(operation.id)) {
            return;
        }
    }
    if (operation.deadline.has_value() && currentTime(self) >= *operation.deadline) {
        finishOperation(self, operation.id, OperationStatus::Failed, timeoutError(),
                        notAppliedResults(operation.request), {});
        return;
    }

    EventList events;
    std::optional<PresentationError> error;
    std::vector<ChangeResult> results = notAppliedResults(operation.request);
    if (const auto* const action = std::get_if<ActionRequest>(&operation.request)) {
        error = applyAction(self, events, operation.id, action->elementId, action->action, highlightOrderOf(*action));
        if (error.has_value()) {
            error->action = action->action;
        }
    } else if (const auto* const changes = std::get_if<StateChangeRequest>(&operation.request)) {
        error = applyChanges(self, events, operation.id, *changes, results);
    } else {
        if (std::holds_alternative<ResetPresentationRequest>(operation.request)) {
            error = resetViews(self);
        } else {
            clearHighlights(self);
        }
        describeChange(self, events, self.editor_->readViewState(), operation.id);
    }

    if (!error.has_value() && waitsForMenu(self, operation.request)) {
        publishSnapshot(self);
        endClosedOpens(self, supersededError());
        self.waiting_.push_back({.id = operation.id,
                                 .row = static_cast<std::size_t>(self.described_.openPopup),
                                 .deadline = operation.deadline,
                                 .results = std::move(results)});
        {
            const std::scoped_lock lock(self.operationsMutex_);
            self.operations_.setPending(operation.id);
        }
        deliverEvents(self, std::move(events));
        deliverWaitingTerminals(self);
        return;
    }
    const OperationStatus status = error.has_value() ? OperationStatus::Failed : OperationStatus::Completed;
    finishOperation(self, operation.id, status, std::move(error), std::move(results), std::move(events));
}

/// True when the request opened the option menu that shows now, and that menu still fades in.
bool PresentationProvider::Internals::waitsForMenu(const PresentationProvider& self,
                                                   const PresentationRequest& request) {
    if (self.described_.openPopup < 0) {
        return false;
    }
    const auto row = static_cast<std::size_t>(self.described_.openPopup);
    if (!isOptionMenu(*self.model_, row) || self.editor_->openMenuFullyDrawn()) {
        return false;
    }
    const std::string_view menu = self.model_->rows()[row].id;
    if (const auto* const action = std::get_if<ActionRequest>(&request)) {
        return action->action == ActionType::Open && action->elementId == menu;
    }
    const auto* const changes = std::get_if<StateChangeRequest>(&request);
    return changes != nullptr && std::ranges::any_of(changes->changes, [menu](const StateChange& change) {
               return change.property == StateProperty::Open && change.value && change.elementId == menu;
           });
}

/// In request order, up to the first change that fails. Each is judged at its turn, after the ones before it.
std::optional<PresentationError> PresentationProvider::Internals::applyChanges(PresentationProvider& self,
                                                                               EventList& events,
                                                                               OperationId operationId,
                                                                               const StateChangeRequest& request,
                                                                               std::vector<ChangeResult>& results) {
    for (std::size_t i = 0; i < request.changes.size(); ++i) {
        const StateChange& change = request.changes[i];
        std::optional<PresentationError> error = applyAction(self, events, operationId, change.elementId,
                                                             actionOf(change.property, change.value), HighlightOrder{});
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

/// Checks 1 and 2 of one change, availability and binding; changeViews makes the others.
std::optional<PresentationError> PresentationProvider::Internals::applyAction(
    PresentationProvider& self, EventList& events, OperationId operationId, const std::string& elementId,
    ActionType action, const HighlightOrder& highlight) {
    const std::optional<std::size_t> element = self.model_->elementNamed(elementId);
    if (!element.has_value()) {
        return unknownElementError(elementId);  // not reached: step 4 has refused it
    }
    const std::size_t row = self.model_->rowOfElement(*element);
    std::optional<PresentationError> error;
    // The tab may have changed since the request.
    if (!elementAvailableFor(*self.model_, *element, action, self.described_)) {
        error = notAvailableError();
    } else if (!self.editor_->isBound(row)) {
        error = makeError(ErrorCode::ActionExecutionFailed, "The editor has no view for the element.",
                          "view_not_bound");
    } else {
        error = changeViews(self, row, action, highlight);
        // Also after a failure: a part may have changed.
        describeChange(self, events, self.editor_->readViewState(), operationId);
    }
    if (error.has_value()) {
        error->elementId = elementId;
    }
    return error;
}

/// Checks 3 to 5, no-op, capacity and shown part, then the change.
std::optional<PresentationError> PresentationProvider::Internals::changeViews(PresentationProvider& self,
                                                                              std::size_t row, ActionType action,
                                                                              const HighlightOrder& highlight) {
    const auto restartHighlightTime = [&self, row, durationMs = highlight.durationMs] {
        if (durationMs.has_value()) {  // only `highlight` has one
            self.highlightEnds_[row] = currentTime(self) + std::chrono::milliseconds(*durationMs);
        }
    };
    if (holdsAlready(row, action, highlight, self.described_)) {
        restartHighlightTime();  // a timed highlight's time starts again
        return std::nullopt;
    }
    if (action == ActionType::Highlight &&
        !hasRoomForHighlight(row, self.described_, self.capabilities_.maxHighlights)) {
        return tooManyHighlightsError();
    }
    if (needsShownElement(action)) {
        switch (self.editor_->shownNow(row)) {
        case ShownResult::Shown:
            break;
        case ShownResult::NotShown:
            return makeError(ErrorCode::ActionExecutionFailed, "The element does not show at the moment.",
                             "element_not_shown");
        case ShownResult::ShapeNotServed:
            return shapeNotServedError();
        }
    }
    switch (action) {
    case ActionType::Select:
        return self.selectTabRow(row);
    case ActionType::Expand:
        return self.movePanelTo(row, true);
    case ActionType::Collapse:
        return self.movePanelTo(row, false);
    case ActionType::Highlight:
        restartHighlightTime();
        self.editor_->setHighlight(row, highlight.entry());
        return std::nullopt;
    case ActionType::ClearHighlight:
        self.editor_->setHighlight(row, HighlightEntry{});
        return std::nullopt;
    case ActionType::ShowTooltip:
        self.editor_->presentTooltip(row);
        return std::nullopt;
    case ActionType::HideTooltip:
        self.editor_->removeTooltip();
        return std::nullopt;
    case ActionType::Open:
        if (self.editor_->closeOpenPopup() == MenuCloseResult::NotClosed) {  // at most one is open
            return popupNotClosedError();
        }
        if (!self.editor_->openPopupRow(row)) {
            return makeError(ErrorCode::ActionExecutionFailed, "The popup could not be shown.", "popup_not_shown");
        }
        return std::nullopt;
    case ActionType::Close:
        if (self.editor_->closeOpenPopup() == MenuCloseResult::NotClosed) {
            return popupNotClosedError();
        }
        return std::nullopt;
    case ActionType::ScrollTo:
        break;
    }
    // Not reached: a table with a scroll container is refused, and the helper has no view to scroll.
    return notOfferedError();
}

// The next two start from the live views and not from described_: a reset has removed popup, tooltip and highlights by
// then and describes them only at its end.

/// What the change will hide goes first. The tab stays when its popup does not close.
std::optional<PresentationError> PresentationProvider::selectTabRow(std::size_t row) {
    PresentationViewState next = editor_->readViewState();
    const std::span<const TabGroup> groups = model_->tabGroups();
    for (std::size_t group = 0; group < groups.size(); ++group) {
        if (std::ranges::find(groups[group].tabs, row) != groups[group].tabs.end()) {
            next.selectedTabs[group] = row;
        }
    }
    if (!clearHiddenIn(next)) {
        return popupNotClosedError();
    }
    editor_->selectTabRow(row);
    return std::nullopt;
}

/// What the move will hide goes first. The panel stays when its menu does not close, and also when what it leaves of a
/// marked element is not one rectangle; in that case nothing goes.
std::optional<PresentationError> PresentationProvider::movePanelTo(std::size_t panelRow, bool expanded) {
    PresentationViewState next = editor_->readViewState();
    const std::span<const std::size_t> panels = model_->panels();
    for (std::size_t panel = 0; panel < panels.size(); ++panel) {
        if (panels[panel] == panelRow) {
            next.expanded[panel] = expanded;
        }
    }
    if (!Internals::shapesAreServed(*this, next)) {
        return shapeNotServedError();
    }
    if (!clearHiddenIn(next)) {
        return popupNotClosedError();
    }
    switch (editor_->movePanelTo(panelRow, expanded)) {  // also when it is there already (holdsAlready)
    case PanelMove::AtPosition:
        return std::nullopt;
    case PanelMove::ShapeNotServed:
        return shapeNotServedError();
    case PanelMove::NotMoved:
        break;
    }
    return makeError(ErrorCode::ActionExecutionFailed, "The panel did not reach its position.", "panel_not_moved");
}

bool PresentationProvider::Internals::shapesAreServed(const PresentationProvider& self,
                                                      const PresentationViewState& view) {
    const auto isServed = [&self, &view](std::size_t row) {
        return self.editor_->shownWith(row, view.expanded) != ShownResult::ShapeNotServed;
    };
    for (std::size_t row = 0; row < view.highlights.size(); ++row) {
        if (view.highlights[row].mark != HighlightMark::None && !isServed(row)) {
            return false;
        }
    }
    if (view.tooltip >= 0 && !isServed(static_cast<std::size_t>(view.tooltip))) {
        return false;
    }
    if (view.openPopup < 0) {
        return true;
    }
    const auto popup = static_cast<std::size_t>(view.openPopup);
    return !isOptionMenu(*self.model_, popup) || isServed(popup);
}

/// Stops when a menu does not close: the caller then makes no change, so nothing else may go.
bool PresentationProvider::clearHiddenIn(const PresentationViewState& view) {
    if (!Internals::closePopupHiddenIn(*this, view)) {
        return false;
    }
    Internals::removeOverlaysHiddenIn(*this, view);
    return true;
}

/// The preset browser lies over the whole editor, so a panel that covers its button does not hide it.
bool PresentationProvider::Internals::closePopupHiddenIn(PresentationProvider& self,
                                                         const PresentationViewState& view) {
    if (view.openPopup < 0) {
        return true;
    }
    const auto row = static_cast<std::size_t>(view.openPopup);
    const bool hidden = !elementVisible(*self.model_, row, view) ||
                        (isOptionMenu(*self.model_, row) &&
                         self.editor_->shownWith(row, view.expanded) != ShownResult::Shown);
    return !hidden || self.editor_->closeOpenPopup() != MenuCloseResult::NotClosed;
}

/// A highlight whose element is merely not drawn stays; a tooltip goes.
void PresentationProvider::Internals::removeOverlaysHiddenIn(PresentationProvider& self,
                                                             const PresentationViewState& view) {
    if (view.tooltip >= 0) {
        const auto row = static_cast<std::size_t>(view.tooltip);
        if (!elementVisible(*self.model_, row, view) ||
            self.editor_->shownWith(row, view.expanded) != ShownResult::Shown) {
            self.editor_->removeTooltip();
        }
    }
    for (std::size_t row = 0; row < view.highlights.size(); ++row) {
        if (view.highlights[row].mark != HighlightMark::None && !elementVisible(*self.model_, row, view)) {
            self.editor_->setHighlight(row, HighlightEntry{});
        }
    }
}

/// Every tab group, then every panel. A panel is always moved: its handle can be wrong while it is where it belongs.
std::optional<PresentationError> PresentationProvider::Internals::resetViews(PresentationProvider& self) {
    if (self.editor_->closeOpenPopup() == MenuCloseResult::NotClosed) {
        return popupNotClosedError();
    }
    self.editor_->removeTooltip();
    clearHighlights(self);
    const PresentationViewState initial = defaultViewState(*self.model_);  // what a new editor shows
    for (std::size_t group = 0; group < initial.selectedTabs.size(); ++group) {
        if (self.described_.selectedTabs[group] == initial.selectedTabs[group]) {
            continue;
        }
        if (auto error = self.selectTabRow(initial.selectedTabs[group])) {
            return error;
        }
    }
    const std::span<const std::size_t> panels = self.model_->panels();
    for (std::size_t panel = 0; panel < panels.size(); ++panel) {
        if (auto error = self.movePanelTo(panels[panel], initial.expanded[panel])) {
            return error;
        }
    }
    return std::nullopt;
}

void PresentationProvider::Internals::clearHighlights(PresentationProvider& self) {
    for (std::size_t row = 0; row < self.model_->rows().size(); ++row) {
        self.editor_->setHighlight(row, HighlightEntry{});
    }
}

/// One order for every cause: the popup that closed, the tooltip that went, the highlights, the tabs, the panels, and
/// last a popup or tooltip that shows now. The tab that was left stays selected until its step.
void PresentationProvider::Internals::describeChange(PresentationProvider& self, EventList& events,
                                                     const PresentationViewState& view,
                                                     std::optional<OperationId> operationId) {
    PresentationViewState step = self.described_;
    if (step.openPopup != view.openPopup) {
        step.openPopup = -1;
        describeStep(self, events, step, operationId);
    }
    if (step.tooltip != view.tooltip) {
        step.tooltip = -1;
        describeStep(self, events, step, operationId);
    }
    step.highlights = view.highlights;
    describeStep(self, events, step, operationId);
    step.selectedTabs = view.selectedTabs;
    describeStep(self, events, step, operationId);
    step.expanded = view.expanded;
    describeStep(self, events, step, operationId);
    describeStep(self, events, view, operationId);
}

/// The contract's emission rules 1 and 2, in schema order.
void PresentationProvider::Internals::describeStep(PresentationProvider& self, EventList& events,
                                                   const PresentationViewState& view,
                                                   std::optional<OperationId> operationId) {
    if (view == self.described_) {
        return;
    }
    const ElementModel& model = *self.model_;
    for (std::size_t element = 0; element < model.elementCount(); ++element) {
        const ElementState before = elementStateOf(model, element, self.described_);
        const ElementState after = elementStateOf(model, element, view);
        if (sameState(before, after)) {
            continue;
        }
        PresentationEvent event;
        event.type = EventType::PresentationStateChanged;
        event.elementId = identifierOf(model, element);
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
    if (view.openPopup != self.described_.openPopup) {
        // Noted here and not from the final state: one request can close a menu and open it again.
        for (PendingOpen& pending : self.waiting_) {
            pending.menuClosed = pending.menuClosed || std::cmp_equal(self.described_.openPopup, pending.row);
        }
    }
    self.described_ = view;
}

void PresentationProvider::Internals::publishSnapshot(PresentationProvider& self) {
    const std::scoped_lock lock(self.snapshotMutex_);
    self.snapshot_.view = self.described_;
}

void PresentationProvider::Internals::endClosedOpens(PresentationProvider& self, const PresentationError& error) {
    {
        const std::scoped_lock lock(self.operationsMutex_);
        for (PendingOpen& pending : self.waiting_) {
            if (pending.menuClosed) {
                self.operations_.endOperation(pending.id, statusFor(error), error, std::move(pending.results));
            }
        }
    }
    std::erase_if(self.waiting_, [](const PendingOpen& pending) { return pending.menuClosed; });
    reportEnded(self);
}

void PresentationProvider::Internals::finishOperation(PresentationProvider& self, OperationId id,
                                                      OperationStatus status, std::optional<PresentationError> error,
                                                      std::vector<ChangeResult> results, EventList events) {
    publishSnapshot(self);
    endClosedOpens(self, supersededError());
    {
        const std::scoped_lock lock(self.operationsMutex_);
        self.operations_.endOperation(id, status, std::move(error), std::move(results));
    }
    reportEnded(self);
    deliverEvents(self, std::move(events));
    deliverWaitingTerminals(self);
}

void PresentationProvider::Internals::deliverEvents(PresentationProvider& self, EventList events) {
    for (PresentationEvent& event : events) {
        if (self.sink_ == nullptr || std::this_thread::get_id() != self.uiThread_) {
            return;  // read again for every event: a receiver may end the session
        }
        event.sequence = ++self.lastSequence_;
        self.sink_->onPresentationEvent(event);
    }
}

void PresentationProvider::Internals::deliverWaitingTerminals(PresentationProvider& self) {
    std::vector<TerminalEvent> ended;
    {
        const std::scoped_lock lock(self.operationsMutex_);
        ended = self.operations_.takeUnsentTerminals();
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
    deliverEvents(self, std::move(events));
}

}  // namespace Krate::Plugins::Presentation
