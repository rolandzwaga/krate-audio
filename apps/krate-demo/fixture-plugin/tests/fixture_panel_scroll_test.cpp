// Krate Demo fixture tests: the panel and the scroll container (specs/krate-demo-phase12 tasks.md T016; plan §3.15,
// §7.2; SC-024, FR-060). Each case reads the views (FixtureViewState) and the reported state (get_presentation_state)
// and requires that both agree. The rules are the contract's (specs/krate-demo/contracts/presentation-api.md "Element
// types", "The reset", "No-op success", "Emission rules"). Every operation runs on the test thread, which is the
// session's UI thread; the session drains explicitly. EXPECTED RED until T033.

#include "fixture_test_optional.h"
#include "fixture_test_support.h"

#include <catch2/catch_approx.hpp>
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
using Presentation::ElementState;
using Presentation::ErrorCode;
using Presentation::EventType;
using Presentation::OperationId;
using Presentation::OperationStatus;
using Presentation::PresentationError;
using Presentation::PresentationEvent;
using Presentation::StateChange;
using Presentation::StateChangeRequest;
using Presentation::StateProperty;
using Presentation::StateReport;

constexpr std::string_view kControlsTab = "main.controls_tab";
constexpr std::string_view kAboutTab = "main.about_tab";
constexpr std::string_view kTonePanel = "controls.tone_panel";
constexpr std::string_view kScrollArea = "about.scroll_area";
constexpr std::string_view kNotesRegion = "about.notes_region";
// The view's position and the reported one are the same number sent through the codec.
constexpr double kFractionTolerance = 1e-6;

std::string errorText(const std::optional<PresentationError>& error) {
    if (!error)
        return "(no error)";
    std::string text(Presentation::toWireName(error->code));
    text += ": ";
    text += error->message;
    return text;
}

void negotiate(FixtureSession& session) {
    const auto response = session.negotiate();
    INFO("negotiate: " << errorText(response.error));
    REQUIRE(response.result.has_value());
}

// Drains until the operation is terminal and requires that it completed.
void requireCompleted(FixtureSession& session, OperationId operationId, OperationStatus initialStatus,
                      const std::optional<PresentationError>& initialError) {
    INFO("initial status " << Presentation::toWireName(initialStatus) << ", " << errorText(initialError));
    REQUIRE(initialStatus != OperationStatus::Failed);
    const auto record = session.waitTerminal(operationId);
    INFO("terminal status " << Presentation::toWireName(record.status) << ", " << errorText(record.error));
    REQUIRE(record.status == OperationStatus::Completed);
}

OperationId performCompleted(FixtureSession& session, std::string_view elementId, ActionType type) {
    INFO("perform_presentation_action " << Presentation::toWireName(type) << " on " << elementId);
    ActionRequest request;
    request.elementId = std::string(elementId);
    request.action = type;
    const auto response = session.perform(request);
    requireCompleted(session, response.operationId, response.status, response.error);
    return response.operationId;
}

void resetCompleted(FixtureSession& session) {
    INFO("reset_presentation_state");
    const auto response = session.reset();
    requireCompleted(session, response.operationId, response.status, response.error);
}

StateChangeRequest panelChange(StateProperty property, bool value) {
    StateChangeRequest request;
    request.changes = {StateChange{.elementId = std::string(kTonePanel), .property = property, .value = value}};
    return request;
}

ElementState reportedState(FixtureSession& session, std::string_view elementId) {
    const auto response = session.state();
    INFO("get_presentation_state of " << elementId << ": " << errorText(response.error));
    REQUIRE(response.result.has_value());
    const StateReport& report = requireValue(response.result);
    const auto& elements = report.state.elements;
    const auto it = std::find_if(elements.begin(), elements.end(),
                                 [elementId](const auto& entry) { return entry.elementId == elementId; });
    REQUIRE(it != elements.end());
    return it->state;
}

// The panel in the views and in the reported state. Call it while the controls page is shown: the region is on it.
void requirePanel(FixtureSession& session, bool expanded) {
    INFO("panel expected " << (expanded ? "expanded" : "collapsed"));
    const FixtureViewState views = FixtureTestAccess::views(session.controller());
    REQUIRE(views.controlsPageVisible);
    REQUIRE(views.panelExpanded == expanded);
    REQUIRE(views.panelRegionVisible == expanded);
    REQUIRE(reportedState(session, kTonePanel).expanded == std::optional<bool>{expanded});
}

// The vertical scroll position, the same in the views and in the reported state of the container.
double agreedScrollPosition(FixtureSession& session) {
    const ElementState area = reportedState(session, kScrollArea);
    REQUIRE(area.scrollFraction.has_value());
    const double reported = requireValue(area.scrollFraction).vertical;
    const double shown = FixtureTestAccess::views(session.controller()).scrollVertical;
    REQUIRE(reported == Catch::Approx(shown).margin(kFractionTolerance));
    return reported;
}

bool regionInView(FixtureSession& session) {
    const FixtureViewState views = FixtureTestAccess::views(session.controller());
    REQUIRE(views.selectedTab == kAboutTab);   // the region is on the about page
    return views.regionInView;
}

std::vector<PresentationEvent> decodedEvents(FixtureSession& session) {
    std::vector<PresentationEvent> events;
    for (const auto& record : session.receiver().records()) {
        INFO("event document: " << record.document);
        events.push_back(requireValue(record.event));
    }
    return events;
}

