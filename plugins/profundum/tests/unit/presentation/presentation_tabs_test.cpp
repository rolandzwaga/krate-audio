// Krate Demo Phase 11: page and tab selection of the Presentation API (SC-006; FR-020, FR-023, FR-024).
//
// The expected events are computed from the live views (readViews of the oracle), never from the provider: the state
// before the selection, then one clean-up step at a time, then the state after it. Inside the tab change the elements
// come in schema order, and the events of one element in the order of the Phase 3 reference (state, selection,
// visibility).

#include "presentation_oracle.h"
#include "presentation_session.h"

#include "presentation/presentation_contract.h"

#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/csegmentbutton.h"
#include "vstgui/lib/cview.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#if KRATE_PRESENTATION_API

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace ProfundumPluginTest;

namespace {

using Presentation::ActionType;
using Presentation::ElementState;
using Presentation::EventType;
using Presentation::OperationId;
using Presentation::OperationStatus;
using Presentation::PresentationEvent;
using Presentation::PresentationState;

constexpr std::array<std::string_view, 2> kPageIds{"page.main", "page.advanced"};
constexpr std::array<std::string_view, 3> kTabIds{"page.sections", "page.modulation", "page.settings"};

// One view directly inside each page and tab container (editor.uidesc): its parent is the container.
constexpr std::array<std::string_view, 2> kPageContent{"section.the_mass", "advanced.tab_switch"};
constexpr std::array<std::string_view, 3> kTabContent{"section.core_spectrum", "motion.motion_target",
                                                      "settings.update_check"};

/// In the header, which no selection hides: its highlight has to survive every departure.
constexpr std::string_view kStayingHighlight = "header.zoom";

/// A page or tab that is left while a menu, a tooltip and a highlight show on it.
struct Departure {
    std::string_view name;
    int page;  // where it starts
    int tab;
    std::string_view menu;
    std::string_view tooltip;
    std::string_view highlight;
    std::string_view target;  // the tab that is selected
    int pageAfter;
    int tabAfter;
};

constexpr std::array<Departure, 4> kDepartures{{
    {.name = "SECTIONS to MODULATION",
     .page = 1,
     .tab = 0,
     .menu = "shape_character.character_type",
     .tooltip = "core_spectrum.core_depth.tooltip",
     .highlight = "section.mass",
     .target = "page.modulation",
     .pageAfter = 1,
     .tabAfter = 1},
    {.name = "MODULATION to SETTINGS",
     .page = 1,
     .tab = 1,
     .menu = "motion.motion_target",
     .tooltip = "motion.motion_cycle_shape.tooltip",
     .highlight = "morph_modulation.morph_mod_source",
     .target = "page.settings",
     .pageAfter = 1,
     .tabAfter = 2},
    {.name = "MAIN to ADVANCED",
     .page = 0,
     .tab = 0,
     .menu = "the_anchor.anchor_waveform",
     .tooltip = "the_mass.core_depth.tooltip",
     .highlight = "the_mass.harmonic_display",
     .target = "page.advanced",
     .pageAfter = 1,
     .tabAfter = 0},
    {.name = "ADVANCED to MAIN",
     .page = 1,
     .tab = 0,
     .menu = "sub_anchor.anchor_waveform",
     .tooltip = "stereo_output.spread_curve.tooltip",
     .highlight = "section.core_spectrum",
     .target = "page.main",
     .pageAfter = 0,
     .tabAfter = 0},
}};

/// The value of an optional that has to hold one. clang-tidy cannot see that a failed REQUIRE ends the case, hence the
/// second check, which never fires.
template <class T>
[[nodiscard]] const T& valueOf(const std::optional<T>& value) {
    REQUIRE(value.has_value());
    if (!value.has_value()) {
        throw std::logic_error("valueOf: REQUIRE did not end the case");
    }
    return *value;
}
template <class T>
void valueOf(const std::optional<T>&& value) = delete;  // the reference would dangle

// ---- States and events as text, so that a list compares and prints by itself ----

[[nodiscard]] std::string describe(const ElementState& state) {
    std::string text;
    const auto flag = [&text](std::string_view name, const std::optional<bool>& value) {
        if (value.has_value()) {
            text += ' ';
            text += name;
            text += *value ? "=1" : "=0";
        }
    };
    flag("selected", state.selected);
    flag("open", state.open);
    flag("expanded", state.expanded);
    flag("visible", state.visible);
    flag("available", state.available);
    flag("tooltipVisible", state.tooltipVisible);
    if (state.highlighted.has_value()) {
        text += " highlighted=";
        text += state.highlighted->style;
        text += state.highlighted->persistent ? "/persistent" : "/timed";
    }
    if (state.scrollFraction.has_value()) {
        text += " scrollFraction";
    }
    return text;
}

[[nodiscard]] std::vector<std::string> describe(const PresentationState& state) {
    std::vector<std::string> lines;
    lines.reserve(state.elements.size() + 1);
    lines.push_back("selectedTab " + state.selectedTab.value_or("none"));
    for (const Presentation::ElementStateEntry& entry : state.elements) {
        lines.push_back(entry.elementId + describe(entry.state));
    }
    return lines;
}

[[nodiscard]] std::string stateEventLine(EventType type, const std::string& elementId, const ElementState& state,
                                         const std::optional<OperationId>& operationId) {
    std::string line(Presentation::toWireName(type));
    line += ' ';
    line += elementId;
    line += describe(state);
    line += operationId.has_value() ? " operation " + std::to_string(*operationId) : std::string(" no operation");
    return line;
}

[[nodiscard]] std::vector<std::string> describe(std::span<const PresentationEvent> events) {
    std::vector<std::string> lines;
    lines.reserve(events.size());
    for (const PresentationEvent& event : events) {
        lines.push_back(stateEventLine(event.type, event.elementId.value_or("no element"),
                                       event.state.value_or(ElementState{}), event.operationId));
    }
    return lines;
}

/// Reports the first difference only: a tab change has several hundred events.
void checkSameLines(const std::vector<std::string>& actual, const std::vector<std::string>& expected) {
    const auto [got, wanted] = std::ranges::mismatch(actual, expected);
    const bool same = got == actual.end() && wanted == expected.end();
    INFO("lines: " << actual.size() << ", expected " << expected.size());
    INFO("first difference at line " << (got - actual.begin()));
    INFO("  got:      " << (got == actual.end() ? std::string("nothing") : *got));
    INFO("  expected: " << (wanted == expected.end() ? std::string("nothing") : *wanted));
    CHECK(same);
}

[[nodiscard]] ElementState& stateOf(PresentationState& state, std::string_view elementId) {
    const auto found = std::ranges::find(state.elements, elementId, &Presentation::ElementStateEntry::elementId);
    INFO("element " << elementId);
    REQUIRE(found != state.elements.end());
    return found->state;
}

/// The state events of one step, by the contract's emission rules 1 and 2.
void appendChanges(std::vector<std::string>& lines, const PresentationState& before, const PresentationState& after,
                   const std::optional<OperationId>& operationId) {
    REQUIRE(before.elements.size() == after.elements.size());
    for (std::size_t i = 0; i < after.elements.size(); ++i) {
        const std::string& id = after.elements[i].elementId;
        const ElementState& was = before.elements[i].state;
        const ElementState& is = after.elements[i].state;
        if (describe(was) == describe(is)) {
            continue;
        }
        lines.push_back(stateEventLine(EventType::PresentationStateChanged, id, is, operationId));
        if (is.selected.value_or(false) && !was.selected.value_or(false)) {
            lines.push_back(stateEventLine(EventType::SelectedTabChanged, id, is, operationId));
        }
        if (is.visible != was.visible || is.available != was.available) {
            lines.push_back(stateEventLine(EventType::ElementVisibilityChanged, id, is, operationId));
        }
    }
}

// ---- The editor ----

/// Performs an action and drains until its operation has completed.
void performAndSettle(PresentationSession& session, std::string_view elementId, ActionType action) {
    INFO("perform " << Presentation::toWireName(action) << " on " << elementId);
    const Presentation::ActionResponse response = session.perform(elementId, action);
    REQUIRE_FALSE(response.error.has_value());
    const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(10);  // stops a hang, not a bar
    OperationStatus status = response.status;
    while ((status == OperationStatus::Accepted || status == OperationStatus::Pending) &&
           std::chrono::steady_clock::now() < limit) {
        session.drain();
        const Presentation::OperationStatusResponse record = session.operation(response.operationId);
        status = valueOf(record.result).status;
    }
    REQUIRE(status == OperationStatus::Completed);
}

/// The index of the one visible container, found through a view directly inside each; -1 when not exactly one is
/// visible.
[[nodiscard]] int onlyVisibleContainer(PresentationSession& session, std::span<const std::string_view> content) {
    int visible = -1;
    int count = 0;
    for (std::size_t i = 0; i < content.size(); ++i) {
        INFO("container of " << content[i]);
        const VSTGUI::CView* view = viewOf(session, content[i]);
        REQUIRE(view != nullptr);
        const VSTGUI::CView* container = view->getParentView();
        REQUIRE(container != nullptr);
        if (container->isVisible()) {
            visible = static_cast<int>(i);
            ++count;
        }
    }
    return count == 1 ? visible : -1;
}

[[nodiscard]] int selectedSegment(PresentationSession& session, std::string_view stripId) {
    INFO("strip " << stripId);
    const auto* strip = dynamic_cast<VSTGUI::CSegmentButton*>(viewOf(session, stripId));
    REQUIRE(strip != nullptr);
    return static_cast<int>(strip->getSelectedSegment());
}

/// The segments the strip draws as selected. VSTGUI keeps them apart from the value, which getSelectedSegment reads.
[[nodiscard]] std::vector<int> drawnSegments(PresentationSession& session, std::string_view stripId) {
    INFO("strip " << stripId);
    const auto* strip = dynamic_cast<VSTGUI::CSegmentButton*>(viewOf(session, stripId));
    REQUIRE(strip != nullptr);
    std::vector<int> drawn;
    for (std::size_t i = 0; i < strip->getSegments().size(); ++i) {
        if (strip->isSegmentSelected(static_cast<std::uint32_t>(i))) {
            drawn.push_back(static_cast<int>(i));
        }
    }
    return drawn;
}

/// The containers, the strips, the controller and the reported state all say `page` and `tab`.
void checkShows(PresentationSession& session, int page, int tab) {
    CAPTURE(page, tab);
    CHECK(onlyVisibleContainer(session, kPageContent) == page);
    CHECK(onlyVisibleContainer(session, kTabContent) == tab);
    CHECK(selectedSegment(session, "header.page_switch") == page);
    CHECK(selectedSegment(session, "advanced.tab_switch") == tab);
    CHECK(drawnSegments(session, "header.page_switch") == std::vector<int>{page});
    CHECK(drawnSegments(session, "advanced.tab_switch") == std::vector<int>{tab});
    CHECK(session.controller().activePage() == page);
    CHECK(session.controller().activeTab() == tab);

    const Presentation::StateResponse response = session.state();
    PresentationState reported = valueOf(response.result).state;
    CHECK(reported.selectedTab.value_or("none") == kPageIds.at(static_cast<std::size_t>(page)));
    for (std::size_t i = 0; i < kPageIds.size(); ++i) {
        CAPTURE(kPageIds[i]);
        const ElementState& state = stateOf(reported, kPageIds[i]);
        CHECK(valueOf(state.selected) == std::cmp_equal(i, page));
        CHECK(valueOf(state.visible));
    }
    for (std::size_t i = 0; i < kTabIds.size(); ++i) {
        CAPTURE(kTabIds[i]);
        const ElementState& state = stateOf(reported, kTabIds[i]);
        CHECK(valueOf(state.selected) == std::cmp_equal(i, tab));  // kept while MAIN shows
        CHECK(valueOf(state.visible) == (page == 1));
    }

    // What each page and tab holds is visible exactly when both it and its page are selected (FR-020).
    CHECK(valueOf(stateOf(reported, "section.header").visible));
    CHECK(valueOf(stateOf(reported, "section.the_mass").visible) == (page == 0));
    CHECK(valueOf(stateOf(reported, "section.core_spectrum").visible) == (page == 1 && tab == 0));
    CHECK(valueOf(stateOf(reported, "section.motion").visible) == (page == 1 && tab == 1));
    CHECK(valueOf(stateOf(reported, "settings.update_check").visible) == (page == 1 && tab == 2));

    checkSameLines(describe(reported), describe(readViews(session)));
}

/// Shows the departure's page with its menu fully drawn, its tooltip and its highlight, and a highlight in the header.
void prepare(PresentationSession& session, const Departure& departure) {
    performAndSettle(session, kPageIds.at(static_cast<std::size_t>(departure.page)), ActionType::Select);
    performAndSettle(session, kTabIds.at(static_cast<std::size_t>(departure.tab)), ActionType::Select);
    performAndSettle(session, kStayingHighlight, ActionType::Highlight);
    performAndSettle(session, departure.highlight, ActionType::Highlight);
    performAndSettle(session, departure.tooltip, ActionType::ShowTooltip);
    performAndSettle(session, departure.menu, ActionType::Open);

    REQUIRE(session.frame()->getModalView() != nullptr);
    REQUIRE(tooltipView(session.frame()) != nullptr);
    REQUIRE(overlayRects(session.frame()).size() == 2);
}

/// The strip click that leaves the departure's page.
void userLeaves(PresentationSession& session, const Departure& departure) {
    if (departure.pageAfter != departure.page) {
        userSelectPage(session, departure.pageAfter);
    } else {
        userSelectTab(session, departure.tabAfter);
    }
}

void checkDeparture(PresentationSession& session, const Departure& departure, bool byHost) {
    prepare(session, departure);
    session.drain();
    static_cast<void>(session.takeEvents());  // those of the preparation

    const PresentationState before = readViews(session);

    std::optional<OperationId> operationId;
    if (byHost) {
        const Presentation::ActionResponse response = session.perform(departure.target, ActionType::Select);
        REQUIRE_FALSE(response.error.has_value());
        operationId = response.operationId;
    } else {
        userLeaves(session, departure);
    }
    session.drain();  // one drain is enough for either cause (FR-021)
    std::vector<PresentationEvent> events = session.takeEvents();

    // Everything on the page that was left is gone; the highlight in the header stays.
    CHECK(session.frame()->getModalView() == nullptr);
    CHECK(tooltipView(session.frame()) == nullptr);
    CHECK(overlayCount(session.frame()) == 1);
    checkShows(session, departure.pageAfter, departure.tabAfter);

    // FR-024: popup, tooltip, highlight, each described with the old page still selected (PD5), then the tab change.
    std::vector<std::string> expected;
    PresentationState closed = before;
    ElementState& menu = stateOf(closed, departure.menu);
    REQUIRE(menu.open.value_or(false));
    menu.open = false;
    appendChanges(expected, before, closed, operationId);

    PresentationState hidden = closed;
    ElementState& tooltip = stateOf(hidden, departure.tooltip);
    REQUIRE(tooltip.tooltipVisible.value_or(false));
    tooltip.tooltipVisible = false;
    appendChanges(expected, closed, hidden, operationId);

    PresentationState cleared = hidden;
    ElementState& highlight = stateOf(cleared, departure.highlight);
    REQUIRE(highlight.highlighted.has_value());
    highlight.highlighted.reset();
    appendChanges(expected, hidden, cleared, operationId);
    REQUIRE(expected.size() == 3);

    PresentationState after = readViews(session);
    REQUIRE(stateOf(after, kStayingHighlight).highlighted.has_value());
    appendChanges(expected, cleared, after, operationId);

    REQUIRE_FALSE(events.empty());
    for (std::size_t i = 1; i < events.size(); ++i) {
        CAPTURE(i);
        REQUIRE(events[i].sequence == events[i - 1].sequence + 1);
    }

    if (byHost) {  // the one terminal event is the last
        const PresentationEvent& terminal = events.back();
        CHECK(terminal.type == EventType::ActionCompleted);
        CHECK(terminal.operationId == operationId);
        CHECK(terminal.status == OperationStatus::Completed);
        CHECK_FALSE(terminal.error.has_value());
        events.pop_back();
    }
    checkSameLines(describe(events), expected);

    // The tab change by hand: exactly the selected tab is named.
    std::vector<std::string> selectedTabs;
    for (const PresentationEvent& event : events) {
        if (event.type == EventType::SelectedTabChanged) {
            selectedTabs.push_back(event.elementId.value_or("no element"));
        }
    }
    CHECK(selectedTabs == std::vector<std::string>{std::string(departure.target)});

    session.drain();
    CHECK(session.takeEvents().empty());  // nothing comes later
}

}  // namespace

