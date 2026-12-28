// Highlight cases, SC-012 to SC-015 (specs/krate-demo-phase13/plan.md section 7.2).
//
// Expected rectangles come from the live views (presentation_oracle.h), every change goes through the real transport.
// Pixels are compared with the tolerances of Phase 11 SC-033, never with a digest.

#include "presentation_oracle.h"
#include "presentation_session.h"

#include "presentation/helper/presentation_overlays.h"
#include "presentation/presentation_contract.h"
#include "ui/drawer_container.h"
#include "ui/editor_zoom.h"  // frameDesignRect

#include "vstgui/lib/ccolor.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/cgraphicstransform.h"
#include "vstgui/lib/cpoint.h"
#include "vstgui/lib/crect.h"
#include "vstgui/lib/cview.h"
#include "vstgui/lib/cviewcontainer.h"
#include "vstgui/uidescription/uidescription.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <iterator>
#include <map>
#include <optional>
#include <set>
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

using Presentation::ActionType;
using Presentation::ElementType;
using Presentation::EventType;
using Presentation::OperationStatus;

constexpr std::size_t kMaxHighlights = 8;  // FR-009
constexpr std::string_view kDrawer = "drawer";

/// The value of an optional that must hold one. clang-tidy cannot see that a failed REQUIRE ends the case.
template <class T>
[[nodiscard]] const T& requireValue(const std::optional<T>& value) {
    REQUIRE(value.has_value());
    if (!value.has_value()) {
        throw std::logic_error("requireValue: REQUIRE did not end the case");
    }
    return *value;
}
template <class T>
void requireValue(const std::optional<T>&& value) = delete;  // the reference would dangle

// ==============================================================================
// Requests and what they caused
// ==============================================================================

struct Outcome {
    Presentation::OperationRecord record;
    std::vector<Presentation::PresentationEvent> events;  // everything received up to the end of the drain
};

[[nodiscard]] Presentation::OperationRecord recordOf(PresentationSession& session, Presentation::OperationId id) {
    const Presentation::OperationStatusResponse status = session.operation(id);
    return requireValue(status.result);
}

/// Runs one tick and reads the operation's record and the events.
[[nodiscard]] Outcome finish(PresentationSession& session, Presentation::OperationId id) {
    REQUIRE(id > 0);
    session.drain();
    return {.record = recordOf(session, id), .events = decodeEvents(session.takeEvents())};
}

[[nodiscard]] Outcome run(PresentationSession& session, std::string_view elementId, ActionType action) {
    return finish(session, session.perform(elementId, action).operationId);
}

/// The same, for an action that must complete in one tick.
void complete(PresentationSession& session, std::string_view elementId, ActionType action) {
    const Outcome outcome = run(session, elementId, action);
    INFO(elementId << ", action " << Presentation::toWireName(action));
    REQUIRE(outcome.record.status == OperationStatus::Completed);
}

[[nodiscard]] Presentation::ActionRequest highlightRequest(std::string_view elementId,
                                                           std::optional<std::int64_t> durationMs,
                                                           std::optional<std::string> style = std::nullopt) {
    Presentation::ActionRequest request;
    request.elementId = std::string(elementId);
    request.action = ActionType::Highlight;
    request.arguments = Presentation::HighlightArguments{.style = std::move(style), .durationMs = durationMs};
    return request;
}

[[nodiscard]] Outcome highlightFor(PresentationSession& session, std::string_view elementId, std::int64_t durationMs) {
    return finish(session, session.perform(highlightRequest(elementId, durationMs)).operationId);
}

/// What a highlight should be: absent, persistent (true) or timed (false).
using Mark = std::optional<bool>;

void checkMark(const std::optional<Presentation::HighlightState>& highlighted, const Mark& expected) {
    CHECK(highlighted.has_value() == expected.has_value());
    if (highlighted.has_value() && expected.has_value()) {
        CHECK(highlighted->style == "demo_focus");
        CHECK(highlighted->persistent == *expected);
    }
}

void checkStateEvent(const Presentation::PresentationEvent& event, std::string_view elementId, const Mark& expected,
                     const std::optional<Presentation::OperationId>& operationId) {
    INFO("state event of " << elementId);
    CHECK(event.type == EventType::PresentationStateChanged);
    CHECK(requireValue(event.elementId) == elementId);
    CHECK((event.operationId == operationId));
    checkMark(requireValue(event.state).highlighted, expected);
}

/// The events that carry a state of this element, in order.
[[nodiscard]] std::vector<Presentation::PresentationEvent> stateEventsOf(
    const std::vector<Presentation::PresentationEvent>& events, std::string_view elementId) {
    std::vector<Presentation::PresentationEvent> found;
    std::ranges::copy_if(events, std::back_inserter(found), [elementId](const auto& event) {
        return event.state.has_value() && event.elementId.has_value() && *event.elementId == elementId;
    });
    return found;
}

/// The operation's terminal event is the last event and the only terminal one.
void checkTerminalEvent(const Outcome& outcome) {
    REQUIRE_FALSE(outcome.events.empty());
    CHECK(std::ranges::count_if(outcome.events, [](const auto& event) {
              return event.type == EventType::ActionCompleted || event.type == EventType::ActionFailed;
          }) == 1);
    const Presentation::PresentationEvent& terminal = outcome.events.back();
    const bool completed = outcome.record.status == OperationStatus::Completed;
    CHECK(terminal.type == (completed ? EventType::ActionCompleted : EventType::ActionFailed));
    CHECK(requireValue(terminal.operationId) == outcome.record.operationId);
    CHECK(requireValue(terminal.status) == outcome.record.status);
}

struct Change {
    std::string_view elementId;
    Mark highlighted;  // afterwards
};

