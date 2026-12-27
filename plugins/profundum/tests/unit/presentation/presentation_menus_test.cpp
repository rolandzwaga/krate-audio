// Krate Demo Phase 11: the option menus of the Presentation API (SC-009, SC-034; FR-025, FR-027, FR-043, DS5, DS6,
// DS12).
//
// All 13 menus, through the real transport. Fades run in real time (120 ms in, 240 ms out), so each criterion is spread
// over several cases with a suffix; together they are Profundum_PresentationOptionMenus and
// Profundum_PresentationMenuPicks. User-side changes are the oracle's direct calls on the live views.

#include "presentation_oracle.h"
#include "presentation_session.h"
#include "presentation_test_access.h"
#include "presentation_test_window.h"

#include "presentation/presentation_contract.h"

#include "pluginterfaces/vst/vsttypes.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/crect.h"
#include "vstgui/lib/cview.h"
#include "vstgui/lib/cviewcontainer.h"
#include "vstgui/lib/controls/coptionmenu.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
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

namespace {

using Presentation::ActionType;
using Presentation::EventType;
using Presentation::OperationId;
using Presentation::OperationStatus;
using Presentation::PresentationEvent;
using Events = std::vector<PresentationEvent>;

constexpr std::string_view kPresetBrowser = "header.preset_browser";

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

struct Surface {
    int page;
    int tab;
    friend bool operator==(const Surface&, const Surface&) = default;
};

[[nodiscard]] Surface surfaceOf(const OracleElement& menu) {
    if (menu.parent == "section.the_anchor" || menu.parent == "section.bass_morph") {
        return {.page = 0, .tab = 0};
    }
    return {.page = 1, .tab = menu.key.inside.label == "tab-modulation" ? 1 : 0};
}

/// Shows the menu's page and forgets the events of getting there.
void showSurfaceOf(PresentationSession& session, const OracleElement& menu) {
    const Surface surface = surfaceOf(menu);
    userSelectPage(session, surface.page);
    if (surface.page == 1) {
        userSelectTab(session, surface.tab);
    }
    session.drain();
    static_cast<void>(session.takeEvents());
}

/// Another menu on the same page and tab.
[[nodiscard]] const OracleElement& neighbourOf(const OracleElement& menu) {
    const auto found = std::ranges::find_if(kOracleMenus, [&menu](const OracleElement& other) {
        return other.id != menu.id && surfaceOf(other) == surfaceOf(menu);
    });
    REQUIRE(found != kOracleMenus.end());
    return *found;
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

/// FR-027: the first popup is reported closed, then the second one open, both with the same cause.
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
        for (PresentationEvent& event : session.takeEvents()) {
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
    const Events events = session.takeEvents();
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
    const auto* view = dynamic_cast<VSTGUI::COptionMenu*>(viewOf(session, menu.id));
    REQUIRE(view != nullptr);
    const std::int32_t rows = view->getNbEntries();
    REQUIRE(rows > 2);
    const std::int32_t picked = (static_cast<std::int32_t>(std::lround(view->getValue())) + 2) % rows;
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
        for (const OracleElement& menu : kOracleMenus) {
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
    for (const OracleElement& menu : kOracleMenus) {
        INFO("menu " << menu.id);
        showSurfaceOf(session, menu);
        openBy(session, menu.id, opener);
        static_cast<void>(session.takeEvents());

        const Pick pick = pickAnotherRow(session, menu);
        Events events;
        const bool reported = pumpUntil([&] {
            for (PresentationEvent& event : session.takeEvents()) {
                events.push_back(std::move(event));
            }
            return !events.empty();
        });
        REQUIRE(reported);
        checkPicked(session, pick);  // the edit came before the report
        CHECK(events.size() == 1);
        CHECK(popupIndex(events, menu.id, false, std::nullopt) == 0);
        CHECK(session.frame()->getModalView() == nullptr);
        CHECK_FALSE(reportedOpen(session, menu.id));
    }
    checkNoEdits(session);
}

/// A pick followed, before any timer tick, by a close, a page change and a reset. Whoever opened the menu also changes
/// the page.
void checkPicksThenRequests(OpenedBy opener) {
    PresentationSession session;
    beginSession(session);
    for (const OracleElement& menu : kOracleMenus) {
        INFO("menu " << menu.id);
        const auto openAndPick = [&] {
            showSurfaceOf(session, menu);
            openBy(session, menu.id, opener);
            static_cast<void>(session.takeEvents());
            return pickAnotherRow(session, menu);
        };
        const auto checkEnded = [&](OperationId operationId, const Pick& pick) {
            const Outcome outcome = waitForEnd(session, operationId);
            checkCompleted(outcome, operationId);
            CHECK(outcome.modalView == nullptr);
            checkPicked(session, pick);
            CHECK_FALSE(reportedOpen(session, menu.id));
        };
        {
            INFO("then close");
            const Pick pick = openAndPick();
            const OperationId operationId = accepted(session.perform(menu.id, ActionType::Close));
            CHECK(session.edits().empty());
            checkEnded(operationId, pick);
        }
        {
            INFO("then a page change");
            const Pick pick = openAndPick();
            const int otherPage = 1 - surfaceOf(menu).page;
            if (opener == OpenedBy::Api) {
                const OperationId operationId =
                    accepted(session.perform(otherPage == 0 ? "page.main" : "page.advanced", ActionType::Select));
                CHECK(session.edits().empty());
                checkEnded(operationId, pick);
            } else {
                userSelectPage(session, otherPage);
                session.drain();
                CHECK(session.frame()->getModalView() == nullptr);
                checkPicked(session, pick);
                CHECK_FALSE(reportedOpen(session, menu.id));
            }
            CHECK(session.controller().activePage() == otherPage);
        }
        {
            INFO("then a reset");
            const Pick pick = openAndPick();
            const OperationId operationId = accepted(session.reset());
            CHECK(session.edits().empty());
            checkEnded(operationId, pick);
        }
    }
    checkNoEdits(session);
}

/// A pick followed, before any timer tick, by the editor closing, and in a new editor by `terminate`.
void checkPicksThenEditorGone(OpenedBy opener) {
    for (const OracleElement& menu : kOracleMenus) {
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
// SC-009
// ==============================================================================

TEST_CASE("Profundum_PresentationOptionMenus", "[profundum][presentation]") {
    PresentationSession session;
    VSTGUI::CFrame* frame = session.frame();
    REQUIRE(frame != nullptr);

    // DS12: the never-shown parent gives a real platform frame with a size.
    REQUIRE(frame->getPlatformFrame() != nullptr);
    REQUIRE_FALSE(frame->getViewSize().isEmpty());
    beginSession(session);

    for (const OracleElement& menu : kOracleMenus) {
        INFO("menu " << menu.id);
        showSurfaceOf(session, menu);
        openByApi(session, menu.id);
        checkInsideFrame(frame);
        closeByApi(session, menu.id);

        // Closing a closed menu succeeds and reports nothing but its own end.
        const OperationId again = accepted(session.perform(menu.id, ActionType::Close));
        const Outcome outcome = waitForEnd(session, again);
        checkCompleted(outcome, again);
        CHECK(outcome.events.size() == 1);
        CHECK(frame->getModalView() == nullptr);
    }
    checkNoEdits(session);
}

TEST_CASE("Profundum_PresentationOptionMenus_Zoom100", "[profundum][presentation]") { checkMenusInsideFrame(100); }

TEST_CASE("Profundum_PresentationOptionMenus_Zoom200", "[profundum][presentation]") { checkMenusInsideFrame(200); }

TEST_CASE("Profundum_PresentationOptionMenus_OneAtATime", "[profundum][presentation]") {
    PresentationSession session;
    beginSession(session);
    for (const OracleElement& menu : kOracleMenus) {
        const OracleElement& second = neighbourOf(menu);
        INFO("menu " << menu.id << ", then " << second.id);
        showSurfaceOf(session, menu);
        {
            INFO("the API opens a second menu");
            openByUser(session, menu.id);
            const Presentation::ActionResponse response = session.perform(second.id, ActionType::Open);
            REQUIRE_FALSE(response.error.has_value());
            REQUIRE(response.status == OperationStatus::Pending);
            const Outcome outcome = waitForEnd(session, response.operationId);
            checkCompleted(outcome, response.operationId);
            CHECK(outcome.menuAlpha == 1.0F);
            checkHandOver(outcome.events, menu.id, second.id, response.operationId);
            CHECK_FALSE(reportedOpen(session, menu.id));
            CHECK(reportedOpen(session, second.id));
            closeByApi(session, second.id);
        }
        {
            INFO("the user opens a second menu");
            openByUser(session, menu.id);
            userOpenMenu(session, second.id);
            session.drain();
            const Events events = session.takeEvents();
            CHECK(events.size() == 2);
            checkHandOver(events, menu.id, second.id, std::nullopt);
            CHECK_FALSE(reportedOpen(session, menu.id));
            CHECK(reportedOpen(session, second.id));
            closeByApi(session, second.id);  // and no modal view of the first is left below it
        }
        {
            INFO("the API opens the preset browser");
            openByUser(session, menu.id);
            const OperationId operationId = accepted(session.perform(kPresetBrowser, ActionType::Open));
            const Outcome outcome = waitForEnd(session, operationId);
            checkCompleted(outcome, operationId);
            CHECK(outcome.modalView == nullptr);
            checkHandOver(outcome.events, menu.id, kPresetBrowser, operationId);
            CHECK(session.controller().presetBrowserIsOpen());
            CHECK_FALSE(reportedOpen(session, menu.id));
            closeByApi(session, kPresetBrowser);
        }
        {
            INFO("the user opens the preset browser");
            openByUser(session, menu.id);
            session.controller().openPresetBrowser(session.editor());  // what the PRESETS button calls
            CHECK(session.frame()->getModalView() == nullptr);
            session.drain();
            const Events events = session.takeEvents();
            CHECK(events.size() == 2);
            checkHandOver(events, menu.id, kPresetBrowser, std::nullopt);
            CHECK_FALSE(reportedOpen(session, menu.id));
            closeByApi(session, kPresetBrowser);
        }
    }
    checkNoEdits(session);
}

TEST_CASE("Profundum_PresentationOptionMenus_StaleSession", "[profundum][presentation]") {
    PresentationSession session;
    beginSession(session);
    for (const OracleElement& menu : kOracleMenus) {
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
// SC-034
// ==============================================================================

TEST_CASE("Profundum_PresentationMenuPicks", "[profundum][presentation]") { checkPicksOfMenusOpenedBy(OpenedBy::Api); }

TEST_CASE("Profundum_PresentationMenuPicks_UserOpened", "[profundum][presentation]") {
    checkPicksOfMenusOpenedBy(OpenedBy::User);
}

TEST_CASE("Profundum_PresentationMenuPicks_Dismissed", "[profundum][presentation]") {
    PresentationSession session;
    beginSession(session);
    for (const OracleElement& menu : kOracleMenus) {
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
            const Events events = session.takeEvents();
            CHECK(events.size() == 1);
            CHECK(popupIndex(events, menu.id, false, std::nullopt) == 0);
            CHECK_FALSE(reportedOpen(session, menu.id));
        }
    }
    checkNoEdits(session);
}

TEST_CASE("Profundum_PresentationMenuPicks_ThenRequest", "[profundum][presentation]") {
    checkPicksThenRequests(OpenedBy::Api);
}

TEST_CASE("Profundum_PresentationMenuPicks_ThenRequestUserOpened", "[profundum][presentation]") {
    checkPicksThenRequests(OpenedBy::User);
}

TEST_CASE("Profundum_PresentationMenuPicks_ThenEditorGone", "[profundum][presentation]") {
    checkPicksThenEditorGone(OpenedBy::Api);
}

TEST_CASE("Profundum_PresentationMenuPicks_ThenEditorGoneUserOpened", "[profundum][presentation]") {
    checkPicksThenEditorGone(OpenedBy::User);
}

}} // namespace KRATE_UNITY_ID

#endif  // KRATE_PRESENTATION_API
