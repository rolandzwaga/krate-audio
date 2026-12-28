// Krate Demo fixture: the presentation provider (plan §3.3 row fixture_provider, "UI thread and timer", "Order of
// apply", "Drain and re-entry"; FR-005, FR-030 to FR-041, FR-045, FR-046, FR-050, FR-051, FR-093; DS6).
//
// Requests (any non-audio thread) run the eight check steps in order against the published snapshot and the static
// schema, take an id from the tracker and push the operation onto the dispatcher; they never touch a view and never send
// an event. The UI thread drains the dispatcher in onUiTick and, per operation with no fixture lock held, applies it
// through FixtureViewHost, publishes the snapshot built from readViews() at that moment, marks the record terminal, sends
// the state events of the real changes and then the one terminal event. No parameter is read or written (FR-040): the
// provider knows views only.

#include "fixture_provider.h"

#include "fixture_ids.h"

#include <algorithm>
#include <array>
#include <ranges>
#include <utility>
#include <variant>

namespace Krate::DemoFixture {

namespace {

using Presentation::ActionType;
using Presentation::Capability;
using Presentation::CapabilitySet;
using Presentation::ChangeOutcome;
using Presentation::ChangeResult;
using Presentation::CheckStep;
using Presentation::ElementState;
using Presentation::ElementType;
using Presentation::ErrorCode;
using Presentation::EventType;
using Presentation::PresentationEvent;
using Presentation::PresentationState;
using Presentation::StateProperty;
using Clock = std::chrono::steady_clock;

namespace Limits = Presentation::PresentationLimits;

// ------------------------------------------------------------------------------
// The element table (FR-004, FR-005; plan §3.4 for the probe build; specs/krate-demo-phase12 plan §3.15 for the panel
// and the scroll container; specs/krate-demo-phase17 FR-056 for the section)
// ------------------------------------------------------------------------------

constexpr std::string_view kControlsTab = "main.controls_tab";
constexpr std::string_view kAboutTab = "main.about_tab";
constexpr std::string_view kModePopup = "controls.mode_popup";
constexpr std::string_view kGainControl = "controls.gain_control";
constexpr std::string_view kGainTooltip = "controls.gain_control.tooltip";
constexpr std::string_view kTonePanel = "controls.tone_panel";
constexpr std::string_view kScrollArea = "about.scroll_area";
constexpr std::string_view kNotesRegion = "about.notes_region";
constexpr std::string_view kHeaderSection = "main.header_section";

#ifdef KRATE_DEMO_FIXTURE_PROBE_POPUPS   // the probe variant only (FR-103)
constexpr std::string_view kProbeNativePopup = "probe.native_popup";
constexpr std::string_view kProbeGenericPopup = "probe.generic_popup";
constexpr std::string_view kPluginId = "fixture_probe";
#else
constexpr std::string_view kPluginId = "fixture";
#endif
constexpr std::string_view kDefaultStyle = "demo_focus";
// The default first, then the two that fill the element (specs/krate-demo-phase23 FR-008; FixtureHighlightOverlay).
constexpr std::array<std::string_view, 3> kHighlightStyles{kDefaultStyle, "measure_dark", "measure_light"};
constexpr std::int64_t kSchemaGeneration = 1;
// Fewer than the elements that allow highlight (eight, ten in the probe build), so the limit can be reached.
constexpr std::int64_t kMaxHighlights = 4;
// Notes are pruned (those whose tracker record is gone) once this many are kept; the tracker keeps at most 512.
constexpr std::size_t kNotesPruneAt = 1024;
// Operations failed in their own response whose terminal event waits for the next drain.
constexpr std::size_t kMaxDeferredTerminal = 1024;
constexpr bool kPanelDefaultExpanded = false;

struct ElementSpec {
    std::string_view id;
    ElementType type = ElementType::Region;
    std::string_view label;
    std::string_view parent;                 // empty: top level
    std::array<ActionType, 4> actions{};     // the first actionCount are advertised
    std::size_t actionCount = 0;
    bool defaultSelected = false;            // tabs only
    std::string_view relatedParameter;       // empty: none
};

// The actions an element advertises, in add. §4.3 order: for the tabs, the popups, the control and the tooltip exactly
// what the type's row allows minus scroll_to (FR-005; plan §7.1 SchemaValidatesAgainstHelpers).
constexpr std::array<ActionType, 4> kTabActions{ActionType::Select, ActionType::Highlight, ActionType::ClearHighlight,
                                                ActionType::Select};
constexpr std::array<ActionType, 4> kPopupActions{ActionType::Open, ActionType::Close, ActionType::Highlight,
                                                  ActionType::ClearHighlight};
constexpr std::array<ActionType, 4> kControlActions{ActionType::Highlight, ActionType::ClearHighlight,
                                                    ActionType::Highlight, ActionType::Highlight};
constexpr std::array<ActionType, 4> kTooltipActions{ActionType::ShowTooltip, ActionType::HideTooltip,
                                                    ActionType::ShowTooltip, ActionType::ShowTooltip};
constexpr std::array<ActionType, 4> kPanelActions{ActionType::Expand, ActionType::Collapse, ActionType::Highlight,
                                                  ActionType::ClearHighlight};
constexpr std::array<ActionType, 4> kScrollAreaActions{ActionType::Highlight, ActionType::ClearHighlight,
                                                       ActionType::Highlight, ActionType::Highlight};
constexpr std::array<ActionType, 4> kRegionActions{ActionType::Highlight, ActionType::ClearHighlight,
                                                   ActionType::ScrollTo, ActionType::Highlight};
constexpr std::array<ActionType, 4> kSectionActions{ActionType::Highlight, ActionType::ClearHighlight,
                                                    ActionType::Highlight, ActionType::Highlight};

// Schema order (PD6); a parent always precedes its children.
constexpr std::array kElements{
    ElementSpec{.id = kControlsTab, .type = ElementType::Tab, .label = "Controls", .parent = {}, .actions = kTabActions, .actionCount = 3, .defaultSelected = true, .relatedParameter = {}},
    ElementSpec{.id = kAboutTab, .type = ElementType::Tab, .label = "About", .parent = {}, .actions = kTabActions, .actionCount = 3, .defaultSelected = false, .relatedParameter = {}},
    ElementSpec{.id = kModePopup, .type = ElementType::Popup, .label = "Mode", .parent = kControlsTab, .actions = kPopupActions, .actionCount = 4, .defaultSelected = false, .relatedParameter = {}},
    ElementSpec{.id = kGainControl, .type = ElementType::Control, .label = "Gain", .parent = kControlsTab, .actions = kControlActions, .actionCount = 2, .defaultSelected = false, .relatedParameter = "output.gain"},
    ElementSpec{.id = kGainTooltip, .type = ElementType::Tooltip, .label = "Gain tooltip", .parent = kGainControl, .actions = kTooltipActions, .actionCount = 2, .defaultSelected = false, .relatedParameter = {}},
    ElementSpec{.id = kTonePanel, .type = ElementType::Panel, .label = "Tone", .parent = kControlsTab, .actions = kPanelActions, .actionCount = 4, .defaultSelected = false, .relatedParameter = {}},
    ElementSpec{.id = kScrollArea, .type = ElementType::ScrollContainer, .label = "About text", .parent = kAboutTab, .actions = kScrollAreaActions, .actionCount = 2, .defaultSelected = false, .relatedParameter = {}},
    ElementSpec{.id = kNotesRegion, .type = ElementType::Region, .label = "Notes", .parent = kScrollArea, .actions = kRegionActions, .actionCount = 3, .defaultSelected = false, .relatedParameter = {}},
    ElementSpec{.id = kHeaderSection, .type = ElementType::Section, .label = "Header", .parent = {}, .actions = kSectionActions, .actionCount = 2, .defaultSelected = false, .relatedParameter = {}},
#ifdef KRATE_DEMO_FIXTURE_PROBE_POPUPS
    ElementSpec{kProbeNativePopup, ElementType::Popup, "Native menu probe", kControlsTab, kPopupActions, 4, false, {}},
    ElementSpec{kProbeGenericPopup, ElementType::Popup, "Generic menu probe", kControlsTab, kPopupActions, 4, false,
                {}},
#endif
};
constexpr std::size_t kElementCount = kElements.size();
constexpr std::size_t kDefaultTab = 0;   // main.controls_tab

[[nodiscard]] std::optional<std::size_t> indexOf(std::string_view elementId) noexcept {
    for (std::size_t i = 0; i < kElementCount; ++i) {
        if (kElements[i].id == elementId)
            return i;
    }
    return std::nullopt;
}

[[nodiscard]] std::optional<std::size_t> parentOf(std::size_t index) noexcept {
    if (kElements[index].parent.empty())
        return std::nullopt;
    return indexOf(kElements[index].parent);
}

// The tab whose page holds the element (nearest tab ancestor), empty for a top-level element.
[[nodiscard]] std::optional<std::size_t> owningTab(std::size_t index) noexcept {
    std::optional<std::size_t> current = parentOf(index);
    while (current.has_value()) {
        if (kElements[*current].type == ElementType::Tab)
            return current;
        current = parentOf(*current);
    }
    return std::nullopt;
}

[[nodiscard]] bool advertises(const ElementSpec& element, ActionType action) noexcept {
    for (std::size_t i = 0; i < element.actionCount; ++i) {
        if (element.actions[i] == action)
            return true;
    }
    return false;
}

[[nodiscard]] constexpr bool isTerminal(Presentation::OperationStatus status) noexcept {
    return status == Presentation::OperationStatus::Completed || status == Presentation::OperationStatus::Failed ||
           status == Presentation::OperationStatus::Cancelled;
}

[[nodiscard]] constexpr bool carriesError(Presentation::OperationStatus status) noexcept {
    return status == Presentation::OperationStatus::Failed || status == Presentation::OperationStatus::Cancelled;
}

[[nodiscard]] bool containsId(const std::vector<std::string>& ids, std::string_view id) {
    return std::find(ids.begin(), ids.end(), id) != ids.end();
}

// Is the page of this tab shown? The controls page reports its own visibility; any other page follows the selection.
[[nodiscard]] bool pageShown(const FixtureViewState& views, std::size_t tabIndex) {
    if (kElements[tabIndex].id == kControlsTab)
        return views.controlsPageVisible;
    return views.selectedTab == kElements[tabIndex].id;
}

[[nodiscard]] bool popupOpenIn(const FixtureViewState& views, std::size_t index) {
    const std::string_view id = kElements[index].id;
    if (id == kModePopup)
        return views.modePopupOpen;
#ifdef KRATE_DEMO_FIXTURE_PROBE_POPUPS
    if (id == kProbeNativePopup)
        return views.probeNativePopupOpen;
    if (id == kProbeGenericPopup)
        return views.probeGenericPopupOpen;
#endif
    return false;
}

void closePopupIn(FixtureViewHost& host, std::size_t index) {
    if (kElements[index].id == kModePopup)
        host.closeModePopup();
#ifdef KRATE_DEMO_FIXTURE_PROBE_POPUPS
    else
        host.closeProbePopup(kElements[index].id);
#endif
}

// Does a set_presentation_state property apply to the type (presentation-api.md "State")? Open: popups only, never a
// panel, whose one state is expanded ("Element types", Q2).
[[nodiscard]] bool propertyApplies(ElementType type, StateProperty property) noexcept {
    switch (property) {
    case StateProperty::Selected:
        return type == ElementType::Tab;
    case StateProperty::Open:
        return type == ElementType::Popup;
    case StateProperty::Expanded:
        return type == ElementType::Panel || type == ElementType::Section;
    case StateProperty::Highlighted:
        return Presentation::isActionAllowedForType(type, ActionType::Highlight);
    case StateProperty::TooltipVisible:
        return type == ElementType::Tooltip;
    }
    return false;
}

// The action a set_presentation_state change stands for (step 5 asks whether the element advertises it).
[[nodiscard]] ActionType actionForChange(StateProperty property, bool value) noexcept {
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
    return ActionType::Select;
}

// The property and value a perform action sets. scroll_to sets none: applyEntry handles it before it asks.
[[nodiscard]] std::pair<StateProperty, bool> changeForAction(ActionType action) noexcept {
    switch (action) {
    case ActionType::Select:
        return {StateProperty::Selected, true};
    case ActionType::Open:
        return {StateProperty::Open, true};
    case ActionType::Close:
        return {StateProperty::Open, false};
    case ActionType::Expand:
        return {StateProperty::Expanded, true};
    case ActionType::Collapse:
        return {StateProperty::Expanded, false};
    case ActionType::Highlight:
        return {StateProperty::Highlighted, true};
    case ActionType::ClearHighlight:
        return {StateProperty::Highlighted, false};
    case ActionType::ShowTooltip:
        return {StateProperty::TooltipVisible, true};
    case ActionType::HideTooltip:
        return {StateProperty::TooltipVisible, false};
    case ActionType::ScrollTo:
        break;
    }
    return {StateProperty::Expanded, true};   // never reached (above)
}

// ------------------------------------------------------------------------------
// Schema and capabilities (FR-005, FR-039)
// ------------------------------------------------------------------------------

[[nodiscard]] constexpr CapabilitySet fixtureCapabilities() noexcept {
    CapabilitySet set;
    for (const Capability capability :
         {Capability::TabSelection, Capability::PopupControl, Capability::PanelExpansion, Capability::Highlighting,
          Capability::TooltipControl, Capability::ScrollToElement, Capability::StateInspection,
          Capability::StateRestoration, Capability::AsyncCompletion, Capability::EventNotifications})
        set.addCapability(capability);
    return set;
}

[[nodiscard]] Presentation::PresentationSchema buildSchema() {
    Presentation::PresentationSchema schema;
    schema.pluginId = std::string(kPluginId);
    schema.schemaRevision = kFixtureSchemaRevision;
    schema.schemaGeneration = kSchemaGeneration;
    schema.elements.reserve(kElementCount);
    unsigned used = 0;
    for (const ElementSpec& spec : kElements) {
        Presentation::ElementDefinition definition;
        definition.elementId = std::string(spec.id);
        definition.type = spec.type;
        definition.label = std::string(spec.label);
        if (!spec.parent.empty())
            definition.parent = std::string(spec.parent);
        for (std::size_t i = 0; i < spec.actionCount; ++i) {
            definition.actions.push_back(spec.actions[i]);
            used |= 1u << static_cast<unsigned>(spec.actions[i]);
        }
        if (!spec.relatedParameter.empty())
            definition.relatedParameters.emplace_back(spec.relatedParameter);
        if (spec.type == ElementType::Tab) {
            Presentation::ElementDefault defaults;
            defaults.selected = spec.defaultSelected;
            definition.defaultState = defaults;
        } else if (spec.type == ElementType::Panel) {
            Presentation::ElementDefault defaults;
            defaults.expanded = kPanelDefaultExpanded;
            definition.defaultState = defaults;
        }
        schema.elements.push_back(std::move(definition));
    }
    for (std::size_t a = 0; a < Presentation::WireNameTable<ActionType>::kNames.size(); ++a) {
        if ((used & (1u << a)) != 0u)
            schema.actionTypes.push_back(static_cast<ActionType>(a));   // the union, in enum order
    }
    schema.capabilities = fixtureCapabilities();
    schema.highlightStyles.assign(kHighlightStyles.begin(), kHighlightStyles.end());
    return schema;
}

// Built once; the same document with or without an editor (FR-039).
[[nodiscard]] const Presentation::PresentationSchema& fixtureSchema() {
    static const Presentation::PresentationSchema schema = buildSchema();
    return schema;
}

// ------------------------------------------------------------------------------
// Errors (FR-047: static text, no address)
// ------------------------------------------------------------------------------

[[nodiscard]] Presentation::PresentationError makeError(ErrorCode code, std::string_view message) {
    Presentation::PresentationError error;
    error.code = code;
    error.message = std::string(message);
    return error;
}

[[nodiscard]] Presentation::PresentationError elementError(ErrorCode code, std::string_view message,
                                                           std::string_view elementId,
                                                           std::optional<ActionType> action) {
    Presentation::PresentationError error = makeError(code, message);
    error.elementId = std::string(elementId);
    error.action = action;
    return error;
}

[[nodiscard]] Presentation::PresentationError validationError(const Presentation::ValidationFailure& failure) {
    Presentation::PresentationError error = makeError(failure.code, "the request is malformed");
    if (!failure.reason.empty())
        error.reason = std::string(failure.reason);
    return error;
}

[[nodiscard]] Presentation::PresentationError editorUnavailableError() {
    return makeError(ErrorCode::EditorUnavailable, "no editor is open");
}

[[nodiscard]] Presentation::PresentationError capacityError(std::string_view reason) {
    Presentation::PresentationError error = makeError(ErrorCode::ActionExecutionFailed, "a capacity limit is reached");
    error.reason = std::string(reason);
    return error;
}

[[nodiscard]] Presentation::PresentationError cancelledError() {
    return makeError(ErrorCode::OperationCancelled, "the operation was cancelled");
}

[[nodiscard]] Presentation::PresentationError editorClosedError() {
    Presentation::PresentationError error = makeError(ErrorCode::OperationCancelled, "the editor closed");
    error.reason = "editor_closed";
    return error;
}

[[nodiscard]] Presentation::PresentationError timeoutError() {
    return makeError(ErrorCode::OperationTimeout, "the operation did not complete within timeoutMs");
}

// Step 3: each guard that differs from the plugin's value, with both values (contract, "Errors").
[[nodiscard]] std::optional<Presentation::PresentationError> guardError(std::optional<std::int64_t> revision,
                                                                        std::optional<std::int64_t> generation) {
    const bool revisionDiffers = revision.has_value() && *revision != kFixtureSchemaRevision;
    const bool generationDiffers = generation.has_value() && *generation != kSchemaGeneration;
    if (!revisionDiffers && !generationDiffers)
        return std::nullopt;
    Presentation::PresentationError error =
        makeError(ErrorCode::SchemaRevisionMismatch,
                  revisionDiffers ? "the schema revision differs" : "the schema generation differs");
    if (revisionDiffers) {
        error.expectedSchemaRevision = revision;
        error.actualSchemaRevision = kFixtureSchemaRevision;
    }
    if (generationDiffers) {
        error.expectedSchemaGeneration = generation;
        error.actualSchemaGeneration = kSchemaGeneration;
    }
    return error;
}

// Request-level step 1 of a request that carries guards and a timeout (their ranges).
[[nodiscard]] bool numberOutOfRange(std::optional<std::int64_t> value, std::int64_t low, std::int64_t high) noexcept {
    return value.has_value() && (*value < low || *value > high);
}

// The entry of an element in a published state, by schema index (the state is built in schema order).
[[nodiscard]] const ElementState* stateEntry(const PresentationState& state, std::size_t index) {
    if (index < state.elements.size() && state.elements[index].elementId == kElements[index].id)
        return &state.elements[index].state;
    for (const Presentation::ElementStateEntry& entry : state.elements) {
        if (entry.elementId == kElements[index].id)
            return &entry.state;
    }
    return nullptr;
}

[[nodiscard]] bool sameState(const ElementState& a, const ElementState& b) noexcept {
    if (a.selected != b.selected || a.open != b.open || a.expanded != b.expanded || a.visible != b.visible ||
        a.available != b.available || a.tooltipVisible != b.tooltipVisible)
        return false;
    if (a.highlighted.has_value() != b.highlighted.has_value())
        return false;
    if (a.highlighted.has_value() &&
        (a.highlighted->style != b.highlighted->style || a.highlighted->persistent != b.highlighted->persistent))
        return false;
    if (a.scrollFraction.has_value() != b.scrollFraction.has_value())
        return false;
    // By value: a scroll is a state change of its container (specs/krate-demo-phase12 plan §3.15). Both sides are the
    // view's own position, so an unmoved view compares equal.
    return !a.scrollFraction.has_value() || (a.scrollFraction->vertical == b.scrollFraction->vertical &&
                                             a.scrollFraction->horizontal == b.scrollFraction->horizontal);
}

// Contract emission rules 1 and 2 for one changed element.
void appendStateEvents(std::vector<PresentationEvent>& events, const Presentation::ElementStateEntry& after,
                       const ElementState& before, std::optional<Presentation::OperationId> operationId) {
    PresentationEvent event;
    event.type = EventType::PresentationStateChanged;
    event.elementId = after.elementId;
    event.state = after.state;
    event.operationId = operationId;
    events.push_back(event);
    if (after.state.selected == std::optional<bool>(true) && before.selected != std::optional<bool>(true)) {
        event.type = EventType::SelectedTabChanged;
        events.push_back(event);
    }
    if (after.state.visible != before.visible || after.state.available != before.available) {
        event.type = EventType::ElementVisibilityChanged;
        events.push_back(event);
    }
}

} // namespace

// ==============================================================================
// Construction, any-thread helpers
// ==============================================================================

FixtureProvider::FixtureProvider(FixtureViewHost& views, std::thread::id uiThread) noexcept
    : views_(views), uiThread_(uiThread) {}

Clock::time_point FixtureProvider::now() const {
    return seams_.clock ? seams_.clock() : Clock::now();
}

Clock::time_point FixtureProvider::deadlineFor(Clock::time_point enqueued,
                                               std::optional<std::int64_t> timeoutMs) {
    if (!timeoutMs.has_value())
        return Clock::time_point::max();   // no timeout: the host owns its waiting (FR-041)
    return enqueued + std::chrono::milliseconds{*timeoutMs};
}

// An operation that ends in its own response: a terminal record (outside the non-terminal cap, so it always gets an
// id), its note, and its terminal event queued for the next drain (contract rule 5; never sent on a request thread).
Presentation::OperationId FixtureProvider::failAtOnce(Presentation::OperationKind kind,
                                                      const Presentation::PresentationError& error,
                                                      OperationNote note) {
    const std::optional<Presentation::OperationId> id = tracker_.begin(kind, Presentation::OperationStatus::Failed);
    if (!id.has_value())
        return 0;
    note.id = *id;
    note.error = error;
    storeNote(std::move(note));
    const std::scoped_lock lock(notesMutex_);
    if (deferredTerminal_.size() < kMaxDeferredTerminal)
        deferredTerminal_.push_back(*id);
    return *id;
}

void FixtureProvider::storeNote(OperationNote note) {
    const std::scoped_lock lock(notesMutex_);
    if (notes_.size() >= kNotesPruneAt) {
        notes_.erase(std::remove_if(notes_.begin(), notes_.end(),
                                    [this](const OperationNote& kept) { return !tracker_.find(kept.id).has_value(); }),
                     notes_.end());
    }
    notes_.push_back(std::move(note));
}

std::optional<FixtureProvider::OperationNote> FixtureProvider::findNote(Presentation::OperationId id) const {
    const std::scoped_lock lock(notesMutex_);
    for (const auto& note : std::ranges::reverse_view(notes_)) {
        if (note.id == id)
            return note;
    }
    return std::nullopt;
}

void FixtureProvider::setNoteResults(Presentation::OperationId id, std::vector<ChangeResult> results) {
    const std::scoped_lock lock(notesMutex_);
    for (auto& note : std::ranges::reverse_view(notes_)) {
        if (note.id == id) {
            note.results = std::move(results);
            return;
        }
    }
}

std::optional<Presentation::OperationRecord> FixtureProvider::mergedRecord(Presentation::OperationId id) const {
    std::optional<Presentation::OperationRecord> record = tracker_.find(id);
    if (!record.has_value())
        return std::nullopt;
    if (const std::optional<OperationNote> note = findNote(id)) {
        record->elementId = note->elementId;
        record->action = note->action;
        if (isTerminal(record->status) && record->operation == Presentation::OperationKind::SetPresentationState)
            record->results = note->results;
        if (carriesError(record->status) && !record->error.has_value())
            record->error = note->error;
    }
    if (carriesError(record->status) && !record->error.has_value())
        record->error = makeError(ErrorCode::ActionExecutionFailed, "the operation failed");
    if (!carriesError(record->status))
        record->error.reset();
    return record;
}

// ==============================================================================
// Queries (FR-093: answered at once, never accepted, no operation id)
// ==============================================================================

Presentation::NegotiateResponse
FixtureProvider::negotiatePresentationVersion(const Presentation::VersionRange& offered) noexcept {
    Presentation::NegotiateResponse response;
    try {
        const Presentation::NegotiationOutcome outcome =
            Presentation::negotiateVersion(offered, Presentation::kApiVersion);
        if (outcome.error.has_value())
            response.error = makeError(*outcome.error, "no common API version");
        else
            response.result = outcome.agreed;
    } catch (...) {
        response.result.reset();
        response.error = Presentation::PresentationError{};
    }
    return response;
}

Presentation::CapabilitiesResponse FixtureProvider::getPresentationCapabilities() noexcept {
    Presentation::CapabilitiesResponse response;
    try {
        Presentation::PresentationCapabilities capabilities;
        capabilities.pluginId = std::string(kPluginId);
        capabilities.capabilities = fixtureCapabilities();
        capabilities.highlightStyles.assign(kHighlightStyles.begin(), kHighlightStyles.end());
        capabilities.maxHighlights = kMaxHighlights;
        capabilities.editorIndependentOperations = {
            PresentationOperation::NegotiatePresentationVersion, PresentationOperation::GetPresentationCapabilities,
            PresentationOperation::GetLifecycleStatus,           PresentationOperation::GetPresentationSchema,
            PresentationOperation::GetOperationStatus,           PresentationOperation::CancelOperation};
        response.result = std::move(capabilities);
    } catch (...) {
        response.result.reset();
        response.error = Presentation::PresentationError{};
    }
    return response;
}

Presentation::LifecycleResponse FixtureProvider::getLifecycleStatus() noexcept {
    Presentation::LifecycleResponse response;
    const std::shared_ptr<const FixtureSnapshotData> snapshot = snapshot_.current();
    const bool open = snapshot != nullptr && snapshot->editorOpen;
    Presentation::LifecycleStatus status;
    status.editorExists = open;
    status.editorVisible = open;
    status.operationsAvailable = open && !shutDown_.load(std::memory_order_acquire);
    status.nonTerminalOperations = static_cast<std::int64_t>(tracker_.nonTerminalCount());
    response.result = status;
    return response;
}

Presentation::SchemaResponse FixtureProvider::getPresentationSchema() noexcept {
    Presentation::SchemaResponse response;
    try {
        response.result = fixtureSchema();
    } catch (...) {
        response.result.reset();
        response.error = Presentation::PresentationError{};
    }
    return response;
}

Presentation::StateResponse FixtureProvider::getPresentationState(const Presentation::StateQuery& query) noexcept {
    Presentation::StateResponse response;
    try {
        if (const auto failure = Presentation::validateStateQuery(query)) {
            response.error = validationError(*failure);
            return response;
        }
        const std::shared_ptr<const FixtureSnapshotData> snapshot = snapshot_.current();
        if (snapshot == nullptr || !snapshot->editorOpen) {
            response.error = editorUnavailableError();
            return response;
        }
        Presentation::StateReport report;
        report.schemaRevision = kFixtureSchemaRevision;
        report.schemaGeneration = kSchemaGeneration;
        if (!query.elementIds.has_value()) {
            report.state = snapshot->state;
        } else {
            for (const std::string& elementId : *query.elementIds) {
                if (!indexOf(elementId).has_value()) {
                    response.error = elementError(ErrorCode::UnknownElement, "the element is not in the schema",
                                                  elementId, std::nullopt);
                    return response;
                }
            }
            report.state.selectedTab = snapshot->state.selectedTab;
            report.state.presentationMode = snapshot->state.presentationMode;
            for (const Presentation::ElementStateEntry& entry : snapshot->state.elements) {
                if (containsId(*query.elementIds, entry.elementId))
                    report.state.elements.push_back(entry);   // schema order (PD6)
            }
        }
        response.result = std::move(report);
    } catch (...) {
        response.result.reset();
        response.error = Presentation::PresentationError{};
    }
    return response;
}

Presentation::OperationStatusResponse
FixtureProvider::getOperationStatus(Presentation::OperationId operationId) noexcept {
    Presentation::OperationStatusResponse response;
    try {
        std::optional<Presentation::OperationRecord> record = mergedRecord(operationId);
        if (!record.has_value()) {
            Presentation::PresentationError error =
                makeError(ErrorCode::InvalidActionArguments, "no operation with this identifier is kept");
            error.operationId = operationId;
            response.error = std::move(error);
            return response;
        }
        response.result = std::move(*record);
    } catch (...) {
        response.result.reset();
        response.error = Presentation::PresentationError{};
    }
    return response;
}

// ==============================================================================
// Mutations (FR-031: the eight check steps in order, on the calling thread, from the snapshot)
// ==============================================================================

Presentation::ActionResponse
FixtureProvider::performPresentationAction(const Presentation::ActionRequest& request) noexcept {
    static constexpr Presentation::OperationKind kKind = Presentation::OperationKind::PerformPresentationAction;
    Presentation::ActionResponse response;
    try {
        const std::scoped_lock admission(admissionMutex_);
        OperationNote note;
        const auto fail = [this, &response, &note](const Presentation::PresentationError& error) {
            response.operationId = failAtOnce(kKind, error, note);
            response.status = Presentation::OperationStatus::Failed;
            response.error = error;
            return response;
        };

        // 1: shape and bounds.
        if (const auto failure = Presentation::validateActionRequest(request))
            return fail(validationError(*failure));
        note.elementId = request.elementId;
        note.action = request.action;
        // 2: an editor exists.
        const std::shared_ptr<const FixtureSnapshotData> snapshot = snapshot_.current();
        if (snapshot == nullptr || !snapshot->editorOpen || shutDown_.load(std::memory_order_acquire))
            return fail(editorUnavailableError());
        // 3: the guards.
        if (auto error = guardError(request.schemaRevision, request.schemaGeneration))
            return fail(*error);
        // 4: the element is known.
        const std::optional<std::size_t> index = indexOf(request.elementId);
        if (!index.has_value())
            return fail(elementError(ErrorCode::UnknownElement, "the element is not in the schema", request.elementId,
                                     request.action));
        // 5: the element advertises the action.
        if (!advertises(kElements[*index], request.action))
            return fail(elementError(ErrorCode::UnsupportedAction, "the element does not advertise the action",
                                     request.elementId, request.action));
        // 6: argument values (a declared style).
        if (request.arguments.has_value() && request.arguments->style.has_value() &&
            std::ranges::find(kHighlightStyles, *request.arguments->style) == kHighlightStyles.end()) {
            Presentation::PresentationError error = elementError(
                ErrorCode::InvalidActionArguments, "the highlight style is not declared", request.elementId,
                request.action);
            error.reason = "undeclared_style";
            return fail(error);
        }
        // 7: the element is available.
        const ElementState* state = stateEntry(snapshot->state, *index);
        if (state == nullptr || !state->available.value_or(false))
            return fail(elementError(ErrorCode::ElementUnavailable, "the element is not available",
                                     request.elementId, request.action));
        // 8: capacity (highlights, then the non-terminal operations and the dispatcher).
        if (request.action == ActionType::Highlight && !state->highlighted.has_value()) {
            std::int64_t drawn = 0;
            for (const Presentation::ElementStateEntry& entry : snapshot->state.elements)
                drawn += entry.state.highlighted.has_value() ? 1 : 0;
            if (drawn >= kMaxHighlights)
                return fail(capacityError("too_many_highlights"));
        }
        const std::optional<Presentation::OperationId> id =
            tracker_.begin(kKind, Presentation::OperationStatus::Accepted);
        if (!id.has_value())
            return fail(capacityError("too_many_pending_operations"));
        note.id = *id;
        storeNote(std::move(note));

        FixtureQueuedOperation entry;
        entry.id = *id;
        entry.operation = PresentationOperation::PerformPresentationAction;
        entry.request = request;
        entry.enqueued = now();
        entry.deadline = deadlineFor(entry.enqueued, request.timeoutMs);
        response.operationId = *id;
        if (dispatcher_.push(std::move(entry)) == FixtureUiDispatcher::PushResult::Full) {
            const Presentation::PresentationError error = capacityError("too_many_pending_operations");
            tracker_.setStatus(*id, Presentation::OperationStatus::Failed, error);
            {
                const std::scoped_lock lock(notesMutex_);
                if (deferredTerminal_.size() < kMaxDeferredTerminal)
                    deferredTerminal_.push_back(*id);
            }
            response.status = Presentation::OperationStatus::Failed;
            response.error = error;
            return response;
        }
        response.status = Presentation::OperationStatus::Accepted;
        return response;
    } catch (...) {
        response.status = Presentation::OperationStatus::Failed;
        response.error = Presentation::PresentationError{};
        return response;
    }
}

Presentation::StateChangeResponse
FixtureProvider::setPresentationState(const Presentation::StateChangeRequest& request) noexcept {
    static constexpr Presentation::OperationKind kKind = Presentation::OperationKind::SetPresentationState;
    Presentation::StateChangeResponse response;
    try {
        const std::scoped_lock admission(admissionMutex_);
        const std::size_t count = request.changes.size();

        // R-1: outside 1 to 64 changes the error is the whole answer (no results).
        if (count < Limits::kMinChangesPerRequest || count > Limits::kMaxChangesPerRequest) {
            Presentation::PresentationError error =
                makeError(ErrorCode::InvalidActionArguments, "the request is malformed");
            error.reason = count < Limits::kMinChangesPerRequest ? "too_few" : "too_many";
            response.operationId = failAtOnce(kKind, error, OperationNote{});
            response.status = Presentation::OperationStatus::Failed;
            response.error = std::move(error);
            return response;
        }

        std::vector<ChangeResult> results(count);
        for (std::size_t i = 0; i < count; ++i) {
            results[i].elementId = request.changes[i].elementId;
            results[i].property = request.changes[i].property;
            results[i].outcome = ChangeOutcome::NotApplied;
        }

        // Request-level steps 1 (ranges), 2 (editor) and 3 (guards): the first that fails.
        std::optional<std::pair<CheckStep, Presentation::PresentationError>> requestFailure;
        const std::shared_ptr<const FixtureSnapshotData> snapshot = snapshot_.current();
        if (numberOutOfRange(request.schemaRevision, Limits::kMinSchemaNumber, Limits::kMaxSchemaNumber) ||
            numberOutOfRange(request.schemaGeneration, Limits::kMinSchemaNumber, Limits::kMaxSchemaNumber) ||
            numberOutOfRange(request.timeoutMs, Limits::kMinTimeoutMs, Limits::kMaxTimeoutMs)) {
            Presentation::PresentationError error =
                makeError(ErrorCode::InvalidActionArguments, "the request is malformed");
            error.reason = "out_of_range";
            requestFailure.emplace(CheckStep::ShapeAndBounds, std::move(error));
        } else if (snapshot == nullptr || !snapshot->editorOpen || shutDown_.load(std::memory_order_acquire)) {
            requestFailure.emplace(CheckStep::EditorExists, editorUnavailableError());
        } else if (auto error = guardError(request.schemaRevision, request.schemaGeneration)) {
            requestFailure.emplace(CheckStep::SchemaGuards, std::move(*error));
        }

        // Per-change steps 1, 4, 5 and 6; steps 7 and 8 per change are checked at apply time, in turn.
        std::vector<std::optional<std::pair<CheckStep, Presentation::PresentationError>>> changeFailures(count);
        const std::pair<CheckStep, Presentation::PresentationError>* lowest = nullptr;   // the first lowest step
        for (std::size_t i = 0; i < count; ++i) {
            const Presentation::StateChange& change = request.changes[i];
            const bool shapeOk = Presentation::isValidElementId(change.elementId) &&
                                 !Presentation::toWireName(change.property).empty() &&
                                 (change.property != StateProperty::Selected || change.value);
            if (!shapeOk) {
                Presentation::PresentationError error =
                    makeError(ErrorCode::InvalidActionArguments, "the change is malformed");
                error.property = change.property;
                error.reason = change.property == StateProperty::Selected && !change.value ? "selected_only_true"
                                                                                           : "bad_grammar";
                changeFailures[i].emplace(CheckStep::ShapeAndBounds, std::move(error));
            } else if (const std::optional<std::size_t> index = indexOf(change.elementId); !index.has_value()) {
                Presentation::PresentationError error = elementError(
                    ErrorCode::UnknownElement, "the element is not in the schema", change.elementId, std::nullopt);
                error.property = change.property;
                changeFailures[i].emplace(CheckStep::ElementKnown, std::move(error));
            } else if (!propertyApplies(kElements[*index].type, change.property)) {
                Presentation::PresentationError error =
                    elementError(ErrorCode::InvalidActionArguments, "the property does not apply to the element",
                                 change.elementId, std::nullopt);
                error.property = change.property;
                error.reason = "property_not_applicable";
                changeFailures[i].emplace(CheckStep::ArgumentValues, std::move(error));
            } else if (!advertises(kElements[*index], actionForChange(change.property, change.value))) {
                Presentation::PresentationError error =
                    elementError(ErrorCode::UnsupportedAction, "the element does not advertise the action",
                                 change.elementId, actionForChange(change.property, change.value));
                error.property = change.property;
                changeFailures[i].emplace(CheckStep::ActionAdvertised, std::move(error));
            }
            if (const auto& failure = changeFailures[i];
                failure.has_value() && (lowest == nullptr || failure->first < lowest->first))
                lowest = &*failure;
        }

        if (requestFailure.has_value() || lowest != nullptr) {
            Presentation::PresentationError error;
            if (requestFailure.has_value() &&
                (lowest == nullptr || requestFailure->first <= lowest->first)) {
                error = requestFailure->second;   // a request-level failure: every change not_applied
            } else {
                for (std::size_t i = 0; i < count; ++i) {
                    const auto& failure = changeFailures[i];
                    if (!failure.has_value())
                        continue;
                    results[i].outcome = ChangeOutcome::Failed;
                    results[i].error = failure->second;
                }
                error = lowest->second;   // no request-level failure ranks first, so a change failure exists
            }
            OperationNote note;
            note.results = results;
            response.operationId = failAtOnce(kKind, error, std::move(note));
            response.status = Presentation::OperationStatus::Failed;
            response.results = std::move(results);
            response.error = std::move(error);
            return response;
        }

        // 8: capacity.
        const std::optional<Presentation::OperationId> id =
            tracker_.begin(kKind, Presentation::OperationStatus::Accepted);
        if (!id.has_value()) {
            const Presentation::PresentationError error = capacityError("too_many_pending_operations");
            OperationNote note;
            note.results = results;
            response.operationId = failAtOnce(kKind, error, std::move(note));
            response.status = Presentation::OperationStatus::Failed;
            response.results = std::move(results);
            response.error = error;
            return response;
        }
        OperationNote note;
        note.id = *id;
        note.results = results;   // all not_applied until the apply decides
        storeNote(std::move(note));

        FixtureQueuedOperation entry;
        entry.id = *id;
        entry.operation = PresentationOperation::SetPresentationState;
        entry.request = request;
        entry.enqueued = now();
        entry.deadline = deadlineFor(entry.enqueued, request.timeoutMs);
        response.operationId = *id;
        if (dispatcher_.push(std::move(entry)) == FixtureUiDispatcher::PushResult::Full) {
            const Presentation::PresentationError error = capacityError("too_many_pending_operations");
            tracker_.setStatus(*id, Presentation::OperationStatus::Failed, error);
            {
                const std::scoped_lock lock(notesMutex_);
                if (deferredTerminal_.size() < kMaxDeferredTerminal)
                    deferredTerminal_.push_back(*id);
            }
            response.status = Presentation::OperationStatus::Failed;
            response.results = std::move(results);
            response.error = error;
            return response;
        }
        response.status = Presentation::OperationStatus::Accepted;
        return response;
    } catch (...) {
        response.status = Presentation::OperationStatus::Failed;
        response.results.clear();
        response.error = Presentation::PresentationError{};
        return response;
    }
}

Presentation::ActionResponse FixtureProvider::enqueueSimple(Presentation::OperationKind kind,
                                                            PresentationOperation operation,
                                                            const Presentation::OperationOptions& options) {
    const std::scoped_lock admission(admissionMutex_);
    Presentation::ActionResponse response;
    const auto fail = [this, kind, &response](const Presentation::PresentationError& error) {
        response.operationId = failAtOnce(kind, error, OperationNote{});
        response.status = Presentation::OperationStatus::Failed;
        response.error = error;
        return response;
    };
    // 1: shape and bounds.
    if (const auto failure = Presentation::validateOperationOptions(options))
        return fail(validationError(*failure));
    // 2: an editor exists (no guard, no element: steps 3 to 7 do not apply).
    const std::shared_ptr<const FixtureSnapshotData> snapshot = snapshot_.current();
    if (snapshot == nullptr || !snapshot->editorOpen || shutDown_.load(std::memory_order_acquire))
        return fail(editorUnavailableError());
    // 8: capacity.
    const std::optional<Presentation::OperationId> id = tracker_.begin(kind, Presentation::OperationStatus::Accepted);
    if (!id.has_value())
        return fail(capacityError("too_many_pending_operations"));
    OperationNote note;
    note.id = *id;
    storeNote(std::move(note));

    FixtureQueuedOperation entry;
    entry.id = *id;
    entry.operation = operation;
    entry.request = options;
    entry.enqueued = now();
    entry.deadline = deadlineFor(entry.enqueued, options.timeoutMs);
    response.operationId = *id;
    if (dispatcher_.push(std::move(entry)) == FixtureUiDispatcher::PushResult::Full) {
        const Presentation::PresentationError error = capacityError("too_many_pending_operations");
        tracker_.setStatus(*id, Presentation::OperationStatus::Failed, error);
        {
            const std::scoped_lock lock(notesMutex_);
            if (deferredTerminal_.size() < kMaxDeferredTerminal)
                deferredTerminal_.push_back(*id);
        }
        response.status = Presentation::OperationStatus::Failed;
        response.error = error;
        return response;
    }
    response.status = Presentation::OperationStatus::Accepted;
    return response;
}

Presentation::ActionResponse
FixtureProvider::clearAllHighlights(const Presentation::OperationOptions& options) noexcept {
    try {
        return enqueueSimple(Presentation::OperationKind::ClearAllHighlights, PresentationOperation::ClearAllHighlights,
                             options);
    } catch (...) {
        Presentation::ActionResponse response;
        response.status = Presentation::OperationStatus::Failed;
        response.error = Presentation::PresentationError{};
        return response;
    }
}

Presentation::ActionResponse
FixtureProvider::resetPresentationState(const Presentation::OperationOptions& options) noexcept {
    try {
        return enqueueSimple(Presentation::OperationKind::ResetPresentationState,
                             PresentationOperation::ResetPresentationState, options);
    } catch (...) {
        Presentation::ActionResponse response;
        response.status = Presentation::OperationStatus::Failed;
        response.error = Presentation::PresentationError{};
        return response;
    }
}

// FR-017: a queued operation that has not started applying is marked cancelled in place; its terminal event goes out
// on the next drain (rule 7: the cancel itself emits nothing).
Presentation::CancelResponse FixtureProvider::cancelOperation(Presentation::OperationId operationId) noexcept {
    Presentation::CancelResponse response;
    try {
        const std::scoped_lock admission(admissionMutex_);
        std::optional<Presentation::OperationRecord> record = tracker_.find(operationId);
        if (!record.has_value()) {
            Presentation::PresentationError error =
                makeError(ErrorCode::InvalidActionArguments, "no operation with this identifier is kept");
            error.operationId = operationId;
            response.error = std::move(error);
            return response;
        }
        Presentation::CancelResult result;
        result.operationId = operationId;
        if (isTerminal(record->status)) {
            result.status = record->status;
            result.alreadyTerminal = true;
            response.result = result;
            return response;
        }
        if (dispatcher_.markCancelled(operationId)) {
            tracker_.setStatus(operationId, Presentation::OperationStatus::Cancelled, cancelledError());
            result.status = Presentation::OperationStatus::Cancelled;
            result.alreadyTerminal = false;
            response.result = result;
            return response;
        }
        // Already taken by a drain (applying, or delayed and about to be queued again): it runs to its end.
        record = tracker_.find(operationId);
        result.status = record.has_value() ? record->status : Presentation::OperationStatus::Cancelled;
        result.alreadyTerminal = record.has_value() && isTerminal(record->status);
        response.result = result;
    } catch (...) {
        response.result.reset();
        response.error = Presentation::PresentationError{};
    }
    return response;
}

void FixtureProvider::setPresentationEventSink(Presentation::IPresentationEventSink* sink) noexcept {
    sink_ = shutDown_.load(std::memory_order_acquire) ? nullptr : sink;
}

// ==============================================================================
// UI thread: state, events, publish
// ==============================================================================

Presentation::PresentationState FixtureProvider::buildState(const FixtureViewState& views) const {
    PresentationState state;
    state.elements.reserve(kElementCount);
    std::array<bool, kElementCount> visible{};
    for (std::size_t i = 0; i < kElementCount; ++i) {
        const ElementSpec& spec = kElements[i];
        bool shown = views.editorOpen;
        if (const std::optional<std::size_t> parent = parentOf(i)) {
            shown = visible[*parent] && (kElements[*parent].type != ElementType::Tab || pageShown(views, *parent));
        }
        visible[i] = shown;

        ElementState element;
        element.visible = shown;
        element.available = shown;   // a top-level tab: whenever the editor exists
        switch (spec.type) {
        case ElementType::Tab:
            element.selected = views.selectedTab == spec.id;
            break;
        case ElementType::Popup:
            element.open = popupOpenIn(views, i);
            break;
        case ElementType::Tooltip:
            element.tooltipVisible = views.tooltipShown;
            break;
        case ElementType::Panel:
            element.expanded = views.panelExpanded;
            break;
        case ElementType::ScrollContainer:   // its content is as wide as its view: no horizontal scroll range
            element.scrollFraction = Presentation::ScrollFraction{.vertical = views.scrollVertical, .horizontal = 0.0};
            break;
        default:
            break;
        }
        if (Presentation::isActionAllowedForType(spec.type, ActionType::Highlight) &&
            containsId(views.highlighted, spec.id)) {
            Presentation::HighlightState highlight;
            highlight.style = std::string(kDefaultStyle);
            highlight.persistent = true;
            if (const auto it = highlights_.find(spec.id); it != highlights_.end()) {
                highlight.style = it->second.style;
                highlight.persistent = it->second.persistent;
            }
            element.highlighted = std::move(highlight);
        }
        state.elements.push_back(Presentation::ElementStateEntry{.elementId = std::string(spec.id), .state = std::move(element)});
    }
    if (!views.selectedTab.empty())
        state.selectedTab = views.selectedTab;
    return state;
}

// Reads the views now, appends the state events of every element that changed since the last step, and remembers the
// new state. Called after each view mutation, so a close made before an open is reported before it (FR-038).
void FixtureProvider::step(EventList& events, std::optional<Presentation::OperationId> operationId) {
    describe(buildState(views_.readViews()), events, operationId);
}

void FixtureProvider::describe(PresentationState current, EventList& events,
                               std::optional<Presentation::OperationId> operationId) {
    if (lastSeen_.has_value() && lastSeen_->elements.size() == current.elements.size()) {
        for (std::size_t i = 0; i < current.elements.size(); ++i) {
            const ElementState& before = lastSeen_->elements[i].state;
            if (!sameState(before, current.elements[i].state))
                appendStateEvents(events, current.elements[i], before, operationId);
        }
    }
    lastSeen_ = std::move(current);
}

// The snapshot built from the views at publish time (plan §3.3 "Drain and re-entry": never a copy taken earlier).
void FixtureProvider::publishCurrent() {
    FixtureSnapshotData data;
    data.editorOpen = editorOpen_;
    if (editorOpen_)
        data.state = buildState(views_.readViews());
    snapshot_.publish(std::move(data));
}

// FR-021, FR-023: events go to the sink on the UI thread only, with a sequence that rises by one per delivered event.
void FixtureProvider::send(Presentation::PresentationEvent event) noexcept {
    if (sink_ == nullptr || shutDown_.load(std::memory_order_acquire) || std::this_thread::get_id() != uiThread_)
        return;
    event.sequence = ++lastSequence_;
    sink_->onPresentationEvent(event);
}

void FixtureProvider::sendTerminal(Presentation::OperationId id) noexcept {
    try {
        const std::optional<Presentation::OperationRecord> record = mergedRecord(id);
        if (!record.has_value() || !isTerminal(record->status))
            return;
        PresentationEvent event;
        event.operationId = id;
        event.status = record->status;
        if (record->status == Presentation::OperationStatus::Completed) {
            event.type = EventType::ActionCompleted;
        } else {
            event.type = EventType::ActionFailed;
            event.error = record->error;
        }
        send(std::move(event));
    } catch (...) {   // NOLINT(bugprone-empty-catch): a noexcept function; the comment below says why nothing is lost
        // An event that cannot be built is not sent; the record still answers get_operation_status.
    }
}

// Order of apply (FR-032): publish, mark terminal, the state events, then the one terminal event.
void FixtureProvider::finish(Presentation::OperationId id, Presentation::OperationStatus status,
                             std::optional<Presentation::PresentationError> error, const EventList& events) {
    publishCurrent();
    const std::optional<Presentation::OperationRecord> before = tracker_.find(id);
    const bool open = before.has_value() && !isTerminal(before->status);
    tracker_.setStatus(id, status, std::move(error));
    for (const PresentationEvent& event : events)
        send(event);
    if (open)
        sendTerminal(id);
}

// ==============================================================================
// UI thread: the drain
// ==============================================================================

void FixtureProvider::onUiTick() noexcept {
    if (shutDown_.load(std::memory_order_acquire))
        return;
    lastDrainThread_ = std::this_thread::get_id();
    ++inDrain_;
    try {
        const bool outer = inDrain_ == 1;
        if (outer) {
            std::vector<Presentation::OperationId> deferred;
            {
                const std::scoped_lock lock(notesMutex_);
                deferred.swap(deferredTerminal_);
            }
            for (const Presentation::OperationId id : deferred)
                sendTerminal(id);
            syncExternal();
        }

        // Moved out under the dispatcher lock; applied with no fixture lock held. A nested tick (a modal loop inside an
        // apply) drains what was queued since, in full, before it returns.
        std::vector<FixtureQueuedOperation> batch = dispatcher_.takeAll();
        if (outer && !waiting_.empty()) {
            for (FixtureQueuedOperation& entry : waiting_)
                batch.push_back(std::move(entry));
            waiting_.clear();
        }
        std::sort(batch.begin(), batch.end(),
                  [](const FixtureQueuedOperation& a, const FixtureQueuedOperation& b) { return a.id < b.id; });
        for (FixtureQueuedOperation& entry : batch) {
            if (shutDown_.load(std::memory_order_acquire))
                break;
            const Presentation::OperationId id = entry.id;
            try {
                processEntry(std::move(entry));
            } catch (...) {
                tracker_.setStatus(id, Presentation::OperationStatus::Failed, std::nullopt);
                sendTerminal(id);
            }
        }

        if (outer) {
            expireHighlights();
            syncExternal();
        }
    } catch (...) {   // NOLINT(bugprone-empty-catch): a noexcept function; the comment below says why nothing is lost
        // Nothing escapes a noexcept tick; the next tick drains what is left.
    }
    --inDrain_;
}

void FixtureProvider::processEntry(FixtureQueuedOperation&& entry) {
    const Presentation::OperationId id = entry.id;
    const std::optional<Presentation::OperationRecord> record = tracker_.find(id);
    if (!record.has_value())
        return;
    if (entry.cancelled) {
        // Cancelled in place by cancel_operation: never applied, its one terminal event goes out here.
        if (!isTerminal(record->status))
            tracker_.setStatus(id, Presentation::OperationStatus::Cancelled, cancelledError());
        sendTerminal(id);
        return;
    }
    if (isTerminal(record->status))
        return;

    const Clock::time_point t = now();
    if (t >= entry.deadline) {   // FR-041
        tracker_.setStatus(id, Presentation::OperationStatus::Failed, timeoutError());
        sendTerminal(id);
        return;
    }
    if (seams_.applyDelay.count() > 0 && t < entry.enqueued + seams_.applyDelay) {   // DS6: not yet
        if (record->status == Presentation::OperationStatus::Accepted)
            tracker_.setStatus(id, Presentation::OperationStatus::Pending, std::nullopt);
        FixtureQueuedOperation again = entry;
        if (dispatcher_.push(std::move(again)) == FixtureUiDispatcher::PushResult::Full)
            waiting_.push_back(std::move(entry));
        return;
    }
    if (!editorOpen_ || !views_.viewsExist()) {
        tracker_.setStatus(id, Presentation::OperationStatus::Cancelled, editorClosedError());
        return;
    }
    applyEntry(entry);
}

void FixtureProvider::applyEntry(const FixtureQueuedOperation& entry) {
    const Presentation::OperationId id = entry.id;
    if (seams_.onApply) {
        const std::function<void()> hook = seams_.onApply;   // the hook may reassign the seam
        hook();
    }
    // The hook (or a modal loop) may have closed the editor or ended the operation.
    if (!editorOpen_ || !views_.viewsExist()) {
        tracker_.setStatus(id, Presentation::OperationStatus::Cancelled, editorClosedError());
        return;
    }
    if (const auto record = tracker_.find(id); !record.has_value() || isTerminal(record->status))
        return;

    EventList events;
    std::optional<Presentation::PresentationError> error;

    if (const auto* action = std::get_if<Presentation::ActionRequest>(&entry.request)) {
        const std::optional<std::size_t> index = indexOf(action->elementId);
        if (!index.has_value()) {
            error = elementError(ErrorCode::UnknownElement, "the element is not in the schema", action->elementId,
                                 action->action);
        } else if (!elementAvailableNow(*index)) {
            error = elementError(ErrorCode::ElementUnavailable, "the element is not available", action->elementId,
                                 action->action);
        } else if (seams_.failApplyOn.has_value() && *seams_.failApplyOn == action->elementId) {
            error = elementError(ErrorCode::ActionExecutionFailed, "the apply failed", action->elementId,
                                 action->action);
        } else if (action->action == ActionType::ScrollTo) {
            scrollRegionIntoView(events, id);   // only about.notes_region advertises it (step 5)
        } else {
            const auto [property, value] = changeForAction(action->action);
            std::string style(kDefaultStyle);
            bool persistent = true;
            Clock::time_point expiry{};
            if (action->arguments.has_value()) {
                if (action->arguments->style.has_value())
                    style = *action->arguments->style;
                if (action->arguments->durationMs.has_value()) {
                    persistent = false;
                    expiry = now() + std::chrono::milliseconds{*action->arguments->durationMs};
                }
            }
            error = applyProperty(*index, property, value, style, persistent, expiry, events, id);
            if (error.has_value()) {
                error->elementId = action->elementId;
                error->action = action->action;
            }
        }
    } else if (const auto* change = std::get_if<Presentation::StateChangeRequest>(&entry.request)) {
        std::vector<ChangeResult> results(change->changes.size());
        for (std::size_t i = 0; i < change->changes.size(); ++i) {
            results[i].elementId = change->changes[i].elementId;
            results[i].property = change->changes[i].property;
            results[i].outcome = ChangeOutcome::NotApplied;
        }
        for (std::size_t i = 0; i < change->changes.size(); ++i) {
            const Presentation::StateChange& c = change->changes[i];
            const std::optional<std::size_t> index = indexOf(c.elementId);
            std::optional<Presentation::PresentationError> changeError;
            if (!index.has_value()) {
                changeError = makeError(ErrorCode::UnknownElement, "the element is not in the schema");
            } else if (!elementAvailableNow(*index)) {   // step 7, against the state the earlier changes left
                changeError = makeError(ErrorCode::ElementUnavailable, "the element is not available");
            } else if (seams_.failApplyOn.has_value() && *seams_.failApplyOn == c.elementId) {
                changeError = makeError(ErrorCode::ActionExecutionFailed, "the apply failed");
            } else if (c.property == StateProperty::Highlighted && c.value &&
                       containsId(views_.readViews().highlighted, c.elementId)) {
                changeError.reset();   // already highlighted: a no-op change
            } else {
                changeError = applyProperty(*index, c.property, c.value, std::string(kDefaultStyle), true,
                                            Clock::time_point{}, events, id);
            }
            if (changeError.has_value()) {
                changeError->elementId = c.elementId;
                changeError->property = c.property;
                results[i].outcome = ChangeOutcome::Failed;
                results[i].error = changeError;
                error = std::move(changeError);
                break;   // not atomic: earlier changes stay applied, later ones not_applied (DS4)
            }
            results[i].outcome = ChangeOutcome::Applied;
        }
        setNoteResults(id, std::move(results));
    } else if (entry.operation == PresentationOperation::ClearAllHighlights) {
        for (std::size_t i = 0; i < kElementCount; ++i)
            clearHighlightOf(i, events, id);
        highlights_.clear();
    } else {
        // DS5: every popup closed, every tooltip hidden, every highlight cleared, the panel at its default, the scroll
        // container at its start, each tab group at its default.
        for (std::size_t i = 0; i < kElementCount; ++i) {
            if (kElements[i].type == ElementType::Popup)
                (void)setPopupOpen(i, false, events, id);
            else if (kElements[i].type == ElementType::Tooltip)
                (void)setTooltipVisible(i, false, events, id);
        }
        for (std::size_t i = 0; i < kElementCount; ++i)
            clearHighlightOf(i, events, id);
        highlights_.clear();
        setPanelExpanded(kPanelDefaultExpanded, events, id);
        resetScroll(events, id);
        (void)selectTab(kDefaultTab, events, id);
    }

    const Presentation::OperationStatus status =
        error.has_value() ? Presentation::OperationStatus::Failed : Presentation::OperationStatus::Completed;
    finish(id, status, std::move(error), events);
}

bool FixtureProvider::elementAvailableNow(std::size_t index) const {
    const PresentationState state = buildState(views_.readViews());
    const ElementState* element = stateEntry(state, index);
    return element != nullptr && element->available.value_or(false);
}

std::optional<Presentation::PresentationError>
FixtureProvider::applyProperty(std::size_t index, StateProperty property, bool value, const std::string& style,
                               bool persistent, Clock::time_point expiry, EventList& events,
                               Presentation::OperationId id) {
    switch (property) {
    case StateProperty::Selected:
        return selectTab(index, events, id);
    case StateProperty::Open:
        return setPopupOpen(index, value, events, id);
    case StateProperty::Highlighted:
        if (value)
            return setHighlight(index, style, persistent, expiry, events, id);
        clearHighlightOf(index, events, id);
        return std::nullopt;
    case StateProperty::TooltipVisible:
        return setTooltipVisible(index, value, events, id);
    case StateProperty::Expanded:
        setPanelExpanded(value, events, id);
        return std::nullopt;
    }
    return makeError(ErrorCode::InvalidActionArguments, "the property does not apply to the element");
}

// FR-035: the switch first closes the popups, hides the tooltip and clears the highlights of the subtree it hides,
// each an applied change reported before the selection.
std::optional<Presentation::PresentationError>
FixtureProvider::selectTab(std::size_t index, EventList& events, std::optional<Presentation::OperationId> id) {
    if (views_.readViews().selectedTab == kElements[index].id)
        return std::nullopt;   // no-op success (FR-039)
    clearHiddenSubtree(index, events, id);
    views_.selectTab(kElements[index].id);
    step(events, id);
    return std::nullopt;
}

void FixtureProvider::clearHiddenSubtree(std::size_t keptTab, EventList& events,
                                         std::optional<Presentation::OperationId> id) {
    for (std::size_t i = 0; i < kElementCount; ++i) {
        if (kElements[i].type == ElementType::Tab)
            continue;
        const std::optional<std::size_t> tab = owningTab(i);
        if (!tab.has_value() || *tab == keptTab)
            continue;
        const FixtureViewState views = views_.readViews();
        if (kElements[i].type == ElementType::Popup && popupOpenIn(views, i)) {
            closePopupIn(views_, i);
            step(events, id);
        }
        if (kElements[i].type == ElementType::Tooltip && views.tooltipShown) {
            views_.hideTooltip();
            step(events, id);
        }
        clearHighlightOf(i, events, id);
    }
}

// FR-038: one popup at a time; opening one first closes the other, its own applied change reported first.
std::optional<Presentation::PresentationError>
FixtureProvider::setPopupOpen(std::size_t index, bool open, EventList& events,
                              std::optional<Presentation::OperationId> id) {
    if (popupOpenIn(views_.readViews(), index) == open)
        return std::nullopt;   // no-op success (FR-039)
    if (!open) {
        closePopupIn(views_, index);
        step(events, id);
        return std::nullopt;
    }
    for (std::size_t other = 0; other < kElementCount; ++other) {
        if (other == index || kElements[other].type != ElementType::Popup)
            continue;
        if (popupOpenIn(views_.readViews(), other)) {
            closePopupIn(views_, other);
            step(events, id);
        }
    }
    if (kElements[index].id == kModePopup) {
        views_.openModePopup();
    }
#ifdef KRATE_DEMO_FIXTURE_PROBE_POPUPS   // the standard build's only popup is controls.mode_popup (FR-103)
    else if (!views_.openProbePopup(kElements[index].id)) {   // returns once popup() has returned
        step(events, id);
        return makeError(ErrorCode::ActionExecutionFailed, "the popup could not be opened");
    }
#endif
    step(events, id);
    return std::nullopt;
}

std::optional<Presentation::PresentationError>
FixtureProvider::setTooltipVisible(std::size_t index, bool visible, EventList& events,
                                   std::optional<Presentation::OperationId> id) {
    (void)index;   // the fixture has one tooltip element; the views show one tooltip at a time
    if (views_.readViews().tooltipShown == visible)
        return std::nullopt;   // no-op success (FR-039)
    if (visible)
        views_.showTooltip();
    else
        views_.hideTooltip();
    step(events, id);
    return std::nullopt;
}

// The fixture has one panel (specs/krate-demo-phase12 plan §3.15).
void FixtureProvider::setPanelExpanded(bool expanded, EventList& events,
                                       std::optional<Presentation::OperationId> id) {
    if (views_.readViews().panelExpanded == expanded)
        return;   // no-op success (FR-039)
    views_.setPanelExpanded(expanded);
    step(events, id);
}

// The fixture has one scroll container with one region in it (specs/krate-demo-phase12 plan §3.15).
void FixtureProvider::scrollRegionIntoView(EventList& events, std::optional<Presentation::OperationId> id) {
    if (views_.readViews().regionInView)
        return;   // no-op success (FR-039)
    views_.scrollRegionIntoView();
    step(events, id);
}

void FixtureProvider::resetScroll(EventList& events, std::optional<Presentation::OperationId> id) {
    if (views_.readViews().scrollVertical == 0.0)
        return;   // no-op success (FR-039)
    views_.resetScroll();
    step(events, id);
}

std::optional<Presentation::PresentationError>
FixtureProvider::setHighlight(std::size_t index, const std::string& style, bool persistent, Clock::time_point expiry,
                              EventList& events, Presentation::OperationId id) {
    const std::string_view elementId = kElements[index].id;
    const FixtureViewState views = views_.readViews();
    const bool drawn = containsId(views.highlighted, elementId);
    const auto it = highlights_.find(elementId);
    if (drawn) {
        const std::string_view currentStyle = it != highlights_.end() ? std::string_view(it->second.style)
                                                                       : kDefaultStyle;
        const bool currentPersistent = it != highlights_.end() ? it->second.persistent : true;
        if (currentStyle == style && currentPersistent == persistent) {
            if (!persistent && it != highlights_.end())
                it->second.expiry = expiry;   // durationMs restarts the expiry, no state change (FR-039)
            return std::nullopt;
        }
    } else if (static_cast<std::int64_t>(views.highlighted.size()) >= kMaxHighlights) {
        return capacityError("too_many_highlights");
    }
    highlights_.insert_or_assign(std::string(elementId), HighlightRecord{.style = style, .persistent = persistent, .expiry = expiry});
    views_.showHighlight(elementId, style);
    step(events, id);
    return std::nullopt;
}

void FixtureProvider::clearHighlightOf(std::size_t index, EventList& events,
                                       std::optional<Presentation::OperationId> id) {
    const std::string_view elementId = kElements[index].id;
    const bool drawn = containsId(views_.readViews().highlighted, elementId);
    if (const auto it = highlights_.find(elementId); it != highlights_.end())
        highlights_.erase(it);
    if (!drawn)
        return;   // no-op success (FR-039)
    views_.clearHighlight(elementId);
    step(events, id);
}

// Changes no operation made (the user's input, a durationMs expiry): the hidden-subtree rule, then their state events
// without an operation id (contract rule 3) and a publish.
void FixtureProvider::syncExternal() {
    if (!editorOpen_ || !views_.viewsExist())
        return;
    EventList events;
    const FixtureViewState views = views_.readViews();
    if (const std::optional<std::size_t> tab = indexOf(views.selectedTab);
        tab.has_value() && kElements[*tab].type == ElementType::Tab)
        clearHiddenSubtree(*tab, events, std::nullopt);
    describeWhatClosed(events);
    step(events, std::nullopt);
    if (events.empty())
        return;
    publishCurrent();
    for (const PresentationEvent& event : events)
        send(event);
}

// A user's change of tab has closed what it hid by the time the tick sees it. As with a host's change of tab, the state
// events that say so come before those of the change itself (specs/krate-demo-phase17 FR-026).
void FixtureProvider::describeWhatClosed(EventList& events) {
    if (!lastSeen_.has_value())
        return;
    const PresentationState current = buildState(views_.readViews());
    PresentationState closed = *lastSeen_;
    for (std::size_t i = 0; i < std::min(closed.elements.size(), current.elements.size()); ++i) {
        ElementState& element = closed.elements[i].state;
        const ElementState& now = current.elements[i].state;
        if (now.open == std::optional<bool>(false))
            element.open = false;
        if (now.tooltipVisible == std::optional<bool>(false))
            element.tooltipVisible = false;
        if (!now.highlighted.has_value())
            element.highlighted.reset();
    }
    describe(std::move(closed), events, std::nullopt);
}

void FixtureProvider::expireHighlights() {
    if (!editorOpen_ || !views_.viewsExist() || highlights_.empty())
        return;
    const Clock::time_point t = now();
    std::vector<std::string> expired;
    for (const auto& [elementId, record] : highlights_) {
        if (!record.persistent && record.expiry <= t)
            expired.push_back(elementId);
    }
    if (expired.empty())
        return;
    const FixtureViewState views = views_.readViews();
    for (const std::string& elementId : expired) {
        highlights_.erase(elementId);
        if (containsId(views.highlighted, elementId))
            views_.clearHighlight(elementId);
    }
}

// FR-046: every non-terminal operation ends cancelled, reason editor_closed, with no event; the records are kept.
void FixtureProvider::resolveAllCancelled() {
    for (const Presentation::OperationId id : tracker_.nonTerminalIds())
        tracker_.setStatus(id, Presentation::OperationStatus::Cancelled, editorClosedError());
}

// ==============================================================================
// UI thread: editor lifecycle
// ==============================================================================

void FixtureProvider::onEditorOpened() noexcept {
    if (shutDown_.load(std::memory_order_acquire))
        return;
    try {
        editorOpen_ = true;
        highlights_.clear();
        // A new editor starts in the reset default (FR-047): the default tab selected, nothing drawn.
        if (views_.viewsExist() && views_.readViews().selectedTab != kElements[kDefaultTab].id)
            views_.selectTab(kElements[kDefaultTab].id);
        lastSeen_ = buildState(views_.readViews());
        publishCurrent();
    } catch (...) {   // NOLINT(bugprone-empty-catch): a noexcept function; the comment below says why nothing is lost
        // A failed publish leaves the previous snapshot; the next drain publishes again.
    }
}

void FixtureProvider::onEditorClosing() noexcept {
    try {
        const std::scoped_lock admission(admissionMutex_);
        editorOpen_ = false;
        FixtureSnapshotData closed;
        closed.editorOpen = false;
        snapshot_.publish(std::move(closed));
        (void)dispatcher_.takeAll();   // queued and cancelled entries alike: no event for an editor-closed end
        waiting_.clear();
        resolveAllCancelled();
        highlights_.clear();
        lastSeen_.reset();
    } catch (...) {   // NOLINT(bugprone-empty-catch): a noexcept function; the comment below says why nothing is lost
        // std::mutex::lock can throw only on a system error; nothing is left half-closed that a reopen does not reset.
    }
}

void FixtureProvider::shutdown() noexcept {
    shutDown_.store(true, std::memory_order_release);
    onEditorClosing();
    sink_ = nullptr;   // never called again (FR-045)
    try {
        const std::scoped_lock lock(notesMutex_);
        deferredTerminal_.clear();
    } catch (...) {   // NOLINT(bugprone-empty-catch): shutdown is noexcept and the provider is never called again (FR-045), so an uncleared list is harmless
    }
}

} // namespace Krate::DemoFixture