/// One state event per change, in any order, then the operation's one terminal event, and nothing else.
void checkEvents(const Outcome& outcome, const std::vector<Change>& changes) {
    REQUIRE(outcome.events.size() == changes.size() + 1);
    for (const Change& change : changes) {
        INFO("change of " << change.elementId);
        const std::vector<Presentation::PresentationEvent> events = stateEventsOf(outcome.events, change.elementId);
        REQUIRE(events.size() == 1);
        checkStateEvent(events.front(), change.elementId, change.highlighted, outcome.record.operationId);
    }
    checkTerminalEvent(outcome);
}

void checkCompleted(const Outcome& outcome, const std::vector<Change>& changes) {
    REQUIRE(outcome.record.status == OperationStatus::Completed);
    checkEvents(outcome, changes);
}

void checkRefused(const Presentation::OperationRecord& record, std::string_view reason) {
    CHECK(record.status == OperationStatus::Failed);
    const Presentation::PresentationError& error = requireValue(record.error);
    CHECK(error.code == Presentation::ErrorCode::ActionExecutionFailed);
    CHECK(requireValue(error.reason) == reason);
}

// ==============================================================================
// Rectangles
// ==============================================================================

[[nodiscard]] bool edgesWithin(const VSTGUI::CRect& a, const VSTGUI::CRect& b, double tolerance) {
    return std::abs(a.left - b.left) <= tolerance && std::abs(a.top - b.top) <= tolerance &&
           std::abs(a.right - b.right) <= tolerance && std::abs(a.bottom - b.bottom) <= tolerance;
}

[[nodiscard]] std::string textOf(const VSTGUI::CRect& rect) {
    return "(" + std::to_string(rect.left) + ", " + std::to_string(rect.top) + ", " + std::to_string(rect.right) +
           ", " + std::to_string(rect.bottom) + ")";
}

[[nodiscard]] bool shows(PresentationSession& session, std::string_view elementId) {
    return !expectedShownPart(session, elementId).isEmpty();
}

/// Expand or collapse through the API; the live drawer is then where it belongs.
Outcome moveDrawer(PresentationSession& session, bool open) {
    INFO((open ? "expand" : "collapse"));
    Outcome outcome = run(session, kDrawer, open ? ActionType::Expand : ActionType::Collapse);
    REQUIRE(outcome.record.status == OperationStatus::Completed);
    const VSTGUI::CRect target =
        open ? ::Seraphis::UI::DrawerContainer::kOpenRect : ::Seraphis::UI::DrawerContainer::kCollapsedRect;
    REQUIRE(edgesWithin(expectedRect(session, kDrawer), target, 0.01));
    return outcome;
}

/// The highlight views that are drawn, in child order, so entry i belongs to entry i of overlayRects().
[[nodiscard]] std::vector<Presentation::PresentationHighlightView*> drawnHighlights(VSTGUI::CFrame& frame) {
    std::vector<Presentation::PresentationHighlightView*> views;
    frame.forEachChild([&views](VSTGUI::CView* child) {
        if (auto* const highlight = dynamic_cast<Presentation::PresentationHighlightView*>(child);
            highlight != nullptr && highlight->isVisible()) {
            views.push_back(highlight);
        }
    });
    return views;
}

/// The frame draws exactly these highlights, each on its element's shown part.
void checkShown(PresentationSession& session, const std::vector<std::string_view>& elementIds) {
    const std::vector<VSTGUI::CRect> overlays = overlayRects(session.frame());
    CHECK(overlays.size() == elementIds.size());
    for (const std::string_view elementId : elementIds) {
        const VSTGUI::CRect expected = expectedShownPart(session, elementId);
        INFO(elementId << ", expected " << textOf(expected));
        CHECK_FALSE(expected.isEmpty());
        CHECK(std::ranges::any_of(
            overlays, [&expected](const VSTGUI::CRect& overlay) { return edgesWithin(overlay, expected, 0.01); }));
    }
}

void checkReported(PresentationSession& session, std::string_view elementId, const Mark& expected) {
    INFO("reported state of " << elementId);
    const Presentation::StateResponse response = session.state(std::vector<std::string>{std::string(elementId)});
    const Presentation::PresentationState& state = requireValue(response.result).state;
    REQUIRE(state.elements.size() == 1);
    CHECK(state.elements.front().elementId == elementId);
    checkMark(state.elements.front().state.highlighted, expected);
    CHECK((state.elements.front().state.visible == std::optional<bool>(true)));
    CHECK((state.elements.front().state.available == std::optional<bool>(true)));
}

/// The view that a click at a point in design coordinates reaches, found as CFrame finds it (cframe.cpp:400).
[[nodiscard]] VSTGUI::CView* hitAt(const VSTGUI::CFrame& frame, VSTGUI::CPoint point) {
    frame.getTransform().transform(point);
    return frame.getViewAt(point, VSTGUI::GetViewOptions().deep().mouseEnabled().includeViewContainer());
}

// ==============================================================================
// The elements by page
// ==============================================================================

using Elements = std::vector<const OracleElement*>;

[[nodiscard]] bool onPage(const OracleElement& element) {
    return drawerPageOf(element) >= 0;
}

/// By the page to select before they can show; "" = the elements outside the pages.
[[nodiscard]] std::map<std::string_view, Elements> elementsByPage() {
    std::map<std::string_view, Elements> pages;
    for (const OracleElement& element : kOracleElements) {
        pages[onPage(element) ? element.parent : std::string_view()].push_back(&element);
    }
    return pages;
}

/// At most eight at a time, so that all of a group can be highlighted at once.
[[nodiscard]] std::vector<Elements> groupsOf(const Elements& elements) {
    std::vector<Elements> groups;
    for (std::size_t i = 0; i < elements.size(); ++i) {
        if (i % kMaxHighlights == 0) {
            groups.emplace_back();
        }
        groups.back().push_back(elements[i]);
    }
    return groups;
}

// ==============================================================================
// SC-012
// ==============================================================================

/// What a click at the centre of each shown part reaches while nothing is highlighted, by drawer position.
using Hits = std::array<std::map<std::string_view, VSTGUI::CView*>, 2>;

