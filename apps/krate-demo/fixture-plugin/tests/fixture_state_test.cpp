// Krate Demo fixture tests: presentation state against the views (specs/krate-demo-phase3 tasks.md T064; plan §7.1 rows
// KrateDemoFixture_StateEqualsViews, _CompleteState, _SetStateAllOrNothing, _ResetToDefaults, _VisibilityAndTabSwitch;
// FR-035 to FR-038, FR-052, v0 FR-015). The rules each case checks are the contract's (specs/krate-demo/contracts/
// presentation-api.md "Atomicity of set_presentation_state", "The reset", "Visibility and availability", "One popup,
// one tooltip"). Every operation goes through FixtureSession's typed calls on the test thread, which is the session's
// UI thread; the session drains explicitly (DrainTrigger::Explicit). EXPECTED RED until T090, T091, T092.

#include "fixture_test_optional.h"
#include "fixture_test_support.h"

#include "fixture_overlays.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Krate::DemoFixture::Test {

namespace {

using Presentation::ActionRequest;
using Presentation::ActionType;
using Presentation::ChangeOutcome;
using Presentation::ElementDefinition;
using Presentation::ElementState;
using Presentation::ElementType;
using Presentation::ErrorCode;
using Presentation::OperationId;
using Presentation::OperationKind;
using Presentation::OperationRecord;
using Presentation::OperationStatus;
using Presentation::PresentationError;
using Presentation::PresentationSchema;
using Presentation::StateChange;
using Presentation::StateChangeRequest;
using Presentation::StateProperty;
using Presentation::StateQuery;
using Presentation::StateReport;

// The five elements of FR-004 (spec.md "FR-004").
constexpr std::string_view kControlsTab = "main.controls_tab";
constexpr std::string_view kAboutTab = "main.about_tab";
constexpr std::string_view kModePopup = "controls.mode_popup";
constexpr std::string_view kGainControl = "controls.gain_control";
constexpr std::string_view kGainTooltip = "controls.gain_control.tooltip";
// The section of specs/krate-demo-phase17 FR-056. It offers neither expand nor collapse.
constexpr std::string_view kHeaderSection = "main.header_section";
// A well-formed identifier the fixture's schema does not declare.
constexpr std::string_view kUnknownElement = "controls.no_such_element";
// presentation-api.md "Highlighting": highlight without a style, and highlighted = true, use demo_focus.
constexpr std::string_view kDefaultHighlightStyle = "demo_focus";
// A drain-count guard for the reset loop: with no apply delay one drain applies every queued entry.
constexpr int kMaxDrains = 1000;

std::string errorText(const std::optional<PresentationError>& error) {
    if (!error)
        return "(no error)";
    std::string text(Presentation::toWireName(error->code));
    text += ": ";
    text += error->message;
    if (error->reason) {
        text += " (";
        text += *error->reason;
        text += ")";
    }
    return text;
}

ActionRequest action(std::string_view elementId, ActionType type) {
    ActionRequest request;
    request.elementId = std::string(elementId);
    request.action = type;
    return request;
}

StateChange change(std::string_view elementId, StateProperty property, bool value) {
    return StateChange{.elementId = std::string(elementId), .property = property, .value = value};
}

void negotiate(FixtureSession& session) {
    const auto response = session.negotiate();
    INFO("negotiate: " << errorText(response.error));
    REQUIRE(response.result.has_value());
    REQUIRE(*response.result == Presentation::kApiVersion);
}

PresentationSchema schema(FixtureSession& session) {
    const auto response = session.schema();
    INFO("get_presentation_schema: " << errorText(response.error));
    REQUIRE(response.result.has_value());
    return *response.result;
}

StateReport fullState(FixtureSession& session) {
    const auto response = session.state();
    INFO("get_presentation_state: " << errorText(response.error));
    REQUIRE(response.result.has_value());
    REQUIRE_FALSE(response.error.has_value());
    return *response.result;
}

const ElementState& stateOf(const StateReport& report, std::string_view elementId) {
    const auto& elements = report.state.elements;
    const auto it = std::find_if(elements.begin(), elements.end(),
                                 [elementId](const auto& entry) { return entry.elementId == elementId; });
    INFO("element " << elementId);
    REQUIRE(it != elements.end());
    return it->state;
}

const ElementDefinition& definitionOf(const PresentationSchema& document, std::string_view elementId) {
    const auto it = std::find_if(document.elements.begin(), document.elements.end(),
                                 [elementId](const auto& definition) { return definition.elementId == elementId; });
    INFO("schema element " << elementId);
    REQUIRE(it != document.elements.end());
    return *it;
}

bool isHighlightedInViews(FixtureSession& session, std::string_view elementId) {
    const auto views = FixtureTestAccess::views(session.controller());
    return std::find(views.highlighted.begin(), views.highlighted.end(), elementId) != views.highlighted.end();
}

// One operation to its terminal status: the initial status is never failed, and the operation ends completed.
OperationRecord requireCompleted(FixtureSession& session, OperationId operationId, OperationStatus initialStatus,
                                 const std::optional<PresentationError>& initialError) {
    INFO("initial status " << Presentation::toWireName(initialStatus) << ", " << errorText(initialError));
    REQUIRE(initialStatus != OperationStatus::Failed);
    REQUIRE(initialStatus != OperationStatus::Cancelled);
    REQUIRE(operationId >= 1u);
    const OperationRecord record = session.waitTerminal(operationId);
    INFO("terminal status " << Presentation::toWireName(record.status) << ", " << errorText(record.error));
    REQUIRE(record.operationId == operationId);
    REQUIRE(record.status == OperationStatus::Completed);
    return record;
}

OperationRecord performCompleted(FixtureSession& session, const ActionRequest& request) {
    INFO("perform_presentation_action " << Presentation::toWireName(request.action) << " on " << request.elementId);
    const auto response = session.perform(request);
    return requireCompleted(session, response.operationId, response.status, response.error);
}

OperationRecord setStateCompleted(FixtureSession& session, const StateChangeRequest& request) {
    INFO("set_presentation_state with " << request.changes.size() << " changes");
    const auto response = session.setState(request);
    return requireCompleted(session, response.operationId, response.status, response.error);
}

// presentation-api.md "Visibility and availability": visible when the element has no parent, or its parent is visible
// and, if the parent is a tab, that tab is selected. The fixture has one top-level tab group (FR-004), so a tab parent is
// selected exactly when it is the views' selected tab.
bool expectedVisible(const PresentationSchema& document, const std::string& selectedTab, std::string_view elementId,
                     std::size_t depth = 0) {
    REQUIRE(depth <= Presentation::PresentationLimits::kMaxElementIdSegments);
    const ElementDefinition& definition = definitionOf(document, elementId);
    if (!definition.parent)
        return true;
    const ElementDefinition& parent = definitionOf(document, *definition.parent);
    if (!expectedVisible(document, selectedTab, parent.elementId, depth + 1))
        return false;
    return parent.type != ElementType::Tab || parent.elementId == selectedTab;
}

// Every element's visible and available flags against the schema's parent chain and the views' selected tab. In the
// fixture available equals visible for every element: its tabs belong to the top-level group, which is visible and
// available whenever the editor exists.
void requireVisibilityFollowsTabs(FixtureSession& session, const PresentationSchema& document,
                                  const StateReport& report) {
    const auto views = FixtureTestAccess::views(session.controller());
    for (const auto& definition : document.elements) {
        const bool visible = expectedVisible(document, views.selectedTab, definition.elementId);
        const ElementState& state = stateOf(report, definition.elementId);
        INFO("element " << definition.elementId << ", selected tab " << views.selectedTab);
        REQUIRE(state.visible.has_value());
        REQUIRE(state.available.has_value());
        REQUIRE(*state.visible == visible);
        REQUIRE(*state.available == visible);
        // A hidden element never reports open, tooltipVisible or highlighted as set.
        if (!visible) {
            REQUIRE_FALSE(state.open.value_or(false));
            REQUIRE_FALSE(state.tooltipVisible.value_or(false));
            REQUIRE_FALSE(state.highlighted.has_value());
        }
    }
}

// The FR-004 defaults, in the views and in the reported state: the default tab (the schema's, which FR-004 names
// main.controls_tab) selected, the popup closed, no highlight, the tooltip hidden.
void requireDefaults(FixtureSession& session) {
    const PresentationSchema document = schema(session);
    const auto defaultTab = std::find_if(document.elements.begin(), document.elements.end(), [](const auto& d) {
        return d.type == ElementType::Tab && d.defaultState && d.defaultState->selected.value_or(false);
    });
    REQUIRE(defaultTab != document.elements.end());
    REQUIRE(defaultTab->elementId == kControlsTab);

    const auto views = FixtureTestAccess::views(session.controller());
    REQUIRE(views.selectedTab == kControlsTab);
    REQUIRE(views.controlsPageVisible);
    REQUIRE_FALSE(views.modePopupOpen);
    REQUIRE(views.highlighted.empty());
    REQUIRE_FALSE(views.tooltipShown);

    const StateReport report = fullState(session);
    REQUIRE(report.state.selectedTab == std::string(kControlsTab));
    REQUIRE(stateOf(report, kControlsTab).selected == std::optional<bool>{true});
    REQUIRE(stateOf(report, kAboutTab).selected == std::optional<bool>{false});
    REQUIRE(stateOf(report, kModePopup).open == std::optional<bool>{false});
    REQUIRE(stateOf(report, kGainTooltip).tooltipVisible == std::optional<bool>{false});
    for (const auto& entry : report.state.elements) {
        INFO("element " << entry.elementId);
        REQUIRE_FALSE(entry.state.highlighted.has_value());
    }
    requireVisibilityFollowsTabs(session, document, report);
}

// A set_presentation_state request that one invalid change makes fail at once: no change applied, each invalid change
// reported failed with its error, each valid one not_applied (presentation-api.md "Atomicity", R-1).
void requireRejectedWhole(FixtureSession& session, const StateChangeRequest& request, std::size_t badIndex,
                          ErrorCode badCode) {
    const auto before = FixtureTestAccess::views(session.controller());
    const auto response = session.setState(request);
    INFO("set_presentation_state: " << errorText(response.error));
    REQUIRE(response.status == OperationStatus::Failed);
    REQUIRE(response.error.has_value());
    REQUIRE(requireValue(response.error).code == badCode);
    REQUIRE(response.results.size() == request.changes.size());
    for (std::size_t i = 0; i < request.changes.size(); ++i) {
        const auto& result = response.results[i];
        INFO("change " << i << " on " << request.changes[i].elementId);
        REQUIRE(result.elementId == request.changes[i].elementId);
        REQUIRE(result.property == request.changes[i].property);
        if (i == badIndex) {
            REQUIRE(result.outcome == ChangeOutcome::Failed);
            REQUIRE(result.error.has_value());
            REQUIRE(requireValue(result.error).code == badCode);
        } else {
            REQUIRE(result.outcome == ChangeOutcome::NotApplied);
            REQUIRE_FALSE(result.error.has_value());
        }
    }
    // Nothing is queued for the UI thread: a drain changes no view.
    session.drain();
    const auto after = FixtureTestAccess::views(session.controller());
    REQUIRE(after.selectedTab == before.selectedTab);
    REQUIRE(after.modePopupOpen == before.modePopupOpen);
    REQUIRE(after.highlighted == before.highlighted);
    REQUIRE(after.tooltipShown == before.tooltipShown);
    requireStateEqualsViews(session);
}

} // namespace

