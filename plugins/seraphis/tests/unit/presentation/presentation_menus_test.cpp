// Krate Demo Phase 13: the option menus of the Presentation API (SC-016, SC-017; FR-031, FR-033, plan section 7.2).
//
// All 14 menus, through the real transport. Fades run in real time (120 ms in, 240 ms out), so each criterion is spread
// over several cases with a suffix; together they are Seraphis_PresentationOptionMenus and
// Seraphis_PresentationMenuPicks. User-side changes are the oracle's direct calls on the live views.

#include "presentation_oracle.h"
#include "presentation_session.h"
#include "presentation_test_access.h"
#include "presentation_test_window.h"

#include "presentation/presentation_contract.h"
#include "ui/drawer_container.h"
#include "ui/preset_browser_view.h"

#include "pluginterfaces/vst/vsttypes.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/coptionmenu.h"
#include "vstgui/lib/crect.h"
#include "vstgui/lib/cview.h"
#include "vstgui/lib/cviewcontainer.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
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

using namespace SeraphisTest;

namespace {

using Presentation::ActionType;
using Presentation::EventType;
using Presentation::OperationId;
using Presentation::OperationStatus;
using Presentation::PresentationEvent;
using ::Seraphis::UI::DrawerContainer;
using Events = std::vector<PresentationEvent>;

constexpr std::string_view kPresetBrowser = "header.preset_browser";
constexpr std::string_view kDrawerId = "drawer";
constexpr std::size_t kMenuCount = 14;

/// Longer than a menu's fade-out: what a finished pick could still send has arrived by then.
constexpr std::chrono::milliseconds kPastTheFade{300};

enum class OpenedBy : std::uint8_t { Api, User };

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

// ---- Where a menu is ----

/// The 14 option menus: every popup but the preset browser.
[[nodiscard]] std::vector<OracleElement> optionMenus() {
    std::vector<OracleElement> menus;
    std::ranges::copy_if(kOracleElements, std::back_inserter(menus), [](const OracleElement& element) {
        return element.type == Presentation::ElementType::Popup && element.id != kPresetBrowser;
    });
    REQUIRE(menus.size() == kMenuCount);
    return menus;
}

/// The menu's page, or -1 for one in the header, which shows on every page and in both drawer positions.
[[nodiscard]] int pageOf(const OracleElement& menu) {
    const auto tab = std::ranges::find_if(kOracleElements, [&menu](const OracleElement& element) {
        return element.type == Presentation::ElementType::Tab && element.id == menu.parent;
    });
    return tab == kOracleElements.end() ? -1 : tab->segment;
}

[[nodiscard]] bool isInHeader(const OracleElement& menu) { return pageOf(menu) < 0; }

/// The identifier of the tab that selects `page`.
[[nodiscard]] std::string_view tabOf(int page) {
    const auto tab = std::ranges::find_if(kOracleElements, [page](const OracleElement& element) {
        return element.type == Presentation::ElementType::Tab && element.segment == page;
    });
    REQUIRE(tab != kOracleElements.end());
    return tab->id;
}

[[nodiscard]] const DrawerContainer& drawerOf(PresentationSession& session) {
    const auto* drawer = dynamic_cast<const DrawerContainer*>(viewOf(session, kDrawerId));
    REQUIRE(drawer != nullptr);
    return *drawer;
}

/// Opens the drawer, shows the menu's page and forgets the events of getting there. A header menu gets an open drawer
/// too, so that a collapse has something to do.
void showSurfaceOf(PresentationSession& session, const OracleElement& menu) {
    const DrawerContainer& drawer = drawerOf(session);
    if (!drawer.isOpen()) {
        userPressHandle(session);
    }
    if (!isInHeader(menu) && drawer.activeTab() != pageOf(menu)) {
        userPressTab(session, pageOf(menu));
    }
    REQUIRE(drawer.isOpen());
    session.drain();
    static_cast<void>(session.takeEvents());
}

/// Another menu that shows together with this one: of the same page, or of the header when the page has no second one.
[[nodiscard]] std::string_view neighbourOf(const OracleElement& menu) {
    const std::vector<OracleElement> menus = optionMenus();
    auto found = std::ranges::find_if(menus, [&menu](const OracleElement& other) {
        return other.id != menu.id && pageOf(other) == pageOf(menu);
    });
    if (found == menus.end()) {
        found = std::ranges::find_if(menus, isInHeader);
    }
    REQUIRE(found != menus.end());
    return found->id;  // of the constant table, so it outlives the copy
}

// ---- What the frame shows and the API reports ----

/// The open menu's own view: the first child of the modal container, which covers the frame. nullptr when none is open.
[[nodiscard]] const VSTGUI::CView* shownMenu(const VSTGUI::CFrame* frame) {
    VSTGUI::CView* modal = frame->getModalView();
    const VSTGUI::CViewContainer* container = modal == nullptr ? nullptr : modal->asViewContainer();
    return container == nullptr ? nullptr : container->getView(0);
}

[[nodiscard]] bool reportedOpen(PresentationSession& session, std::string_view elementId) {
    const Presentation::StateResponse response = session.state(std::vector<std::string>{std::string(elementId)});
    const Presentation::PresentationState& state = valueOf(response.result).state;
    REQUIRE(state.elements.size() == 1);
    CHECK(state.elements.front().elementId == elementId);
    return valueOf(state.elements.front().state.open);
}

/// The frame holds one preset browser, and it is open.
void checkBrowserShows(PresentationSession& session) {
    CHECK(browserCount(session.frame()) == 1);
    const Krate::Plugins::PresetBrowserView* browser = session.controller().presetBrowserForTest();
    REQUIRE(browser != nullptr);
    CHECK(browser->isOpen());
}

void checkInsideFrame(const VSTGUI::CFrame* frame) {
    const VSTGUI::CView* menuView = shownMenu(frame);
    REQUIRE(menuView != nullptr);
    const VSTGUI::CRect menuRect = menuView->translateToGlobal(menuView->getViewSize());
    const VSTGUI::CRect frameRect = frame->getViewSize();
    CHECK_FALSE(menuRect.isEmpty());
    CHECK(menuRect.left >= frameRect.left);
    CHECK(menuRect.top >= frameRect.top);
    CHECK(menuRect.right <= frameRect.right);
    CHECK(menuRect.bottom <= frameRect.bottom);
}

// ---- Events ----

[[nodiscard]] bool isTerminal(const PresentationEvent& event) {
    return event.type == EventType::ActionCompleted || event.type == EventType::ActionFailed;
}

/// The position of the operation's terminal event, or -1.
[[nodiscard]] std::ptrdiff_t terminalIndex(const Events& events, OperationId operationId) {
    const auto found = std::ranges::find_if(events, [operationId](const PresentationEvent& event) {
        return isTerminal(event) && event.operationId == operationId;
    });
    return found == events.end() ? -1 : found - events.begin();
}

/// The position of the event that reports the popup open or closed because of `operationId` (none = a user-side
/// change), or -1.
[[nodiscard]] std::ptrdiff_t popupIndex(const Events& events, std::string_view elementId, bool open,
                                        const std::optional<OperationId>& operationId) {
    const auto found = std::ranges::find_if(events, [&](const PresentationEvent& event) {
        return event.type == EventType::PresentationStateChanged && event.elementId == elementId &&
               event.operationId == operationId && event.state.has_value() && event.state->open == open;
    });
    return found == events.end() ? -1 : found - events.begin();
}

/// FR-033: the first popup is reported closed, then the second one open, both with the same cause.
void checkHandOver(const Events& events, std::string_view first, std::string_view second,
                   const std::optional<OperationId>& operationId) {
    INFO("from " << first << " to " << second);
    const std::ptrdiff_t closed = popupIndex(events, first, false, operationId);
    const std::ptrdiff_t opened = popupIndex(events, second, true, operationId);
    CHECK(closed >= 0);
    CHECK(opened > closed);
}

/// An operation that has ended: every event up to then, and what the frame showed at the first look after its terminal
/// event, before any other message ran.
struct Outcome {
    Events events;
    const VSTGUI::CView* modalView = nullptr;  // compared only
    float menuAlpha = 0.0F;                    // 0 = no menu
};

[[nodiscard]] Outcome waitForEnd(PresentationSession& session, OperationId operationId) {
    Outcome outcome;
    const bool ended = pumpUntil([&] {
        for (PresentationEvent& event : decodeEvents(session.takeEvents())) {
            outcome.events.push_back(std::move(event));
        }
        if (terminalIndex(outcome.events, operationId) < 0) {
            return false;
        }
        const VSTGUI::CView* menuView = shownMenu(session.frame());
        outcome.modalView = session.frame()->getModalView();
        outcome.menuAlpha = menuView == nullptr ? 0.0F : menuView->getAlphaValue();
        return true;
    });
    REQUIRE(ended);
    CHECK(std::ranges::count_if(outcome.events, isTerminal) == 1);
    return outcome;
}

void checkCompleted(const Outcome& outcome, OperationId operationId) {
    const std::ptrdiff_t index = terminalIndex(outcome.events, operationId);
    REQUIRE(index >= 0);
    const PresentationEvent& event = outcome.events[static_cast<std::size_t>(index)];
    CHECK(event.type == EventType::ActionCompleted);
    CHECK(event.status == OperationStatus::Completed);
    CHECK_FALSE(event.error.has_value());
}

void checkFailed(const Outcome& outcome, OperationId operationId, std::string_view reason) {
    const std::ptrdiff_t index = terminalIndex(outcome.events, operationId);
    REQUIRE(index >= 0);
    const PresentationEvent& event = outcome.events[static_cast<std::size_t>(index)];
    CHECK(event.type == EventType::ActionFailed);
    CHECK(event.status == OperationStatus::Failed);
    const Presentation::PresentationError& error = valueOf(event.error);
    CHECK(error.code == Presentation::ErrorCode::ActionExecutionFailed);
    CHECK(error.reason.value_or("none") == reason);
}

// ---- Requests ----

/// The identifier of a request that was accepted: every valid one but `open` on an option menu.
[[nodiscard]] OperationId accepted(const Presentation::ActionResponse& response) {
    REQUIRE_FALSE(response.error.has_value());
    REQUIRE(response.status == OperationStatus::Accepted);
    return response.operationId;
}

/// `open` answered `pending`, and one tick later the menu is on screen, still fading in, with no terminal event.
[[nodiscard]] OperationId beginOpen(PresentationSession& session, std::string_view menuId) {
    INFO("open " << menuId);
    REQUIRE(session.frame()->getModalView() == nullptr);
    CHECK_FALSE(reportedOpen(session, menuId));
    static_cast<void>(session.takeEvents());

    const Presentation::ActionResponse response = session.perform(menuId, ActionType::Open);
    REQUIRE_FALSE(response.error.has_value());
    REQUIRE(response.status == OperationStatus::Pending);

    session.drain();
    const VSTGUI::CView* menuView = shownMenu(session.frame());
    REQUIRE(menuView != nullptr);
    CHECK(menuView->getAlphaValue() < 1.0F);
    const Presentation::OperationStatusResponse record = session.operation(response.operationId);
    CHECK(valueOf(record.result).status == OperationStatus::Pending);
    return response.operationId;
}

/// Opens a menu through the API and waits until it is fully drawn.
void openByApi(PresentationSession& session, std::string_view menuId) {
    INFO("open " << menuId);
    const OperationId operationId = beginOpen(session, menuId);
    const VSTGUI::CView* modal = session.frame()->getModalView();

    const Outcome outcome = waitForEnd(session, operationId);
    checkCompleted(outcome, operationId);
    CHECK(outcome.menuAlpha == 1.0F);  // never completed while it still fades in
    CHECK(outcome.modalView == modal);
    const std::ptrdiff_t opened = popupIndex(outcome.events, menuId, true, operationId);
    CHECK(opened >= 0);
    CHECK(opened < terminalIndex(outcome.events, operationId));
    CHECK(reportedOpen(session, menuId));
}

/// Opens a menu as a click does. One tick later it is reported, without an operation. It may still be fading in.
void openByUser(PresentationSession& session, std::string_view menuId) {
    INFO("user opens " << menuId);
    REQUIRE(session.frame()->getModalView() == nullptr);
    static_cast<void>(session.takeEvents());
    userOpenMenu(session, menuId);
    REQUIRE(shownMenu(session.frame()) != nullptr);
    session.drain();
    const Events events = decodeEvents(session.takeEvents());
    CHECK(events.size() == 1);
    CHECK(popupIndex(events, menuId, true, std::nullopt) == 0);
    CHECK(reportedOpen(session, menuId));
}

void openBy(PresentationSession& session, std::string_view menuId, OpenedBy opener) {
    if (opener == OpenedBy::Api) {
        openByApi(session, menuId);
    } else {
        openByUser(session, menuId);
    }
}

/// Closes an open popup through the API: its view is gone from the frame when `close` reports `completed`.
void closeByApi(PresentationSession& session, std::string_view popupId) {
    INFO("close " << popupId);
    static_cast<void>(session.takeEvents());
    const OperationId operationId = accepted(session.perform(popupId, ActionType::Close));
    const Outcome outcome = waitForEnd(session, operationId);
    checkCompleted(outcome, operationId);
    CHECK(outcome.modalView == nullptr);
    const std::ptrdiff_t closed = popupIndex(outcome.events, popupId, false, operationId);
    CHECK(closed >= 0);
    CHECK(closed < terminalIndex(outcome.events, operationId));
    CHECK_FALSE(reportedOpen(session, popupId));
}

// ---- Picks and edits ----

struct Pick {
    Steinberg::Vst::ParamID parameter;
    double value;  // normalized
};

/// Picks another row of the open menu. The pick is still fading when this returns: the host has no edit yet.
[[nodiscard]] Pick pickAnotherRow(PresentationSession& session, const OracleElement& menu) {
    const auto* view = dynamic_cast<const VSTGUI::COptionMenu*>(viewOf(session, menu.id));
    REQUIRE(view != nullptr);
    const std::int32_t rows = view->getNbEntries();
    REQUIRE(rows >= 2);
    const std::int32_t picked = (static_cast<std::int32_t>(std::lround(view->getValue())) + 1) % rows;
    CHECK(session.edits().empty());  // nothing late from an earlier pick
    userPickRow(session, picked);
    CHECK(session.edits().empty());
    return {.parameter = static_cast<Steinberg::Vst::ParamID>(menu.key.controlTag),
            .value = static_cast<double>(picked) / static_cast<double>(rows - 1)};
}

/// The host has received the pick exactly once: one edit triple with the row's value.
void checkPicked(PresentationSession& session, const Pick& pick) {
    const std::vector<HostEdit> edits = session.edits();
    REQUIRE(edits.size() == 3);
    CHECK(edits[0].call == HostEdit::Call::Begin);
    CHECK(edits[1].call == HostEdit::Call::Perform);
    CHECK(edits[2].call == HostEdit::Call::End);
    for (const HostEdit& edit : edits) {
        CHECK(edit.id == pick.parameter);
    }
    CHECK(edits[1].value == Catch::Approx(pick.value).margin(1e-6));
    session.clearEdits();
}

/// No edit since the last clearEdits(), and none that a fade still holds back.
void checkNoEdits(PresentationSession& session) {
    CHECK(session.edits().empty());
    CHECK_FALSE(pumpUntil([&session] { return !session.edits().empty(); }, kPastTheFade));
}

/// A session with an open editor. The events need an agreed version.
void beginSession(PresentationSession& session) {
    REQUIRE(session.frame() != nullptr);
    const Presentation::NegotiateResponse negotiated = session.negotiate();
    REQUIRE(negotiated.result.has_value());
    session.clearEdits();
}

// ---- The bodies that several cases share ----

void checkMenusInsideFrame(int zoomPercent) {
    PresentationSession session;
    beginSession(session);
    session.setZoom(zoomPercent);
    for (const float contentScale : {1.0F, 2.0F}) {
        CAPTURE(zoomPercent, contentScale);
        session.setContentScale(contentScale);
        session.drain();
        const double scale = static_cast<double>(zoomPercent) / 100.0 * static_cast<double>(contentScale);
        REQUIRE(session.frame()->getTransform().m11 == Catch::Approx(scale).margin(1e-6));
        for (const OracleElement& menu : optionMenus()) {
            INFO("menu " << menu.id);
            showSurfaceOf(session, menu);
            openByApi(session, menu.id);
            checkInsideFrame(session.frame());
            closeByApi(session, menu.id);
        }
    }
    checkNoEdits(session);
}

/// A pick that fades out by itself: one edit triple, then a close that nobody requested.
void checkPicksOfMenusOpenedBy(OpenedBy opener) {
    PresentationSession session;
    beginSession(session);
    for (const OracleElement& menu : optionMenus()) {
        INFO("menu " << menu.id);
        showSurfaceOf(session, menu);
        openBy(session, menu.id, opener);
        static_cast<void>(session.takeEvents());

        const Pick pick = pickAnotherRow(session, menu);
        std::vector<std::string> documents;
        const bool reported = pumpUntil([&] {
            documents = session.takeEvents();
            return !documents.empty();
        });
        REQUIRE(reported);
        checkPicked(session, pick);  // the edit came before the report
        const Events events = decodeEvents(documents);
        CHECK(events.size() == 1);
        CHECK(popupIndex(events, menu.id, false, std::nullopt) == 0);
        CHECK(session.frame()->getModalView() == nullptr);
        CHECK_FALSE(reportedOpen(session, menu.id));
    }
    checkNoEdits(session);
}

/// What follows a pick in an editor that stays open. Whoever opened the menu also changes the page or collapses the
/// drawer; a close and a reset always come from the API.
enum class Follower : std::uint8_t { Close, PageChange, Collapse, Reset };

/// Sends the follower, or makes the user's change. Returns the operation's identifier; none for a user-side change.
[[nodiscard]] std::optional<OperationId> follow(PresentationSession& session, const OracleElement& menu,
                                                OpenedBy opener, Follower follower, int otherPage) {
    switch (follower) {
        case Follower::Close:
            return accepted(session.perform(menu.id, ActionType::Close));
        case Follower::Reset:
            return accepted(session.reset());
        case Follower::PageChange:
            if (opener == OpenedBy::Api) {
                return accepted(session.perform(tabOf(otherPage), ActionType::Select));
            }
            userPressTab(session, otherPage);
            return std::nullopt;
        case Follower::Collapse:
            if (opener == OpenedBy::Api) {
                return accepted(session.perform(kDrawerId, ActionType::Collapse));
            }
            userPressHandle(session);
            return std::nullopt;
    }
    throw std::logic_error("follow: an unknown follower");
}

/// A pick followed, before any message is pumped, by one follower.
void checkPickThen(PresentationSession& session, const OracleElement& menu, OpenedBy opener, Follower follower) {
    INFO("menu " << menu.id << ", follower " << static_cast<int>(follower));
    showSurfaceOf(session, menu);
    openBy(session, menu.id, opener);
    static_cast<void>(session.takeEvents());

    const DrawerContainer& drawer = drawerOf(session);
    const int page = drawer.activeTab();
    const int otherPage = (page + 1) % DrawerContainer::kTabCount;
    const Pick pick = pickAnotherRow(session, menu);
    const std::optional<OperationId> operationId = follow(session, menu, opener, follower, otherPage);
    CHECK(session.edits().empty());

    Events events;
    if (operationId.has_value()) {
        Outcome outcome = waitForEnd(session, *operationId);
        checkCompleted(outcome, *operationId);
        events = std::move(outcome.events);
    } else {
        session.drain();
    }

    const bool leavesHeaderMenus = follower == Follower::PageChange || follower == Follower::Collapse;
    if (leavesHeaderMenus && isInHeader(menu)) {
        // Neither closes a header menu (FR-026, FR-030), so the pick fades out by itself.
        if (operationId.has_value()) {
            CHECK(popupIndex(events, menu.id, false, operationId) == -1);
        }
        const bool gone = pumpUntil([&session] { return session.frame()->getModalView() == nullptr; });
        REQUIRE(gone);
        session.drain();
    }
    CHECK(session.frame()->getModalView() == nullptr);
    checkPicked(session, pick);
    CHECK_FALSE(reportedOpen(session, menu.id));

    // The follower has done its own work too.
    const bool collapsed = follower == Follower::Collapse || follower == Follower::Reset;
    const bool atTarget =
        drawer.getViewSize() == (collapsed ? DrawerContainer::kCollapsedRect : DrawerContainer::kOpenRect);
    CHECK(atTarget);
    int expectedPage = page;
    if (follower == Follower::PageChange) {
        expectedPage = otherPage;
    } else if (follower == Follower::Reset) {
        expectedPage = 0;
    }
    CHECK(drawer.activeTab() == expectedPage);
}

void checkPicksThen(OpenedBy opener, Follower first, Follower second) {
    PresentationSession session;
    beginSession(session);
    for (const OracleElement& menu : optionMenus()) {
        checkPickThen(session, menu, opener, first);
        checkPickThen(session, menu, opener, second);
    }
    checkNoEdits(session);
}

/// A pick followed, before any message is pumped, by the editor closing, and in a new editor by `terminate`.
void checkPicksThenEditorGone(OpenedBy opener) {
    for (const OracleElement& menu : optionMenus()) {
        INFO("menu " << menu.id);
        PresentationSession session;
        beginSession(session);
        {
            INFO("then the editor closes");
            showSurfaceOf(session, menu);
            openBy(session, menu.id, opener);
            const Pick pick = pickAnotherRow(session, menu);
            session.closeEditor();
            checkPicked(session, pick);
        }
        REQUIRE(session.openEditor());
        {
            INFO("then terminate");
            showSurfaceOf(session, menu);
            openBy(session, menu.id, opener);
            const Pick pick = pickAnotherRow(session, menu);
            session.terminateController();
            checkPicked(session, pick);
            CHECK(session.frame()->getModalView() == nullptr);
            session.closeEditor();
        }
        CHECK(session.edits().empty());  // no wait: the fade went with the frame
    }
}

}  // namespace