[[nodiscard]] Hits hitsWithoutOverlay(PresentationSession& session, const Elements& elements) {
    REQUIRE(overlayCount(session.frame()) == 0);
    Hits hits;
    for (const bool open : {false, true}) {
        moveDrawer(session, open);
        for (const OracleElement* element : elements) {
            INFO(element->id << ", drawer " << (open ? "open" : "collapsed"));
            const VSTGUI::CRect shown = expectedShownPart(session, element->id);
            if (shown.isEmpty()) {
                continue;
            }
            VSTGUI::CView* hit = hitAt(*session.frame(), shown.getCenter());
            REQUIRE(hit != nullptr);
            // Every view but the drawer itself takes the click at its own centre, so the comparison is not vacuous.
            if (element->type != ElementType::Panel) {
                CHECK(hit == viewOf(session, element->id));
            }
            hits[open ? 1U : 0U].emplace(element->id, hit);
        }
    }
    return hits;
}

/// Every element of the group that shows has its overlay, in design units and in the window, and no other is drawn.
void checkGroup(PresentationSession& session, const Elements& group,
                const std::map<std::string_view, VSTGUI::CView*>& hits, double factor) {
    VSTGUI::CFrame& frame = *session.frame();
    const std::vector<VSTGUI::CRect> overlays = overlayRects(&frame);
    const std::vector<Presentation::PresentationHighlightView*> views = drawnHighlights(frame);
    REQUIRE(views.size() == overlays.size());
    std::size_t shownCount = 0;
    for (const OracleElement* element : group) {
        const VSTGUI::CRect expected = expectedShownPart(session, element->id);
        INFO(element->id << ", expected " << textOf(expected));
        const auto hit = hits.find(element->id);
        REQUIRE((hit == hits.end()) == expected.isEmpty());
        if (hit == hits.end()) {
            continue;
        }
        ++shownCount;
        const auto overlay = std::ranges::find_if(overlays, [&expected](const VSTGUI::CRect& candidate) {
            return edgesWithin(candidate, expected, 0.01);
        });
        CHECK(overlay != overlays.end());
        if (overlay != overlays.end()) {
            const auto* const view = views[static_cast<std::size_t>(overlay - overlays.begin())];
            const VSTGUI::CRect window = view->translateToGlobal(view->elementRect());
            const VSTGUI::CRect expectedWindow(expected.left * factor, expected.top * factor, expected.right * factor,
                                               expected.bottom * factor);
            INFO("in window pixels " << textOf(window) << ", expected " << textOf(expectedWindow));
            CHECK(edgesWithin(window, expectedWindow, 0.05));
        }
        // The overlay takes no click: the same view as without it is found.
        CHECK(hitAt(frame, expected.getCenter()) == hit->second);
    }
    CHECK(overlays.size() == shownCount);
}

/// The group at every zoom step and content scale. No highlight request is sent.
void checkGroupAtEveryScale(PresentationSession& session, const Elements& group,
                            const std::map<std::string_view, VSTGUI::CView*>& hits) {
    const bool anyShows =
        std::ranges::any_of(group, [&hits](const OracleElement* element) { return hits.contains(element->id); });
    if (!anyShows) {  // nothing to measure at any scale
        CHECK(overlayRects(session.frame()).empty());
        return;
    }
    for (const int percent : {100, 125, 150, 175, 200}) {
        session.setZoom(percent);
        for (const float contentScale : {1.0F, 1.25F, 2.0F}) {
            session.setContentScale(contentScale);
            session.drain();
            INFO("zoom " << percent << " %, content scale " << contentScale);
            checkGroup(session, group, hits, percent / 100.0 * static_cast<double>(contentScale));
        }
    }
    session.setContentScale(1.0F);
    session.setZoom(100);
}

TEST_CASE("Seraphis_PresentationHighlightRects", "[seraphis][presentation]") {
    PresentationSession session;
    REQUIRE(session.frame() != nullptr);

    // Exactly the 128 elements that are not tooltips can be highlighted.
    const Presentation::SchemaResponse schema = session.schema();
    std::set<std::string> highlightable;
    for (const Presentation::ElementDefinition& element : requireValue(schema.result).elements) {
        if (std::ranges::find(element.actions, ActionType::Highlight) != element.actions.end()) {
            highlightable.insert(element.elementId);
        }
    }
    std::set<std::string> expected;
    for (const OracleElement& element : kOracleElements) {
        expected.emplace(element.id);
    }
    CHECK(highlightable == expected);

    std::array<std::size_t, 2> shownCounts{};  // by drawer position
    for (const auto& [page, elements] : elementsByPage()) {
        INFO("page " << page);
        if (!page.empty()) {
            complete(session, page, ActionType::Select);
        }
        const Hits hits = hitsWithoutOverlay(session, elements);
        shownCounts[0] += hits[0].size();
        shownCounts[1] += hits[1].size();

        // Highlighted where all of the group show; then the drawer moves, and the overlays follow.
        const bool start = !page.empty();
        for (const Elements& group : groupsOf(elements)) {
            moveDrawer(session, start);
            for (const OracleElement* element : group) {
                INFO(element->id);
                CHECK(session.perform(element->id, ActionType::Highlight).status != OperationStatus::Failed);
            }
            session.drain();
            checkGroupAtEveryScale(session, group, hits[start ? 1U : 0U]);
            moveDrawer(session, !start);
            checkGroupAtEveryScale(session, group, hits[start ? 0U : 1U]);
            REQUIRE(finish(session, session.clearAll().operationId).record.status == OperationStatus::Completed);
            REQUIRE(overlayCount(session.frame()) == 0);
        }
    }
    CHECK(shownCounts[0] == 128 - 99);
    CHECK(shownCounts[1] == 128 - 6);

    // The one element that the drawer covers in part.
    constexpr std::string_view kConstellation = "cloud_view.constellation";
    moveDrawer(session, false);
    complete(session, kConstellation, ActionType::Highlight);
    const std::vector<VSTGUI::CRect> collapsed = overlayRects(session.frame());
    REQUIRE(collapsed.size() == 1);
    INFO("collapsed " << textOf(collapsed.front()));
    CHECK(std::abs(collapsed.front().getWidth() - 1000.0) <= 0.01);
    CHECK(std::abs(collapsed.front().getHeight() - 638.0) <= 0.01);
    moveDrawer(session, true);
    const std::vector<VSTGUI::CRect> open = overlayRects(session.frame());
    REQUIRE(open.size() == 1);
    INFO("open " << textOf(open.front()));
    CHECK(std::abs(open.front().getWidth() - 1000.0) <= 0.01);
    CHECK(std::abs(open.front().getHeight() - 388.0) <= 0.01);
}