// ------------------------------------------------------------------------------
// FR-052, FR-038: after every operation the reported state equals the views; an unknown id is unknown_element
// ------------------------------------------------------------------------------

TEST_CASE("KrateDemoFixture_StateEqualsViews", "[krate-demo][fixture][state]") {
    FixtureDs7DeltaGuard ds7;
    FixtureSession session;
    session.openEditor();
    negotiate(session);
    requireStateEqualsViews(session);

    SECTION("every operation") {
        performCompleted(session, action(kModePopup, ActionType::Open));
        REQUIRE(FixtureTestAccess::views(session.controller()).modePopupOpen);
        requireStateEqualsViews(session);

        performCompleted(session, action(kGainControl, ActionType::Highlight));
        REQUIRE(isHighlightedInViews(session, kGainControl));
        requireStateEqualsViews(session);

        performCompleted(session, action(kGainTooltip, ActionType::ShowTooltip));
        REQUIRE(FixtureTestAccess::views(session.controller()).tooltipShown);
        requireStateEqualsViews(session);

        // The switch hides the controls page and with it the popup, the highlight and the tooltip (FR-035).
        performCompleted(session, action(kAboutTab, ActionType::Select));
        REQUIRE(FixtureTestAccess::views(session.controller()).selectedTab == kAboutTab);
        requireStateEqualsViews(session);

        performCompleted(session, action(kAboutTab, ActionType::Highlight));
        REQUIRE(isHighlightedInViews(session, kAboutTab));
        requireStateEqualsViews(session);

        performCompleted(session, action(kAboutTab, ActionType::ClearHighlight));
        REQUIRE_FALSE(isHighlightedInViews(session, kAboutTab));
        requireStateEqualsViews(session);

        performCompleted(session, action(kControlsTab, ActionType::Select));
        REQUIRE(FixtureTestAccess::views(session.controller()).selectedTab == kControlsTab);
        requireStateEqualsViews(session);

        StateChangeRequest request;
        request.changes = {change(kModePopup, StateProperty::Open, true),
                           change(kGainTooltip, StateProperty::TooltipVisible, true)};
        setStateCompleted(session, request);
        REQUIRE(FixtureTestAccess::views(session.controller()).modePopupOpen);
        REQUIRE(FixtureTestAccess::views(session.controller()).tooltipShown);
        requireStateEqualsViews(session);

        performCompleted(session, action(kGainTooltip, ActionType::HideTooltip));
        REQUIRE_FALSE(FixtureTestAccess::views(session.controller()).tooltipShown);
        requireStateEqualsViews(session);

        performCompleted(session, action(kModePopup, ActionType::Close));
        REQUIRE_FALSE(FixtureTestAccess::views(session.controller()).modePopupOpen);
        requireStateEqualsViews(session);

        performCompleted(session, action(kModePopup, ActionType::Highlight));
        REQUIRE(isHighlightedInViews(session, kModePopup));
        requireStateEqualsViews(session);

        const auto clearAll = session.clearAll();
        requireCompleted(session, clearAll.operationId, clearAll.status, clearAll.error);
        REQUIRE(FixtureTestAccess::views(session.controller()).highlighted.empty());
        requireStateEqualsViews(session);

        performCompleted(session, action(kAboutTab, ActionType::Select));
        const auto reset = session.reset();
        requireCompleted(session, reset.operationId, reset.status, reset.error);
        REQUIRE(FixtureTestAccess::views(session.controller()).selectedTab == kControlsTab);
        requireStateEqualsViews(session);
    }

    SECTION("unknown_element") {
        StateQuery unknownOnly;
        unknownOnly.elementIds = std::vector<std::string>{std::string(kUnknownElement)};
        const auto unknownResponse = session.state(unknownOnly);
        REQUIRE_FALSE(unknownResponse.result.has_value());
        REQUIRE(unknownResponse.error.has_value());
        REQUIRE(requireValue(unknownResponse.error).code == ErrorCode::UnknownElement);

        StateQuery mixed;
        mixed.elementIds = std::vector<std::string>{std::string(kControlsTab), std::string(kUnknownElement)};
        const auto mixedResponse = session.state(mixed);
        REQUIRE_FALSE(mixedResponse.result.has_value());
        REQUIRE(mixedResponse.error.has_value());
        REQUIRE(requireValue(mixedResponse.error).code == ErrorCode::UnknownElement);

        // A list of known ids answers those elements only.
        StateQuery subset;
        subset.elementIds = std::vector<std::string>{std::string(kGainControl), std::string(kAboutTab)};
        const auto subsetResponse = session.state(subset);
        INFO("subset: " << errorText(subsetResponse.error));
        REQUIRE(subsetResponse.result.has_value());
        std::vector<std::string> answered;
        for (const auto& entry : requireValue(subsetResponse.result).state.elements)
            answered.push_back(entry.elementId);
        std::sort(answered.begin(), answered.end());
        REQUIRE(answered == std::vector<std::string>{std::string(kGainControl), std::string(kAboutTab)});

        // The queries changed nothing; one applied select keeps the DS7 bar from being vacuous.
        requireStateEqualsViews(session);
        performCompleted(session, action(kAboutTab, ActionType::Select));
        requireStateEqualsViews(session);
    }

    ds7.requireClean();
}

