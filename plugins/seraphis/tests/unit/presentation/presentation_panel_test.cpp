// Panel cases, SC-008 to SC-010 (specs/krate-demo-phase13/plan.md section 7.2): the drawer through the API, by the
// user, and what a move does to menus, tooltips and highlights.
//
// The expected events are written down by the cases and never asked from the code under test: a model of the state
// starts from the live views (the oracle), and each step of the order in plan section 2.6 is one change of the model.
// The order is popup, tooltip, page, `expanded`, then the terminal event.

#include "presentation_conformance_checks.h"
#include "presentation_oracle.h"
#include "presentation_session.h"
#include "presentation_test_access.h"
#include "presentation_test_window.h"

#include "presentation/presentation_contract.h"
#include "ui/drawer_container.h"
#include "ui/presentation_overlays.h"

#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/cpoint.h"
#include "vstgui/lib/crect.h"
#include "vstgui/lib/cview.h"
#include "vstgui/lib/cviewcontainer.h"
#include "vstgui/lib/events.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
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
using Presentation::ErrorCode;
using Presentation::EventType;
using Presentation::OperationId;
using Presentation::OperationStatus;
using Presentation::PresentationEvent;
using Presentation::PresentationState;
using ::Seraphis::UI::DrawerContainer;

constexpr std::string_view kDrawer = "drawer";
constexpr std::string_view kHandle = "drawer.handle";

/// In the order of the strip.
constexpr std::array<std::string_view, 7> kPageTabs{"page.cloud",  "page.morph", "page.body",    "page.atmos",
                                                    "page.aether", "page.fx",    "page.life_env"};

/// As many highlights as one editor can hold, all on one page of the drawer.
constexpr std::array<std::string_view, 8> kPageHighlights{
    "cloud.cloud_richness", "cloud.cloud_inharmonicity", "cloud.cloud_tilt",   "cloud.cloud_mutation",
    "cloud.cloud_gravity",  "cloud.cloud_drift_depth",   "cloud.cloud_attack", "cloud.cloud_decay"};
constexpr std::string_view kPageTooltip = "cloud.cloud_env_offset_spread.tooltip";

/// What the open drawer covers (spec FR-037).
constexpr std::array<std::string_view, 6> kCoveredByDrawer{"macros.macro_gravity", "macros.macro_dissolve",
                                                           "macros.macro_entropy", "cloud_view.edit_mode",
                                                           "cloud_view.blend",     "cloud_view.tilt"};

enum class MovedBy : std::uint8_t { Api, User };

/// The operation that caused an event; empty for the user.
using Cause = std::optional<OperationId>;

/// The value of an optional that the case needs. A copy: clang-tidy cannot see that a failed REQUIRE ends the case.
template <typename T>
[[nodiscard]] T must(const std::optional<T>& value) {
    REQUIRE(value.has_value());
    return value.value_or(T{});
}

// ==============================================================================
// States and events as text, so that a difference reads as one line
// ==============================================================================