// ==============================================================================
// Pixels
// ==============================================================================

constexpr VSTGUI::CColor kOutlineColor(0x40, 0xE0, 0xFF);

/// The largest difference of a colour channel. The editor is opaque, so alpha says nothing.
[[nodiscard]] int channelDifference(const VSTGUI::CColor& a, const VSTGUI::CColor& b) {
    return std::max({std::abs(static_cast<int>(a.red) - static_cast<int>(b.red)),
                     std::abs(static_cast<int>(a.green) - static_cast<int>(b.green)),
                     std::abs(static_cast<int>(a.blue) - static_cast<int>(b.blue))});
}

[[nodiscard]] bool isOutlineColor(const VSTGUI::CColor& color) { return channelDifference(color, kOutlineColor) <= 8; }

/// Half-open, in pixels.
struct PixelRect {
    int left = 0;
    int top = 0;
    int right = 0;
    int bottom = 0;

    [[nodiscard]] bool contains(int x, int y) const { return x >= left && x < right && y >= top && y < bottom; }
    [[nodiscard]] PixelRect grownBy(int pixels) const {
        return {.left = left - pixels, .top = top - pixels, .right = right + pixels, .bottom = bottom + pixels};
    }
};

[[nodiscard]] PixelRect pixelRectOf(const VSTGUI::CRect& rect, double scale) {
    const auto pixel = [scale](double coordinate) { return static_cast<int>(std::lround(coordinate * scale)); };
    return {.left = pixel(rect.left), .top = pixel(rect.top), .right = pixel(rect.right), .bottom = pixel(rect.bottom)};
}

/// pixelAt() without its assertion: the loops below visit millions of pixels.
[[nodiscard]] const VSTGUI::CColor& colorAt(const RenderedFrame& rendered, int x, int y) {
    return rendered.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(rendered.width) +
                           static_cast<std::size_t>(x)];
}

void requireComparable(const RenderedFrame& a, const RenderedFrame& b) {
    REQUIRE(a.width > 0);
    REQUIRE(a.height > 0);
    REQUIRE(a.width == b.width);
    REQUIRE(a.height == b.height);
    REQUIRE(a.pixels.size() == static_cast<std::size_t>(a.width) * static_cast<std::size_t>(a.height));
    REQUIRE(b.pixels.size() == a.pixels.size());
}

/// The number of pixels that differ by more than 2 of 255 in a channel, among those that `counts(x, y)` accepts.
template <class Counts>
[[nodiscard]] std::size_t changedPixels(const RenderedFrame& a, const RenderedFrame& b, Counts counts) {
    std::size_t changed = 0;
    for (int y = 0; y < a.height; ++y) {
        for (int x = 0; x < a.width; ++x) {
            if (channelDifference(colorAt(a, x, y), colorAt(b, x, y)) > 2 && counts(x, y)) {
                ++changed;
            }
        }
    }
    return changed;
}

[[nodiscard]] std::size_t changedPixels(const RenderedFrame& a, const RenderedFrame& b) {
    return changedPixels(a, b, [](int, int) { return true; });
}

/// The highlight changes only the outline of `element`, and all of that outline has its full colour.
void checkOutline(const RenderedFrame& without, const RenderedFrame& with, const PixelRect& element, double scale) {
    requireComparable(without, with);
    REQUIRE(element.left >= 0);
    REQUIRE(element.top >= 0);
    REQUIRE(element.right <= with.width);
    REQUIRE(element.bottom <= with.height);

    CHECK(changedPixels(without, with) > 0);
    const PixelRect outer = element.grownBy(1);
    CHECK(changedPixels(without, with, [&outer](int x, int y) { return !outer.contains(x, y); }) == 0);
    const int line = static_cast<int>(std::lround(2.0 * scale));
    if (scale == 1.0) {  // no fill, tint or inner glow
        const PixelRect inner = element.grownBy(-(line + 1));
        CHECK(changedPixels(without, with, [&inner](int x, int y) { return inner.contains(x, y); }) == 0);
    }

    // Along each edge every position has the full colour somewhere in the thickness of the line.
    std::array<int, 4> gaps{};  // left, top, right, bottom
    const auto hasColor = [&with, line](int x, int y, int dx, int dy) {
        for (int depth = 0; depth < line; ++depth) {
            if (isOutlineColor(colorAt(with, x + (dx * depth), y + (dy * depth)))) {
                return true;
            }
        }
        return false;
    };
    for (int y = element.top; y < element.bottom; ++y) {
        gaps[0] += hasColor(element.left, y, 1, 0) ? 0 : 1;
        gaps[2] += hasColor(element.right - 1, y, -1, 0) ? 0 : 1;
    }
    for (int x = element.left; x < element.right; ++x) {
        gaps[1] += hasColor(x, element.top, 0, 1) ? 0 : 1;
        gaps[3] += hasColor(x, element.bottom - 1, 0, -1) ? 0 : 1;
    }
    CHECK(gaps[0] == 0);
    CHECK(gaps[1] == 0);
    CHECK(gaps[2] == 0);
    CHECK(gaps[3] == 0);

    // Square corners.
    CHECK(isOutlineColor(pixelAt(with, element.left, element.top)));
    CHECK(isOutlineColor(pixelAt(with, element.right - 1, element.top)));
    CHECK(isOutlineColor(pixelAt(with, element.left, element.bottom - 1)));
    CHECK(isOutlineColor(pixelAt(with, element.right - 1, element.bottom - 1)));
}