// ------------------------------------------------------------------------------
// FR-038: the complete state lists every element with visible, available and every property of its type
// ------------------------------------------------------------------------------

TEST_CASE("KrateDemoFixture_CompleteState", "[krate-demo][fixture][state]") {
    FixtureDs7DeltaGuard ds7(Ds7Mode::ViolationsOnly);
    FixtureSession session;
    session.openEditor();
    negotiate(session);

    const PresentationSchema document = schema(session);
    const StateReport report = fullState(session);

    REQUIRE(report.schemaRevision == document.schemaRevision);
    REQUIRE(report.schemaGeneration == document.schemaGeneration);
    REQUIRE(report.state.selectedTab == std::string(kControlsTab));

    // Every element of the schema, in schema order (PD6), and nothing else.
    REQUIRE(report.state.elements.size() == document.elements.size());
    for (std::size_t i = 0; i < document.elements.size(); ++i) {
        const ElementDefinition& definition = document.elements[i];
        const ElementState& state = report.state.elements[i].state;
        INFO("element " << i << ": " << definition.elementId);
        REQUIRE(report.state.elements[i].elementId == definition.elementId);
        REQUIRE(state.visible.has_value());
        REQUIRE(state.available.has_value());
        // The properties of the element's type (presentation-api.md "State and state authority"), and no other.
        REQUIRE(state.selected.has_value() == (definition.type == ElementType::Tab));
        REQUIRE(state.open.has_value() == (definition.type == ElementType::Popup));
        REQUIRE(state.tooltipVisible.has_value() == (definition.type == ElementType::Tooltip));
        REQUIRE(state.expanded.has_value() == (definition.type == ElementType::Panel));   // the fixture's section has none
        REQUIRE(state.scrollFraction.has_value() == (definition.type == ElementType::ScrollContainer));
        REQUIRE_FALSE(state.highlighted.has_value());     // nothing highlighted in the default state
    }

    // The five FR-004 elements and the section are all there.
    for (const std::string_view id : {kControlsTab, kAboutTab, kModePopup, kGainControl, kGainTooltip, kHeaderSection})
        static_cast<void>(stateOf(report, id));
    requireVisibilityFollowsTabs(session, document, report);

    ds7.requireClean();
}