[[nodiscard]] std::string describe(const ElementState& state) {
    std::string text;
    const auto flag = [&text](std::string_view name, const std::optional<bool>& value) {
        if (value.has_value()) {
            text += ' ';
            text += name;
            text += value.value_or(false) ? "=1" : "=0";
        }
    };
    flag("selected", state.selected);
    flag("open", state.open);
    flag("expanded", state.expanded);
    flag("visible", state.visible);
    flag("available", state.available);
    flag("tooltipVisible", state.tooltipVisible);
    if (state.highlighted.has_value()) {
        text += " highlighted=" + state.highlighted->style;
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
    lines.push_back("selectedTab " + state.selectedTab.value_or("none"));  // always none (DS2)
    for (const Presentation::ElementStateEntry& entry : state.elements) {
        lines.push_back(entry.elementId + describe(entry.state));
    }
    return lines;
}

[[nodiscard]] std::string causeText(const Cause& cause) {
    return cause.has_value() ? " by operation " + std::to_string(cause.value_or(0)) : std::string(" by the user");
}

[[nodiscard]] std::string stateLine(EventType type, const std::string& elementId, const ElementState& state,
                                    const Cause& cause) {
    return std::string(Presentation::toWireName(type)) + " " + elementId + causeText(cause) + ":" + describe(state);
}

[[nodiscard]] std::string terminalLine(EventType type, OperationStatus status, const Cause& cause,
                                       const std::string& error) {
    return std::string(Presentation::toWireName(type)) + " " + std::string(Presentation::toWireName(status)) +
           causeText(cause) + error;
}

[[nodiscard]] std::string errorText(ErrorCode code, std::string_view reason) {
    return ": " + std::string(Presentation::toWireName(code)) + " " + std::string(reason);
}

[[nodiscard]] bool isTerminal(const PresentationEvent& event) {
    return event.type == EventType::ActionCompleted || event.type == EventType::ActionFailed;
}

/// The same forms for an event that arrived.
[[nodiscard]] std::string describe(const PresentationEvent& event) {
    if (isTerminal(event)) {
        std::string error;
        if (event.error.has_value()) {
            error = errorText(event.error->code, event.error->reason.value_or("(no reason)"));
        }
        return terminalLine(event.type, event.status.value_or(OperationStatus::Accepted), event.operationId, error);
    }
    return stateLine(event.type, event.elementId.value_or("(no element)"), event.state.value_or(ElementState{}),
                     event.operationId);
}

/// Reports the first difference only: a page change has many events.
void checkSameLines(std::string_view what, const std::vector<std::string>& actual,
                    const std::vector<std::string>& expected) {
    const auto [actualAt, expectedAt] = std::ranges::mismatch(actual, expected);
    INFO(what << ": " << actual.size() << " lines, expected " << expected.size() << "; first difference at line "
              << (actualAt - actual.begin()));
    INFO("  actual:   " << (actualAt == actual.end() ? std::string("(end)") : *actualAt));
    INFO("  expected: " << (expectedAt == expected.end() ? std::string("(end)") : *expectedAt));
    const bool same = actualAt == actual.end() && expectedAt == expected.end();
    CHECK(same);
}

[[nodiscard]] ElementState& stateOf(PresentationState& state, std::string_view elementId) {
    const auto found = std::ranges::find(state.elements, elementId, &Presentation::ElementStateEntry::elementId);
    INFO("element " << elementId);
    REQUIRE(found != state.elements.end());
    return found->state;
}

// ==============================================================================
// The live drawer
// ==============================================================================

[[nodiscard]] DrawerContainer& drawerOf(PresentationSession& session) {
    auto* const drawer = dynamic_cast<DrawerContainer*>(viewOf(session, kDrawer));
    REQUIRE(drawer != nullptr);
    return *drawer;
}

/// 1 = the chevron says open.
[[nodiscard]] float handleValue(PresentationSession& session) {
    const auto* const handle = dynamic_cast<VSTGUI::CControl*>(viewOf(session, kHandle));
    REQUIRE(handle != nullptr);
    return handle->getValue();
}

/// Exactly, not nearly: setOpen stores the constant.
[[nodiscard]] bool isAt(const VSTGUI::CRect& rect, bool open) {
    return rect == (open ? DrawerContainer::kOpenRect : DrawerContainer::kCollapsedRect);
}

void checkDrawer(PresentationSession& session, bool open) {
    INFO("the drawer has to be " << (open ? "open" : "collapsed"));
    const DrawerContainer& drawer = drawerOf(session);
    CAPTURE(drawer.getViewSize().top, drawer.getViewSize().bottom);
    CHECK(isAt(drawer.getViewSize(), open));
    CHECK(drawer.isOpen() == open);
}

/// After a move by the API the chevron shows where the drawer is (FR-025).
void checkDrawerAndHandle(PresentationSession& session, bool open) {
    checkDrawer(session, open);
    CHECK(handleValue(session) == (open ? 1.0F : 0.0F));
}

// ==============================================================================
// Requests
// ==============================================================================

/// Events need an agreed version.
void agreeOnVersion(PresentationSession& session) {
    const Presentation::NegotiateResponse negotiated = session.negotiate();
    REQUIRE(negotiated.result.has_value());
}

[[nodiscard]] OperationId accepted(const Presentation::ActionResponse& response) {
    REQUIRE_FALSE(response.error.has_value());
    REQUIRE(response.status == OperationStatus::Accepted);
    return response.operationId;
}

/// Performs an action of a preparation and drains until it has completed.
void performAndSettle(PresentationSession& session, std::string_view elementId, ActionType action) {
    INFO("perform " << Presentation::toWireName(action) << " on " << elementId);
    const Presentation::ActionResponse response = session.perform(elementId, action);
    REQUIRE_FALSE(response.error.has_value());
    const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(10);  // stops a hang, not a bar
    OperationStatus status = response.status;
    while ((status == OperationStatus::Accepted || status == OperationStatus::Pending) &&
           std::chrono::steady_clock::now() < limit) {
        session.drain();
        status = must(session.operation(response.operationId).result).status;
    }
    REQUIRE(status == OperationStatus::Completed);
}

[[nodiscard]] ActionType moveAction(bool open) { return open ? ActionType::Expand : ActionType::Collapse; }

/// Asks for a move of the drawer, which must be on the other side, and drains once. Returns the operation.
[[nodiscard]] Cause moveDrawer(PresentationSession& session, bool open, MovedBy by) {
    REQUIRE(drawerOf(session).isOpen() != open);
    Cause cause;
    if (by == MovedBy::Api) {
        cause = accepted(session.perform(kDrawer, moveAction(open)));
    } else {
        userPressHandle(session);
    }
    session.drain();
    return cause;
}

// ==============================================================================
// The expected events of a step
// ==============================================================================

/// Usage: construct it, make the change, drain once, write down what must have happened, verify(). Construct it while
/// every highlight is drawn: the model starts from the live views, and they show no other.
class PanelScript {
public:
    explicit PanelScript(PresentationSession& session) : session_(session) {
        session.drain();
        static_cast<void>(session.takeEvents());  // those of the preparation
        model_ = readViews(session);
    }

    void popupClosed(std::string_view id, const Cause& cause) {
        change(id, cause, [](ElementState& state) { state.open = false; });
    }
    void tooltipHidden(std::string_view id, const Cause& cause) {
        change(id, cause, [](ElementState& state) { state.tooltipVisible = false; });
    }
    void expanded(bool value, const Cause& cause) {
        change(kDrawer, cause, [value](ElementState& state) { state.expanded = value; });
    }
    /// The page change alone: `expanded` keeps the value it had.
    void pageSelected(std::string_view tab, const Cause& cause) {
        REQUIRE_FALSE(must(stateOf(model_, tab).selected));
        PresentationState after = readViews(session_);
        REQUIRE(must(stateOf(after, tab).selected));
        stateOf(after, kDrawer).expanded = stateOf(model_, kDrawer).expanded;
        advanceTo(std::move(after), cause);
    }

    /// Writes nothing for a change by the user, which has no operation.
    void completed(const Cause& cause) {
        if (cause.has_value()) {
            expected_.push_back(terminalLine(EventType::ActionCompleted, OperationStatus::Completed, cause, ""));
        }
    }
    void failed(OperationId id, std::string_view reason) {
        expected_.push_back(terminalLine(EventType::ActionFailed, OperationStatus::Failed, id,
                                         errorText(ErrorCode::ActionExecutionFailed, reason)));
    }

    /// The events are exactly those written down, the reported state is the model, the live views show the model, and
    /// nothing comes later.
    void verify() {
        const std::vector<PresentationEvent> events = decodeEvents(session_.takeEvents());
        std::vector<std::string> actual;
        actual.reserve(events.size());
        for (std::size_t i = 0; i < events.size(); ++i) {
            const bool numbered = i == 0 || events[i].sequence == events[i - 1].sequence + 1;
            CHECK(numbered);
            actual.push_back(describe(events[i]));
        }
        checkSameLines("the events", actual, expected_);
        expected_.clear();

        checkSameLines("the reported state", describe(must(session_.state().result).state), describe(model_));
        checkSameLines("the live views", describe(readViews(session_)), describe(asDrawn()));

        session_.drain();
        CHECK(session_.takeEvents().empty());
    }

private:
    template <typename Change>
    void change(std::string_view id, const Cause& cause, const Change& apply) {
        PresentationState after = model_;
        ElementState& state = stateOf(after, id);
        const std::string before = describe(state);
        apply(state);
        const bool changes = describe(state) != before;
        REQUIRE(changes);  // a step that changes nothing would expect nothing
        advanceTo(std::move(after), cause);
    }

    /// Writes down the state events of one step, by the contract's emission rules 1 and 2.
    void advanceTo(PresentationState after, const Cause& cause) {
        REQUIRE(after.elements.size() == model_.elements.size());
        for (std::size_t i = 0; i < after.elements.size(); ++i) {
            const std::string& id = after.elements[i].elementId;
            const ElementState& was = model_.elements[i].state;
            const ElementState& is = after.elements[i].state;
            if (describe(was) == describe(is)) {
                continue;
            }
            expected_.push_back(stateLine(EventType::PresentationStateChanged, id, is, cause));
            if (is.selected.value_or(false) && !was.selected.value_or(false)) {
                expected_.push_back(stateLine(EventType::SelectedTabChanged, id, is, cause));
            }
            if (is.visible != was.visible || is.available != was.available) {
                expected_.push_back(stateLine(EventType::ElementVisibilityChanged, id, is, cause));
            }
        }
        model_ = std::move(after);
    }

    /// The model without the highlights that the drawer hides now: the live views cannot show those.
    [[nodiscard]] PresentationState asDrawn() const {
        PresentationState drawn = model_;
        for (Presentation::ElementStateEntry& entry : drawn.elements) {
            if (entry.state.highlighted.has_value() && expectedShownPart(session_, entry.elementId).isEmpty()) {
                entry.state.highlighted.reset();
            }
        }
        return drawn;
    }

    PresentationSession& session_;  // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members): bound to it for life
    PresentationState model_;
    std::vector<std::string> expected_;
};

// ==============================================================================
// Inside the event receiver
// ==============================================================================

/// What held while the plugin was still delivering a terminal event.
struct Arrival {
    OperationId operationId = 0;
    VSTGUI::CRect drawerRect;
    bool drawerIsOpen = false;
    std::optional<bool> reportedExpanded;  // from a state query made inside the receiver
};

/// Looks at the drawer inside each terminal event, for as long as it lives. A failed REQUIRE in the receiver is
/// recorded by Catch2, and the host adapter keeps its exception from the plugin; the arrival is then missing.
class DrawerWatch {
public:
    explicit DrawerWatch(PresentationSession& session) : session_(session) {
        const DrawerContainer* const drawer = &drawerOf(session);
        session.setEventObserver([this, drawer](const std::string& document) {
            for (const PresentationEvent& event : decodeEvents({document})) {
                if (!isTerminal(event)) {
                    continue;
                }
                Arrival arrival;
                arrival.operationId = event.operationId.value_or(0);
                arrival.drawerRect = drawer->getViewSize();
                arrival.drawerIsOpen = drawer->isOpen();
                const std::vector<std::string> drawerOnly{std::string(kDrawer)};
                PresentationState state = must(session_.state(drawerOnly).result).state;
                arrival.reportedExpanded = stateOf(state, kDrawer).expanded;
                arrivals_.push_back(arrival);
            }
        });
    }
    ~DrawerWatch() { session_.setEventObserver({}); }
    DrawerWatch(const DrawerWatch&) = delete;
    DrawerWatch& operator=(const DrawerWatch&) = delete;
    DrawerWatch(DrawerWatch&&) = delete;
    DrawerWatch& operator=(DrawerWatch&&) = delete;

    /// The operation's one terminal event arrived when the drawer was already there and already reported there.
    void checkArrived(OperationId operationId, bool open) const {
        REQUIRE(arrivals_.size() == 1);
        const Arrival& arrival = arrivals_.front();
        CHECK(arrival.operationId == operationId);
        CAPTURE(arrival.drawerRect.top, arrival.drawerRect.bottom);
        CHECK(isAt(arrival.drawerRect, open));
        CHECK(arrival.drawerIsOpen == open);
        CHECK(must(arrival.reportedExpanded) == open);
    }

private:
    PresentationSession& session_;  // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members): bound to it for life
    std::vector<Arrival> arrivals_;
};

// ==============================================================================
// Steps of SC-008
// ==============================================================================

/// The common check reaches the session through these. An editor that is already open stays the open one.
[[nodiscard]] ConformanceHooks hooksFor(PresentationSession& session) {
    ConformanceHooks hooks;
    hooks.openEditor = [&session] {
        if (session.editor() == nullptr) {
            const bool opened = session.openEditor();
            REQUIRE(opened);
        }
    };
    hooks.closeEditor = [&session] { session.closeEditor(); };
    hooks.drain = [&session] { session.drain(); };
    hooks.transport = [&session] { return session.transport(); };
    hooks.readViews = [&session] { return readViews(session); };
    hooks.takeEvents = [&session] { return decodeEvents(session.takeEvents()); };
    hooks.observeEvents = [&session](std::function<void(const PresentationEvent&)> observer) {
        if (!observer) {
            session.setEventObserver({});
            return;
        }
        session.setEventObserver([observer = std::move(observer)](const std::string& document) {
            for (const PresentationEvent& event : decodeEvents({document})) {
                observer(event);
            }
        });
    };
    return hooks;
}

/// One move through the API, then the same request again, which is a no-op success.
void checkMoveAndRepeat(PresentationSession& session, bool open) {
    INFO(Presentation::toWireName(moveAction(open)));
    PanelScript script(session);
    {
        const DrawerWatch watch(session);
        const OperationId moved = must(moveDrawer(session, open, MovedBy::Api));
        watch.checkArrived(moved, open);
        script.expanded(open, moved);
        script.completed(moved);
        script.verify();
        CHECK(must(session.operation(moved).result).status == OperationStatus::Completed);
        checkDrawerAndHandle(session, open);
    }

    const DrawerWatch watch(session);
    const OperationId repeated = accepted(session.perform(kDrawer, moveAction(open)));
    session.drain();
    watch.checkArrived(repeated, open);
    script.completed(repeated);
    script.verify();
    checkDrawerAndHandle(session, open);
}

/// With the drawer held, the move fails, and state and handle say where the drawer really is.
void checkHeldDrawer(PresentationSession& session, bool open) {
    INFO(Presentation::toWireName(moveAction(open)) << " with the drawer held");
    PanelScript script(session);
    const DrawerWatch watch(session);
    ::Seraphis::PresentationTestAccess::seams(session.controller()).holdDrawer = true;
    const OperationId held = must(moveDrawer(session, open, MovedBy::Api));
    ::Seraphis::PresentationTestAccess::seams(session.controller()).holdDrawer = false;

    watch.checkArrived(held, !open);
    script.failed(held, "panel_not_moved");
    script.verify();
    const Presentation::OperationRecord record = must(session.operation(held).result);
    CHECK(record.status == OperationStatus::Failed);
    CHECK(must(record.error).code == ErrorCode::ActionExecutionFailed);
    CHECK(must(record.error).reason.value_or("(no reason)") == "panel_not_moved");
    checkDrawerAndHandle(session, !open);
}

/// A tab press opens the collapsed drawer and leaves the handle at 0, as in the published plugin (spec, Review note 8).
void openByTabPress(PresentationSession& session, int tab) {
    REQUIRE_FALSE(drawerOf(session).isOpen());
    REQUIRE(handleValue(session) == 0.0F);
    userPressTab(session, tab);
    session.drain();
    REQUIRE(drawerOf(session).isOpen());
    REQUIRE(handleValue(session) == 0.0F);  // wrong now
}

/// The handle press that then collapses the drawer sets the handle to 1.
void collapseAfterTabPress(PresentationSession& session) {
    static_cast<void>(moveDrawer(session, false, MovedBy::User));
    REQUIRE_FALSE(drawerOf(session).isOpen());
    REQUIRE(handleValue(session) == 1.0F);  // wrong again
}

// ==============================================================================
// Steps of SC-010
// ==============================================================================

/// What shows on one page of the open drawer; "" and empty = nothing.
struct Shown {
    std::string_view menu;
    std::string_view tooltip;
    std::span<const std::string_view> highlights;
};

[[nodiscard]] std::string_view parentOf(std::string_view elementId) {
    const auto found = std::ranges::find(kOracleElements, elementId, &OracleElement::id);
    INFO("element " << elementId);
    REQUIRE(found != kOracleElements.end());
    return found->parent;
}

/// The 12 option menus on the pages of the drawer.
[[nodiscard]] std::vector<std::string_view> drawerMenus() {
    std::vector<std::string_view> menus;
    for (const OracleElement& element : kOracleElements) {
        if (element.type == Presentation::ElementType::Popup && element.place != ::Seraphis::ViewPlace::Surface) {
            menus.push_back(element.id);
        }
    }
    REQUIRE(menus.size() == 12);
    return menus;
}

/// Opens the drawer and shows `shown` on `page`, the menu last because it lies on top.
void show(PresentationSession& session, std::string_view page, const Shown& shown) {
    performAndSettle(session, kDrawer, ActionType::Expand);
    performAndSettle(session, page, ActionType::Select);
    for (const std::string_view id : shown.highlights) {
        performAndSettle(session, id, ActionType::Highlight);
    }
    if (!shown.tooltip.empty()) {
        performAndSettle(session, shown.tooltip, ActionType::ShowTooltip);
    }
    if (!shown.menu.empty()) {
        performAndSettle(session, shown.menu, ActionType::Open);
    }
    const bool tooltipShows = tooltipView(session.frame()) != nullptr;
    const bool menuShows = session.frame()->getModalView() != nullptr;
    REQUIRE(overlayRects(session.frame()).size() == shown.highlights.size());
    REQUIRE(tooltipShows == !shown.tooltip.empty());
    REQUIRE(menuShows == !shown.menu.empty());
}

/// A collapse takes the menu, then the tooltip, and only then moves. The highlights stay in the state, undrawn, and are
/// drawn again when the drawer opens. Leaves the drawer collapsed and nothing on it.
void checkCollapse(PresentationSession& session, std::string_view page, const Shown& shown, MovedBy by) {
    INFO("collapse by the " << (by == MovedBy::Api ? "API" : "user") << " on " << page << " with menu '" << shown.menu
                            << "', tooltip '" << shown.tooltip << "' and " << shown.highlights.size()
                            << " highlights");
    show(session, page, shown);
    PanelScript script(session);

    const Cause cause = moveDrawer(session, false, by);
    const bool menuGone = session.frame()->getModalView() == nullptr;
    const bool tooltipGone = tooltipView(session.frame()) == nullptr;
    CHECK(menuGone);
    CHECK(tooltipGone);
    CHECK(overlayRects(session.frame()).empty());
    checkDrawer(session, false);
    if (!shown.menu.empty()) {
        script.popupClosed(shown.menu, cause);
    }
    if (!shown.tooltip.empty()) {
        script.tooltipHidden(shown.tooltip, cause);
    }
    script.expanded(false, cause);
    script.completed(cause);
    script.verify();  // the model still holds every highlight, and so must the reported state

    if (!shown.highlights.empty()) {
        const Cause reopened = moveDrawer(session, true, MovedBy::Api);
        script.expanded(true, reopened);
        script.completed(reopened);
        script.verify();
        CHECK(overlayRects(session.frame()).size() == shown.highlights.size());
        for (const std::string_view id : shown.highlights) {
            performAndSettle(session, id, ActionType::ClearHighlight);
        }
        performAndSettle(session, kDrawer, ActionType::Collapse);
    }
}

/// The tooltip of an element that the collapsed strip still shows: it stays and follows its element.
void checkTooltipStays(PresentationSession& session, std::string_view elementId, MovedBy by) {
    const std::string tooltip = std::string(elementId) + ".tooltip";
    INFO(tooltip << ", collapse by the " << (by == MovedBy::Api ? "API" : "user"));
    show(session, kPageTabs[0], {.menu = "", .tooltip = tooltip, .highlights = {}});
    PanelScript script(session);

    const Cause cause = moveDrawer(session, false, by);
    script.expanded(false, cause);
    script.completed(cause);
    script.verify();
    checkDrawer(session, false);

    const ::Seraphis::UI::PresentationTooltipView* const view = tooltipView(session.frame());
    const bool stays = view != nullptr;
    REQUIRE(stays);
    const VSTGUI::CRect box = view->getViewSize();
    const VSTGUI::CRect element = expectedRect(session, elementId);
    CAPTURE(box.top, box.bottom, element.top, element.bottom);
    // Directly above or below the element where it is now, by the tooltip's gap (plan section 3.9).
    CHECK(std::max(box.top - element.bottom, element.top - box.bottom) == Catch::Approx(2.0).margin(0.01));

    performAndSettle(session, tooltip, ActionType::HideTooltip);
}

/// A popup outside the drawer: the collapse reports nothing but itself.
void checkPopupStays(PresentationSession& session, std::string_view popup) {
    INFO(popup << " stays open");
    performAndSettle(session, kDrawer, ActionType::Expand);
    performAndSettle(session, popup, ActionType::Open);
    const VSTGUI::CView* const modal = session.frame()->getModalView();
    const std::size_t browsers = browserCount(session.frame());
    PanelScript script(session);

    const Cause cause = moveDrawer(session, false, MovedBy::Api);
    script.expanded(false, cause);
    script.completed(cause);
    script.verify();
    checkDrawer(session, false);
    const bool sameModal = session.frame()->getModalView() == modal;
    CHECK(sameModal);
    CHECK(browserCount(session.frame()) == browsers);
    PresentationState reported = must(session.state().result).state;
    CHECK(must(stateOf(reported, popup).open));

    performAndSettle(session, popup, ActionType::Close);
}

/// A point of the handle, in design coordinates, that the open menu leaves free.
[[nodiscard]] VSTGUI::CPoint freePointOnHandle(PresentationSession& session) {
    VSTGUI::CView* const modal = session.frame()->getModalView();
    REQUIRE(modal != nullptr);
    const VSTGUI::CViewContainer* const container = modal->asViewContainer();  // covers the frame
    REQUIRE(container != nullptr);
    const VSTGUI::CView* const menu = container->getView(0);
    REQUIRE(menu != nullptr);

    const VSTGUI::CRect handle = expectedShownPart(session, kHandle);
    REQUIRE_FALSE(handle.isEmpty());
    const VSTGUI::CCoord middle = (handle.top + handle.bottom) / 2.0;
    const std::array<VSTGUI::CPoint, 3> points{VSTGUI::CPoint((handle.left + handle.right) / 2.0, middle),
                                               VSTGUI::CPoint(handle.left + 2.0, middle),
                                               VSTGUI::CPoint(handle.right - 2.0, middle)};
    const auto freePoint = std::ranges::find_if(
        points, [&](const VSTGUI::CPoint& point) { return !menu->getViewSize().pointInside(point); });
    INFO("the menu must leave a point of the handle free");
    REQUIRE(freePoint != points.end());
    return *freePoint;
}

/// FR-026: the open menu takes a click on the handle. It closes, and the handle never sees the click.
void checkClickOnHandle(PresentationSession& session, std::string_view menu) {
    INFO("a click on the handle while " << menu << " is open");
    show(session, parentOf(menu), {.menu = menu, .tooltip = "", .highlights = {}});
    PanelScript script(session);

    // The editor is at 100 %, so design coordinates are the frame's own.
    VSTGUI::MouseDownEvent click(freePointOnHandle(session), VSTGUI::MouseButton::Left);
    session.frame()->dispatchEvent(click);
    const bool consumed = click.consumed;
    CHECK(consumed);
    const bool gone = pumpUntil([&session] { return session.frame()->getModalView() == nullptr; });
    REQUIRE(gone);  // the menu has faded out
    session.drain();

    script.popupClosed(menu, std::nullopt);
    script.verify();
    checkDrawerAndHandle(session, true);
    CHECK(session.edits().empty());
}

}  // namespace