/// Behind the open preset browser the highlight changes nothing inside the opaque panel, and outside it, where the
/// browser dims the editor, it shows but never in its full colour.
void checkBehindBrowser(const RenderedFrame& without, const RenderedFrame& with, const PixelRect& element,
                        const PixelRect& panel) {
    requireComparable(without, with);
    CHECK(changedPixels(without, with, [&panel](int x, int y) { return panel.contains(x, y); }) == 0);
    CHECK(changedPixels(without, with, [&panel](int x, int y) { return !panel.contains(x, y); }) > 0);
    const PixelRect outer = element.grownBy(1);
    CHECK(changedPixels(without, with, [&outer](int x, int y) { return !outer.contains(x, y); }) == 0);

    std::size_t fullColor = 0;
    for (int y = 0; y < with.height; ++y) {
        for (int x = 0; x < with.width; ++x) {
            if (!panel.contains(x, y) && isOutlineColor(colorAt(with, x, y))) {
                ++fullColor;
            }
        }
    }
    CHECK(fullColor == 0);
}

// ==============================================================================
// SC-013
// ==============================================================================

/// The contract's rule for all 245 elements: only an element of a page that is not selected is not visible.
void checkVisibility(PresentationSession& session, std::string_view selectedPage) {
    const Presentation::StateResponse response = session.state();
    std::map<std::string_view, const Presentation::ElementState*> states;
    for (const Presentation::ElementStateEntry& entry : requireValue(response.result).state.elements) {
        states.emplace(entry.elementId, &entry.state);
    }
    CHECK(states.size() == 245);
    for (const OracleElement& element : kOracleElements) {
        const std::optional<bool> expected = !onPage(element) || element.parent == selectedPage;
        std::vector<std::string> ids{std::string(element.id)};
        if (element.hasTooltip) {
            ids.push_back(ids.front() + ".tooltip");
        }
        for (const std::string& id : ids) {
            INFO(id);
            const auto found = states.find(id);
            REQUIRE(found != states.end());
            CHECK((found->second->visible == expected));
            CHECK((found->second->available == expected));
        }
    }
}

struct Attempt {
    std::string elementId;
    ActionType action;
    Presentation::OperationId operationId;
};

/// Asks for a highlight of each element, and for the menu and the tooltip of each that does not show. Adds the elements
/// whose highlight is refused to `refused`.
void collectRefused(PresentationSession& session, const Elements& elements, std::set<std::string>& refused) {
    for (const Elements& group : groupsOf(elements)) {
        static_cast<void>(session.takeEvents());
        std::vector<Attempt> attempts;
        const auto attempt = [&](std::string id, ActionType action) {
            const Presentation::OperationId operationId = session.perform(id, action).operationId;
            attempts.push_back({.elementId = std::move(id), .action = action, .operationId = operationId});
        };
        std::set<std::string, std::less<>> hidden;  // by the oracle
        for (const OracleElement* element : group) {
            attempt(std::string(element->id), ActionType::Highlight);
            if (shows(session, element->id)) {
                continue;
            }
            hidden.emplace(element->id);
            if (element->type == ElementType::Popup) {
                attempt(std::string(element->id), ActionType::Open);
            }
            if (element->hasTooltip) {
                attempt(std::string(element->id) + ".tooltip", ActionType::ShowTooltip);
            }
        }
        session.drain();
        const std::vector<Presentation::PresentationEvent> events = decodeEvents(session.takeEvents());

        for (const Attempt& made : attempts) {
            INFO(made.elementId << ", action " << Presentation::toWireName(made.action));
            const Presentation::OperationRecord record = recordOf(session, made.operationId);
            const bool isHighlight = made.action == ActionType::Highlight;
            if (isHighlight && record.status == OperationStatus::Failed) {
                refused.insert(made.elementId);
            }
            if (isHighlight && !hidden.contains(made.elementId)) {
                CHECK(record.status == OperationStatus::Completed);
                CHECK(stateEventsOf(events, made.elementId).size() == 1);
                checkReported(session, made.elementId, true);
            } else {
                checkRefused(record, "element_not_shown");
                CHECK(stateEventsOf(events, made.elementId).empty());
                if (isHighlight) {
                    checkReported(session, made.elementId, std::nullopt);
                }
            }
        }
        // Nothing but the accepted highlights changed.
        CHECK(std::ranges::count_if(events, [](const auto& event) { return event.state.has_value(); }) ==
              static_cast<std::ptrdiff_t>(group.size() - hidden.size()));
        CHECK(overlayCount(session.frame()) == group.size() - hidden.size());
        CHECK(session.frame()->getModalView() == nullptr);
        CHECK(tooltipView(session.frame()) == nullptr);
        REQUIRE(finish(session, session.clearAll().operationId).record.status == OperationStatus::Completed);
    }
}

/// An element that shows in one drawer position only.
struct HiddenCase {
    std::string_view elementId;
    bool shownWhenOpen;
};

/// Highlights the element where it shows and moves the drawer so that it does not.
void highlightAndHide(PresentationSession& session, const HiddenCase& hidden, std::optional<std::int64_t> durationMs) {
    const Mark mark = !durationMs.has_value();
    moveDrawer(session, hidden.shownWhenOpen);
    checkCompleted(finish(session, session.perform(highlightRequest(hidden.elementId, durationMs)).operationId),
                   {{.elementId = hidden.elementId, .highlighted = mark}});
    checkShown(session, {hidden.elementId});

    const Outcome hide = moveDrawer(session, !hidden.shownWhenOpen);
    CHECK(stateEventsOf(hide.events, hidden.elementId).empty());
    REQUIRE_FALSE(shows(session, hidden.elementId));
    CHECK(overlayRects(session.frame()).empty());
    checkReported(session, hidden.elementId, mark);
}

[[nodiscard]] Outcome setHighlighted(PresentationSession& session, std::string_view elementId) {
    Presentation::StateChangeRequest request;
    request.changes.push_back({.elementId = std::string(elementId),
                               .property = Presentation::StateProperty::Highlighted,
                               .value = true});
    return finish(session, session.setState(request).operationId);
}