// ------------------------------------------------------------------------------
// v0 FR-015: one invalid change rejects the whole request; a following valid request applies every change
// ------------------------------------------------------------------------------

TEST_CASE("KrateDemoFixture_SetStateAllOrNothing", "[krate-demo][fixture][state]") {
    FixtureDs7DeltaGuard ds7;
    FixtureSession session;
    session.openEditor();
    negotiate(session);
    requireStateEqualsViews(session);

    // A property that does not apply to the element's type.
    StateChangeRequest wrongProperty;
    wrongProperty.changes = {change(kModePopup, StateProperty::Open, true),
                             change(kGainControl, StateProperty::Open, true)};
    requireRejectedWhole(session, wrongProperty, 1, ErrorCode::InvalidActionArguments);

    // An identifier the schema does not declare, after a change that would switch the tab.
    StateChangeRequest unknownElement;
    unknownElement.changes = {change(kAboutTab, StateProperty::Selected, true),
                              change(kUnknownElement, StateProperty::Highlighted, true)};
    requireRejectedWhole(session, unknownElement, 1, ErrorCode::UnknownElement);

    // expanded is a property of a section, but the fixture's offers no expand (specs/krate-demo-phase17 FR-056).
    StateChangeRequest expandSection;
    expandSection.changes = {change(kModePopup, StateProperty::Open, true),
                             change(kHeaderSection, StateProperty::Expanded, true)};
    requireRejectedWhole(session, expandSection, 1, ErrorCode::UnsupportedAction);

    // Still the default: none of the valid changes above was applied.
    requireDefaults(session);

    // A valid request applies every change, in request order.
    StateChangeRequest valid;
    valid.changes = {change(kModePopup, StateProperty::Open, true),
                     change(kGainControl, StateProperty::Highlighted, true),
                     change(kGainTooltip, StateProperty::TooltipVisible, true)};
    const OperationRecord record = setStateCompleted(session, valid);
    REQUIRE(record.operation == OperationKind::SetPresentationState);
    REQUIRE(record.results.size() == valid.changes.size());
    for (std::size_t i = 0; i < valid.changes.size(); ++i) {
        INFO("change " << i << " on " << valid.changes[i].elementId);
        REQUIRE(record.results[i].elementId == valid.changes[i].elementId);
        REQUIRE(record.results[i].property == valid.changes[i].property);
        REQUIRE(record.results[i].outcome == ChangeOutcome::Applied);
        REQUIRE_FALSE(record.results[i].error.has_value());
    }

    const auto views = FixtureTestAccess::views(session.controller());
    REQUIRE(views.modePopupOpen);
    REQUIRE(isHighlightedInViews(session, kGainControl));
    REQUIRE(views.tooltipShown);

    const StateReport report = fullState(session);
    REQUIRE(stateOf(report, kModePopup).open == std::optional<bool>{true});
    REQUIRE(stateOf(report, kGainTooltip).tooltipVisible == std::optional<bool>{true});
    const ElementState& gain = stateOf(report, kGainControl);
    REQUIRE(gain.highlighted.has_value());
    REQUIRE(requireValue(gain.highlighted).style == kDefaultHighlightStyle);
    REQUIRE(requireValue(gain.highlighted).persistent);
    requireStateEqualsViews(session);

    ds7.requireClean();
}