// ==============================================================================
// SC-008
// ==============================================================================

TEST_CASE("Seraphis_PresentationPanel", "[seraphis][presentation]") {
    PresentationSession session;

    SECTION("the common panel check") { checkPanel(hooksFor(session)); }

    SECTION("expand and collapse on each page") {
        agreeOnVersion(session);
        checkDrawerAndHandle(session, false);
        for (const std::string_view page : kPageTabs) {
            INFO("on " << page);
            performAndSettle(session, page, ActionType::Select);
            checkMoveAndRepeat(session, true);
            checkMoveAndRepeat(session, false);
        }
    }

    // The handle is wrong before each request, so that it agrees with the drawer afterwards is the request's work.
    SECTION("a drawer that does not move") {
        agreeOnVersion(session);
        openByTabPress(session, 1);
        checkHeldDrawer(session, false);

        performAndSettle(session, kDrawer, ActionType::Collapse);
        openByTabPress(session, 2);
        collapseAfterTabPress(session);
        checkHeldDrawer(session, true);
    }

    SECTION("a reset sets the handle right without a state event") {
        agreeOnVersion(session);
        performAndSettle(session, kPageTabs[1], ActionType::Select);
        openByTabPress(session, 0);  // the default page, so nothing else is left for the reset to change
        collapseAfterTabPress(session);

        PanelScript script(session);
        const OperationId reset = accepted(session.reset());
        session.drain();
        script.completed(reset);
        script.verify();
        checkDrawerAndHandle(session, false);
    }

    CHECK(session.edits().empty());  // FR-024
}