// ==============================================================================
// SC-016
// ==============================================================================

TEST_CASE("Seraphis_PresentationOptionMenus", "[seraphis][presentation]") {
    PresentationSession session;
    beginSession(session);
    const VSTGUI::CFrame* frame = session.frame();

    for (const OracleElement& menu : optionMenus()) {
        INFO("menu " << menu.id);
        showSurfaceOf(session, menu);
        const std::uint32_t viewsBefore = frame->getNbViews();
        openByApi(session, menu.id);
        checkInsideFrame(frame);
        closeByApi(session, menu.id);
        CHECK(frame->getNbViews() == viewsBefore);

        // Closing a closed menu succeeds and reports nothing but its own end.
        const OperationId again = accepted(session.perform(menu.id, ActionType::Close));
        const Outcome outcome = waitForEnd(session, again);
        checkCompleted(outcome, again);
        CHECK(outcome.events.size() == 1);
        CHECK(frame->getModalView() == nullptr);
    }
    checkNoEdits(session);
}

TEST_CASE("Seraphis_PresentationOptionMenus_Zoom100", "[seraphis][presentation]") { checkMenusInsideFrame(100); }

TEST_CASE("Seraphis_PresentationOptionMenus_Zoom200", "[seraphis][presentation]") { checkMenusInsideFrame(200); }