TEST_CASE("Profundum_PresentationTabSelection", "[profundum][presentation]") {
    PresentationSession session;
    REQUIRE(session.frame() != nullptr);
    const Presentation::NegotiateResponse negotiated = session.negotiate();  // events need an agreed version
    REQUIRE(negotiated.result.has_value());

    SECTION("the six page and tab combinations") {
        checkShows(session, 0, 0);
        for (const int page : {0, 1}) {
            performAndSettle(session, kPageIds.at(static_cast<std::size_t>(page)), ActionType::Select);
            // SECTIONS last, so that each tab is really selected on both pages, also while MAIN shows (FR-020).
            for (const int tab : {1, 2, 0}) {
                performAndSettle(session, kTabIds.at(static_cast<std::size_t>(tab)), ActionType::Select);
                checkShows(session, page, tab);
            }
        }
    }

    for (const Departure& departure : kDepartures) {
        for (const bool byHost : {true, false}) {
            DYNAMIC_SECTION(departure.name << (byHost ? ", by the host" : ", by the user")) {
                checkDeparture(session, departure, byHost);
            }
        }
    }

    CHECK(session.edits().empty());  // FR-023: no selection sets a parameter
}

}} // namespace KRATE_UNITY_ID

#endif  // KRATE_PRESENTATION_API
