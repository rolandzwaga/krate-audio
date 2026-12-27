// Preset browser and pending open cases, SC-018 and SC-023 (specs/krate-demo-phase13/plan.md section 7.2).
//
// A menu's fade-in runs in real time (120 ms), so a loaded machine could finish it between two ticks. The cases that
// need a menu that is still fading in therefore end its animation and hold its alpha value below 1 themselves. That
// also proves that nothing waits for the fade.

#include "presentation_oracle.h"
#include "presentation_session.h"

#include "controller/presentation_schema.h"
#include "presentation/helper/presentation_overlays.h"
#include "presentation/presentation_contract.h"
#include "ui/outline_button.h"
#include "ui/preset_browser_view.h"

#include "vstgui/lib/cbuttonstate.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/cpoint.h"
#include "vstgui/lib/crect.h"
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
#include <functional>
#include <ios>
#include <iterator>
#include <map>
#include <memory>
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
using Presentation::ErrorCode;
using Presentation::EventType;
using Presentation::OperationId;
using Presentation::OperationStatus;
using Presentation::PresentationEvent;
using Presentation::StateProperty;

using Events = std::vector<PresentationEvent>;
using ElementIds = std::vector<std::string>;

constexpr std::string_view kDrawer = "drawer";
constexpr std::string_view kDefaultPage = "page.cloud";
// Both menus are on the Morph page, so that leaving the page and collapsing the drawer close them too.
constexpr std::string_view kMenuPage = "page.morph";
constexpr std::string_view kMenu = "morph.morph_travel_mode";
constexpr std::string_view kOtherMenu = "morph.morph_state_count";
constexpr std::string_view kOtherPage = "page.body";
constexpr std::string_view kUnselectedPageMenu = "fx.fx_delay_sync_note";
constexpr std::string_view kBrowser = "header.preset_browser";
constexpr std::string_view kUnknownElement = "morph.no_such_menu";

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