TEST_CASE("Seraphis_PresentationOptionMenus_OneAtATime", "[seraphis][presentation]") {
    PresentationSession session;
    beginSession(session);
    for (const OracleElement& menu : optionMenus()) {
        const std::string_view second = neighbourOf(menu);
        INFO("menu " << menu.id << ", then " << second);
        showSurfaceOf(session, menu);
        {
            INFO("the API opens a second menu");
            openByUser(session, menu.id);
            const Presentation::ActionResponse response = session.perform(second, ActionType::Open);
            REQUIRE_FALSE(response.error.has_value());
            REQUIRE(response.status == OperationStatus::Pending);
            const Outcome outcome = waitForEnd(session, response.operationId);
            checkCompleted(outcome, response.operationId);
            CHECK(outcome.menuAlpha == 1.0F);
            checkHandOver(outcome.events, menu.id, second, response.operationId);
            CHECK_FALSE(reportedOpen(session, menu.id));
            CHECK(reportedOpen(session, second));
            closeByApi(session, second);
        }
        {
            INFO("the user opens a second menu");
            openByUser(session, menu.id);
            userOpenMenu(session, second);
            session.drain();
            const Events events = decodeEvents(session.takeEvents());
            CHECK(events.size() == 2);
            checkHandOver(events, menu.id, second, std::nullopt);
            CHECK_FALSE(reportedOpen(session, menu.id));
            CHECK(reportedOpen(session, second));
            closeByApi(session, second);  // and no modal view of the first is left below it
        }
        {
            INFO("the API opens the preset browser");
            openByUser(session, menu.id);
            const OperationId operationId = accepted(session.perform(kPresetBrowser, ActionType::Open));
            const Outcome outcome = waitForEnd(session, operationId);
            checkCompleted(outcome, operationId);
            CHECK(outcome.modalView == nullptr);
            checkHandOver(outcome.events, menu.id, kPresetBrowser, operationId);
            checkBrowserShows(session);
            CHECK_FALSE(reportedOpen(session, menu.id));
            closeByApi(session, kPresetBrowser);
        }
        {
            INFO("the user opens the preset browser");
            openByUser(session, menu.id);
            userPressPresets(session);
            CHECK(session.frame()->getModalView() == nullptr);
            checkBrowserShows(session);
            session.drain();
            const Events events = decodeEvents(session.takeEvents());
            CHECK(events.size() == 2);
            checkHandOver(events, menu.id, kPresetBrowser, std::nullopt);
            CHECK_FALSE(reportedOpen(session, menu.id));
            closeByApi(session, kPresetBrowser);
        }
    }
    checkNoEdits(session);
}