// ==============================================================================
// SC-009
// ==============================================================================

TEST_CASE("Seraphis_PresentationPanelByUser", "[seraphis][presentation]") {
    PresentationSession session;
    agreeOnVersion(session);

    SECTION("the handle") {
        for (const bool open : {true, false, true}) {
            INFO("the handle press has to " << (open ? "open" : "collapse"));
            PanelScript script(session);
            const Cause none = moveDrawer(session, open, MovedBy::User);  // one drain
            script.expanded(open, none);
            script.verify();
            checkDrawer(session, open);
        }
    }

    SECTION("a tab on the collapsed drawer selects and opens") {
        for (const int tab : {1, 2, 3, 4, 5, 6, 0}) {
            const std::string_view page = kPageTabs.at(static_cast<std::size_t>(tab));
            INFO("press " << page);
            checkDrawer(session, false);
            PanelScript script(session);
            userPressTab(session, tab);
            session.drain();
            script.pageSelected(page, std::nullopt);
            script.expanded(true, std::nullopt);
            script.verify();
            checkDrawer(session, true);
            CHECK(drawerOf(session).activeTab() == tab);

            static_cast<void>(moveDrawer(session, false, MovedBy::User));
        }
    }

    CHECK(session.edits().empty());
}

// ==============================================================================
// SC-010
// ==============================================================================

