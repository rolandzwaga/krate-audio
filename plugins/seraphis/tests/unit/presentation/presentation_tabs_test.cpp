// Page cases, SC-011 and SC-043 (1) (specs/krate-demo-phase13/plan.md section 7.2; FR-012, FR-029, FR-030, DS7).
//
// The expected events are computed from the live views (readViews of the oracle), never from the provider: the state
// before the selection, then one clean-up step at a time, then the state after it. Inside the tab change the elements
// come in schema order, and the events of one element in the contract's order (state, selection, visibility).

#include "presentation_oracle.h"
#include "presentation_session.h"

#include "presentation/presentation_contract.h"
#include "ui/drawer_container.h"
#include "ui/icon_segment_button.h"

#include "vstgui/lib/ccolor.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/crect.h"
#include "vstgui/lib/cview.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdlib>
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

using namespace SeraphisTest;

namespace {

using Presentation::ActionType;
using Presentation::ElementState;
using Presentation::EventType;
using Presentation::OperationId;
using Presentation::OperationStatus;
using Presentation::PresentationEvent;
using Presentation::PresentationState;
using ::Seraphis::UI::DrawerContainer;

constexpr int kNumPages = 7;

constexpr std::array<std::string_view, kNumPages> kPageIds{
    "page.cloud", "page.morph", "page.body", "page.atmos", "page.aether", "page.fx", "page.life_env"};

// One view directly inside each page container (editor.uidesc): its parent is the container.
constexpr std::array<std::string_view, kNumPages> kPageContent{
    "cloud.cloud_richness", "morph.morph_entropy", "body.body_resonance",        "atmos.atmos_level",
    "aether.aether_mix",    "fx.fx_saturation",    "life_env.life_spatial_depth"};

/// In the header, which no page change hides and no drawer covers: its highlight has to survive every departure.
constexpr std::string_view kStayingHighlight = "header.zoom";

/// A page that is left while a menu, a tooltip and a highlight show on it.
struct Departure {
    std::string_view name;
    int page;  // where it starts
    std::string_view menu;
    std::string_view tooltip;
    std::string_view highlight;
    int target;  // the page that is selected
};

/// The five pages that have a menu.
constexpr std::array<Departure, 5> kDepartures{{
    {.name = "Morph to Body",
     .page = 1,
     .menu = "morph.morph_travel_mode",
     .tooltip = "morph.morph_entropy.tooltip",
     .highlight = "morph.morph_state_a",
     .target = 2},
    {.name = "Body to Morph",
     .page = 2,
     .menu = "body.body_material",
     .tooltip = "body.body_resonance.tooltip",
     .highlight = "body.body_drive",
     .target = 1},
    {.name = "Atmos to Aether",
     .page = 3,
     .menu = "atmos.atmos_grain_envelope",
     .tooltip = "atmos.atmos_level.tooltip",
     .highlight = "atmos.atmos_blur",
     .target = 4},
    {.name = "FX to Life/Env",
     .page = 5,
     .menu = "fx.fx_delay_sync_note",
     .tooltip = "fx.fx_delay_mix.tooltip",
     .highlight = "fx.fx_saturation",
     .target = 6},
    {.name = "Life/Env to Cloud",
     .page = 6,
     .menu = "life_env.env_mode",
     .tooltip = "life_env.life_spatial_depth.tooltip",
     .highlight = "life_env.env_release",
     .target = 0},
}};

[[nodiscard]] std::string_view pageId(int page) { return kPageIds.at(static_cast<std::size_t>(page)); }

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
    lines.reserve(state.elements.size());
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

/// Reports the first difference only: a page change has many events.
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

[[nodiscard]] const DrawerContainer& drawerOf(PresentationSession& session) {
    const auto* drawer = dynamic_cast<const DrawerContainer*>(viewOf(session, "drawer"));
    REQUIRE(drawer != nullptr);
    return *drawer;
}

[[nodiscard]] const Krate::Plugins::IconSegmentButton& stripOf(PresentationSession& session) {
    const auto* strip =
        dynamic_cast<const Krate::Plugins::IconSegmentButton*>(viewOf(session, "drawer.tab_switch"));
    REQUIRE(strip != nullptr);
    return *strip;
}

/// The index of the one visible page container, found through a view directly inside each; -1 when not exactly one is
/// visible.
[[nodiscard]] int onlyVisiblePage(PresentationSession& session) {
    const VSTGUI::CView* const drawer = &drawerOf(session);
    int visible = -1;
    int count = 0;
    for (std::size_t i = 0; i < kPageContent.size(); ++i) {
        INFO("page of " << kPageContent[i]);
        const VSTGUI::CView* view = viewOf(session, kPageContent[i]);
        REQUIRE(view != nullptr);
        const VSTGUI::CView* page = view->getParentView();
        REQUIRE(page != nullptr);
        const bool insideDrawer = page->getParentView() == drawer;
        REQUIRE(insideDrawer);
        if (page->isVisible()) {
            visible = static_cast<int>(i);
            ++count;
        }
    }
    return count == 1 ? visible : -1;
}

/// The page containers, the strip's value, the drawer and the reported state all say `page`, and the drawer is where
/// `expanded` says.
void checkShows(PresentationSession& session, int page, bool expanded) {
    CAPTURE(page, expanded);
    CHECK(onlyVisiblePage(session) == page);
    CHECK(std::cmp_equal(stripOf(session).getSelectedSegment(), page));

    const DrawerContainer& drawer = drawerOf(session);
    CHECK(drawer.activeTab() == page);
    CHECK(drawer.isOpen() == expanded);
    const bool inPlace =
        drawer.getViewSize() == (expanded ? DrawerContainer::kOpenRect : DrawerContainer::kCollapsedRect);
    CHECK(inPlace);

    const Presentation::StateResponse response = session.state();
    PresentationState reported = valueOf(response.result).state;
    CHECK_FALSE(reported.selectedTab.has_value());  // DS2: the tabs are not at the top level
    CHECK(valueOf(stateOf(reported, "drawer").expanded) == expanded);
    for (std::size_t i = 0; i < kPageIds.size(); ++i) {
        CAPTURE(kPageIds[i]);
        const ElementState& tab = stateOf(reported, kPageIds[i]);
        CHECK(valueOf(tab.selected) == std::cmp_equal(i, page));
        CHECK(valueOf(tab.visible));
        // What a page holds is visible exactly when the page is selected, also while the drawer is collapsed (DS9).
        CHECK(valueOf(stateOf(reported, kPageContent[i]).visible) == std::cmp_equal(i, page));
    }
    checkSameLines(describe(reported), describe(readViews(session)));
}

// ---- A page that is left ----

/// Shows the departure's page in the open drawer with its menu fully drawn, its tooltip and its highlight, and a
/// highlight in the header.
void prepare(PresentationSession& session, const Departure& departure) {
    performAndSettle(session, "drawer", ActionType::Expand);
    performAndSettle(session, pageId(departure.page), ActionType::Select);
    performAndSettle(session, kStayingHighlight, ActionType::Highlight);
    performAndSettle(session, departure.highlight, ActionType::Highlight);
    performAndSettle(session, departure.tooltip, ActionType::ShowTooltip);
    performAndSettle(session, departure.menu, ActionType::Open);

    REQUIRE(session.frame()->getModalView() != nullptr);
    REQUIRE(tooltipView(session.frame()) != nullptr);
    REQUIRE(overlayRects(session.frame()).size() == 2);
}

void checkDeparture(PresentationSession& session, const Departure& departure, bool byHost) {
    prepare(session, departure);
    session.drain();
    static_cast<void>(session.takeEvents());  // those of the preparation

    const PresentationState before = readViews(session);

    std::optional<OperationId> operationId;
    if (byHost) {
        const Presentation::ActionResponse response = session.perform(pageId(departure.target), ActionType::Select);
        REQUIRE_FALSE(response.error.has_value());
        operationId = response.operationId;
    } else {
        userPressTab(session, departure.target);
    }
    session.drain();  // one drain is enough for either cause (FR-022)
    std::vector<PresentationEvent> events = decodeEvents(session.takeEvents());

    // Everything on the page that was left is gone; the highlight in the header stays.
    CHECK(session.frame()->getModalView() == nullptr);
    CHECK(tooltipView(session.frame()) == nullptr);
    CHECK(overlayCount(session.frame()) == 1);
    checkShows(session, departure.target, true);

    // FR-030: popup, tooltip, highlight, each described with the old page still selected, then the tab change.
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

    // The tab change by hand: exactly the selected page is named.
    std::vector<std::string> selectedPages;
    for (const PresentationEvent& event : events) {
        if (event.type == EventType::SelectedTabChanged) {
            selectedPages.push_back(event.elementId.value_or("no element"));
        }
    }
    CHECK(selectedPages == std::vector<std::string>{std::string(pageId(departure.target))});

    session.drain();
    CHECK(session.takeEvents().empty());  // nothing comes later
}

// ---- The strip as drawn ----

constexpr double kStripScale = 4.0;  // a stem of the strip's 9-unit letters is then over three pixels wide
constexpr int kColorTolerance = 8;   // of 255, SC-043

[[nodiscard]] bool isNear(const VSTGUI::CColor& color, const VSTGUI::CColor& wanted) {
    return std::abs(color.red - wanted.red) <= kColorTolerance &&
           std::abs(color.green - wanted.green) <= kColorTolerance &&
           std::abs(color.blue - wanted.blue) <= kColorTolerance;
}

/// The segments of the strip that hold its selection colour, the accent, in one offscreen render.
[[nodiscard]] std::vector<int> accentSegments(PresentationSession& session) {
    const VSTGUI::CColor accent = stripOf(session).getSelectedColor();
    REQUIRE_FALSE(isNear(stripOf(session).getUnselectedColor(), accent));
    const RenderedFrame rendered = renderFrame(session.frame(), kStripScale);

    std::vector<int> found;
    for (int page = 0; page < kNumPages; ++page) {
        INFO("segment " << page);
        const VSTGUI::CRect segment = expectedRect(session, pageId(page));
        // One unit inside the segment: the frame and the dividers are not its own.
        const int left = static_cast<int>(std::ceil((segment.left + 1.0) * rendered.scale));
        const int right = static_cast<int>(std::floor((segment.right - 1.0) * rendered.scale));
        const int top = static_cast<int>(std::ceil((segment.top + 1.0) * rendered.scale));
        const int bottom = static_cast<int>(std::floor((segment.bottom - 1.0) * rendered.scale));
        REQUIRE((left >= 0 && left < right && right <= rendered.width));
        REQUIRE((top >= 0 && top < bottom && bottom <= rendered.height));
        REQUIRE(rendered.pixels.size() ==
                static_cast<std::size_t>(rendered.width) * static_cast<std::size_t>(rendered.height));

        bool holdsAccent = false;
        for (int y = top; y < bottom && !holdsAccent; ++y) {
            // Read directly: pixelAt makes an assertion per pixel.
            const std::size_t row = static_cast<std::size_t>(y) * static_cast<std::size_t>(rendered.width);
            const std::span<const VSTGUI::CColor> pixels = std::span(rendered.pixels)
                .subspan(row + static_cast<std::size_t>(left), static_cast<std::size_t>(right - left));
            holdsAccent = std::ranges::any_of(
                pixels, [&accent](const VSTGUI::CColor& pixel) { return isNear(pixel, accent); });
        }
        if (holdsAccent) {
            found.push_back(page);
        }
    }
    return found;
}

}  // namespace