TEST_CASE("Seraphis_PresentationOptionMenus_StaleSession", "[seraphis][presentation]") {
    PresentationSession session;
    beginSession(session);
    for (const OracleElement& menu : optionMenus()) {
        INFO("menu " << menu.id);
        showSurfaceOf(session, menu);
        openByApi(session, menu.id);
        const VSTGUI::CView* modal = session.frame()->getModalView();
        REQUIRE(modal != nullptr);

        VSTGUI::Optional<VSTGUI::ModalViewSessionID>& stored =
            Presentation::PresentationTestAccess::storedSession(session.controller());
        REQUIRE(static_cast<bool>(stored));
        const VSTGUI::ModalViewSessionID right = *stored;
        *stored = right - 1;  // a session that has already ended

        static_cast<void>(session.takeEvents());
        const OperationId operationId = accepted(session.perform(menu.id, ActionType::Close));
        const Outcome outcome = waitForEnd(session, operationId);
        checkFailed(outcome, operationId, "popup_not_closed");
        CHECK(outcome.events.size() == 1);  // nothing changed, so no state event
        CHECK(outcome.modalView == modal);
        CHECK(reportedOpen(session, menu.id));

        REQUIRE(static_cast<bool>(stored));
        *stored = right;
        closeByApi(session, menu.id);
    }
    checkNoEdits(session);
}