// ------------------------------------------------------------------------------
// FR-037: reset returns every element to its FR-004 default and completes only when all of it is applied
// ------------------------------------------------------------------------------

namespace {

// Issues reset_presentation_state and drains until it is terminal. Whenever the operation reports completed (in its
// response or through get_operation_status), the views and the reported state already show every default.
void resetAndRequireDefaults(FixtureSession& session) {
    const auto response = session.reset();
    INFO("reset_presentation_state: " << errorText(response.error));
    REQUIRE(response.status != OperationStatus::Failed);
    REQUIRE(response.status != OperationStatus::Cancelled);
    REQUIRE(response.operationId >= 1u);

    bool completed = response.status == OperationStatus::Completed;
    if (completed)
        requireDefaults(session);
    for (int drains = 0; !completed && drains < kMaxDrains; ++drains) {
        session.drain();
        const auto status = session.status(response.operationId);
        INFO("get_operation_status: " << errorText(status.error));
        REQUIRE(status.result.has_value());
        REQUIRE(requireValue(status.result).operation == OperationKind::ResetPresentationState);
        INFO("status " << Presentation::toWireName(requireValue(status.result).status) << ", "
                       << errorText(requireValue(status.result).error));
        REQUIRE(requireValue(status.result).status != OperationStatus::Failed);
        REQUIRE(requireValue(status.result).status != OperationStatus::Cancelled);
        if (requireValue(status.result).status == OperationStatus::Completed) {
            completed = true;
            requireDefaults(session);
        }
    }
    REQUIRE(completed);
    requireStateEqualsViews(session);
}

} // namespace