// Scrolls to the region and returns the state events of the container that the operation caused. The operation's
// terminal event is there exactly once, and no state event follows it.
std::vector<PresentationEvent> scrollToRegion(FixtureSession& session) {
    session.receiver().clear();
    const OperationId operationId = performCompleted(session, kNotesRegion, ActionType::ScrollTo);
    std::vector<PresentationEvent> scrollEvents;
    std::size_t terminalEvents = 0;
    for (const PresentationEvent& event : decodedEvents(session)) {
        if (event.operationId != std::optional<OperationId>{operationId})
            continue;
        if (event.type == EventType::ActionCompleted) {
            ++terminalEvents;
        } else if (event.type == EventType::PresentationStateChanged && event.elementId == std::string(kScrollArea)) {
            REQUIRE(terminalEvents == 0u);
            scrollEvents.push_back(event);
        }
    }
    REQUIRE(terminalEvents == 1u);
    return scrollEvents;
}

} // namespace

TEST_CASE("KrateDemoFixture_PanelExpandCollapse", "[krate-demo][fixture][panel]") {
    FixtureDs7DeltaGuard ds7;
    FixtureSession session;
    session.openEditor();
    negotiate(session);
    requirePanel(session, false);

    SECTION("by action") {
        performCompleted(session, kTonePanel, ActionType::Expand);
        requirePanel(session, true);
        performCompleted(session, kTonePanel, ActionType::Collapse);
        requirePanel(session, false);
    }

    SECTION("by the state property expanded") {
        const auto expand = session.setState(panelChange(StateProperty::Expanded, true));
        requireCompleted(session, expand.operationId, expand.status, expand.error);
        requirePanel(session, true);
        const auto collapse = session.setState(panelChange(StateProperty::Expanded, false));
        requireCompleted(session, collapse.operationId, collapse.status, collapse.error);
        requirePanel(session, false);
    }

    ds7.requireClean();
}

// presentation-api.md: a panel's state carries only expanded, the state property open applies to popups only, and a
// property that does not apply to the element's type is invalid_action_arguments.
TEST_CASE("KrateDemoFixture_PanelRefusesOpen", "[krate-demo][fixture][panel]") {
    FixtureDs7DeltaGuard ds7;
    FixtureSession session;
    session.openEditor();
    negotiate(session);

    // Each value is refused while it would change the panel, if open were taken as a synonym of expanded.
    const auto requireOpenRefused = [&session](bool value) {
        INFO("set_presentation_state open = " << value);
        const auto response = session.setState(panelChange(StateProperty::Open, value));
        INFO("answer: " << errorText(response.error));
        REQUIRE(response.status == OperationStatus::Failed);
        REQUIRE(requireValue(response.error).code == ErrorCode::InvalidActionArguments);
        REQUIRE(response.results.size() == 1u);
        REQUIRE(response.results[0].outcome == ChangeOutcome::Failed);
        REQUIRE(requireValue(response.results[0].error).code == ErrorCode::InvalidActionArguments);
        session.drain();   // nothing was queued: the panel stays as it was
        requirePanel(session, !value);
        REQUIRE_FALSE(reportedState(session, kTonePanel).open.has_value());
    };

    requireOpenRefused(true);
    performCompleted(session, kTonePanel, ActionType::Expand);
    requireOpenRefused(false);

    ds7.requireClean();
}

TEST_CASE("KrateDemoFixture_ScrollToRegion", "[krate-demo][fixture][panel]") {
    FixtureDs7DeltaGuard ds7;
    FixtureSession session;
    session.openEditor();
    negotiate(session);

    performCompleted(session, kAboutTab, ActionType::Select);
    REQUIRE_FALSE(regionInView(session));
    REQUIRE(agreedScrollPosition(session) == Catch::Approx(0.0).margin(kFractionTolerance));

    const std::vector<PresentationEvent> scrollEvents = scrollToRegion(session);
    REQUIRE(regionInView(session));
    const double scrolled = agreedScrollPosition(session);
    REQUIRE(scrolled > kFractionTolerance);

    // One applied change, one state event, and it carries the position the state now reports.
    REQUIRE(scrollEvents.size() == 1u);
    const ElementState& eventState = requireValue(scrollEvents[0].state);
    REQUIRE(requireValue(eventState.scrollFraction).vertical == Catch::Approx(scrolled).margin(kFractionTolerance));

    // Already in view: a no-op success, without a state event.
    REQUIRE(scrollToRegion(session).empty());
    REQUIRE(regionInView(session));
    REQUIRE(agreedScrollPosition(session) == Catch::Approx(scrolled).margin(kFractionTolerance));

    ds7.requireClean();
}

TEST_CASE("KrateDemoFixture_ResetRestoresPanelAndScroll", "[krate-demo][fixture][panel]") {
    FixtureDs7DeltaGuard ds7;
    FixtureSession session;
    session.openEditor();
    negotiate(session);

    // The panel is on the hidden page when the reset comes: the reset applies to every element, visible or not.
    performCompleted(session, kTonePanel, ActionType::Expand);
    requirePanel(session, true);
    performCompleted(session, kAboutTab, ActionType::Select);
    performCompleted(session, kNotesRegion, ActionType::ScrollTo);
    REQUIRE(regionInView(session));
    REQUIRE(agreedScrollPosition(session) > kFractionTolerance);
    REQUIRE(reportedState(session, kTonePanel).expanded == std::optional<bool>{true});

    resetCompleted(session);
    REQUIRE(FixtureTestAccess::views(session.controller()).selectedTab == kControlsTab);
    requirePanel(session, false);
    REQUIRE(agreedScrollPosition(session) == Catch::Approx(0.0).margin(kFractionTolerance));

    // Back on the about page the region is out of view again.
    performCompleted(session, kAboutTab, ActionType::Select);
    REQUIRE_FALSE(regionInView(session));
    REQUIRE(agreedScrollPosition(session) == Catch::Approx(0.0).margin(kFractionTolerance));

    ds7.requireClean();
}

} // namespace Krate::DemoFixture::Test