// ==============================================================================
// SC-017
// ==============================================================================

TEST_CASE("Seraphis_PresentationMenuPicks", "[seraphis][presentation]") { checkPicksOfMenusOpenedBy(OpenedBy::Api); }

TEST_CASE("Seraphis_PresentationMenuPicks_UserOpened", "[seraphis][presentation]") {
    checkPicksOfMenusOpenedBy(OpenedBy::User);
}

TEST_CASE("Seraphis_PresentationMenuPicks_Dismissed", "[seraphis][presentation]") {
    PresentationSession session;
    beginSession(session);
    for (const OracleElement& menu : optionMenus()) {
        INFO("menu " << menu.id);
        showSurfaceOf(session, menu);
        {
            INFO("opened by the API");
            const OperationId operationId = beginOpen(session, menu.id);
            userDismissMenu(session);
            const Outcome outcome = waitForEnd(session, operationId);
            checkFailed(outcome, operationId, "closed_by_user");
            CHECK(outcome.modalView == nullptr);
            const std::ptrdiff_t closed = popupIndex(outcome.events, menu.id, false, std::nullopt);
            CHECK(closed >= 0);
            CHECK(closed < terminalIndex(outcome.events, operationId));
            CHECK_FALSE(reportedOpen(session, menu.id));
        }
        {
            INFO("opened by the user");
            openByUser(session, menu.id);
            userDismissMenu(session);
            CHECK(pumpUntil([&session] { return session.frame()->getModalView() == nullptr; }));
            session.drain();
            const Events events = decodeEvents(session.takeEvents());
            CHECK(events.size() == 1);
            CHECK(popupIndex(events, menu.id, false, std::nullopt) == 0);
            CHECK_FALSE(reportedOpen(session, menu.id));
        }
    }
    checkNoEdits(session);
}