/// Exactly one state event for the element, with the operation's identifier and before its terminal event.
void checkRemoval(PresentationSession& session, const Outcome& outcome, std::string_view elementId) {
    REQUIRE(outcome.record.status == OperationStatus::Completed);
    const std::vector<Presentation::PresentationEvent> events = stateEventsOf(outcome.events, elementId);
    REQUIRE(events.size() == 1);
    checkStateEvent(events.front(), elementId, std::nullopt, outcome.record.operationId);
    checkTerminalEvent(outcome);
    CHECK(overlayCount(session.frame()) == 0);
    checkReported(session, elementId, std::nullopt);
}

TEST_CASE("Seraphis_PresentationNotShown", "[seraphis][presentation]") {
    PresentationSession session;
    REQUIRE(session.frame() != nullptr);

    SECTION("the refused elements") {
        const std::map<std::string_view, Elements> pages = elementsByPage();
        std::set<std::string> pageElements;
        for (const OracleElement& element : kOracleElements) {
            if (onPage(element)) {
                pageElements.emplace(element.id);
            }
        }
        REQUIRE(pageElements.size() == 99);
        const std::set<std::string> coveredElements{"macros.macro_gravity",  "macros.macro_dissolve",
                                                    "macros.macro_entropy",  "cloud_view.edit_mode",
                                                    "cloud_view.blend",      "cloud_view.tilt"};

        for (const bool open : {false, true}) {
            INFO("drawer " << (open ? "open" : "collapsed"));
            moveDrawer(session, open);
            std::set<std::string> refused;
            for (const auto& [page, elements] : pages) {
                if (!page.empty()) {
                    complete(session, page, ActionType::Select);
                    checkVisibility(session, page);
                }
                collectRefused(session, elements, refused);
            }
            CHECK(refused == (open ? coveredElements : pageElements));
        }
    }

    SECTION("a highlight that does not show") {
        using std::chrono::milliseconds;
        session.setClock(std::chrono::steady_clock::now());
        // On the default page, so that a reset does not leave it. Once in the collapsed drawer, once under the open.
        for (const HiddenCase& hidden : {HiddenCase{.elementId = "cloud.cloud_richness", .shownWhenOpen = true},
                                         HiddenCase{.elementId = "macros.macro_gravity", .shownWhenOpen = false}}) {
            const std::string_view element = hidden.elementId;
            INFO(element);

            // Kept while the drawer hides it, and drawn again when the user moves the drawer back.
            highlightAndHide(session, hidden, std::nullopt);
            userPressHandle(session);
            session.drain();
            CHECK(stateEventsOf(decodeEvents(session.takeEvents()), element).empty());
            checkShown(session, {element});
            checkReported(session, element, true);

            // What it already holds succeeds without a state event; another persistence would be a change.
            CHECK(stateEventsOf(moveDrawer(session, !hidden.shownWhenOpen).events, element).empty());
            checkCompleted(run(session, element, ActionType::Highlight), {});
            const Outcome set = setHighlighted(session, element);
            checkCompleted(set, {});
            REQUIRE(set.record.results.size() == 1);
            CHECK(set.record.results.front().outcome == Presentation::ChangeOutcome::Applied);
            const Outcome toTimed = highlightFor(session, element, 1000);
            checkRefused(toTimed.record, "element_not_shown");
            checkEvents(toTimed, {});
            checkReported(session, element, true);
            session.advanceClock(milliseconds(5000));  // the refused duration did not start
            session.drain();
            CHECK(session.takeEvents().empty());
            checkReported(session, element, true);
            CHECK(overlayRects(session.frame()).empty());

            // Drawn again when the API moves the drawer back.
            CHECK(stateEventsOf(moveDrawer(session, hidden.shownWhenOpen).events, element).empty());
            checkShown(session, {element});
            checkCompleted(run(session, element, ActionType::ClearHighlight),
                           {{.elementId = element, .highlighted = std::nullopt}});

            // Removed while it does not show. No pixel moves.
            highlightAndHide(session, hidden, std::nullopt);
            const RenderedFrame before = renderFrame(session.frame());
            const Outcome cleared = run(session, element, ActionType::ClearHighlight);
            checkRemoval(session, cleared, element);
            CHECK(cleared.events.size() == 2);
            const RenderedFrame after = renderFrame(session.frame());
            requireComparable(before, after);
            CHECK(changedPixels(before, after) == 0);

            highlightAndHide(session, hidden, std::nullopt);
            const Outcome clearedAll = finish(session, session.clearAll().operationId);
            checkRemoval(session, clearedAll, element);
            CHECK(clearedAll.events.size() == 2);

            highlightAndHide(session, hidden, std::nullopt);
            checkRemoval(session, finish(session, session.reset().operationId), element);

            // A timed one: repeated at 600 ms its time starts again. It would have ended at 1000 ms.
            highlightAndHide(session, hidden, 1000);
            session.advanceClock(milliseconds(600));
            checkCompleted(highlightFor(session, element, 1000), {});
            const Outcome toPersistent = run(session, element, ActionType::Highlight);
            checkRefused(toPersistent.record, "element_not_shown");
            checkEvents(toPersistent, {});
            session.advanceClock(milliseconds(999));
            session.drain();
            CHECK(session.takeEvents().empty());
            checkReported(session, element, false);
            session.advanceClock(milliseconds(2));
            session.drain();
            const std::vector<Presentation::PresentationEvent> expiry = decodeEvents(session.takeEvents());
            REQUIRE(expiry.size() == 1);
            checkStateEvent(expiry.front(), element, std::nullopt, std::nullopt);
            CHECK(overlayCount(session.frame()) == 0);
        }
    }
}

// ==============================================================================
// SC-014
// ==============================================================================