TEST_CASE("KrateDemoFixture_ResetToDefaults", "[krate-demo][fixture][state]") {
    FixtureDs7DeltaGuard ds7;
    FixtureSession session;
    session.openEditor();
    negotiate(session);
    requireDefaults(session);
    requireStateEqualsViews(session);

    SECTION("popup, highlight and tooltip on the controls page") {
        performCompleted(session, action(kModePopup, ActionType::Open));
        requireStateEqualsViews(session);
        performCompleted(session, action(kGainControl, ActionType::Highlight));
        requireStateEqualsViews(session);
        performCompleted(session, action(kGainTooltip, ActionType::ShowTooltip));
        requireStateEqualsViews(session);

        const auto views = FixtureTestAccess::views(session.controller());
        REQUIRE(views.modePopupOpen);
        REQUIRE(isHighlightedInViews(session, kGainControl));
        REQUIRE(views.tooltipShown);

        resetAndRequireDefaults(session);
    }

    SECTION("the other tab selected and highlighted") {
        performCompleted(session, action(kAboutTab, ActionType::Select));
        requireStateEqualsViews(session);
        performCompleted(session, action(kAboutTab, ActionType::Highlight));
        requireStateEqualsViews(session);

        const auto views = FixtureTestAccess::views(session.controller());
        REQUIRE(views.selectedTab == kAboutTab);
        REQUIRE(isHighlightedInViews(session, kAboutTab));

        resetAndRequireDefaults(session);
    }

    ds7.requireClean();
}

// ------------------------------------------------------------------------------
// FR-036 then FR-035: one popup and one tooltip; a tab switch closes, clears and hides the hidden subtree
// ------------------------------------------------------------------------------