TEST_CASE("Seraphis_PresentationTabSelection", "[seraphis][presentation]") {
    PresentationSession session;
    REQUIRE(session.frame() != nullptr);
    const Presentation::NegotiateResponse negotiated = session.negotiate();  // events need an agreed version
    REQUIRE(negotiated.result.has_value());

    for (const bool expanded : {false, true}) {
        DYNAMIC_SECTION("the 42 page changes, drawer " << (expanded ? "open" : "collapsed")) {
            performAndSettle(session, "drawer", expanded ? ActionType::Expand : ActionType::Collapse);
            checkShows(session, 0, expanded);
            int changes = 0;
            for (int from = 0; from < kNumPages; ++from) {
                for (int to = 0; to < kNumPages; ++to) {
                    if (from == to) {
                        continue;
                    }
                    CAPTURE(from, to);
                    performAndSettle(session, pageId(from), ActionType::Select);
                    REQUIRE(onlyVisiblePage(session) == from);
                    const VSTGUI::CRect drawerBefore = drawerOf(session).getViewSize();
                    performAndSettle(session, pageId(to), ActionType::Select);
                    const bool drawerStayed = drawerOf(session).getViewSize() == drawerBefore;
                    CHECK(drawerStayed);  // DS7
                    checkShows(session, to, expanded);
                    ++changes;
                }
            }
            CHECK(changes == 42);
        }
    }

    for (const Departure& departure : kDepartures) {
        for (const bool byHost : {true, false}) {
            DYNAMIC_SECTION(departure.name << (byHost ? ", by the host" : ", by the user")) {
                checkDeparture(session, departure, byHost);
            }
        }
    }

    SECTION("the strip draws the new segment and not the old one") {  // SC-043 (1)
        REQUIRE(accentSegments(session) == std::vector<int>{0});
        for (const int target : {1, 2, 3, 4, 5, 6, 0}) {
            CAPTURE(target);
            performAndSettle(session, pageId(target), ActionType::Select);
            CHECK(accentSegments(session) == std::vector<int>{target});
        }
    }

    CHECK(session.edits().empty());  // no selection sets a parameter
}

}}  // namespace KRATE_UNITY_ID

#endif  // KRATE_PRESENTATION_API