/// Highlights each persistently, one operation at a time.
void highlightEach(PresentationSession& session, const std::vector<std::string_view>& elementIds) {
    for (const std::string_view id : elementIds) {
        INFO(id);
        checkCompleted(run(session, id, ActionType::Highlight), {{.elementId = id, .highlighted = true}});
    }
}

/// Clear all: one state event for each, then nothing is left.
void clearAllOf(PresentationSession& session, const std::vector<std::string_view>& elementIds) {
    std::vector<Change> cleared;
    cleared.reserve(elementIds.size());
    for (const std::string_view id : elementIds) {
        cleared.push_back({.elementId = id, .highlighted = std::nullopt});
    }
    checkCompleted(finish(session, session.clearAll().operationId), cleared);
    CHECK(overlayCount(session.frame()) == 0);
    for (const std::string_view id : elementIds) {
        checkReported(session, id, std::nullopt);
    }
}

TEST_CASE("Seraphis_PresentationHighlightLifecycle", "[seraphis][presentation]") {
    using std::chrono::milliseconds;
    // All show in a new editor: the drawer is collapsed.
    const std::vector<std::string_view> eight{"macros.macro_dream",       "cloud_view.constellation",
                                              "drawer",                   "drawer.handle",
                                              "header.global_polyphony",  "header.zoom",
                                              "header.global_master_gain", "page.fx"};
    REQUIRE(eight.size() == kMaxHighlights);
    constexpr std::string_view kNinth = "macros.macro_bloom";
    const std::string_view element = eight.front();

    PresentationSession session;
    REQUIRE(session.frame() != nullptr);
    session.setClock(std::chrono::steady_clock::now());
    session.drain();
    static_cast<void>(session.takeEvents());
    REQUIRE(overlayCount(session.frame()) == 0);

    SECTION("one element") {
        // Persistent: shown until it is cleared.
        checkCompleted(run(session, element, ActionType::Highlight), {{.elementId = element, .highlighted = true}});
        checkShown(session, {element});
        checkReported(session, element, true);
        session.advanceClock(std::chrono::hours(1));
        session.drain();
        CHECK(session.takeEvents().empty());
        checkShown(session, {element});

        // The same again, with the default style and with its name: success, no state event, no second overlay.
        checkCompleted(run(session, element, ActionType::Highlight), {});
        checkCompleted(
            finish(session, session.perform(highlightRequest(element, std::nullopt, "demo_focus")).operationId), {});
        CHECK(overlayCount(session.frame()) == 1);
        checkReported(session, element, true);

        // Replaced by a timed one: the persistence changes, the overlay stays the only one.
        checkCompleted(highlightFor(session, element, 1000), {{.elementId = element, .highlighted = false}});
        checkShown(session, {element});
        CHECK(overlayCount(session.frame()) == 1);
        checkReported(session, element, false);

        // Repeated at 600 ms: the state does not change, but the time starts again. It would have ended at 1000 ms.
        session.advanceClock(milliseconds(600));
        checkCompleted(highlightFor(session, element, 1000), {});
        session.advanceClock(milliseconds(999));
        session.drain();
        CHECK(session.takeEvents().empty());
        checkShown(session, {element});

        // The first tick after its time ends it: one state event that no operation caused.
        session.advanceClock(milliseconds(2));
        session.drain();
        const std::vector<Presentation::PresentationEvent> expiry = decodeEvents(session.takeEvents());
        REQUIRE(expiry.size() == 1);
        checkStateEvent(expiry.front(), element, std::nullopt, std::nullopt);
        CHECK(overlayCount(session.frame()) == 0);
        checkReported(session, element, std::nullopt);

        // Timed, then replaced by a persistent one: the old time no longer ends it.
        checkCompleted(highlightFor(session, element, 1000), {{.elementId = element, .highlighted = false}});
        checkCompleted(run(session, element, ActionType::Highlight), {{.elementId = element, .highlighted = true}});
        session.advanceClock(milliseconds(5000));
        session.drain();
        CHECK(session.takeEvents().empty());
        checkShown(session, {element});

        // Clear one, and once more: a no-op that succeeds.
        checkCompleted(run(session, element, ActionType::ClearHighlight),
                       {{.elementId = element, .highlighted = std::nullopt}});
        CHECK(overlayCount(session.frame()) == 0);
        checkReported(session, element, std::nullopt);
        checkCompleted(run(session, element, ActionType::ClearHighlight), {});
    }

    SECTION("eight at once") {
        // The ninth is refused and changes nothing.
        highlightEach(session, eight);
        checkShown(session, eight);
        const Outcome ninth = run(session, kNinth, ActionType::Highlight);
        checkRefused(ninth.record, "too_many_highlights");
        checkEvents(ninth, {});
        checkShown(session, eight);
        checkReported(session, kNinth, std::nullopt);
        for (const std::string_view id : eight) {
            checkReported(session, id, true);
        }

        // At the limit a shown one can still be replaced.
        checkCompleted(highlightFor(session, eight.back(), 2000),
                       {{.elementId = eight.back(), .highlighted = false}});
        checkShown(session, eight);

        // Clearing one makes room for the ninth.
        checkCompleted(run(session, element, ActionType::ClearHighlight),
                       {{.elementId = element, .highlighted = std::nullopt}});
        std::vector<std::string_view> shown(eight.begin() + 1, eight.end());
        checkShown(session, shown);
        CHECK(overlayCount(session.frame()) == shown.size());
        highlightEach(session, {kNinth});
        shown.push_back(kNinth);
        checkShown(session, shown);

        // Clear all, and once more. The timed one sends nothing later.
        clearAllOf(session, shown);
        checkCompleted(finish(session, session.clearAll().operationId), {});
        session.advanceClock(std::chrono::hours(1));
        session.drain();
        CHECK(session.takeEvents().empty());
        CHECK(overlayCount(session.frame()) == 0);
    }

    SECTION("nine requests before one tick") {
        // The limit counts what is applied, not what a request saw when it was sent.
        std::vector<Presentation::OperationId> operations;
        operations.reserve(eight.size());
        for (const std::string_view id : eight) {
            operations.push_back(session.perform(id, ActionType::Highlight).operationId);
        }
        const Presentation::OperationId ninth = session.perform(kNinth, ActionType::Highlight).operationId;
        session.drain();
        for (const Presentation::OperationId id : operations) {
            CHECK(recordOf(session, id).status == OperationStatus::Completed);
        }
        checkRefused(recordOf(session, ninth), "too_many_highlights");
        checkShown(session, eight);
        static_cast<void>(session.takeEvents());
        clearAllOf(session, eight);
    }

    SECTION("highlights that are not drawn count too") {
        const std::vector<std::string_view> inDrawer{"cloud.cloud_richness", "cloud.cloud_tilt"};
        const std::vector<std::string_view> elsewhere(eight.begin(), eight.begin() + 6);
        moveDrawer(session, true);
        highlightEach(session, inDrawer);
        highlightEach(session, elsewhere);
        moveDrawer(session, false);
        checkShown(session, elsewhere);

        const Outcome ninth = run(session, kNinth, ActionType::Highlight);
        checkRefused(ninth.record, "too_many_highlights");
        checkEvents(ninth, {});
        checkShown(session, elsewhere);
        checkReported(session, kNinth, std::nullopt);
        for (const std::string_view id : inDrawer) {
            checkReported(session, id, true);
        }

        // Clearing one that is not drawn makes room.
        checkCompleted(run(session, inDrawer.front(), ActionType::ClearHighlight),
                       {{.elementId = inDrawer.front(), .highlighted = std::nullopt}});
        highlightEach(session, {kNinth});
        std::vector<std::string_view> all = elsewhere;
        all.push_back(kNinth);
        checkShown(session, all);
        all.push_back(inDrawer.back());
        clearAllOf(session, all);
    }
}

