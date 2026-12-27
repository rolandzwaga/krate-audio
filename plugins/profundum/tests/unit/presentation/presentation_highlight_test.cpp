// Krate Demo Phase 11: highlights of the Presentation API
// (SC-007, SC-008, SC-033; FR-028, FR-029).
//
// Expected rectangles come from the live views (presentation_oracle.h), the element list and every change from the real
// transport. Pixels are compared with the spec's tolerances, never with a digest.

#include "presentation_oracle.h"
#include "presentation_session.h"

#include "presentation/helper/presentation_overlays.h"
#include "presentation/presentation_contract.h"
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
#include <map>
#include <optional>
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

using Presentation::ActionType;
using Presentation::EventType;
using Presentation::OperationStatus;

constexpr std::size_t kMaxHighlights = 8;  // FR-009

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

/// Runs one tick and reads the operation's record and the events.
[[nodiscard]] Outcome finish(PresentationSession& session, const Presentation::ActionResponse& response) {
    REQUIRE(response.operationId > 0);
    session.drain();
    const Presentation::OperationStatusResponse status = session.operation(response.operationId);
    return {.record = requireValue(status.result), .events = session.takeEvents()};
}

[[nodiscard]] Outcome run(PresentationSession& session, std::string_view elementId, ActionType action) {
    return finish(session, session.perform(elementId, action));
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

struct Change {
    std::string_view elementId;
    Mark highlighted;  // afterwards
};

/// One state event per change, in any order, then the operation's one terminal event, and nothing else.
void checkEvents(const Outcome& outcome, const std::vector<Change>& changes) {
    const Presentation::OperationId id = outcome.record.operationId;
    REQUIRE(outcome.events.size() == changes.size() + 1);
    for (const Change& change : changes) {
        INFO("change of " << change.elementId);
        const auto event = std::find_if(outcome.events.begin(), outcome.events.end(), [&change](const auto& candidate) {
            return candidate.elementId == std::optional<std::string>(change.elementId) && candidate.state.has_value();
        });
        REQUIRE(event != outcome.events.end());
        checkStateEvent(*event, change.elementId, change.highlighted, id);
    }
    const Presentation::PresentationEvent& terminal = outcome.events.back();
    const bool completed = outcome.record.status == OperationStatus::Completed;
    CHECK(terminal.type == (completed ? EventType::ActionCompleted : EventType::ActionFailed));
    CHECK(requireValue(terminal.operationId) == id);
    CHECK(requireValue(terminal.status) == outcome.record.status);
}

void checkCompleted(const Outcome& outcome, const std::vector<Change>& changes) {
    REQUIRE(outcome.record.status == OperationStatus::Completed);
    checkEvents(outcome, changes);
}

void checkTooMany(const Presentation::OperationRecord& record) {
    CHECK(record.status == OperationStatus::Failed);
    const Presentation::PresentationError& error = requireValue(record.error);
    CHECK(error.code == Presentation::ErrorCode::ActionExecutionFailed);
    CHECK(requireValue(error.reason) == "too_many_highlights");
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

/// The highlight views in child order, so entry i belongs to entry i of overlayRects().
[[nodiscard]] std::vector<const Presentation::PresentationHighlightView*> highlightViews(VSTGUI::CFrame& frame) {
    std::vector<const Presentation::PresentationHighlightView*> views;
    frame.forEachChild([&views](VSTGUI::CView* child) {
        if (const auto* const view = dynamic_cast<const Presentation::PresentationHighlightView*>(child)) {
            views.push_back(view);
        }
    });
    return views;
}

/// The frame shows exactly these highlights, each on its element.
void checkShown(PresentationSession& session, const std::vector<std::string_view>& elementIds) {
    CHECK(overlayCount(session.frame()) == elementIds.size());
    const std::vector<VSTGUI::CRect> overlays = overlayRects(session.frame());
    CHECK(overlays.size() == elementIds.size());
    for (const std::string_view elementId : elementIds) {
        INFO(elementId);
        const VSTGUI::CRect expected = expectedRect(session, elementId);
        CHECK(std::any_of(overlays.begin(), overlays.end(),
                          [&expected](const VSTGUI::CRect& overlay) { return edgesWithin(overlay, expected, 0.01); }));
    }
}

void checkReported(PresentationSession& session, std::string_view elementId, const Mark& expected) {
    INFO("reported state of " << elementId);
    const Presentation::StateResponse response = session.state(std::vector<std::string>{std::string(elementId)});
    const Presentation::PresentationState& state = requireValue(response.result).state;
    REQUIRE(state.elements.size() == 1);
    CHECK(state.elements.front().elementId == elementId);
    checkMark(state.elements.front().state.highlighted, expected);
}

/// The view that a click at a point in design coordinates reaches, found as CFrame finds it (cframe.cpp:400).
[[nodiscard]] VSTGUI::CView* hitAt(const VSTGUI::CFrame& frame, VSTGUI::CPoint point) {
    frame.getTransform().transform(point);
    return frame.getViewAt(point, VSTGUI::GetViewOptions().deep().mouseEnabled().includeViewContainer());
}

/// The elements that can be highlighted, by the tabs to select, outermost first, before they show. A tab itself belongs
/// to the page that shows its strip.
[[nodiscard]] std::map<std::vector<std::string>, std::vector<std::string>> highlightableByPage(
    const Presentation::PresentationSchema& schema) {
    std::map<std::string, const Presentation::ElementDefinition*, std::less<>> byId;
    for (const Presentation::ElementDefinition& element : schema.elements) {
        byId.emplace(element.elementId, &element);
    }
    std::map<std::vector<std::string>, std::vector<std::string>> pages;
    for (const Presentation::ElementDefinition& element : schema.elements) {
        if (std::find(element.actions.begin(), element.actions.end(), ActionType::Highlight) ==
            element.actions.end()) {
            continue;
        }
        std::vector<std::string> tabs;
        const Presentation::ElementDefinition* current = &element;
        while (current->parent.has_value()) {
            INFO("parent " << *current->parent << " of " << current->elementId);
            const auto parent = byId.find(*current->parent);
            REQUIRE(parent != byId.end());
            current = parent->second;
            if (current->type == Presentation::ElementType::Tab) {
                tabs.insert(tabs.begin(), current->elementId);
            }
            REQUIRE(tabs.size() <= 2);
        }
        pages[tabs].push_back(element.elementId);
    }
    return pages;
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

/// SC-033: the highlight changes only the outline of `element`, and all of that outline has its full colour.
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

/// SC-033: behind the open preset browser the highlight changes nothing inside the opaque panel, and outside it, where
/// the browser dims the editor, it shows but never in its full colour.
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
// SC-007
// ==============================================================================

TEST_CASE("Profundum_PresentationHighlightRects", "[profundum][presentation]") {
    constexpr std::array<int, 5> kZoomPercents{100, 125, 150, 175, 200};
    constexpr std::array<float, 3> kContentScales{1.0F, 1.25F, 2.0F};

    PresentationSession session;
    REQUIRE(session.frame() != nullptr);
    VSTGUI::CFrame& frame = *session.frame();
    const Presentation::SchemaResponse schema = session.schema();
    const auto pages = highlightableByPage(requireValue(schema.result));

    std::size_t elementCount = 0;
    std::size_t directHits = 0;  // elements whose own view takes the click at its centre
    for (const auto& [tabs, elements] : pages) {
        for (const std::string& tab : tabs) {
            complete(session, tab, ActionType::Select);
        }
        for (std::size_t first = 0; first < elements.size(); first += kMaxHighlights) {
            const std::size_t count = std::min(kMaxHighlights, elements.size() - first);

            // What a click at each centre reaches while nothing is highlighted.
            REQUIRE(overlayCount(&frame) == 0);
            std::vector<VSTGUI::CView*> hits;
            for (std::size_t i = 0; i < count; ++i) {
                const std::string& elementId = elements[first + i];
                INFO(elementId);
                const VSTGUI::CRect expected = expectedRect(session, elementId);
                REQUIRE_FALSE(expected.isEmpty());
                hits.push_back(hitAt(frame, expected.getCenter()));
                REQUIRE(hits.back() != nullptr);
                VSTGUI::CView* view = viewOf(session, elementId);
                if (view != nullptr && view->asViewContainer() == nullptr && view->getMouseEnabled()) {
                    CHECK(hits.back() == view);
                    ++directHits;
                }
                CHECK(session.perform(elementId, ActionType::Highlight).status != OperationStatus::Failed);
            }
            session.drain();

            // The group stays shown through every zoom step and content scale. No further request is sent.
            for (const int percent : kZoomPercents) {
                session.setZoom(percent);
                for (const float contentScale : kContentScales) {
                    session.setContentScale(contentScale);
                    session.drain();
                    INFO("zoom " << percent << " %, content scale " << contentScale);
                    const double factor = percent / 100.0 * static_cast<double>(contentScale);
                    const std::vector<VSTGUI::CRect> overlays = overlayRects(&frame);
                    const std::vector<const Presentation::PresentationHighlightView*> views = highlightViews(frame);
                    REQUIRE(overlays.size() == count);
                    REQUIRE(views.size() == count);
                    for (std::size_t i = 0; i < count; ++i) {
                        const std::string& elementId = elements[first + i];
                        const VSTGUI::CRect expected = expectedRect(session, elementId);
                        INFO(elementId << ", expected " << textOf(expected));
                        CHECK_FALSE(expected.isEmpty());
                        const auto overlay = std::find_if(overlays.begin(), overlays.end(),
                                                          [&expected](const VSTGUI::CRect& candidate) {
                                                              return edgesWithin(candidate, expected, 0.01);
                                                          });
                        CHECK(overlay != overlays.end());
                        if (overlay != overlays.end()) {
                            const auto* const view = views[static_cast<std::size_t>(overlay - overlays.begin())];
                            const VSTGUI::CRect window = view->translateToGlobal(view->elementRect());
                            const VSTGUI::CRect expectedWindow(expected.left * factor, expected.top * factor,
                                                               expected.right * factor, expected.bottom * factor);
                            INFO("in window pixels " << textOf(window) << ", expected " << textOf(expectedWindow));
                            CHECK(edgesWithin(window, expectedWindow, 0.05));
                        }
                        // The overlay takes no click: the same view as before is found.
                        CHECK(hitAt(frame, expected.getCenter()) == hits[i]);
                    }
                }
            }
            session.setContentScale(1.0F);
            session.setZoom(100);
            REQUIRE(finish(session, session.clearAll()).record.status == OperationStatus::Completed);
            elementCount += count;
        }
    }
    CHECK(elementCount == 147);    // SC-007: everything but tooltips
    CHECK(directHits >= 96 + 14);  // every control and popup, so the hit test above is not vacuous
    CHECK(overlayCount(&frame) == 0);
}

// ==============================================================================
// SC-008
// ==============================================================================

TEST_CASE("Profundum_PresentationHighlightLifecycle", "[profundum][presentation]") {
    using std::chrono::milliseconds;
    // All on the MAIN page, where a new editor opens.
    const std::vector<std::string_view> eight{"the_mass.core_depth",        "the_mass.harmonic_display",
                                              "section.the_mass",           "section.the_anchor",
                                              "the_anchor.anchor_waveform", "bass_morph.compare",
                                              "header.page_switch",          "page.advanced"};
    REQUIRE(eight.size() == kMaxHighlights);
    constexpr std::string_view kNinth = "bass_morph.morph_mod_source";
    const std::string_view element = eight.front();

    PresentationSession session;
    const Presentation::NegotiateResponse version = session.negotiate();
    REQUIRE(version.result.has_value());
    session.setClock(std::chrono::steady_clock::now());
    session.drain();
    static_cast<void>(session.takeEvents());
    REQUIRE(overlayCount(session.frame()) == 0);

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
    checkCompleted(finish(session, session.perform(highlightRequest(element, std::nullopt, "demo_focus"))), {});
    checkShown(session, {element});
    checkReported(session, element, true);

    // Replaced by a timed one: the persistence changes, the overlay stays the only one.
    checkCompleted(finish(session, session.perform(highlightRequest(element, 1000))),
                   {{.elementId = element, .highlighted = false}});
    checkShown(session, {element});
    checkReported(session, element, false);

    // Repeated at 600 ms: the state does not change, but the time starts again. It would have ended at 1000 ms.
    session.advanceClock(milliseconds(600));
    checkCompleted(finish(session, session.perform(highlightRequest(element, 1000))), {});
    session.advanceClock(milliseconds(999));
    session.drain();
    CHECK(session.takeEvents().empty());
    checkShown(session, {element});

    // The first tick after its time ends it: one state event that no operation caused.
    session.advanceClock(milliseconds(2));
    session.drain();
    const std::vector<Presentation::PresentationEvent> expiry = session.takeEvents();
    REQUIRE(expiry.size() == 1);
    checkStateEvent(expiry.front(), element, std::nullopt, std::nullopt);
    CHECK(overlayCount(session.frame()) == 0);
    checkReported(session, element, std::nullopt);

    // Timed, then replaced by a persistent one: the old time no longer ends it.
    checkCompleted(finish(session, session.perform(highlightRequest(element, 1000))),
                   {{.elementId = element, .highlighted = false}});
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

    // Eight at once; the ninth is refused and changes nothing.
    for (const std::string_view id : eight) {
        INFO(id);
        checkCompleted(run(session, id, ActionType::Highlight), {{.elementId = id, .highlighted = true}});
    }
    checkShown(session, eight);
    const Outcome ninth = run(session, kNinth, ActionType::Highlight);
    checkTooMany(ninth.record);
    checkEvents(ninth, {});
    checkShown(session, eight);
    checkReported(session, kNinth, std::nullopt);
    for (const std::string_view id : eight) {
        checkReported(session, id, true);
    }

    // At the limit a shown one can still be replaced.
    checkCompleted(finish(session, session.perform(highlightRequest(eight.back(), 2000))),
                   {{.elementId = eight.back(), .highlighted = false}});
    checkShown(session, eight);

    // Clearing one makes room for the ninth.
    checkCompleted(run(session, element, ActionType::ClearHighlight),
                   {{.elementId = element, .highlighted = std::nullopt}});
    std::vector<std::string_view> shown(eight.begin() + 1, eight.end());
    checkShown(session, shown);
    checkCompleted(run(session, kNinth, ActionType::Highlight), {{.elementId = kNinth, .highlighted = true}});
    shown.push_back(kNinth);
    checkShown(session, shown);

    // Clear all: one state event for each, then nothing is left, and the timed one sends nothing later.
    std::vector<Change> cleared;
    cleared.reserve(shown.size());
    for (const std::string_view id : shown) {
        cleared.push_back({.elementId = id, .highlighted = std::nullopt});
    }
    checkCompleted(finish(session, session.clearAll()), cleared);
    CHECK(overlayCount(session.frame()) == 0);
    for (const std::string_view id : shown) {
        checkReported(session, id, std::nullopt);
    }
    checkCompleted(finish(session, session.clearAll()), {});
    session.advanceClock(std::chrono::hours(1));
    session.drain();
    CHECK(session.takeEvents().empty());
    CHECK(overlayCount(session.frame()) == 0);

    // Nine requests before one tick: the limit counts what is applied, not what a request saw when it was sent.
    std::vector<Presentation::OperationId> operations;
    operations.reserve(eight.size());
    for (const std::string_view id : eight) {
        operations.push_back(session.perform(id, ActionType::Highlight).operationId);
    }
    const Presentation::OperationId ninthOperation = session.perform(kNinth, ActionType::Highlight).operationId;
    session.drain();
    for (const Presentation::OperationId id : operations) {
        const Presentation::OperationStatusResponse status = session.operation(id);
        CHECK(requireValue(status.result).status == OperationStatus::Completed);
    }
    const Presentation::OperationStatusResponse ninthStatus = session.operation(ninthOperation);
    checkTooMany(requireValue(ninthStatus.result));
    checkShown(session, eight);
    REQUIRE(finish(session, session.clearAll()).record.status == OperationStatus::Completed);
    CHECK(overlayCount(session.frame()) == 0);
}

// ==============================================================================
// SC-033
// ==============================================================================

TEST_CASE("Profundum_PresentationHighlightPixels", "[profundum][presentation]") {
    PresentationSession session;
    VSTGUI::CFrame* frame = session.frame();
    REQUIRE(frame != nullptr);

    // The outline cannot be taken for the token that marks macro targets.
    const VSTGUI::UIDescription* description = session.editor()->getUIDescription();
    REQUIRE(description != nullptr);
    VSTGUI::CColor token;
    REQUIRE(description->getColor("highlight", token));
    CHECK(channelDifference(kOutlineColor, token) >= 48);

    // One element of each type that can be highlighted: tab, section, control, popup, region.
    constexpr std::array<std::string_view, 5> kOneOfEachType{"page.advanced", "section.the_mass", "the_mass.core_depth",
                                                             "the_anchor.anchor_waveform", "the_mass.harmonic_display"};
    for (const int percent : {100, 200}) {
        session.setZoom(percent);
        session.drain();
        const double scale = percent / 100.0;
        RenderedFrame without = renderFrame(frame, scale);
        for (const std::string_view elementId : kOneOfEachType) {
            INFO(elementId << " at zoom " << percent << " %");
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
    }
    session.setZoom(100);
    session.drain();

    // Behind the preset browser: a black layer over the whole editor and, 40 units inside it, an opaque panel
    // (preset_browser_view.cpp, drawBackgroundRect). The element's left edge lies outside the panel, the rest inside.
    constexpr std::string_view kBrowser = "header.preset_browser";
    constexpr std::string_view kBehind = "the_mass.harmonic_display";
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

}} // namespace KRATE_UNITY_ID

#endif  // KRATE_PRESENTATION_API