[[nodiscard]] OperationId requestReset(PresentationSession& session) {
    const Presentation::ActionResponse response = session.reset();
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

/// One drain, in which the operation completes.
void drainCompleted(PresentationSession& session, OperationId id) {
    session.drain();
    REQUIRE(recordOf(session, id).status == OperationStatus::Completed);
}

// ---- What shows ----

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

void checkPageAndDrawer(const Presentation::PresentationState& state, std::string_view page, bool expanded) {
    ElementIds selected;
    std::optional<bool> drawerExpanded;
    for (const Presentation::ElementStateEntry& entry : state.elements) {
        if (entry.state.selected.value_or(false)) {
            selected.push_back(entry.elementId);
        }
        if (entry.elementId == kDrawer) {
            drawerExpanded = entry.state.expanded;
        }
    }
    CHECK(selected == ElementIds{std::string(page)});
    CHECK(required(drawerExpanded) == expanded);
}

/// The selected page and the drawer's position, in the views and in the reported state.
void checkPageAndDrawer(PresentationSession& session, std::string_view page, bool expanded) {
    checkPageAndDrawer(readViews(session), page, expanded);
    const Presentation::StateResponse reported = session.state();
    checkPageAndDrawer(required(reported.result).state, page, expanded);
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

[[nodiscard]] Events takeEvents(PresentationSession& session) { return decodeEvents(session.takeEvents()); }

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

void checkCollapseEvent(const PresentationEvent& event, OperationId cause) {
    CHECK(event.type == EventType::PresentationStateChanged);
    CHECK(event.elementId.value_or("") == kDrawer);
    const Presentation::ElementState state = event.state.value_or(Presentation::ElementState{});
    REQUIRE(state.expanded.has_value());
    CHECK_FALSE(state.expanded.value_or(true));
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

[[nodiscard]] std::ptrdiff_t timesEnded(const PresentationSession& session, OperationId id) {
    const std::vector<Presentation::OperationRecord> ended = session.endedOperations();
    return std::ranges::count_if(
        ended, [id](const Presentation::OperationRecord& one) { return one.operationId == id; });
}

/// The kept record, and that the operation ended once. A set_presentation_state whose changes were made keeps them
/// `applied`, however the operation ended.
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
    CHECK(timesEnded(session, id) == 1);
}

// ---- A pending open ----

/// Opens the drawer on the page of the two menus, with no event left.
void showMenuPage(PresentationSession& session) {
    drainCompleted(session, requestChanges(session, {change(kDrawer, StateProperty::Expanded, true),
                                                     change(kMenuPage, StateProperty::Selected, true)}));
    checkPageAndDrawer(session, kMenuPage, true);
    checkOpen(session, {});
    (void)session.takeEvents();
}

/// Opens kMenu, whose page must show, and holds its fade-in: the operation is pending and its state event is taken.
[[nodiscard]] OperationId openAndHold(PresentationSession& session, Route route,
                                      std::optional<std::int64_t> timeoutMs = std::nullopt) {
    const OperationId id = requestOpen(session, route, kMenu, timeoutMs);
    session.drain();
    holdFadeIn(session);
    CHECK(recordOf(session, id).status == OperationStatus::Pending);
    const Events events = takeEvents(session);
    REQUIRE(events.size() == 1);
    checkPopupEvent(events.front(), kMenu, true, id);
    checkOpen(session, {std::string(kMenu)});
    return id;
}

/// Back to the default state, with no event left.
void resetSession(PresentationSession& session) {
    drainCompleted(session, requestReset(session));
    (void)session.takeEvents();
    checkOpen(session, {});
    checkPageAndDrawer(session, kDefaultPage, false);
}

// ---- The later request of SC-023 ----

enum class Later : std::uint8_t { Close, OpenMenu, OpenBrowser, SelectPage, Collapse, Reset };

[[nodiscard]] const char* nameOf(Later later) {
    switch (later) {
        case Later::Close: return "close";
        case Later::OpenMenu: return "open of another menu";
        case Later::OpenBrowser: return "open of the preset browser";
        case Later::SelectPage: return "select of another page";
        case Later::Collapse: return "collapse";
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
            return perform ? requestAction(session, kOtherPage, ActionType::Select)
                           : requestChanges(session, {change(kOtherPage, StateProperty::Selected, true)});
        case Later::Collapse:
            return perform ? requestAction(session, kDrawer, ActionType::Collapse)
                           : requestChanges(session, {change(kDrawer, StateProperty::Expanded, false)});
        case Later::Reset: break;
    }
    // As changes: the default state, in the order in which every element is still available at its turn.
    return perform ? requestReset(session)
                   : requestChanges(session, {change(kMenu, StateProperty::Open, false),
                                              change(kDefaultPage, StateProperty::Selected, true),
                                              change(kDrawer, StateProperty::Expanded, false)});
}

[[nodiscard]] ElementIds openAfter(Later later) {
    if (later == Later::OpenMenu) {
        return {std::string(kOtherMenu)};
    }
    if (later == Later::OpenBrowser) {
        return {std::string(kBrowser)};
    }
    return {};
}

[[nodiscard]] std::string_view pageAfter(Later later) {
    if (later == Later::SelectPage) {
        return kOtherPage;
    }
    return later == Later::Reset ? kDefaultPage : kMenuPage;
}

/// The state events of the later request, after the first one, which closes kMenu.
void checkLaterEvents(const Events& events, Later later, OperationId cause) {
    const auto selections = [&events](std::string_view page) {
        return std::ranges::count_if(events, [page](const PresentationEvent& event) {
            return event.type == EventType::SelectedTabChanged && event.elementId.value_or("") == page;
        });
    };
    switch (later) {
        case Later::Close: CHECK(events.empty()); break;
        case Later::OpenMenu:
        case Later::OpenBrowser:
            REQUIRE(events.size() == 1);
            checkPopupEvent(events.front(), later == Later::OpenMenu ? kOtherMenu : kBrowser, true, cause);
            break;
        case Later::SelectPage: CHECK(selections(kOtherPage) == 1); break;
        case Later::Collapse:
            REQUIRE(events.size() == 1);
            checkCollapseEvent(events.front(), cause);
            break;
        case Later::Reset:
            CHECK(selections(kDefaultPage) == 1);
            REQUIRE_FALSE(events.empty());
            checkCollapseEvent(events.back(), cause);
            break;
    }
}

/// The first open waits for its menu, and the later request closes it. One tick does it all: the state events of the
/// later request, the end of the first, the end of the later one. Only the open of another menu ends in a later tick,
/// when that menu is fully drawn itself.
void checkSupersededBy(PresentationSession& session, Later later, Route firstRoute, Route laterRoute) {
    showMenuPage(session);
    const OperationId first = openAndHold(session, firstRoute);
    const OperationId second = requestLater(session, later, laterRoute);
    session.drain();

    const bool secondWaits = later == Later::OpenMenu;
    checkOpen(session, openAfter(later));
    checkPageAndDrawer(session, pageAfter(later), later != Later::Collapse && later != Later::Reset);
    CHECK((session.frame()->getModalView() != nullptr) == secondWaits);
    checkEnded(session, first, kSuperseded);

    Events events = takeEvents(session);
    const auto firstEnd = std::ranges::find_if(events, isTerminal);
    REQUIRE(firstEnd != events.end());
    REQUIRE(firstEnd != events.begin());
    for (auto event = events.begin(); event != firstEnd; ++event) {
        CHECK(event->operationId.value_or(kNoOperation) == second);
    }
    checkPopupEvent(events.front(), kMenu, false, second);
    checkLaterEvents(Events(std::next(events.begin()), firstEnd), later, second);
    checkTerminalEvent(*firstEnd, first, kSuperseded);
    REQUIRE(std::distance(firstEnd, events.end()) == (secondWaits ? 1 : 2));

    if (secondWaits) {
        CHECK(recordOf(session, second).status == OperationStatus::Pending);
        REQUIRE(pumpUntil(
            [&session, second] { return recordOf(session, second).status != OperationStatus::Pending; }));
        const Events rest = takeEvents(session);
        REQUIRE(rest.size() == 1);
        events.push_back(rest.front());
    }
    checkTerminalEvent(events.back(), second, kCompleted);
    checkEnded(session, second, kCompleted);

    // Nothing more comes for either of them.
    session.drain();
    CHECK(session.takeEvents().empty());
}

// ---- The preset browser of SC-018 ----

enum class BrowserOpen : std::uint8_t { Api, PresetsButton };
enum class BrowserClose : std::uint8_t { Api, CloseButton, EscapeKey };

[[nodiscard]] const char* nameOf(BrowserOpen route) {
    return route == BrowserOpen::Api ? "the API" : "the Presets button";
}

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

/// The one preset browser of the frame, open or hidden.
[[nodiscard]] Krate::Plugins::PresetBrowserView* browserView(PresentationSession& session) {
    VSTGUI::CFrame* frame = session.frame();
    REQUIRE(frame != nullptr);
    REQUIRE(browserCount(frame) == 1);
    Krate::Plugins::PresetBrowserView* found = nullptr;
    for (std::uint32_t i = 0; i < frame->getNbViews() && found == nullptr; ++i) {
        found = dynamic_cast<Krate::Plugins::PresetBrowserView*>(frame->getView(i));
    }
    REQUIRE(found != nullptr);
    return found;
}

/// Presses the browser's own Close button: a direct call on the live view, no input is injected.
void pressCloseButton(PresentationSession& session) {
    const Krate::Plugins::PresetBrowserView* browser = browserView(session);
    Krate::Plugins::OutlineBrowserButton* found = nullptr;
    for (std::uint32_t i = 0; i < browser->getNbViews(); ++i) {
        auto* button = dynamic_cast<Krate::Plugins::OutlineBrowserButton*>(browser->getView(i));
        if (button != nullptr && button->getTag() == Krate::Plugins::kCloseButtonTag) {
            found = button;
        }
    }
    REQUIRE(found != nullptr);
    VSTGUI::CPoint where = found->getViewSize().getCenter();
    CHECK(found->onMouseDown(where, VSTGUI::CButtonState(VSTGUI::kLButton)) != VSTGUI::kMouseEventNotHandled);
}

void pressEscapeInBrowser(PresentationSession& session) {
    VSTGUI::KeyboardEvent event(VSTGUI::EventType::KeyDown);
    event.virt = VSTGUI::VirtualKey::Escape;
    browserView(session)->onKeyboardEvent(event, session.frame());
    CHECK(static_cast<bool>(event.consumed));
}

/// The events of one change of the browser: the state event and, when the API made it, the end of its operation.
void checkBrowserEvents(PresentationSession& session, bool open, OperationId cause) {
    const Events events = takeEvents(session);
    REQUIRE(events.size() == (cause == kNoOperation ? 1U : 2U));
    checkPopupEvent(events.front(), kBrowser, open, cause);
    if (cause != kNoOperation) {
        checkTerminalEvent(events.back(), cause, kCompleted);
        checkEnded(session, cause, kCompleted);
    }
}

/// One change of the browser, seen in one tick. The frame holds exactly one browser, open or hidden.
void checkBrowserChange(PresentationSession& session, bool open, OperationId cause) {
    session.drain();
    const Krate::Plugins::PresetBrowserView* browser = browserView(session);
    CHECK(browser->isOpen() == open);
    CHECK(browser->isVisible() == open);
    checkOpen(session, open ? ElementIds{std::string(kBrowser)} : ElementIds{});
    checkBrowserEvents(session, open, cause);
}

/// The frame holds this many highlights and tooltips, and every one lies below its one browser.
void checkOverlaysBelowBrowser(PresentationSession& session, std::size_t expected) {
    const VSTGUI::CView* const browser = browserView(session);
    const VSTGUI::CFrame* const frame = session.frame();
    CHECK(overlayCount(session.frame()) == expected);
    std::size_t below = 0;
    for (std::uint32_t i = 0; i < frame->getNbViews(); ++i) {
        const VSTGUI::CView* const child = frame->getView(i);
        if (child == browser) {
            break;  // later children are drawn above it
        }
        if (dynamic_cast<const Presentation::PresentationHighlightView*>(child) != nullptr ||
            dynamic_cast<const Presentation::PresentationTooltipView*>(child) != nullptr) {
            ++below;
        }
    }
    CHECK(below == expected);
}

/// Runs `onPress` inside its mouse-down, as the Import button runs its file dialog. The dialog's message loop is the
/// handler's.
class NestedLoopTestView final : public VSTGUI::CView {
public:
    NestedLoopTestView(const VSTGUI::CRect& size, std::function<void()> onPress)
        : CView(size), onPress_(std::move(onPress)) {}

    /// Expires when the view is destroyed.
    [[nodiscard]] std::weak_ptr<const int> lifetime() const { return lifetime_; }

    void onMouseDownEvent(VSTGUI::MouseDownEvent& event) override {
        const std::function<void()> onPress = onPress_;  // a copy: a faulty plugin destroys this view while it runs
        event.consumed = true;
        event.ignoreFollowUpMoveAndUpEvents(true);
        onPress();
    }

private:
    std::function<void()> onPress_;
    std::shared_ptr<const int> lifetime_ = std::make_shared<const int>(0);
};

}  // namespace

// ==============================================================================
// SC-018
// ==============================================================================

TEST_CASE("Seraphis_PresentationPresetBrowser", "[seraphis][presentation]") {
    PresentationSession session;
    // One file in each folder, so that a lost or a changed file would show.
    writeFile(session.presetFolder() / "user" / "Kept User.vstpreset", "not a preset, user");
    writeFile(session.presetFolder() / "factory" / "Kept Factory.vstpreset", "not a preset, factory");
    const std::map<std::string, std::string> before = listing(session.presetFolder());
    REQUIRE(before.size() == 4);
    (void)session.takeEvents();
    checkOpen(session, {});
    REQUIRE(browserCount(session.frame()) == 0);

    SECTION("opened and closed by the API and by the editor's own controls") {
        struct Round {
            BrowserOpen openedBy;
            BrowserClose closedBy;
        };
        // All six pairs, one press of the Presets button each time. The third and the fifth round press it after the
        // browser closed itself, which used to take two presses (the published editor's old fault, plan PD8).
        constexpr Round kRounds[] = {
            {.openedBy = BrowserOpen::PresetsButton, .closedBy = BrowserClose::CloseButton},
            {.openedBy = BrowserOpen::Api, .closedBy = BrowserClose::EscapeKey},
            {.openedBy = BrowserOpen::PresetsButton, .closedBy = BrowserClose::Api},
            {.openedBy = BrowserOpen::Api, .closedBy = BrowserClose::CloseButton},
            {.openedBy = BrowserOpen::PresetsButton, .closedBy = BrowserClose::EscapeKey},
            {.openedBy = BrowserOpen::Api, .closedBy = BrowserClose::Api},
            {.openedBy = BrowserOpen::Api, .closedBy = BrowserClose::Api},
        };
        const Krate::Plugins::PresetBrowserView* first = nullptr;
        for (const Round& round : kRounds) {
            INFO("opened by " << nameOf(round.openedBy) << ", closed by " << nameOf(round.closedBy));
            OperationId cause = kNoOperation;
            if (round.openedBy == BrowserOpen::Api) {
                cause = requestAction(session, kBrowser, ActionType::Open);
            } else {
                userPressPresets(session);  // one press
            }
            checkBrowserChange(session, true, cause);
            if (first == nullptr) {
                first = browserView(session);
            }
            CHECK(browserView(session) == first);  // the hidden one is shown again

            cause = kNoOperation;
            switch (round.closedBy) {
                case BrowserClose::Api: cause = requestAction(session, kBrowser, ActionType::Close); break;
                case BrowserClose::CloseButton: pressCloseButton(session); break;
                case BrowserClose::EscapeKey: pressEscapeInBrowser(session); break;
            }
            checkBrowserChange(session, false, cause);
            CHECK(browserView(session) == first);
        }
    }

    SECTION("the Presets button closes it, and one API open opens it again") {
        for (const BrowserOpen openedBy : {BrowserOpen::Api, BrowserOpen::PresetsButton}) {
            INFO("opened by " << nameOf(openedBy));
            OperationId cause = kNoOperation;
            if (openedBy == BrowserOpen::Api) {
                cause = requestAction(session, kBrowser, ActionType::Open);
            } else {
                userPressPresets(session);
            }
            checkBrowserChange(session, true, cause);

            userPressPresets(session);
            session.drain();
            CHECK(browserCount(session.frame()) == 1);  // closed, and hidden in the frame
            checkOpen(session, {});
            checkBrowserEvents(session, false, kNoOperation);

            checkBrowserChange(session, true, requestAction(session, kBrowser, ActionType::Open));
            checkBrowserChange(session, false, requestAction(session, kBrowser, ActionType::Close));
        }
    }

    SECTION("a highlight and a tooltip lie below it, whenever they were added") {
        // Before the frame has a browser.
        drainCompleted(session, requestAction(session, "macros.macro_dream", ActionType::Highlight));
        drainCompleted(session,
                       requestAction(session, "header.global_master_gain.tooltip", ActionType::ShowTooltip));
        CHECK(overlayCount(session.frame()) == 2);
        drainCompleted(session, requestAction(session, kBrowser, ActionType::Open));
        checkOverlaysBelowBrowser(session, 2);

        // While it is open.
        drainCompleted(session, requestAction(session, "macros.macro_bloom", ActionType::Highlight));
        drainCompleted(session,
                       requestAction(session, "header.global_soft_limit.tooltip", ActionType::ShowTooltip));
        checkOverlaysBelowBrowser(session, 3);  // the second tooltip replaces the first

        // While it is hidden, closed by the API and by its own button.
        drainCompleted(session, requestAction(session, kBrowser, ActionType::Close));
        drainCompleted(session, requestAction(session, "macros.macro_gravity", ActionType::Highlight));
        drainCompleted(session, requestAction(session, "header.atmos_freeze.tooltip", ActionType::ShowTooltip));
        drainCompleted(session, requestAction(session, kBrowser, ActionType::Open));
        checkOverlaysBelowBrowser(session, 4);

        pressCloseButton(session);
        session.drain();
        drainCompleted(session, requestAction(session, "macros.macro_entropy", ActionType::Highlight));
        drainCompleted(session, requestAction(session, "header.aether_freeze.tooltip", ActionType::ShowTooltip));
        drainCompleted(session, requestAction(session, kBrowser, ActionType::Open));
        checkOverlaysBelowBrowser(session, 5);
        checkOpen(session, {std::string(kBrowser)});
    }

    // No preset was loaded, saved or deleted.
    CHECK(listing(session.presetFolder()) == before);
    CHECK(session.edits().empty());
}

TEST_CASE("Seraphis_PresentationPresetBrowserNested", "[seraphis][presentation][lifecycle]") {
    PresentationSession session;
    drainCompleted(session, requestAction(session, kBrowser, ActionType::Open));
    Krate::Plugins::PresetBrowserView* const browser = browserView(session);
    REQUIRE(browser->isOpen());
    (void)session.takeEvents();

    std::vector<OperationId> requested;
    bool allEnded = false;
    std::weak_ptr<const int> lifetime;
    bool aliveInHandler = false;
    const auto onPress = [&] {
        requested.push_back(requestAction(session, kBrowser, ActionType::Close));
        requested.push_back(requestAction(session, kBrowser, ActionType::Open));
        requested.push_back(requestReset(session));
        allEnded = pumpUntil([&] {
            return std::ranges::all_of(requested, [&](OperationId id) { return timesEnded(session, id) > 0; });
        });
        aliveInHandler = !lifetime.expired();
    };

    // In the title bar: the browser itself takes a click on its empty preset list.
    const VSTGUI::CRect place(100.0, 46.0, 140.0, 66.0);
    auto* const pressed = new NestedLoopTestView(place, onPress);  // the browser takes the reference
    lifetime = pressed->lifetime();
    REQUIRE(browser->addView(pressed));

    VSTGUI::CPoint where = place.getCenter();
    where.offset(browser->getViewSize().left, browser->getViewSize().top);
    VSTGUI::MouseDownEvent press(where, VSTGUI::MouseButton::Left);
    session.frame()->dispatchEvent(press);

    CHECK(static_cast<bool>(press.consumed));
    REQUIRE(requested.size() == 3);  // the press reached the view, once
    CHECK(allEnded);
    CHECK(aliveInHandler);
    CHECK_FALSE(lifetime.expired());

    // Nothing was removed from the frame: the same browser, now closed.
    REQUIRE(browserView(session) == browser);
    CHECK_FALSE(browser->isOpen());
    CHECK_FALSE(browser->isVisible());
    checkOpen(session, {});
    for (const OperationId id : requested) {
        checkEnded(session, id, kCompleted);
    }
    const Events events = takeEvents(session);
    REQUIRE(events.size() == 6);
    for (std::size_t i = 0; i < requested.size(); ++i) {
        checkPopupEvent(events[2 * i], kBrowser, i == 1, requested[i]);
        checkTerminalEvent(events[(2 * i) + 1], requested[i], kCompleted);
    }

    // What the Import dialog's callback leads to on return, and the browser still works afterwards.
    browser->onSearchTextChanged("");
    CHECK_FALSE(browser->isOpen());
    checkBrowserChange(session, true, requestAction(session, kBrowser, ActionType::Open));
    CHECK(browserView(session) == browser);
    checkBrowserChange(session, false, requestAction(session, kBrowser, ActionType::Close));
    CHECK(session.edits().empty());
}

// ==============================================================================
// SC-023
// ==============================================================================

TEST_CASE("Seraphis_PresentationPendingOpen", "[seraphis][presentation]") {
    // A host does not retry a superseded open.
    STATIC_REQUIRE(Presentation::defaultDisposition(ErrorCode::OperationCancelled) ==
                   Presentation::ErrorDisposition::NoAction);

    PresentationSession session;
    (void)session.takeEvents();

    for (const Later later : {Later::Close, Later::OpenMenu, Later::OpenBrowser, Later::SelectPage, Later::Collapse,
                              Later::Reset}) {
        DYNAMIC_SECTION("superseded by " << nameOf(later)) {
            for (const Route firstRoute : {Route::Perform, Route::SetState}) {
                for (const Route laterRoute : {Route::Perform, Route::SetState}) {
                    INFO("first through " << nameOf(firstRoute) << ", later through " << nameOf(laterRoute));
                    checkSupersededBy(session, later, firstRoute, laterRoute);
                    resetSession(session);
                    CHECK(session.frame()->getModalView() == nullptr);
                }
            }
        }
    }

    SECTION("a later request that fails validation supersedes nothing") {
        showMenuPage(session);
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
        request.schemaRevision = ::Seraphis::presentationTable().schemaRevision + 1;
        refuse(request, ErrorCode::SchemaRevisionMismatch);
        request.schemaRevision.reset();
        request.action = ActionType::Open;
        request.elementId = std::string(kUnknownElement);
        refuse(request, ErrorCode::UnknownElement);
        request.elementId = std::string(kUnselectedPageMenu);
        refuse(request, ErrorCode::ElementUnavailable);
        request.elementId = std::string(kDrawer);
        refuse(request, ErrorCode::UnsupportedAction);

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
        const Events events = takeEvents(session);  // the ends of the refused requests and nothing else
        REQUIRE(events.size() == refused.size());
        for (std::size_t i = 0; i < events.size(); ++i) {
            CHECK(events[i].type == EventType::ActionFailed);
            CHECK(events[i].operationId.value_or(kNoOperation) == refused[i]);
        }

        finishFadeIn(session);
        session.drain();
        const Events last = takeEvents(session);
        REQUIRE(last.size() == 1);
        checkTerminalEvent(last.front(), first, kCompleted);
        checkEnded(session, first, kCompleted);
        checkOpen(session, {std::string(kMenu)});
    }

    SECTION("the same menu opened twice while it fades in: both complete in the same tick") {
        showMenuPage(session);
        const OperationId first = openAndHold(session, Route::Perform);
        const OperationId second = requestOpen(session, Route::SetState, kMenu);
        session.drain();
        checkStillHeld(session);
        CHECK(session.takeEvents().empty());  // the menu opened once: no second state event, and nothing has ended
        CHECK(recordOf(session, first).status == OperationStatus::Pending);
        CHECK(recordOf(session, second).status == OperationStatus::Pending);

        finishFadeIn(session);
        session.drain();
        const Events events = takeEvents(session);
        REQUIRE(events.size() == 2);
        CHECK(terminalEvents(events, first) == 1);
        CHECK(terminalEvents(events, second) == 1);
        checkEnded(session, first, kCompleted);
        checkEnded(session, second, kCompleted);
        checkOpen(session, {std::string(kMenu)});
    }

    SECTION("two owners of one menu: the end of one closes it and supersedes the other") {
        session.setClock(std::chrono::steady_clock::now());
        showMenuPage(session);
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

            const Events events = takeEvents(session);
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

    SECTION("a timeout and a cancel close the menu first") {
        session.setClock(std::chrono::steady_clock::now());
        showMenuPage(session);
        const std::uint32_t childrenWithoutMenu = session.frame()->getNbViews();
        for (const Route route : {Route::Perform, Route::SetState}) {
            for (const bool byTimeout : {true, false}) {
                INFO("opened through " << nameOf(route) << ", ended by "
                                       << (byTimeout ? "its timeout" : "a cancel"));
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
                    // The answer comes before the menu is closed, so the operation is still pending in it.
                    const Presentation::CancelResponse response = session.cancel(id);
                    const Presentation::CancelResult& result = required(response.result);
                    CHECK(result.operationId == id);
                    CHECK(result.status == OperationStatus::Pending);
                    CHECK_FALSE(result.alreadyTerminal);
                    checkStillHeld(session);
                }
                session.drain();

                const Ending& ending = byTimeout ? kTimedOut : kCancelled;
                const Events events = takeEvents(session);
                REQUIRE(events.size() == 2);
                checkPopupEvent(events[0], kMenu, false, id);
                checkTerminalEvent(events[1], id, ending);
                CHECK(session.frame()->getModalView() == nullptr);
                CHECK(session.frame()->getNbViews() == childrenWithoutMenu);
                checkOpen(session, {});
                checkPageAndDrawer(session, kMenuPage, true);

                // It has ended for good: its deadline passes, or passes again, without another event.
                session.advanceClock(std::chrono::seconds(10));
                session.drain();
                CHECK(session.takeEvents().empty());
                checkEnded(session, id, ending);
            }
        }
    }

    CHECK(session.edits().empty());
}

}} // namespace KRATE_UNITY_ID

#endif  // KRATE_PRESENTATION_API
