// Krate Demo Phase 11: the preset browser, superseded, timed-out and cancelled opens of the Presentation API
// (SC-010, SC-039, SC-040; FR-026, FR-057, FR-058; plan PD6 to PD8).
//
// A menu's fade-in runs in real time (120 ms), so a loaded machine could finish it between two ticks. The cases that
// need a menu that is still fading in therefore end its animation and hold its alpha value below 1 themselves. That
// also proves that nothing waits for the fade.

#include "presentation_oracle.h"
#include "presentation_session.h"

#include "controller/presentation_schema.h"
#include "presentation/presentation_contract.h"
#include "ui/outline_button.h"
#include "ui/panel_sub_controller.h"
#include "ui/preset_browser_view.h"
#include "ui_tree_helpers.h"

#include "vstgui/lib/cbuttonstate.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/cpoint.h"
#include "vstgui/lib/cview.h"
#include "vstgui/lib/cviewcontainer.h"
#include "vstgui/lib/events.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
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

namespace {

using Presentation::ActionType;
using Presentation::ErrorCode;
using Presentation::EventType;
using Presentation::OperationId;
using Presentation::OperationStatus;
using Presentation::PresentationEvent;
using Presentation::StateProperty;

using Events = std::vector<PresentationEvent>;
using ElementIds = std::vector<std::string>;

// Both menus are on the MAIN page, which a new editor shows; the third is on the hidden ADVANCED page.
constexpr std::string_view kMenu = "the_anchor.anchor_waveform";
constexpr std::string_view kOtherMenu = "bass_morph.morph_mod_source";
constexpr std::string_view kHiddenMenu = "sub_anchor.anchor_waveform";
constexpr std::string_view kBrowser = "header.preset_browser";
constexpr std::string_view kUnknownElement = "the_anchor.no_such_menu";

constexpr OperationId kNoOperation = 0;  // identifiers start at 1
constexpr float kHeldAlpha = 0.5F;

/// The value of an optional that the case needs. The second check tells clang-tidy that a failed REQUIRE has thrown.
template <class T>
[[nodiscard]] const T& required(const std::optional<T>& value) {
    REQUIRE(value.has_value());
    if (!value.has_value()) {
        throw std::logic_error("REQUIRE did not end the case");
    }
    return *value;
}
template <class T>
void required(const std::optional<T>&& value) = delete;  // the reference would dangle

// ---- Requests ----

enum class Route : std::uint8_t { Perform, SetState };

[[nodiscard]] const char* nameOf(Route route) {
    return route == Route::Perform ? "perform_presentation_action" : "set_presentation_state";
}

[[nodiscard]] Presentation::StateChange change(std::string_view elementId, StateProperty property, bool value) {
    return {.elementId = std::string(elementId), .property = property, .value = value};
}

[[nodiscard]] OperationId requestChanges(PresentationSession& session, std::vector<Presentation::StateChange> changes,
                                         std::optional<std::int64_t> timeoutMs = std::nullopt) {
    Presentation::StateChangeRequest request;
    request.changes = std::move(changes);
    request.timeoutMs = timeoutMs;
    const Presentation::StateChangeResponse response = session.setState(request);
    REQUIRE_FALSE(response.error.has_value());
    REQUIRE(response.operationId != kNoOperation);
    return response.operationId;
}

[[nodiscard]] OperationId requestAction(PresentationSession& session, std::string_view elementId, ActionType action,
                                        std::optional<std::int64_t> timeoutMs = std::nullopt) {
    Presentation::ActionRequest request;
    request.elementId = std::string(elementId);
    request.action = action;
    request.timeoutMs = timeoutMs;
    const Presentation::ActionResponse response = session.perform(request);
    REQUIRE_FALSE(response.error.has_value());
    REQUIRE(response.operationId != kNoOperation);
    return response.operationId;
}

[[nodiscard]] OperationId requestOpen(PresentationSession& session, Route route, std::string_view elementId,
                                      std::optional<std::int64_t> timeoutMs = std::nullopt) {
    return route == Route::Perform
               ? requestAction(session, elementId, ActionType::Open, timeoutMs)
               : requestChanges(session, {change(elementId, StateProperty::Open, true)}, timeoutMs);
}

[[nodiscard]] Presentation::OperationRecord recordOf(PresentationSession& session, OperationId id) {
    const Presentation::OperationStatusResponse response = session.operation(id);
    return required(response.result);
}

// ---- What is open ----

[[nodiscard]] ElementIds openElements(const Presentation::PresentationState& state) {
    ElementIds open;
    for (const Presentation::ElementStateEntry& entry : state.elements) {
        if (entry.state.open.value_or(false)) {
            open.push_back(entry.elementId);
        }
    }
    return open;
}

/// Exactly these popups are open, in the views and in the reported state.
void checkOpen(PresentationSession& session, const ElementIds& expected) {
    CHECK(openElements(readViews(session)) == expected);
    const Presentation::StateResponse reported = session.state();
    CHECK(openElements(required(reported.result).state) == expected);
}

/// The view of the open menu that fades in: the first child of the modal container. nullptr when no menu is open.
[[nodiscard]] VSTGUI::CView* fadingMenu(PresentationSession& session) {
    VSTGUI::CFrame* frame = session.frame();
    REQUIRE(frame != nullptr);
    VSTGUI::CView* modal = frame->getModalView();
    VSTGUI::CViewContainer* container = modal == nullptr ? nullptr : modal->asViewContainer();
    return container == nullptr ? nullptr : container->getView(0);
}

/// Stops the fade-in of the open menu half-way. It stays there until finishFadeIn().
void holdFadeIn(PresentationSession& session) {
    VSTGUI::CView* menu = fadingMenu(session);
    REQUIRE(menu != nullptr);
    REQUIRE(menu->getAlphaValue() < 1.0F);
    menu->removeAllAnimations();  // jumps to the end value
    menu->setAlphaValue(kHeldAlpha);
}

void finishFadeIn(PresentationSession& session) {
    VSTGUI::CView* menu = fadingMenu(session);
    REQUIRE(menu != nullptr);
    menu->setAlphaValue(1.0F);
}

/// The held menu is still the one on screen.
void checkStillHeld(PresentationSession& session) {
    const VSTGUI::CView* menu = fadingMenu(session);
    REQUIRE(menu != nullptr);
    CHECK(menu->getAlphaValue() == kHeldAlpha);
}

// ---- Events ----

[[nodiscard]] bool isTerminal(const PresentationEvent& event) {
    return event.type == EventType::ActionCompleted || event.type == EventType::ActionFailed;
}

[[nodiscard]] std::ptrdiff_t terminalEvents(const Events& events, OperationId id) {
    return std::ranges::count_if(events, [id](const PresentationEvent& event) {
        return isTerminal(event) && event.operationId.value_or(kNoOperation) == id;
    });
}

/// `cause` is the operation the event names, kNoOperation for a change that the user made.
void checkPopupEvent(const PresentationEvent& event, std::string_view elementId, bool open, OperationId cause) {
    CHECK(event.type == EventType::PresentationStateChanged);
    CHECK(event.elementId.value_or("") == elementId);
    const Presentation::ElementState state = event.state.value_or(Presentation::ElementState{});
    REQUIRE(state.open.has_value());
    CHECK(state.open.value_or(!open) == open);
    CHECK(event.operationId.value_or(kNoOperation) == cause);
}

struct Ending {
    OperationStatus status = OperationStatus::Completed;
    std::optional<ErrorCode> code;
    bool superseded = false;
};
constexpr Ending kCompleted{};
constexpr Ending kSuperseded{
    .status = OperationStatus::Cancelled, .code = ErrorCode::OperationCancelled, .superseded = true};
constexpr Ending kCancelled{
    .status = OperationStatus::Cancelled, .code = ErrorCode::OperationCancelled, .superseded = false};
constexpr Ending kTimedOut{.status = OperationStatus::Failed, .code = ErrorCode::OperationTimeout, .superseded = false};

void checkError(const std::optional<Presentation::PresentationError>& error, const Ending& ending) {
    REQUIRE(error.has_value() == ending.code.has_value());
    if (error.has_value() && ending.code.has_value()) {
        CHECK(error->code == *ending.code);
        CHECK((error->reason.value_or("") == "superseded") == ending.superseded);
    }
}

void checkTerminalEvent(const PresentationEvent& event, OperationId id, const Ending& ending) {
    CHECK(event.type ==
          (ending.status == OperationStatus::Completed ? EventType::ActionCompleted : EventType::ActionFailed));
    CHECK(event.operationId.value_or(kNoOperation) == id);
    CHECK(event.status.value_or(OperationStatus::Accepted) == ending.status);
    checkError(event.error, ending);
}

/// The kept record, and that the operation ended once. A set_presentation_state whose changes were made keeps them
/// `applied`, however the operation ended (FR-034).
void checkEnded(PresentationSession& session, OperationId id, const Ending& ending) {
    const Presentation::OperationRecord record = recordOf(session, id);
    CHECK(record.status == ending.status);
    checkError(record.error, ending);
    if (record.operation == Presentation::OperationKind::SetPresentationState) {
        CHECK_FALSE(record.results.empty());
        for (const Presentation::ChangeResult& result : record.results) {
            CHECK(result.outcome == Presentation::ChangeOutcome::Applied);
        }
    }
    const std::vector<Presentation::OperationRecord> ended = session.endedOperations();
    CHECK(std::ranges::count_if(ended, [id](const Presentation::OperationRecord& one) {
              return one.operationId == id;
          }) == 1);
}

/// Opens kMenu on a fresh or reset editor and holds its fade-in: the operation is pending and its state event is taken.
[[nodiscard]] OperationId openAndHold(PresentationSession& session, Route route,
                                      std::optional<std::int64_t> timeoutMs = std::nullopt) {
    const OperationId id = requestOpen(session, route, kMenu, timeoutMs);
    session.drain();
    holdFadeIn(session);
    CHECK(recordOf(session, id).status == OperationStatus::Pending);
    const Events events = session.takeEvents();
    REQUIRE(events.size() == 1);
    checkPopupEvent(events.front(), kMenu, true, id);
    checkOpen(session, {std::string(kMenu)});
    return id;
}

// ---- The later request of SC-039 ----

enum class Later : std::uint8_t { Close, OpenMenu, OpenBrowser, SelectPage, Reset };

[[nodiscard]] const char* nameOf(Later later) {
    switch (later) {
        case Later::Close: return "close";
        case Later::OpenMenu: return "open of another menu";
        case Later::OpenBrowser: return "open of the preset browser";
        case Later::SelectPage: return "select of another page";
        case Later::Reset: return "reset";
    }
    return "";
}

[[nodiscard]] OperationId requestLater(PresentationSession& session, Later later, Route route) {
    const bool perform = route == Route::Perform;
    switch (later) {
        case Later::Close:
            return perform ? requestAction(session, kMenu, ActionType::Close)
                           : requestChanges(session, {change(kMenu, StateProperty::Open, false)});
        case Later::OpenMenu: return requestOpen(session, route, kOtherMenu);
        case Later::OpenBrowser: return requestOpen(session, route, kBrowser);
        case Later::SelectPage:
            return perform ? requestAction(session, "page.advanced", ActionType::Select)
                           : requestChanges(session, {change("page.advanced", StateProperty::Selected, true)});
        case Later::Reset: break;
    }
    if (!perform) {
        // The default state as changes: what a host sends to restore it.
        return requestChanges(session, {change("page.main", StateProperty::Selected, true),
                                        change("page.sections", StateProperty::Selected, true),
                                        change(kMenu, StateProperty::Open, false)});
    }
    const Presentation::ActionResponse response = session.reset();
    REQUIRE_FALSE(response.error.has_value());
    REQUIRE(response.operationId != kNoOperation);
    return response.operationId;
}

[[nodiscard]] ElementIds openAfter(Later later) {
    switch (later) {
        case Later::OpenMenu: return {std::string(kOtherMenu)};
        case Later::OpenBrowser: return {std::string(kBrowser)};
        case Later::Close:
        case Later::SelectPage:
        case Later::Reset: break;
    }
    return {};
}

/// The first open waits for its menu, and the later request closes it. One tick does it all, in the order of PD7: the
/// state events of the later request, the end of the first, the end of the later one. Only the open of another menu
/// ends in a later tick, when that menu is fully drawn itself.
void checkSupersededBy(PresentationSession& session, Later later, Route firstRoute, Route laterRoute) {
    const OperationId first = openAndHold(session, firstRoute);
    const OperationId second = requestLater(session, later, laterRoute);
    session.drain();

    const bool secondWaits = later == Later::OpenMenu;
    checkOpen(session, openAfter(later));
    CHECK((session.frame()->getModalView() != nullptr) == secondWaits);
    CHECK(session.controller().presetBrowserIsOpen() == (later == Later::OpenBrowser));
    checkEnded(session, first, kSuperseded);

    Events events = session.takeEvents();
    const auto firstEnd = std::ranges::find_if(events, isTerminal);
    REQUIRE(firstEnd != events.end());
    REQUIRE(firstEnd != events.begin());
    checkPopupEvent(events.front(), kMenu, false, second);
    for (auto event = events.begin(); event != firstEnd; ++event) {
        CHECK(event->operationId.value_or(kNoOperation) == second);
    }
    checkTerminalEvent(*firstEnd, first, kSuperseded);
    REQUIRE(std::distance(firstEnd, events.end()) == (secondWaits ? 1 : 2));

    const std::ptrdiff_t stateEvents = std::distance(events.begin(), firstEnd);
    switch (later) {
        case Later::Close:
        case Later::Reset: CHECK(stateEvents == 1); break;
        case Later::OpenMenu:
        case Later::OpenBrowser:
            REQUIRE(stateEvents == 2);
            checkPopupEvent(events[1], later == Later::OpenMenu ? kOtherMenu : kBrowser, true, second);
            break;
        case Later::SelectPage:
            CHECK(std::count_if(events.begin(), firstEnd, [](const PresentationEvent& event) {
                      return event.type == EventType::SelectedTabChanged &&
                             event.elementId.value_or("") == "page.advanced";
                  }) == 1);
            break;
    }

    if (secondWaits) {
        CHECK(recordOf(session, second).status == OperationStatus::Pending);
        REQUIRE(pumpUntil(
            [&session, second] { return recordOf(session, second).status != OperationStatus::Pending; }));
        const Events rest = session.takeEvents();
        REQUIRE(rest.size() == 1);
        events.push_back(rest.front());
    }
    checkTerminalEvent(events.back(), second, kCompleted);
    checkEnded(session, second, kCompleted);

    // Nothing more comes for either of them.
    session.drain();
    CHECK(session.takeEvents().empty());
}

/// Back to the default state, with no event left.
void resetSession(PresentationSession& session) {
    const Presentation::ActionResponse response = session.reset();
    REQUIRE_FALSE(response.error.has_value());
    session.drain();
    REQUIRE(recordOf(session, response.operationId).status == OperationStatus::Completed);
    (void)session.takeEvents();
    checkOpen(session, {});
}

// ---- The preset browser of SC-010 ----

enum class BrowserOpen : std::uint8_t { Api, PresetsButton };
enum class BrowserClose : std::uint8_t { Api, CloseButton, EscapeKey };

[[nodiscard]] const char* nameOf(BrowserClose route) {
    switch (route) {
        case BrowserClose::Api: return "the API";
        case BrowserClose::CloseButton: return "the Close button";
        case BrowserClose::EscapeKey: return "the Escape key";
    }
    return "";
}

/// Every folder and file below `root`, with the content of each file.
[[nodiscard]] std::map<std::string, std::string> listing(const std::filesystem::path& root) {
    std::map<std::string, std::string> entries;
    for (const std::filesystem::directory_entry& entry : std::filesystem::recursive_directory_iterator(root)) {
        const std::string name = std::filesystem::relative(entry.path(), root).generic_string();
        if (entry.is_directory()) {
            entries[name] = "a folder";
            continue;
        }
        std::ifstream in(entry.path(), std::ios::binary);
        REQUIRE(in.is_open());
        entries[name] = std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    return entries;
}

void writeFile(const std::filesystem::path& file, std::string_view content) {
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out << content;
    out.close();
    REQUIRE(out.good());
}

[[nodiscard]] Krate::Plugins::PresetBrowserView* browserView(PresentationSession& session) {
    const auto views = collectViewsOfType<Krate::Plugins::PresetBrowserView>(session.frame());
    REQUIRE(views.size() == 1);
    return views.front();
}

/// Presses the one button with this tag: a direct call on the live view, no input is injected.
void pressButton(VSTGUI::CViewContainer* container, std::int32_t tag) {
    Krate::Plugins::OutlineBrowserButton* found = nullptr;
    for (Krate::Plugins::OutlineBrowserButton* button :
         collectViewsOfType<Krate::Plugins::OutlineBrowserButton>(container)) {
        if (button->getTag() == tag) {
            REQUIRE(found == nullptr);
            found = button;
        }
    }
    REQUIRE(found != nullptr);
    VSTGUI::CPoint where = found->getViewSize().getCenter();
    CHECK(found->onMouseDown(where, VSTGUI::CButtonState(VSTGUI::kLButton)) != VSTGUI::kMouseEventNotHandled);
}

/// One change of the browser and, when the API made it, the end of its operation, all in one tick.
void checkBrowserChange(PresentationSession& session, bool open, OperationId cause) {
    session.drain();
    const Krate::Plugins::PresetBrowserView* browser = browserView(session);
    CHECK(browser->isOpen() == open);
    CHECK(browser->isVisible() == open);
    checkOpen(session, open ? ElementIds{std::string(kBrowser)} : ElementIds{});

    const Events events = session.takeEvents();
    REQUIRE(events.size() == (cause == kNoOperation ? 1U : 2U));
    checkPopupEvent(events.front(), kBrowser, open, cause);
    if (cause != kNoOperation) {
        checkTerminalEvent(events.back(), cause, kCompleted);
        checkEnded(session, cause, kCompleted);
    }
}

}  // namespace

// ==============================================================================
// SC-010
// ==============================================================================

TEST_CASE("Profundum_PresentationPresetBrowser", "[profundum][presentation]") {
    PresentationSession session;
    // One file in each folder, so that a lost or a changed file would show.
    writeFile(session.presetFolder() / "user" / "Kept User.vstpreset", "not a preset, user");
    writeFile(session.presetFolder() / "factory" / "Kept Factory.vstpreset", "not a preset, factory");
    const std::map<std::string, std::string> before = listing(session.presetFolder());
    REQUIRE(before.size() == 4);
    (void)session.takeEvents();
    checkOpen(session, {});

    for (const BrowserOpen openedBy : {BrowserOpen::Api, BrowserOpen::PresetsButton}) {
        for (const BrowserClose closedBy : {BrowserClose::Api, BrowserClose::CloseButton, BrowserClose::EscapeKey}) {
            INFO("opened by " << (openedBy == BrowserOpen::Api ? "the API" : "the PRESETS button"));
            INFO("closed by " << nameOf(closedBy));
            OperationId cause = kNoOperation;
            if (openedBy == BrowserOpen::Api) {
                cause = requestAction(session, kBrowser, ActionType::Open);
            } else {
                pressButton(session.frame(), ::Profundum::UI::kPresetBrowserTag);
            }
            checkBrowserChange(session, true, cause);

            cause = kNoOperation;
            switch (closedBy) {
                case BrowserClose::Api: cause = requestAction(session, kBrowser, ActionType::Close); break;
                case BrowserClose::CloseButton:
                    pressButton(browserView(session), Krate::Plugins::kCloseButtonTag);
                    break;
                case BrowserClose::EscapeKey: {
                    VSTGUI::KeyboardEvent event(VSTGUI::EventType::KeyDown);
                    event.virt = VSTGUI::VirtualKey::Escape;
                    browserView(session)->onKeyboardEvent(event, session.frame());
                    CHECK(static_cast<bool>(event.consumed));
                    break;
                }
            }
            checkBrowserChange(session, false, cause);
        }
    }

    // No preset was loaded, saved or deleted.
    CHECK(listing(session.presetFolder()) == before);
    CHECK(session.edits().empty());
}

// ==============================================================================
// SC-039
// ==============================================================================

TEST_CASE("Profundum_PresentationSupersededOpen", "[profundum][presentation]") {
    // A host does not retry a superseded open.
    STATIC_REQUIRE(Presentation::defaultDisposition(ErrorCode::OperationCancelled) ==
                   Presentation::ErrorDisposition::NoAction);

    PresentationSession session;
    (void)session.takeEvents();

    for (const Later later :
         {Later::Close, Later::OpenMenu, Later::OpenBrowser, Later::SelectPage, Later::Reset}) {
        DYNAMIC_SECTION("superseded by " << nameOf(later)) {
            struct Routes {
                Route first;
                Route later;
            };
            for (const Routes routes : {Routes{.first = Route::Perform, .later = Route::Perform},
                                        Routes{.first = Route::SetState, .later = Route::Perform},
                                        Routes{.first = Route::Perform, .later = Route::SetState}}) {
                INFO("first through " << nameOf(routes.first) << ", later through " << nameOf(routes.later));
                checkSupersededBy(session, later, routes.first, routes.later);
                const Presentation::PresentationState views = readViews(session);
                const auto advanced =
                    std::ranges::find_if(views.elements, [](const Presentation::ElementStateEntry& entry) {
                        return entry.elementId == "page.advanced";
                    });
                REQUIRE(advanced != views.elements.end());
                CHECK(advanced->state.selected.value_or(later != Later::SelectPage) == (later == Later::SelectPage));
                resetSession(session);
            }
        }
    }

    SECTION("a later request that fails validation supersedes nothing") {
        const OperationId first = openAndHold(session, Route::Perform);

        std::vector<OperationId> refused;
        const auto refuse = [&session, &refused](const Presentation::ActionRequest& request, ErrorCode code) {
            const Presentation::ActionResponse response = session.perform(request);
            CHECK(response.status == OperationStatus::Failed);
            CHECK(required(response.error).code == code);
            refused.push_back(response.operationId);
        };
        Presentation::ActionRequest request;
        request.elementId = std::string(kMenu);
        request.action = ActionType::Close;
        request.schemaRevision = ::Profundum::presentationTable().schemaRevision + 1;
        refuse(request, ErrorCode::SchemaRevisionMismatch);
        request.schemaRevision.reset();
        request.action = ActionType::Open;
        request.elementId = std::string(kUnknownElement);
        refuse(request, ErrorCode::UnknownElement);
        request.elementId = std::string(kHiddenMenu);
        refuse(request, ErrorCode::ElementUnavailable);

        // One invalid change: the valid close before it is not made either.
        Presentation::StateChangeRequest changes;
        changes.changes = {change(kMenu, StateProperty::Open, false),
                           change(kUnknownElement, StateProperty::Open, true)};
        const Presentation::StateChangeResponse response = session.setState(changes);
        CHECK(response.status == OperationStatus::Failed);
        refused.push_back(response.operationId);

        session.drain();
        checkStillHeld(session);
        CHECK(recordOf(session, first).status == OperationStatus::Pending);
        checkOpen(session, {std::string(kMenu)});
        const Events events = session.takeEvents();  // the ends of the four refused requests and nothing else
        REQUIRE(events.size() == refused.size());
        for (std::size_t i = 0; i < events.size(); ++i) {
            CHECK(events[i].type == EventType::ActionFailed);
            CHECK(events[i].operationId.value_or(kNoOperation) == refused[i]);
        }

        finishFadeIn(session);
        session.drain();
        const Events last = session.takeEvents();
        REQUIRE(last.size() == 1);
        checkTerminalEvent(last.front(), first, kCompleted);
        checkEnded(session, first, kCompleted);
        checkOpen(session, {std::string(kMenu)});
    }

    SECTION("the same menu opened twice while it fades in: both complete in the same tick") {
        const OperationId first = openAndHold(session, Route::Perform);
        const OperationId second = requestOpen(session, Route::SetState, kMenu);
        session.drain();
        checkStillHeld(session);
        CHECK(session.takeEvents().empty());  // the menu opened once: no second state event, and nothing has ended
        CHECK(recordOf(session, first).status == OperationStatus::Pending);
        CHECK(recordOf(session, second).status == OperationStatus::Pending);

        finishFadeIn(session);
        session.drain();
        const Events events = session.takeEvents();
        REQUIRE(events.size() == 2);
        CHECK(terminalEvents(events, first) == 1);
        CHECK(terminalEvents(events, second) == 1);
        checkEnded(session, first, kCompleted);
        checkEnded(session, second, kCompleted);
        checkOpen(session, {std::string(kMenu)});
    }

    SECTION("two owners of one menu: the end of one closes it and supersedes the other") {
        session.setClock(std::chrono::steady_clock::now());
        for (const bool byTimeout : {false, true}) {
            INFO((byTimeout ? "the second owner reaches its timeout" : "the first owner is cancelled"));
            const OperationId first = openAndHold(session, Route::Perform);
            const OperationId second = requestOpen(session, Route::SetState, kMenu, 500);
            session.drain();
            checkStillHeld(session);
            CHECK(session.takeEvents().empty());

            const OperationId closing = byTimeout ? second : first;
            const OperationId other = byTimeout ? first : second;
            const Ending& ending = byTimeout ? kTimedOut : kCancelled;
            if (byTimeout) {
                session.advanceClock(std::chrono::milliseconds(501));
            } else {
                const Presentation::CancelResponse response = session.cancel(closing);
                REQUIRE_FALSE(response.error.has_value());
            }
            session.drain();

            const Events events = session.takeEvents();
            REQUIRE(events.size() == 3);
            checkPopupEvent(events[0], kMenu, false, closing);
            checkTerminalEvent(events[1], other, kSuperseded);
            checkTerminalEvent(events[2], closing, ending);
            checkEnded(session, other, kSuperseded);
            checkEnded(session, closing, ending);
            CHECK(session.frame()->getModalView() == nullptr);
            checkOpen(session, {});
        }
    }

    CHECK(session.edits().empty());
}

// ==============================================================================
// SC-040
// ==============================================================================

TEST_CASE("Profundum_PresentationOpenTimeoutCancel", "[profundum][presentation]") {
    PresentationSession session;
    (void)session.takeEvents();
    session.setClock(std::chrono::steady_clock::now());

    for (const Route route : {Route::Perform, Route::SetState}) {
        for (const bool byTimeout : {true, false}) {
            INFO("opened through " << nameOf(route) << ", ended by " << (byTimeout ? "its timeout" : "a cancel"));
            const OperationId id = openAndHold(session, route, 500);

            // Just before its deadline nothing happens.
            session.advanceClock(std::chrono::milliseconds(499));
            session.drain();
            checkStillHeld(session);
            CHECK(recordOf(session, id).status == OperationStatus::Pending);
            CHECK(session.takeEvents().empty());

            if (byTimeout) {
                session.advanceClock(std::chrono::milliseconds(2));
            } else {
                // PD6: the answer comes before the menu is closed, so the operation is still pending in it.
                const Presentation::CancelResponse response = session.cancel(id);
                const Presentation::CancelResult& result = required(response.result);
                CHECK(result.operationId == id);
                CHECK(result.status == OperationStatus::Pending);
                CHECK_FALSE(result.alreadyTerminal);
                checkStillHeld(session);
            }
            session.drain();

            const Ending& ending = byTimeout ? kTimedOut : kCancelled;
            const Events events = session.takeEvents();
            REQUIRE(events.size() == 2);
            checkPopupEvent(events[0], kMenu, false, id);
            checkTerminalEvent(events[1], id, ending);
            CHECK(session.frame()->getModalView() == nullptr);
            checkOpen(session, {});

            // It has ended for good: its deadline passes, or passes again, without another event.
            session.advanceClock(std::chrono::seconds(10));
            session.drain();
            CHECK(session.takeEvents().empty());
            checkEnded(session, id, ending);
        }
    }

    CHECK(session.edits().empty());
}

}} // namespace KRATE_UNITY_ID

#endif  // KRATE_PRESENTATION_API