TEST_CASE("KrateDemoFixture_VisibilityAndTabSwitch", "[krate-demo][fixture][state]") {
    FixtureDs7DeltaGuard ds7;
    FixtureSession session;
    session.openEditor();
    negotiate(session);
    requireStateEqualsViews(session);

    FixtureController& controller = session.controller();
    REQUIRE(FixtureTestAccess::frameOverlayCount<FixtureOverlayPopup>(controller) == 0);
    const int popupOpensBefore = FixtureTestAccess::overlayPopupOpens();

    // FR-036, on the controls page: a second open and a second show_tooltip are no-op successes.
    performCompleted(session, action(kModePopup, ActionType::Open));
    requireStateEqualsViews(session);
    performCompleted(session, action(kModePopup, ActionType::Open));
    requireStateEqualsViews(session);
    performCompleted(session, action(kGainTooltip, ActionType::ShowTooltip));
    requireStateEqualsViews(session);
    performCompleted(session, action(kGainTooltip, ActionType::ShowTooltip));
    requireStateEqualsViews(session);

    REQUIRE(FixtureTestAccess::frameOverlayCount<FixtureOverlayPopup>(controller) == 1);
    REQUIRE(FixtureTestAccess::frameOverlayCount<FixtureTooltipView>(controller) == 1);
    REQUIRE(FixtureTestAccess::liveObjects(FixtureLiveKind::OverlayPopup) == 1);
    REQUIRE(FixtureTestAccess::liveObjects(FixtureLiveKind::TooltipView) == 1);
    REQUIRE(FixtureTestAccess::overlayPopupOpens() - popupOpensBefore == 1);
    {
        const auto views = FixtureTestAccess::views(controller);
        REQUIRE(views.modePopupOpen);
        REQUIRE(views.tooltipShown);
    }

    // A highlight in the subtree the switch will hide.
    performCompleted(session, action(kGainControl, ActionType::Highlight));
    requireStateEqualsViews(session);
    REQUIRE(FixtureTestAccess::frameOverlayCount<FixtureHighlightOverlay>(controller) == 1);

    // FR-035: selecting the about tab hides the controls page, closes the popup, clears the highlight, hides the
    // tooltip, and reports the hidden elements visible: false.
    performCompleted(session, action(kAboutTab, ActionType::Select));
    requireStateEqualsViews(session);

    const auto views = FixtureTestAccess::views(controller);
    REQUIRE(views.selectedTab == kAboutTab);
    REQUIRE_FALSE(views.controlsPageVisible);
    REQUIRE_FALSE(views.modePopupOpen);
    REQUIRE(views.highlighted.empty());
    REQUIRE_FALSE(views.tooltipShown);
    REQUIRE(FixtureTestAccess::frameOverlayCount<FixtureOverlayPopup>(controller) == 0);
    REQUIRE(FixtureTestAccess::frameOverlayCount<FixtureHighlightOverlay>(controller) == 0);

    const StateReport report = fullState(session);
    REQUIRE(report.state.selectedTab == std::string(kAboutTab));
    REQUIRE(stateOf(report, kAboutTab).selected == std::optional<bool>{true});
    REQUIRE(stateOf(report, kControlsTab).selected == std::optional<bool>{false});
    for (const std::string_view hidden : {kModePopup, kGainControl, kGainTooltip}) {
        INFO("hidden element " << hidden);
        const ElementState& state = stateOf(report, hidden);
        REQUIRE(state.visible == std::optional<bool>{false});
        REQUIRE(state.available == std::optional<bool>{false});
        REQUIRE_FALSE(state.highlighted.has_value());
    }
    REQUIRE(stateOf(report, kModePopup).open == std::optional<bool>{false});
    REQUIRE(stateOf(report, kGainTooltip).tooltipVisible == std::optional<bool>{false});
    requireVisibilityFollowsTabs(session, schema(session), report);

    ds7.requireClean();
}

// specs/krate-demo-phase17 FR-056: the section is on no page, so a tab switch hides nothing of it.
TEST_CASE("KrateDemoFixture_SectionHighlightSurvivesTabSwitch", "[krate-demo][fixture][state]") {
    constexpr std::string_view kSection = "main.header_section";
    FixtureDs7DeltaGuard ds7;
    FixtureSession session;
    session.openEditor();
    negotiate(session);

    performCompleted(session, action(kSection, ActionType::Highlight));
    REQUIRE(isHighlightedInViews(session, kSection));
    for (const std::string_view tab : {kAboutTab, kControlsTab}) {
        INFO("selected " << tab);
        performCompleted(session, action(tab, ActionType::Select));
        REQUIRE(isHighlightedInViews(session, kSection));
        requireStateEqualsViews(session);
    }

    ds7.requireClean();
}

} // namespace Krate::DemoFixture::Test