TEST_CASE("Seraphis_PresentationMenuPicks_ThenCloseOrReset", "[seraphis][presentation]") {
    checkPicksThen(OpenedBy::Api, Follower::Close, Follower::Reset);
}

TEST_CASE("Seraphis_PresentationMenuPicks_ThenCloseOrResetUserOpened", "[seraphis][presentation]") {
    checkPicksThen(OpenedBy::User, Follower::Close, Follower::Reset);
}

TEST_CASE("Seraphis_PresentationMenuPicks_ThenPageOrCollapse", "[seraphis][presentation]") {
    checkPicksThen(OpenedBy::Api, Follower::PageChange, Follower::Collapse);
}

TEST_CASE("Seraphis_PresentationMenuPicks_ThenPageOrCollapseUserOpened", "[seraphis][presentation]") {
    checkPicksThen(OpenedBy::User, Follower::PageChange, Follower::Collapse);
}

TEST_CASE("Seraphis_PresentationMenuPicks_ThenEditorGone", "[seraphis][presentation]") {
    checkPicksThenEditorGone(OpenedBy::Api);
}

TEST_CASE("Seraphis_PresentationMenuPicks_ThenEditorGoneUserOpened", "[seraphis][presentation]") {
    checkPicksThenEditorGone(OpenedBy::User);
}

}} // namespace KRATE_UNITY_ID

#endif  // KRATE_PRESENTATION_API