TEST_CASE("Seraphis_PresentationPanelSideEffects", "[seraphis][presentation]") {
    PresentationSession session;
    agreeOnVersion(session);

    SECTION("collapse with each drawer menu open") {
        for (const std::string_view menu : drawerMenus()) {
            checkCollapse(session, parentOf(menu), {.menu = menu, .tooltip = "", .highlights = {}}, MovedBy::Api);
        }
    }

    SECTION("collapse with a tooltip of a drawer element") {
        for (const MovedBy by : {MovedBy::Api, MovedBy::User}) {
            checkCollapse(session, kPageTabs[0], {.menu = "", .tooltip = kPageTooltip, .highlights = {}}, by);
        }
    }

    SECTION("collapse with 8 highlights") {
        for (const MovedBy by : {MovedBy::Api, MovedBy::User}) {
            checkCollapse(session, kPageTabs[0], {.menu = "", .tooltip = "", .highlights = kPageHighlights}, by);
        }
    }

    SECTION("collapse with a menu, a tooltip and a highlight at once") {
        constexpr std::array<std::string_view, 1> kMorphHighlight{"morph.morph_bloom"};
        checkCollapse(session, kPageTabs[1],
                      {.menu = "morph.morph_travel_mode",
                       .tooltip = "morph.morph_entropy.tooltip",
                       .highlights = kMorphHighlight},
                      MovedBy::Api);
    }

    SECTION("what the collapsed drawer still shows keeps its tooltip") {
        for (const MovedBy by : {MovedBy::Api, MovedBy::User}) {
            checkTooltipStays(session, kHandle, by);
            checkTooltipStays(session, "drawer.tab_switch", by);
        }
    }

    SECTION("a popup outside the drawer stays open") {
        checkPopupStays(session, "header.global_polyphony");
        checkPopupStays(session, "header.global_seed");
        checkPopupStays(session, "header.preset_browser");
    }

    SECTION("expand hides the tooltip of an element that it covers") {
        for (const std::string_view element : kCoveredByDrawer) {
            const std::string tooltip = std::string(element) + ".tooltip";
            INFO(tooltip);
            performAndSettle(session, tooltip, ActionType::ShowTooltip);
            const bool shows = tooltipView(session.frame()) != nullptr;
            REQUIRE(shows);
            PanelScript script(session);

            const Cause cause = moveDrawer(session, true, MovedBy::Api);
            const bool hidden = tooltipView(session.frame()) == nullptr;
            CHECK(hidden);
            script.tooltipHidden(tooltip, cause);
            script.expanded(true, cause);
            script.completed(cause);
            script.verify();
            checkDrawer(session, true);

            performAndSettle(session, kDrawer, ActionType::Collapse);
        }
    }

    SECTION("a click on the handle while a drawer menu is open") {
        for (const std::string_view menu : drawerMenus()) {
            checkClickOnHandle(session, menu);
        }
    }

    CHECK(session.edits().empty());
}

}} // namespace KRATE_UNITY_ID

#endif  // KRATE_PRESENTATION_API