// ==============================================================================
// SC-015
// ==============================================================================

TEST_CASE("Seraphis_PresentationHighlightPixels", "[seraphis][presentation]") {
    PresentationSession session;
    VSTGUI::CFrame* frame = session.frame();
    REQUIRE(frame != nullptr);

    // The outline cannot be taken for a colour of the editor.
    const VSTGUI::UIDescription* description = session.editor()->getUIDescription();
    REQUIRE(description != nullptr);
    for (const char* name : {"bg", "panel", "text", "text-dim", "track", "accent", "toggle-off"}) {
        INFO(name);
        VSTGUI::CColor color;
        REQUIRE(description->getColor(name, color));
        CHECK(channelDifference(kOutlineColor, color) >= 48);
    }

    SECTION("only the outline changes") {
        constexpr std::string_view kConstellation = "cloud_view.constellation";
        // One element of each type that can be highlighted: panel, tab, control, popup, region.
        constexpr std::array<std::string_view, 5> kOneOfEachType{"drawer", "page.morph", "macros.macro_dream",
                                                                 "header.global_polyphony", "cloud_view.edit_mode"};
        for (const int percent : {100, 200}) {
            INFO("zoom " << percent << " %");
            session.setZoom(percent);
            session.drain();
            const double scale = percent / 100.0;
            moveDrawer(session, false);
            RenderedFrame without = renderFrame(frame, scale);
            for (const std::string_view elementId : kOneOfEachType) {
                INFO(elementId);
                complete(session, elementId, ActionType::Highlight);
                const RenderedFrame with = renderFrame(frame, scale);
                checkOutline(without, with, pixelRectOf(expectedRect(session, elementId), scale), scale);

                // Cleared, the editor looks as before: the difference above is the highlight's alone.
                complete(session, elementId, ActionType::ClearHighlight);
                RenderedFrame after = renderFrame(frame, scale);
                requireComparable(without, after);
                CHECK(changedPixels(without, after) == 0);
                without = std::move(after);
            }

            // The constellation above the open drawer: its outline is closed there, and the drawer keeps every pixel.
            INFO(kConstellation);
            moveDrawer(session, true);
            without = renderFrame(frame, scale);
            complete(session, kConstellation, ActionType::Highlight);
            const RenderedFrame with = renderFrame(frame, scale);
            checkOutline(without, with, pixelRectOf(expectedShownPart(session, kConstellation), scale), scale);
            const PixelRect drawer = pixelRectOf(expectedRect(session, kDrawer), scale);
            CHECK(changedPixels(without, with, [&drawer](int x, int y) { return drawer.contains(x, y); }) == 0);
            complete(session, kConstellation, ActionType::ClearHighlight);
        }
    }

    SECTION("behind the preset browser") {
        // A black layer over the whole editor and, 40 units inside it, an opaque panel (preset_browser_view.cpp,
        // drawBackgroundRect). The element's left edge lies outside the panel, the rest inside.
        constexpr std::string_view kBrowser = "header.preset_browser";
        constexpr std::string_view kBehind = "macros.macro_dream";
        const PixelRect element = pixelRectOf(expectedRect(session, kBehind), 1.0);
        const PixelRect panel = pixelRectOf(Krate::Plugins::frameDesignRect(*frame), 1.0).grownBy(-40);
        REQUIRE(element.left < panel.left);
        REQUIRE(element.right > panel.left);

        // Highlighted while the browser is open.
        complete(session, kBrowser, ActionType::Open);
        {
            const RenderedFrame without = renderFrame(frame);
            complete(session, kBehind, ActionType::Highlight);
            checkBehindBrowser(without, renderFrame(frame), element, panel);
        }

        // Closing the browser uncovers it; opening the browser over it covers it again.
        complete(session, kBrowser, ActionType::Close);
        CHECK(isOutlineColor(pixelAt(renderFrame(frame), element.left, element.top)));
        complete(session, kBrowser, ActionType::Open);
        {
            const RenderedFrame with = renderFrame(frame);
            complete(session, kBehind, ActionType::ClearHighlight);
            checkBehindBrowser(renderFrame(frame), with, element, panel);
        }
    }
}

}}  // namespace KRATE_UNITY_ID

#endif  // KRATE_PRESENTATION_API
