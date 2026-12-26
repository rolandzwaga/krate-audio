// Krate Demo Phase 13: state, reset, set-state, operations and events of the Presentation API
// (SC-020, SC-021, SC-022, SC-025; specs/krate-demo-phase13/plan.md section 7.2).
//
// The expected events of a step are built here, never asked from the code under test: a model of the state starts from
// the live views (the oracle), and each step is written down as the changes it must make.
//
// The order that the cases expect (plan sections 2.6 and 3.5):
//   - per changed element: presentation_state_changed, then selected_tab_changed when it became the selected tab, then
//     element_visibility_changed when `visible` or `available` flipped (contract, emission rules 1 and 2);
//   - the elements of one change in schema order;
//   - for one cause: the popup that closes, the tooltip that hides, the highlights in schema order, the page,
//     `expanded`, then the popup or tooltip that shows. Each is a change of its own.
//
// readViews cannot find a highlight that is not drawn, so no step here leaves one behind the drawer; SC-013 does.

#include "presentation_conformance_checks.h"
#include "presentation_oracle.h"
#include "presentation_session.h"
#include "presentation_test_access.h"
#include "presentation_test_window.h"

#include "controller/controller.h"
#include "presentation/presentation_contract.h"
#include "ui/drawer_container.h"
#include "ui/preset_browser_view.h"

#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/crect.h"
#include "vstgui/lib/cview.h"
#include "vstgui/lib/cviewcontainer.h"

#include <nlohmann/json.hpp>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <optional>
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
using Presentation::ChangeOutcome;
using Presentation::ErrorCode;
using Presentation::EventType;
using Presentation::OperationId;
using Presentation::OperationStatus;
using Presentation::StateProperty;

/// The operation that caused an event; empty for the user.
using Cause = std::optional<OperationId>;

constexpr std::array<std::string_view, 7> kPages{"page.cloud",  "page.morph", "page.body",    "page.atmos",
                                                 "page.aether", "page.fx",    "page.life_env"};
constexpr int kMorphPage = 1;
constexpr int kBodyPage = 2;
constexpr int kFxPage = 5;

constexpr std::string_view kDrawer = "drawer";
constexpr std::string_view kBrowser = "header.preset_browser";
constexpr std::string_view kHeaderMenu = "header.global_polyphony";  // shows in both drawer positions
constexpr std::string_view kBodyMenu = "body.body_material";         // shows on page.body with the drawer open
constexpr std::string_view kGain = "header.global_master_gain";      // shows in both drawer positions

// ==============================================================================
// Small helpers
// ==============================================================================

/// The value of an optional that the case needs. A copy: clang-tidy cannot see that a failed REQUIRE ends the case.
template <typename T>
[[nodiscard]] T must(const std::optional<T>& value) {
    REQUIRE(value.has_value());
    return value.value_or(T{});
}

[[nodiscard]] bool isTerminal(OperationStatus status) {
    return status == OperationStatus::Completed || status == OperationStatus::Failed ||
           status == OperationStatus::Cancelled;
}

[[nodiscard]] Presentation::OperationRecord recordOf(PresentationSession& session, OperationId id) {
    return must(session.operation(id).result);
}

/// The identifier of a request that was admitted and waits for the next drain.
[[nodiscard]] OperationId accepted(const Presentation::ActionResponse& response) {
    REQUIRE(response.status == OperationStatus::Accepted);
    CHECK_FALSE(response.error.has_value());
    return response.operationId;
}

/// The identifier of an `open` on an option menu: its completion always waits for the fade-in.
[[nodiscard]] OperationId pending(const Presentation::ActionResponse& response) {
    REQUIRE(response.status == OperationStatus::Pending);
    CHECK_FALSE(response.error.has_value());
    return response.operationId;
}

/// The identifier of a request that failed in its own response with `code`.
[[nodiscard]] OperationId refused(const Presentation::ActionResponse& response, ErrorCode code) {
    REQUIRE(response.status == OperationStatus::Failed);
    CHECK(must(response.error).code == code);
    return response.operationId;
}

/// Drains until the operation has ended. The limit stops a hang; it is not a measured bar.
void settle(PresentationSession& session, OperationId id) {
    const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (!isTerminal(recordOf(session, id).status) && std::chrono::steady_clock::now() < limit) {
        session.drain();
    }
    REQUIRE(isTerminal(recordOf(session, id).status));
}

/// Lets a menu that the user picked from or dismissed finish its fade-out.
void waitUntilMenuIsGone(PresentationSession& session) {
    REQUIRE(pumpUntil([&session] { return session.frame()->getModalView() == nullptr; }));
}

/// The view of the open menu that fades in: the first child of the modal container. REQUIREs an open menu.
[[nodiscard]] VSTGUI::CView& openMenuView(PresentationSession& session) {
    VSTGUI::CView* modal = session.frame()->getModalView();
    REQUIRE(modal != nullptr);
    VSTGUI::CViewContainer* container = modal->asViewContainer();
    REQUIRE(container != nullptr);
    VSTGUI::CView* menu = container->getView(0);
    REQUIRE(menu != nullptr);
    return *menu;
}

/// Below 1 while the menu fades in.
[[nodiscard]] float openMenuAlpha(PresentationSession& session) { return openMenuView(session).getAlphaValue(); }

/// Stops the fade-in half-way, so that a busy machine cannot finish it before the next request is applied.
void holdFadeIn(PresentationSession& session) {
    VSTGUI::CView& menu = openMenuView(session);
    REQUIRE(menu.getAlphaValue() < 1.0F);
    menu.removeAllAnimations();  // jumps to the end value
    menu.setAlphaValue(0.5F);
}

/// The normalized value of an element whose view is a control.
[[nodiscard]] float controlValue(PresentationSession& session, std::string_view elementId) {
    const auto* const control = dynamic_cast<VSTGUI::CControl*>(viewOf(session, elementId));
    REQUIRE(control != nullptr);
    return control->getValueNormalized();
}

[[nodiscard]] bool drawerIsAtCollapsedRect(PresentationSession& session) {
    return viewOf(session, kDrawer)->getViewSize() == ::Seraphis::UI::DrawerContainer::kCollapsedRect;
}

// ==============================================================================
// Text forms, so that a difference reads as one line
// ==============================================================================

[[nodiscard]] std::string flag(const std::optional<bool>& value) {
    if (!value.has_value()) {
        return "-";
    }
    return value.value_or(false) ? "1" : "0";
}

[[nodiscard]] std::string describe(const Presentation::ElementState& state) {
    std::string text = "selected=" + flag(state.selected) + " open=" + flag(state.open) +
                       " expanded=" + flag(state.expanded) + " visible=" + flag(state.visible) +
                       " available=" + flag(state.available) + " tooltip=" + flag(state.tooltipVisible) +
                       " highlighted=";
    if (state.highlighted.has_value()) {
        text += state.highlighted->style + (state.highlighted->persistent ? "/persistent" : "/timed");
    } else {
        text += "-";
    }
    return text + (state.scrollFraction.has_value() ? " scrollFraction" : "");
}

/// One line per element, in the order of the document, after the line of the two members that Seraphis leaves out.
[[nodiscard]] std::vector<std::string> describe(const Presentation::PresentationState& state) {
    std::vector<std::string> lines;
    lines.reserve(state.elements.size() + 1);
    lines.push_back("selectedTab=" + state.selectedTab.value_or("-") + " mode=" + state.presentationMode.value_or("-"));
    for (const Presentation::ElementStateEntry& entry : state.elements) {
        lines.push_back(entry.elementId + ": " + describe(entry.state));
    }
    return lines;
}

[[nodiscard]] std::string causeText(const Cause& cause) {
    return cause.has_value() ? " by " + std::to_string(cause.value_or(0)) : std::string();
}

[[nodiscard]] std::string stateEventLine(EventType type, const std::string& elementId,
                                         const Presentation::ElementState& state, const Cause& cause) {
    return std::string(Presentation::toWireName(type)) + " " + elementId + causeText(cause) + ": " + describe(state);
}

[[nodiscard]] std::string completedLine(OperationId id) { return "action_completed completed" + causeText(id); }

[[nodiscard]] std::string failedLine(OperationId id, OperationStatus status, ErrorCode code) {
    return "action_failed " + std::string(Presentation::toWireName(status)) + causeText(id) + ": " +
           std::string(Presentation::toWireName(code));
}

/// The same forms for an event that arrived. Anything an event of its type must not carry makes a line of its own form.
[[nodiscard]] std::string describe(const Presentation::PresentationEvent& event) {
    const bool terminal = event.type == EventType::ActionCompleted || event.type == EventType::ActionFailed;
    std::string line = std::string(Presentation::toWireName(event.type));
    if (event.elementId.has_value()) {
        line += " " + event.elementId.value_or("");
    }
    if (event.status.has_value()) {
        line += " " + std::string(Presentation::toWireName(event.status.value_or(OperationStatus::Accepted)));
    }
    line += causeText(event.operationId);
    if (event.state.has_value()) {
        line += ": " + describe(event.state.value_or(Presentation::ElementState{}));
    }
    if (event.error.has_value()) {
        const ErrorCode code = event.error.value_or(Presentation::PresentationError{}).code;
        line += ": " + std::string(Presentation::toWireName(code));
    }
    if (terminal && !event.operationId.has_value()) {
        line += " (no operationId)";
    }
    if (event.schemaRevision.has_value() || event.schemaGeneration.has_value()) {
        line += " (schema numbers)";
    }
    return line;
}

/// Equal lists, or the first line that differs: a page change alone sends about a hundred events.
void checkLines(std::string_view what, const std::vector<std::string>& actual,
                const std::vector<std::string>& expected) {
    const auto [actualAt, expectedAt] = std::ranges::mismatch(actual, expected);
    INFO(what << ": first difference at line " << (actualAt - actual.begin()));
    INFO("actual:   " << (actualAt == actual.end() ? std::string("(end)") : *actualAt));
    INFO("expected: " << (expectedAt == expected.end() ? std::string("(end)") : *expectedAt));
    CHECK(actual.size() == expected.size());
    const bool equal = actualAt == actual.end() && expectedAt == expected.end();
    CHECK(equal);
}

// ==============================================================================
// What a state shows, in the words of a case
// ==============================================================================

/// The set properties of a state, written by hand in the cases. The default is the default state (FR-038).
struct Shown {
    int page = 0;
    bool expanded = false;
    std::string_view popup;    // "" = none
    std::string_view tooltip;  // "" = none
    std::vector<std::string_view> highlights;
};

[[nodiscard]] std::string joinSorted(std::vector<std::string> ids) {
    std::ranges::sort(ids);
    std::string text;
    for (const std::string& id : ids) {
        text += " " + id;
    }
    return text;
}

[[nodiscard]] std::string describe(const Shown& shown) {
    std::string text = "selected " + std::string(kPages.at(static_cast<std::size_t>(shown.page)));
    text += "; expanded";
    text += shown.expanded ? " " + std::string(kDrawer) : std::string();
    text += "; open";
    text += shown.popup.empty() ? std::string() : " " + std::string(shown.popup);
    text += "; tooltip";
    text += shown.tooltip.empty() ? std::string() : " " + std::string(shown.tooltip);
    return text + "; highlighted" + joinSorted({shown.highlights.begin(), shown.highlights.end()});
}

/// The same text for a state that was read.
[[nodiscard]] std::string shownIn(const Presentation::PresentationState& state) {
    std::vector<std::string> selected;
    std::vector<std::string> expanded;
    std::vector<std::string> open;
    std::vector<std::string> tooltips;
    std::vector<std::string> highlighted;
    for (const Presentation::ElementStateEntry& entry : state.elements) {
        if (entry.state.selected.value_or(false)) {
            selected.push_back(entry.elementId);
        }
        if (entry.state.expanded.value_or(false)) {
            expanded.push_back(entry.elementId);
        }
        if (entry.state.open.value_or(false)) {
            open.push_back(entry.elementId);
        }
        if (entry.state.tooltipVisible.value_or(false)) {
            tooltips.push_back(entry.elementId);
        }
        if (entry.state.highlighted.has_value()) {
            highlighted.push_back(entry.elementId);
        }
    }
    return "selected" + joinSorted(std::move(selected)) + "; expanded" + joinSorted(std::move(expanded)) + "; open" +
           joinSorted(std::move(open)) + "; tooltip" + joinSorted(std::move(tooltips)) + "; highlighted" +
           joinSorted(std::move(highlighted));
}

/// The reported state and the live views both show exactly this.
void checkShown(PresentationSession& session, const Shown& expected) {
    CHECK(shownIn(readViews(session)) == describe(expected));
    CHECK(shownIn(must(session.state().result).state) == describe(expected));
}

/// The default state of FR-038, read from the state, the views and the frame.
void checkDefaultState(PresentationSession& session) {
    checkShown(session, Shown{});
    CHECK(drawerIsAtCollapsedRect(session));
    CHECK(controlValue(session, "drawer.handle") == 0.0F);
    CHECK(controlValue(session, "drawer.tab_switch") == 0.0F);
    CHECK(session.frame()->getModalView() == nullptr);
    CHECK(overlayCount(session.frame()) == 0U);
}

[[nodiscard]] std::vector<std::string> inSchemaOrder(const Presentation::PresentationState& state,
                                                     const std::vector<std::string_view>& ids) {
    std::vector<std::string> ordered;
    for (const Presentation::ElementStateEntry& entry : state.elements) {
        if (std::ranges::find(ids, std::string_view(entry.elementId)) != ids.end()) {
            ordered.push_back(entry.elementId);
        }
    }
    REQUIRE(ordered.size() == ids.size());
    return ordered;
}

// ==============================================================================
// The expected events of a step
// ==============================================================================

/// Usage: make the change, drain once, write down what must have happened, verify(). Needs an open editor.
class EventScript {
public:
    explicit EventScript(PresentationSession& session) : session_(session), model_(readViews(session)) {}

    /// One change of one element.
    void open(std::string_view id, bool value, const Cause& cause) {
        change(id, cause, [value](Presentation::ElementState& state) { state.open = value; });
    }
    void tooltip(std::string_view id, bool value, const Cause& cause) {
        change(id, cause, [value](Presentation::ElementState& state) { state.tooltipVisible = value; });
    }
    void highlight(std::string_view id, bool value, const Cause& cause) {
        change(id, cause, [value](Presentation::ElementState& state) {
            state.highlighted.reset();
            if (value) {
                state.highlighted = Presentation::HighlightState{.style = "demo_focus", .persistent = true};
            }
        });
    }
    void expanded(bool value, const Cause& cause) {
        change(kDrawer, cause, [value](Presentation::ElementState& state) { state.expanded = value; });
    }

    /// The page change as one change: the tabs, and what lies on the pages with its tooltips (contract, "Visibility").
    /// What must leave the page first is written down before it.
    void selectPage(int page, const Cause& cause) {
        constexpr int kFirstPlace = static_cast<int>(::Seraphis::ViewPlace::Page0);
        Presentation::PresentationState after = model_;
        for (const OracleElement& element : kOracleElements) {
            if (element.segment >= 0) {
                stateOf(after, element.id).selected = element.segment == page;
            }
            const int pageOfElement = static_cast<int>(element.place) - kFirstPlace;
            if (pageOfElement < 0) {
                continue;  // on the surface, or in the drawer's own strip
            }
            setVisible(after, element.id, pageOfElement == page);
            if (element.hasTooltip) {
                setVisible(after, std::string(element.id) + ".tooltip", pageOfElement == page);
            }
        }
        advanceTo(after, cause);
    }

    void completed(OperationId id) { expected_.push_back(completedLine(id)); }
    void failed(OperationId id, ErrorCode code) {
        expected_.push_back(failedLine(id, OperationStatus::Failed, code));
    }
    void cancelled(OperationId id) {
        expected_.push_back(failedLine(id, OperationStatus::Cancelled, ErrorCode::OperationCancelled));
    }

    /// The events since the last call are exactly those written down, numbered without a gap; the model, the live views
    /// and the reported state are the same; and no raw document carries `selectedTab` (DS2).
    void verify() {
        const std::vector<std::string> documents = session_.takeEvents();
        for (const std::string& document : documents) {
            checkNoSelectedTab(document);
        }
        std::vector<std::string> actual;
        for (const Presentation::PresentationEvent& event : decodeEvents(documents)) {
            noteSequence(event);
            if (event.type == EventType::ActionCompleted || event.type == EventType::ActionFailed) {
                terminals_.push_back(event.operationId.value_or(0));
            }
            actual.push_back(describe(event));
        }
        checkLines("the events", actual, expected_);
        expected_.clear();

        const std::vector<std::string> views = describe(readViews(session_));
        checkLines("the views against the changes written down", views, describe(model_));
        checkLines("the reported state against the views", describe(must(session_.state().result).state), views);

        const nlohmann::json raw = session_.call("get_presentation_state", nlohmann::json::object());
        const bool holdsElements = raw.value("state", nlohmann::json::object()).contains("elements");
        CHECK(holdsElements);
        checkNoSelectedTab(raw.dump());
    }

    /// Forgets the events of a preparation and starts again from the live views.
    void restart() {
        for (const Presentation::PresentationEvent& event : decodeEvents(session_.takeEvents())) {
            noteSequence(event);
        }
        expected_.clear();
        model_ = readViews(session_);
    }

    /// The operations whose terminal event has arrived, in that order. A second event for one shows twice.
    [[nodiscard]] const std::vector<OperationId>& terminals() const { return terminals_; }

private:
    static void checkNoSelectedTab(const std::string& document) {
        const bool holdsSelectedTab = document.find("selectedTab") != std::string::npos;
        CHECK_FALSE(holdsSelectedTab);
    }

    [[nodiscard]] static Presentation::ElementState& stateOf(Presentation::PresentationState& state,
                                                             std::string_view id) {
        const auto entry = std::ranges::find(state.elements, id, &Presentation::ElementStateEntry::elementId);
        REQUIRE(entry != state.elements.end());
        return entry->state;
    }

    static void setVisible(Presentation::PresentationState& state, std::string_view id, bool visible) {
        Presentation::ElementState& element = stateOf(state, id);
        element.visible = visible;
        element.available = visible;
    }

    void noteSequence(const Presentation::PresentationEvent& event) {
        CHECK(event.sequence == sequence_ + 1);
        sequence_ = event.sequence;
    }

    template <typename Change>
    void change(std::string_view id, const Cause& cause, const Change& apply) {
        Presentation::PresentationState after = model_;
        apply(stateOf(after, id));
        advanceTo(after, cause);
    }

    void advanceTo(const Presentation::PresentationState& after, const Cause& cause) {
        REQUIRE(after.elements.size() == model_.elements.size());
        for (std::size_t i = 0; i < after.elements.size(); ++i) {
            const Presentation::ElementStateEntry& now = after.elements[i];
            const Presentation::ElementState& before = model_.elements[i].state;
            if (describe(now.state) == describe(before)) {
                continue;
            }
            expected_.push_back(stateEventLine(EventType::PresentationStateChanged, now.elementId, now.state, cause));
            if (now.state.selected.value_or(false) && !before.selected.value_or(false)) {
                expected_.push_back(stateEventLine(EventType::SelectedTabChanged, now.elementId, now.state, cause));
            }
            if (now.state.visible != before.visible || now.state.available != before.available) {
                expected_.push_back(
                    stateEventLine(EventType::ElementVisibilityChanged, now.elementId, now.state, cause));
            }
        }
        model_ = after;
    }

    PresentationSession& session_;  // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members): bound to it for life
    Presentation::PresentationState model_;
    std::vector<std::string> expected_;
    std::vector<OperationId> terminals_;
    std::uint64_t sequence_ = 0;  // the plugin session starts at 1
};

/// The drawer's rectangle at the moment each `action_completed` arrives. For one open editor.
class DrawerAtCompletion {
public:
    explicit DrawerAtCompletion(PresentationSession& session) : session_(session), drawer_(viewOf(session, kDrawer)) {
        session_.setEventObserver([this](const std::string& document) {
            if (document.find("\"action_completed\"") != std::string::npos) {
                rects_.push_back(drawer_->getViewSize());
            }
        });
    }
    ~DrawerAtCompletion() { session_.setEventObserver({}); }  // the session outlives this object

    DrawerAtCompletion(const DrawerAtCompletion&) = delete;
    DrawerAtCompletion& operator=(const DrawerAtCompletion&) = delete;
    DrawerAtCompletion(DrawerAtCompletion&&) = delete;
    DrawerAtCompletion& operator=(DrawerAtCompletion&&) = delete;

    /// Those since the last call.
    [[nodiscard]] std::vector<VSTGUI::CRect> take() { return std::exchange(rects_, {}); }

private:
    PresentationSession& session_;  // NOLINT(cppcoreguidelines-avoid-const-or-ref-data-members): bound to it for life
    VSTGUI::CView* drawer_;
    std::vector<VSTGUI::CRect> rects_;
};

// ==============================================================================
// set_presentation_state
// ==============================================================================

[[nodiscard]] Presentation::StateChange turnOn(std::string_view id, StateProperty property) {
    return {.elementId = std::string(id), .property = property, .value = true};
}

[[nodiscard]] Presentation::StateChange turnOff(std::string_view id, StateProperty property) {
    return {.elementId = std::string(id), .property = property, .value = false};
}

[[nodiscard]] Presentation::StateChange selectChange(int page) {
    return turnOn(kPages.at(static_cast<std::size_t>(page)), StateProperty::Selected);
}

/// One result per change, in request order, with these outcomes; an error exactly where the outcome is `failed`.
void checkResults(const std::vector<Presentation::ChangeResult>& results,
                  const std::vector<Presentation::StateChange>& changes,
                  std::initializer_list<ChangeOutcome> outcomes) {
    REQUIRE(results.size() == changes.size());
    REQUIRE(outcomes.size() == changes.size());
    for (std::size_t i = 0; i < results.size(); ++i) {
        CAPTURE(i, changes[i].elementId);
        const ChangeOutcome expected = *(outcomes.begin() + i);
        CHECK(results[i].elementId == changes[i].elementId);
        CHECK(results[i].property == changes[i].property);
        CHECK(Presentation::toWireName(results[i].outcome) == Presentation::toWireName(expected));
        CHECK(results[i].error.has_value() == (expected == ChangeOutcome::Failed));
    }
}

/// Sends the request, which must be admitted, and drains until it has ended.
[[nodiscard]] Presentation::OperationRecord applyChanges(PresentationSession& session,
                                                         const std::vector<Presentation::StateChange>& changes) {
    const Presentation::StateChangeResponse response = session.setState({.changes = changes});
    REQUIRE_FALSE(isTerminal(response.status));
    settle(session, response.operationId);
    return recordOf(session, response.operationId);
}

/// From the default state to page.body with the drawer open.
void openBodyPage(PresentationSession& session) {
    const std::vector<Presentation::StateChange> changes{selectChange(kBodyPage),
                                                         turnOn(kDrawer, StateProperty::Expanded)};
    REQUIRE(applyChanges(session, changes).status == OperationStatus::Completed);
}

// ==============================================================================
// The start states of SC-021
// ==============================================================================

/// What one combination of page and drawer offers. Every element of it shows there.
struct Scene {
    std::array<std::string_view, 4> highlights;  // besides the four that enterStartState adds
    std::string_view tooltip;
    std::string_view menu;
};

/// The open drawer covers all of these but the handle.
constexpr Scene kCollapsedScene{
    .highlights = {"macros.macro_gravity", "macros.macro_entropy", "cloud_view.tilt", "drawer.handle"},
    .tooltip = "cloud_view.blend.tooltip",
    .menu = kHeaderMenu};

/// By page. Cloud and Aether have no option menu.
constexpr std::array<Scene, 7> kOpenScenes{{
    {.highlights = {"cloud.cloud_richness", "cloud.cloud_gravity", "cloud.cloud_attack",
                    "cloud.cloud_env_offset_spread"},
     .tooltip = "cloud.cloud_decay.tooltip",
     .menu = kHeaderMenu},
    {.highlights = {"morph.morph_entropy", "morph.morph_travel_mode", "morph.morph_state_d", "morph.edit_slot"},
     .tooltip = "morph.morph_state_a.tooltip",
     .menu = "morph.morph_travel_mode"},
    {.highlights = {"body.body_material", "body.body_drive", "body.body_cloud_mix", "body.body_resonator_bypass"},
     .tooltip = "body.body_width.tooltip",
     .menu = kBodyMenu},
    {.highlights = {"atmos.atmos_level", "atmos.atmos_freeze", "atmos.atmos_pitch", "atmos.atmos_grain_envelope"},
     .tooltip = "atmos.atmos_blur.tooltip",
     .menu = "atmos.atmos_grain_envelope"},
    {.highlights = {"aether.aether_mix", "aether.aether_freeze", "aether.aether_shimmer_fifth", "aether.aether_width"},
     .tooltip = "aether.aether_size.tooltip",
     .menu = kHeaderMenu},
    {.highlights = {"fx.fx_saturation", "fx.fx_delay_spread_direction", "fx.fx_delay_sync_note",
                    "fx.fx_azimuth_depth"},
     .tooltip = "fx.fx_delay_mix.tooltip",
     .menu = "fx.fx_delay_sync_note"},
    {.highlights = {"life_env.life_spatial_depth", "life_env.env_mode", "life_env.env_stage_two",
                    "life_env.env_release"},
     .tooltip = "life_env.life_voice_width.tooltip",
     .menu = "life_env.env_mode"},
}};

enum class StartExtra : std::uint8_t { Nothing, Overlays, Browser, Menu };

/// Puts the editor, which is in the default state, into a start state. Returns what must show.
[[nodiscard]] Shown enterStartState(PresentationSession& session, int page, bool expanded, StartExtra extra) {
    const Scene& scene = expanded ? kOpenScenes.at(static_cast<std::size_t>(page)) : kCollapsedScene;
    // The drawer before the highlights: a page's element shows only in an open drawer.
    std::vector<Presentation::StateChange> changes{
        selectChange(page),
        {.elementId = std::string(kDrawer), .property = StateProperty::Expanded, .value = expanded}};
    Shown shown{.page = page, .expanded = expanded, .popup = "", .tooltip = "", .highlights = {}};
    switch (extra) {
    case StartExtra::Nothing:
        break;
    case StartExtra::Overlays:
        shown.highlights = {kDrawer, "cloud_view.constellation", kGain, kPages.at(static_cast<std::size_t>(page))};
        shown.highlights.insert(shown.highlights.end(), scene.highlights.begin(), scene.highlights.end());
        REQUIRE(shown.highlights.size() == 8U);
        shown.tooltip = scene.tooltip;
        for (const std::string_view id : shown.highlights) {
            changes.push_back(turnOn(id, StateProperty::Highlighted));
        }
        changes.push_back(turnOn(shown.tooltip, StateProperty::TooltipVisible));
        break;
    case StartExtra::Browser:
        shown.popup = kBrowser;
        changes.push_back(turnOn(shown.popup, StateProperty::Open));
        break;
    case StartExtra::Menu:
        shown.popup = scene.menu;
        changes.push_back(turnOn(shown.popup, StateProperty::Open));
        break;
    }
    REQUIRE(applyChanges(session, changes).status == OperationStatus::Completed);
    return shown;
}

/// Every restorable value of the reported state, in schema order: a capture.
[[nodiscard]] std::vector<Presentation::StateChange> captureState(PresentationSession& session) {
    std::vector<Presentation::StateChange> captured;
    const Presentation::StateReport report = must(session.state().result);
    for (const Presentation::ElementStateEntry& entry : report.state.elements) {
        if (entry.state.selected.has_value()) {
            captured.push_back({.elementId = entry.elementId,
                                .property = StateProperty::Selected,
                                .value = entry.state.selected.value_or(false)});
        }
        if (entry.state.expanded.has_value()) {
            captured.push_back({.elementId = entry.elementId,
                                .property = StateProperty::Expanded,
                                .value = entry.state.expanded.value_or(false)});
        }
    }
    return captured;
}

[[nodiscard]] std::string valuesText(const std::vector<Presentation::StateChange>& values) {
    std::string text;
    for (const Presentation::StateChange& value : values) {
        text += value.elementId + "." + std::string(Presentation::toWireName(value.property)) +
                (value.value ? "=1 " : "=0 ");
    }
    return text;
}

/// The contract's restore: the captured `expanded` values, then the captured selection.
void restoreState(PresentationSession& session, const std::vector<Presentation::StateChange>& captured) {
    std::vector<Presentation::StateChange> changes;
    std::ranges::copy_if(captured, std::back_inserter(changes), [](const Presentation::StateChange& value) {
        return value.property == StateProperty::Expanded;
    });
    std::ranges::copy_if(captured, std::back_inserter(changes), [](const Presentation::StateChange& value) {
        return value.property == StateProperty::Selected && value.value;
    });
    const Presentation::OperationRecord record = applyChanges(session, changes);
    CHECK(record.status == OperationStatus::Completed);
    checkResults(record.results, changes, {ChangeOutcome::Applied, ChangeOutcome::Applied});
}

/// The common checks reach the session through these. An editor that is already open stays the open one.
[[nodiscard]] ConformanceHooks hooksFor(PresentationSession& session) {
    ConformanceHooks hooks;
    hooks.openEditor = [&session] {
        if (session.editor() == nullptr) {
            REQUIRE(session.openEditor());
        }
    };
    hooks.closeEditor = [&session] { session.closeEditor(); };
    hooks.drain = [&session] { session.drain(); };
    hooks.transport = [&session] { return session.transport(); };
    hooks.readViews = [&session] { return readViews(session); };
    hooks.takeEvents = [&session] { return decodeEvents(session.takeEvents()); };
    hooks.observeEvents = [&session](const std::function<void(const Presentation::PresentationEvent&)>& observer) {
        if (!observer) {
            session.setEventObserver({});
            return;
        }
        session.setEventObserver([observer](const std::string& document) {
            for (const Presentation::PresentationEvent& event : decodeEvents({document})) {
                observer(event);
            }
        });
    };
    return hooks;
}

}  // namespace

// ==============================================================================
// SC-020
// ==============================================================================

TEST_CASE("Seraphis_PresentationStateAndEvents", "[seraphis][presentation]") {
    PresentationSession session;

    SECTION("the reported state equals the views") { checkStateEqualsViews(hooksFor(session)); }

    SECTION("the emission rules") { checkEventRules(hooksFor(session)); }

    SECTION("a scripted sequence of host requests and user-side changes") {
        const std::string_view menuTooltip = "body.body_material.tooltip";
        const std::string_view pageTooltip = "morph.morph_entropy.tooltip";
        std::vector<OperationId> issued;
        const auto note = [&issued](OperationId id) {
            issued.push_back(id);
            return id;
        };

        EventScript script(session);
        session.drain();
        script.verify();  // opening an editor sends nothing
        checkDefaultState(session);

        // The host highlights a control that the drawer never touches.
        OperationId id = note(accepted(session.perform(kGain, ActionType::Highlight)));
        session.drain();
        script.highlight(kGain, true, id);
        script.completed(id);
        script.verify();
        checkShown(session, {.highlights = {kGain}});

        // The user pulls the drawer up. One drain is enough.
        userPressHandle(session);
        session.drain();
        script.expanded(true, std::nullopt);
        script.verify();
        checkShown(session, {.expanded = true, .highlights = {kGain}});

        id = note(accepted(session.perform("cloud.cloud_richness", ActionType::Highlight)));
        session.drain();
        script.highlight("cloud.cloud_richness", true, id);
        script.completed(id);
        script.verify();

        // The user leaves the page: its highlight goes first, the header's stays.
        userPressTab(session, kBodyPage);
        session.drain();
        script.highlight("cloud.cloud_richness", false, std::nullopt);
        script.selectPage(kBodyPage, std::nullopt);
        script.verify();
        checkShown(session, {.page = kBodyPage, .expanded = true, .highlights = {kGain}});

        id = note(accepted(session.perform(menuTooltip, ActionType::ShowTooltip)));
        session.drain();
        script.tooltip(menuTooltip, true, id);
        script.completed(id);
        script.verify();

        // A menu that the host opens is reported complete once it is fully drawn.
        id = note(pending(session.perform(kBodyMenu, ActionType::Open)));
        settle(session, id);
        script.open(kBodyMenu, true, id);
        script.completed(id);
        script.verify();

        id = note(accepted(session.perform("body.body_drive", ActionType::Highlight)));
        session.drain();
        script.highlight("body.body_drive", true, id);
        script.completed(id);
        script.verify();
        checkShown(session, {.page = kBodyPage,
                             .expanded = true,
                             .popup = kBodyMenu,
                             .tooltip = menuTooltip,
                             .highlights = {kGain, "body.body_drive"}});

        // The user picks a row in the menu that the host opened.
        userPickRow(session, 1);
        waitUntilMenuIsGone(session);
        session.drain();
        script.open(kBodyMenu, false, std::nullopt);
        script.verify();

        // The user opens a second menu above the host's: the first one closes and is reported first.
        id = note(pending(session.perform(kHeaderMenu, ActionType::Open)));
        settle(session, id);
        script.open(kHeaderMenu, true, id);
        script.completed(id);
        script.verify();
        userOpenMenu(session, kBodyMenu);
        session.drain();
        script.open(kHeaderMenu, false, std::nullopt);
        script.open(kBodyMenu, true, std::nullopt);
        script.verify();

        // The host opens the preset browser: the same rule, now with its operation.
        id = note(accepted(session.perform(kBrowser, ActionType::Open)));
        session.drain();
        script.open(kBodyMenu, false, id);
        script.open(kBrowser, true, id);
        script.completed(id);
        script.verify();

        // A request for what already is: only the terminal event.
        id = note(accepted(session.perform(kBrowser, ActionType::Open)));
        session.drain();
        script.completed(id);
        script.verify();

        id = note(accepted(session.perform("body.body_drive", ActionType::ClearHighlight)));
        session.drain();
        script.highlight("body.body_drive", false, id);
        script.completed(id);
        script.verify();

        // The host collapses the drawer: the tooltip of one of its elements goes first. The browser is no part of it.
        id = note(accepted(session.perform(kDrawer, ActionType::Collapse)));
        session.drain();
        script.tooltip(menuTooltip, false, id);
        script.expanded(false, id);
        script.completed(id);
        script.verify();
        checkShown(session, {.page = kBodyPage, .popup = kBrowser, .highlights = {kGain}});

        id = note(accepted(session.perform(kDrawer, ActionType::Collapse)));
        session.drain();
        script.completed(id);
        script.verify();

        // The host changes the page and leaves the drawer where it is (DS7).
        id = note(accepted(session.perform(kPages[kFxPage], ActionType::Select)));
        session.drain();
        script.selectPage(kFxPage, id);
        script.completed(id);
        script.verify();
        checkShown(session, {.page = kFxPage, .popup = kBrowser, .highlights = {kGain}});

        // The browser closes the way its own close button closes it.
        Krate::Plugins::PresetBrowserView* const browser = session.controller().presetBrowserForTest();
        REQUIRE(browser != nullptr);
        browser->close();
        session.drain();
        script.open(kBrowser, false, std::nullopt);
        script.verify();

        // The host opens and closes it, then the user does with the Presets button.
        id = note(accepted(session.perform(kBrowser, ActionType::Open)));
        session.drain();
        script.open(kBrowser, true, id);
        script.completed(id);
        script.verify();
        id = note(accepted(session.perform(kBrowser, ActionType::Close)));
        session.drain();
        script.open(kBrowser, false, id);
        script.completed(id);
        script.verify();
        userPressPresets(session);
        session.drain();
        script.open(kBrowser, true, std::nullopt);
        script.verify();
        userPressPresets(session);
        session.drain();
        script.open(kBrowser, false, std::nullopt);
        script.verify();

        // A tab that the user presses in the collapsed drawer selects its page and opens the drawer.
        userPressTab(session, kMorphPage);
        session.drain();
        script.selectPage(kMorphPage, std::nullopt);
        script.expanded(true, std::nullopt);
        script.verify();
        checkShown(session, {.page = kMorphPage, .expanded = true, .highlights = {kGain}});

        // The user opens a menu and dismisses it.
        userOpenMenu(session, "morph.morph_travel_mode");
        session.drain();
        script.open("morph.morph_travel_mode", true, std::nullopt);
        script.verify();
        userDismissMenu(session);
        waitUntilMenuIsGone(session);
        session.drain();
        script.open("morph.morph_travel_mode", false, std::nullopt);
        script.verify();

        // The user pushes the drawer down while a tooltip of the page shows.
        id = note(accepted(session.perform(pageTooltip, ActionType::ShowTooltip)));
        session.drain();
        script.tooltip(pageTooltip, true, id);
        script.completed(id);
        script.verify();
        userPressHandle(session);
        session.drain();
        script.tooltip(pageTooltip, false, std::nullopt);
        script.expanded(false, std::nullopt);
        script.verify();
        checkShown(session, {.page = kMorphPage, .highlights = {kGain}});

        // A request that fails in its own response still has its terminal event, and changes nothing.
        id = note(refused(session.perform("cloud.no_such_control", ActionType::Highlight), ErrorCode::UnknownElement));
        session.drain();
        script.failed(id, ErrorCode::UnknownElement);
        script.verify();

        id = note(accepted(session.clearAll()));
        session.drain();
        script.highlight(kGain, false, id);
        script.completed(id);
        script.verify();

        id = note(accepted(session.perform(kDrawer, ActionType::Expand)));
        session.drain();
        script.expanded(true, id);
        script.completed(id);
        script.verify();

        id = note(accepted(session.reset()));
        session.drain();
        script.selectPage(0, id);
        script.expanded(false, id);
        script.completed(id);
        script.verify();
        checkDefaultState(session);

        // One terminal event per operation, in the order in which the operations ended, which is that of the requests.
        std::vector<OperationId> ended;
        for (const Presentation::OperationRecord& record : session.endedOperations()) {
            ended.push_back(record.operationId);
        }
        CHECK(script.terminals() == issued);
        CHECK(ended == issued);
    }
}

// ==============================================================================
// SC-021
// ==============================================================================

TEST_CASE("Seraphis_PresentationResetAndRestore", "[seraphis][presentation]") {
    PresentationSession session;

    SECTION("a reset from each of the 56 start states") {
        EventScript script(session);
        DrawerAtCompletion drawer(session);
        int startStates = 0;
        for (int page = 0; std::cmp_less(page, kPages.size()); ++page) {
            for (const bool expanded : {false, true}) {
                for (const StartExtra extra :
                     {StartExtra::Nothing, StartExtra::Overlays, StartExtra::Browser, StartExtra::Menu}) {
                    ++startStates;
                    CAPTURE(page, expanded, static_cast<int>(extra));
                    const Shown start = enterStartState(session, page, expanded, extra);
                    checkShown(session, start);
                    script.restart();
                    static_cast<void>(drawer.take());

                    const OperationId id = accepted(session.reset());
                    session.drain();
                    if (!start.popup.empty()) {
                        script.open(start.popup, false, id);
                    }
                    if (!start.tooltip.empty()) {
                        script.tooltip(start.tooltip, false, id);
                    }
                    for (const std::string& highlighted : inSchemaOrder(readViews(session), start.highlights)) {
                        script.highlight(highlighted, false, id);
                    }
                    script.selectPage(0, id);
                    script.expanded(false, id);
                    script.completed(id);
                    script.verify();
                    checkDefaultState(session);
                    CHECK(recordOf(session, id).status == OperationStatus::Completed);

                    const std::vector<VSTGUI::CRect> atCompletion = drawer.take();
                    REQUIRE(atCompletion.size() == 1U);
                    const bool collapsed = atCompletion.front() == ::Seraphis::UI::DrawerContainer::kCollapsedRect;
                    CHECK(collapsed);
                }
            }
        }
        CHECK(startStates == 56);
    }

    SECTION("a reset in the default state sends only its terminal event") {
        EventScript script(session);
        const OperationId id = accepted(session.reset());
        session.drain();
        script.completed(id);
        script.verify();
        checkDefaultState(session);
        CHECK(recordOf(session, id).status == OperationStatus::Completed);
    }

    SECTION("a reset while an open is still pending") {
        EventScript script(session);
        for (const bool inDrawer : {false, true}) {
            for (const bool onScreen : {false, true}) {  // false: both requests are applied in one drain
                CAPTURE(inDrawer, onScreen);
                const std::string_view menu = inDrawer ? kBodyMenu : kHeaderMenu;
                if (inDrawer) {
                    openBodyPage(session);
                }
                script.restart();

                const OperationId opening = pending(session.perform(menu, ActionType::Open));
                if (onScreen) {
                    session.drain();
                    holdFadeIn(session);
                    REQUIRE(recordOf(session, opening).status == OperationStatus::Pending);
                }
                const OperationId resetting = accepted(session.reset());
                session.drain();
                script.open(menu, true, opening);
                script.open(menu, false, resetting);
                script.selectPage(0, resetting);
                script.expanded(false, resetting);
                script.cancelled(opening);
                script.completed(resetting);
                script.verify();
                checkDefaultState(session);  // no menu is left

                const Presentation::OperationRecord superseded = recordOf(session, opening);
                CHECK(superseded.status == OperationStatus::Cancelled);
                CHECK(must(superseded.error).code == ErrorCode::OperationCancelled);
                CHECK(must(must(superseded.error).reason) == "superseded");
                CHECK(recordOf(session, resetting).status == OperationStatus::Completed);

                session.drain();
                script.verify();  // nothing comes later
            }
        }
    }

    SECTION("capture and restore") {
        int roundTrips = 0;
        for (int page = 0; std::cmp_less(page, kPages.size()); ++page) {
            for (const bool expanded : {false, true}) {
                ++roundTrips;
                CAPTURE(page, expanded);
                const Shown shown = enterStartState(session, page, expanded, StartExtra::Nothing);
                const std::vector<Presentation::StateChange> captured = captureState(session);
                CHECK(captured.size() == 8U);  // seven tabs and the drawer

                // In the same editor.
                const OperationId id = accepted(session.reset());
                session.drain();
                CHECK(recordOf(session, id).status == OperationStatus::Completed);
                checkDefaultState(session);
                restoreState(session, captured);
                CHECK(valuesText(captureState(session)) == valuesText(captured));
                checkShown(session, shown);

                // In a new one, which starts in the default state.
                session.closeEditor();
                REQUIRE(session.openEditor());
                session.drain();
                checkDefaultState(session);
                restoreState(session, captured);
                CHECK(valuesText(captureState(session)) == valuesText(captured));
                checkShown(session, shown);

                static_cast<void>(accepted(session.reset()));
                session.drain();
            }
        }
        CHECK(roundTrips == 14);
    }
}

// ==============================================================================
// SC-022
// ==============================================================================

TEST_CASE("Seraphis_PresentationSetState", "[seraphis][presentation]") {
    PresentationSession session;

    SECTION("one request opens the drawer, selects a page and highlights a control on it") {
        EventScript script(session);
        const std::vector<Presentation::StateChange> changes{turnOn(kDrawer, StateProperty::Expanded),
                                                             selectChange(kBodyPage),
                                                             turnOn("body.body_drive", StateProperty::Highlighted)};
        const Presentation::StateChangeResponse response = session.setState({.changes = changes});
        REQUIRE(response.status == OperationStatus::Accepted);
        CHECK(response.results.empty());
        const OperationId id = response.operationId;
        session.drain();

        const Presentation::OperationRecord record = recordOf(session, id);
        CHECK(record.operation == Presentation::OperationKind::SetPresentationState);
        CHECK(record.status == OperationStatus::Completed);
        checkResults(record.results, changes, {ChangeOutcome::Applied, ChangeOutcome::Applied, ChangeOutcome::Applied});
        script.expanded(true, id);
        script.selectPage(kBodyPage, id);
        script.highlight("body.body_drive", true, id);
        script.completed(id);
        script.verify();
        checkShown(session, {.page = kBodyPage, .expanded = true, .highlights = {"body.body_drive"}});
        CHECK(overlayRects(session.frame()).size() == 1U);
    }

    SECTION("the same without opening the drawer") {
        EventScript script(session);
        const std::vector<Presentation::StateChange> changes{selectChange(kBodyPage),
                                                             turnOn("body.body_drive", StateProperty::Highlighted)};
        const Presentation::StateChangeResponse response = session.setState({.changes = changes});
        REQUIRE(response.status == OperationStatus::Accepted);
        const OperationId id = response.operationId;
        session.drain();

        const Presentation::OperationRecord record = recordOf(session, id);
        CHECK(record.status == OperationStatus::Failed);
        checkResults(record.results, changes, {ChangeOutcome::Applied, ChangeOutcome::Failed});
        const Presentation::PresentationError ofChange = must(record.results[1].error);
        CHECK(ofChange.code == ErrorCode::ActionExecutionFailed);
        CHECK(must(ofChange.reason) == "element_not_shown");
        const Presentation::PresentationError ofRequest = must(record.error);
        CHECK(ofRequest.code == ErrorCode::ActionExecutionFailed);
        CHECK(must(ofRequest.reason) == "element_not_shown");
        script.selectPage(kBodyPage, id);
        script.failed(id, ErrorCode::ActionExecutionFailed);
        script.verify();
        checkShown(session, {.page = kBodyPage});  // the page stays, the drawer is still collapsed
        CHECK(drawerIsAtCollapsedRect(session));
        CHECK(overlayCount(session.frame()) == 0U);
    }

    SECTION("a change that fails while the request runs stops it, and the earlier ones stay") {
        EventScript script(session);
        const std::vector<Presentation::StateChange> changes{
            selectChange(kBodyPage),
            turnOn("cloud.cloud_richness", StateProperty::Highlighted),  // its page is no longer selected by then
            turnOn(kGain, StateProperty::Highlighted)};
        const Presentation::StateChangeResponse response = session.setState({.changes = changes});
        REQUIRE(response.status == OperationStatus::Accepted);
        const OperationId id = response.operationId;
        session.drain();

        const Presentation::OperationRecord record = recordOf(session, id);
        CHECK(record.status == OperationStatus::Failed);
        checkResults(record.results, changes,
                     {ChangeOutcome::Applied, ChangeOutcome::Failed, ChangeOutcome::NotApplied});
        CHECK(must(record.results[1].error).code == ErrorCode::ElementUnavailable);
        script.selectPage(kBodyPage, id);
        script.failed(id, must(record.error).code);
        script.verify();
        checkShown(session, {.page = kBodyPage});
        CHECK(overlayCount(session.frame()) == 0U);
    }

    SECTION("one invalid change between two valid ones: nothing is applied") {
        EventScript script(session);
        const std::vector<Presentation::StateChange> changes{
            turnOn(kDrawer, StateProperty::Expanded), turnOn("cloud.no_such_control", StateProperty::Highlighted),
            turnOn(kGain, StateProperty::Highlighted)};
        const Presentation::StateChangeResponse response = session.setState({.changes = changes});
        REQUIRE(response.status == OperationStatus::Failed);
        const ErrorCode requestCode = must(response.error).code;
        checkResults(response.results, changes,
                     {ChangeOutcome::NotApplied, ChangeOutcome::Failed, ChangeOutcome::NotApplied});
        CHECK(must(response.results[1].error).code == ErrorCode::UnknownElement);
        checkResults(recordOf(session, response.operationId).results, changes,
                     {ChangeOutcome::NotApplied, ChangeOutcome::Failed, ChangeOutcome::NotApplied});

        session.drain();
        script.failed(response.operationId, requestCode);
        script.verify();
        checkDefaultState(session);
    }

    SECTION("several invalid changes: each reports its own error") {
        EventScript script(session);
        const std::vector<Presentation::StateChange> changes{
            turnOn("cloud.no_such_control", StateProperty::Highlighted), turnOn(kDrawer, StateProperty::Expanded),
            turnOn(kGain, StateProperty::Expanded)};  // a control has no such property
        const Presentation::StateChangeResponse response = session.setState({.changes = changes});
        REQUIRE(response.status == OperationStatus::Failed);
        const ErrorCode requestCode = must(response.error).code;
        checkResults(response.results, changes,
                     {ChangeOutcome::Failed, ChangeOutcome::NotApplied, ChangeOutcome::Failed});
        CHECK(must(response.results[0].error).code == ErrorCode::UnknownElement);
        CHECK(must(response.results[2].error).code == ErrorCode::InvalidActionArguments);

        session.drain();
        script.failed(response.operationId, requestCode);
        script.verify();
        checkDefaultState(session);
    }

    SECTION("0 and 65 changes: the error is the whole answer") {
        // Ruling R-1. The count is check step 1, made by the decode before the plugin's provider is asked
        // (presentation-api.md "VST3 transport"), so no operation begins: no status, no identifier and no event.
        EventScript script(session);
        for (const std::size_t count : {std::size_t{0}, std::size_t{65}}) {
            CAPTURE(count);
            nlohmann::json changes = nlohmann::json::array();
            for (std::size_t i = 0; i < count; ++i) {
                changes.push_back({{"elementId", std::string(kGain)}, {"property", "highlighted"}, {"value", true}});
            }
            const nlohmann::json request = {{"changes", changes}};
            const nlohmann::json response = session.call("set_presentation_state", request);
            INFO(response.dump());
            const nlohmann::json error = response.value("error", nlohmann::json::object());
            CHECK(error.value("code", std::string()) == "invalid_action_arguments");
            CHECK(error.value("message", std::string()).starts_with("changes"));  // the field R-1 names
            CHECK_FALSE(response.contains("results"));
            CHECK_FALSE(response.contains("status"));
            CHECK_FALSE(response.contains("operationId"));

            session.drain();
            script.verify();  // nothing written down: no event arrived and nothing changed
        }
        checkDefaultState(session);
    }

    SECTION("a change after an open does not wait for the menu") {
        EventScript script(session);
        const std::vector<Presentation::StateChange> changes{turnOn(kHeaderMenu, StateProperty::Open),
                                                             turnOn(kGain, StateProperty::Highlighted)};
        const Presentation::StateChangeResponse response = session.setState({.changes = changes});
        REQUIRE_FALSE(isTerminal(response.status));
        const OperationId id = response.operationId;

        // One drain: both view changes are made, the menu still fades in and the operation waits for it.
        session.drain();
        CHECK(openMenuAlpha(session) < 1.0F);
        CHECK(recordOf(session, id).status == OperationStatus::Pending);
        checkShown(session, {.popup = kHeaderMenu, .highlights = {kGain}});
        CHECK(overlayRects(session.frame()).size() == 1U);

        settle(session, id);
        CHECK(openMenuAlpha(session) == 1.0F);
        const Presentation::OperationRecord record = recordOf(session, id);
        CHECK(record.status == OperationStatus::Completed);
        checkResults(record.results, changes, {ChangeOutcome::Applied, ChangeOutcome::Applied});
        script.open(kHeaderMenu, true, id);
        script.highlight(kGain, true, id);
        script.completed(id);
        script.verify();
    }

    SECTION("a menu that one request opens and closes again") {
        EventScript script(session);
        const std::vector<Presentation::StateChange> changes{turnOn(kHeaderMenu, StateProperty::Open),
                                                             turnOff(kHeaderMenu, StateProperty::Open)};
        const Presentation::StateChangeResponse response = session.setState({.changes = changes});
        REQUIRE_FALSE(isTerminal(response.status));
        const OperationId id = response.operationId;
        session.drain();

        const Presentation::OperationRecord record = recordOf(session, id);
        CHECK(record.status == OperationStatus::Completed);  // not superseded by its own close
        CHECK_FALSE(record.error.has_value());
        checkResults(record.results, changes, {ChangeOutcome::Applied, ChangeOutcome::Applied});
        script.open(kHeaderMenu, true, id);
        script.open(kHeaderMenu, false, id);
        script.completed(id);
        script.verify();
        checkDefaultState(session);
    }

    SECTION("a drawer menu that one request opens before it collapses the drawer") {
        openBodyPage(session);
        EventScript script(session);
        script.restart();
        const std::vector<Presentation::StateChange> changes{turnOn(kBodyMenu, StateProperty::Open),
                                                             turnOff(kDrawer, StateProperty::Expanded)};
        const Presentation::StateChangeResponse response = session.setState({.changes = changes});
        REQUIRE_FALSE(isTerminal(response.status));
        const OperationId id = response.operationId;
        session.drain();

        const Presentation::OperationRecord record = recordOf(session, id);
        CHECK(record.status == OperationStatus::Completed);
        CHECK_FALSE(record.error.has_value());
        checkResults(record.results, changes, {ChangeOutcome::Applied, ChangeOutcome::Applied});
        script.open(kBodyMenu, true, id);
        script.open(kBodyMenu, false, id);
        script.expanded(false, id);
        script.completed(id);
        script.verify();
        checkShown(session, {.page = kBodyPage});
        CHECK(session.frame()->getModalView() == nullptr);
        CHECK(drawerIsAtCollapsedRect(session));
    }

    SECTION("a request-level failure marks every change not_applied") {
        const std::vector<Presentation::StateChange> changes{turnOn(kDrawer, StateProperty::Expanded),
                                                             selectChange(kBodyPage),
                                                             turnOn("body.body_drive", StateProperty::Highlighted)};

        SECTION("no editor") {
            session.closeEditor();
            const Presentation::StateChangeResponse response = session.setState({.changes = changes});
            REQUIRE(response.status == OperationStatus::Failed);
            CHECK(must(response.error).code == ErrorCode::EditorUnavailable);
            checkResults(response.results, changes,
                         {ChangeOutcome::NotApplied, ChangeOutcome::NotApplied, ChangeOutcome::NotApplied});
        }

        SECTION("a wrong schema revision") {
            const Presentation::StateChangeResponse response =
                session.setState({.changes = changes, .schemaRevision = 2});
            REQUIRE(response.status == OperationStatus::Failed);
            const Presentation::PresentationError error = must(response.error);
            CHECK(error.code == ErrorCode::SchemaRevisionMismatch);
            CHECK(must(error.expectedSchemaRevision) == 2);
            CHECK(must(error.actualSchemaRevision) == 1);
            checkResults(response.results, changes,
                         {ChangeOutcome::NotApplied, ChangeOutcome::NotApplied, ChangeOutcome::NotApplied});
            session.drain();
            checkDefaultState(session);
        }

        SECTION("a wrong schema generation") {
            const Presentation::StateChangeResponse response =
                session.setState({.changes = changes, .schemaGeneration = 2});
            REQUIRE(response.status == OperationStatus::Failed);
            const Presentation::PresentationError error = must(response.error);
            CHECK(error.code == ErrorCode::SchemaRevisionMismatch);
            CHECK(must(error.expectedSchemaGeneration) == 2);
            CHECK(must(error.actualSchemaGeneration) == 1);
            checkResults(response.results, changes,
                         {ChangeOutcome::NotApplied, ChangeOutcome::NotApplied, ChangeOutcome::NotApplied});
            session.drain();
            checkDefaultState(session);
        }
    }
}

// ==============================================================================
// SC-025
// ==============================================================================

TEST_CASE("Seraphis_PresentationOperations", "[seraphis][presentation]") {
    SECTION("an operation that is not applied within its timeout fails and changes nothing") {
        PresentationSession session;
        EventScript script(session);
        session.setClock(std::chrono::steady_clock::now());
        const Presentation::ActionRequest shortRequest{
            .elementId = std::string(kGain), .action = ActionType::Highlight, .timeoutMs = 100};
        const Presentation::ActionRequest longRequest{
            .elementId = std::string(kDrawer), .action = ActionType::Expand, .timeoutMs = 1000};
        const OperationId late = accepted(session.perform(shortRequest));
        const OperationId inTime = accepted(session.perform(longRequest));
        session.advanceClock(std::chrono::milliseconds(101));
        session.drain();
        script.failed(late, ErrorCode::OperationTimeout);
        script.expanded(true, inTime);
        script.completed(inTime);
        script.verify();
        checkShown(session, {.expanded = true});

        const Presentation::OperationRecord record = recordOf(session, late);
        CHECK(record.status == OperationStatus::Failed);
        CHECK(must(record.error).code == ErrorCode::OperationTimeout);
    }

    SECTION("cancellation") {
        PresentationSession session;
        EventScript script(session);
        const OperationId id = accepted(session.perform(kDrawer, ActionType::Expand));
        const Presentation::CancelResult first = must(session.cancel(id).result);
        CHECK(first.operationId == id);
        CHECK(first.status == OperationStatus::Cancelled);
        CHECK_FALSE(first.alreadyTerminal);
        const Presentation::OperationRecord record = recordOf(session, id);
        CHECK(record.status == OperationStatus::Cancelled);
        CHECK(must(record.error).code == ErrorCode::OperationCancelled);

        session.drain();
        script.cancelled(id);
        script.verify();
        checkDefaultState(session);

        // Again: it had ended, and nothing more is sent.
        const Presentation::CancelResult again = must(session.cancel(id).result);
        CHECK(again.status == OperationStatus::Cancelled);
        CHECK(again.alreadyTerminal);

        const OperationId done = accepted(session.clearAll());
        session.drain();
        const Presentation::CancelResult tooLate = must(session.cancel(done).result);
        CHECK(tooLate.status == OperationStatus::Completed);
        CHECK(tooLate.alreadyTerminal);
        session.drain();
        script.completed(done);
        script.verify();

        // An identifier that was never issued.
        const Presentation::CancelResponse unknown = session.cancel(done + 1000);
        CHECK_FALSE(unknown.result.has_value());
        CHECK(must(unknown.error).code == ErrorCode::InvalidActionArguments);
    }

    SECTION("256 operations can wait, and the 257th is refused") {
        PresentationSession session;
        EventScript script(session);
        std::vector<OperationId> waiting;
        waiting.reserve(256);
        for (std::size_t i = 0; i < 256; ++i) {
            waiting.push_back(accepted(session.perform(kGain, ActionType::Highlight)));
        }
        CHECK(must(session.lifecycle().result).nonTerminalOperations == 256);

        const Presentation::ActionResponse oneMore = session.perform(kGain, ActionType::Highlight);
        const OperationId surplus = refused(oneMore, ErrorCode::ActionExecutionFailed);
        CHECK(must(must(oneMore.error).reason) == "too_many_pending_operations");
        CHECK(must(session.lifecycle().result).nonTerminalOperations == 256);

        // The refused one has ended already, so its event waits in front of the others.
        session.drain();
        script.failed(surplus, ErrorCode::ActionExecutionFailed);
        script.highlight(kGain, true, waiting.front());
        for (const OperationId id : waiting) {
            script.completed(id);
        }
        script.verify();
        CHECK(must(session.lifecycle().result).nonTerminalOperations == 0);

        const OperationId next = accepted(session.clearAll());
        session.drain();
        script.highlight(kGain, false, next);
        script.completed(next);
        script.verify();
    }

    SECTION("the last 256 records are kept") {
        PresentationSession session;
        std::vector<OperationId> ids;
        const auto completeSome = [&session, &ids](std::size_t count) {
            for (std::size_t i = 0; i < count; ++i) {
                ids.push_back(accepted(session.clearAll()));
            }
            session.drain();
        };
        constexpr std::size_t kDropped = 3;
        completeSome(kDropped);
        CHECK(recordOf(session, ids.front()).status == OperationStatus::Completed);
        completeSome(256);
        for (std::size_t i = 0; i < ids.size(); ++i) {
            CAPTURE(i);
            const Presentation::OperationStatusResponse response = session.operation(ids[i]);
            if (i < kDropped) {
                CHECK_FALSE(response.result.has_value());
                CHECK(must(response.error).code == ErrorCode::InvalidActionArguments);
            } else {
                const Presentation::OperationRecord record = must(response.result);
                CHECK(record.operationId == ids[i]);
                CHECK(record.operation == Presentation::OperationKind::ClearAllHighlights);
                CHECK(record.status == OperationStatus::Completed);
            }
        }
    }

    SECTION("identifiers rise over two editors and a second initialisation") {
        PresentationSession session;
        std::vector<OperationId> ids;
        const auto issueTwo = [&session, &ids] {
            ids.push_back(session.perform(kGain, ActionType::Highlight).operationId);
            ids.push_back(session.clearAll().operationId);
        };
        issueTwo();
        session.drain();
        REQUIRE(session.openSecondEditor());
        issueTwo();  // for the second editor, while the first is still open
        session.drain();
        session.closeEditor(WhichEditor::First);
        session.closeEditor(WhichEditor::Second);
        issueTwo();  // refused without an editor, and numbered all the same
        REQUIRE(session.openEditor());
        issueTwo();
        session.drain();
        session.closeEditor();
        session.reinitialize();
        issueTwo();
        REQUIRE(session.openEditor());
        issueTwo();
        session.drain();
        CHECK(recordOf(session, ids.back()).status == OperationStatus::Completed);

        REQUIRE(ids.size() == 12U);
        CHECK(ids.front() >= 1U);
        const bool rising = std::ranges::adjacent_find(ids, std::ranges::greater_equal{}) == ids.end();
        CHECK(rising);
    }

    SECTION("the terminal events of requests without an editor wait for the next one") {
        PresentationSession session(PresentationSessionOptions{.editor = SessionEditor::None});
        std::vector<OperationId> ids;
        for (std::size_t i = 0; i < 300; ++i) {
            CAPTURE(i);
            switch (i % 4) {
            case 0:
                ids.push_back(refused(session.perform(kGain, ActionType::Highlight), ErrorCode::EditorUnavailable));
                break;
            case 1: {
                const Presentation::StateChangeResponse response =
                    session.setState({.changes = {selectChange(kBodyPage)}});
                REQUIRE(response.status == OperationStatus::Failed);
                CHECK(must(response.error).code == ErrorCode::EditorUnavailable);
                ids.push_back(response.operationId);
                break;
            }
            case 2:
                ids.push_back(refused(session.clearAll(), ErrorCode::EditorUnavailable));
                break;
            default:
                ids.push_back(refused(session.reset(), ErrorCode::EditorUnavailable));
                break;
            }
        }
        CHECK(session.takeEvents().empty());
        CHECK_FALSE(session.operation(ids.front()).result.has_value());  // its record is dropped, its event is not

        REQUIRE(session.openEditor());
        EventScript script(session);
        const OperationId next = accepted(session.perform(kGain, ActionType::Highlight));
        session.drain();
        for (const OperationId id : ids) {
            script.failed(id, ErrorCode::EditorUnavailable);
        }
        script.highlight(kGain, true, next);
        script.completed(next);
        script.verify();
    }

    SECTION("terminate drops the events that still wait") {
        PresentationSession session(PresentationSessionOptions{.editor = SessionEditor::None});
        for (int i = 0; i < 10; ++i) {
            static_cast<void>(refused(session.clearAll(), ErrorCode::EditorUnavailable));
        }
        session.reinitialize();
        CHECK(session.takeEvents().empty());
        REQUIRE(session.openEditor());
        session.drain();
        CHECK(session.takeEvents().empty());

        // The receiver of the second life works: it gets the event of its own operation.
        const OperationId id = accepted(session.clearAll());
        session.drain();
        const std::vector<Presentation::PresentationEvent> events = decodeEvents(session.takeEvents());
        REQUIRE(events.size() == 1U);
        CHECK(describe(events.front()) == completedLine(id));
    }
}

TEST_CASE("Seraphis_PresentationSchemaChanged", "[seraphis][presentation]") {
    PresentationSession session;

    // An operation first, so that the next sequence number is not the first one.
    const OperationId before = accepted(session.perform(kGain, ActionType::Highlight));
    session.drain();
    const std::vector<Presentation::PresentationEvent> earlier = decodeEvents(session.takeEvents());
    REQUIRE_FALSE(earlier.empty());
    CHECK(describe(earlier.back()) == completedLine(before));
    CHECK(must(session.schema().result).schemaGeneration == 1);

    ::Seraphis::PresentationTestAccess::raiseSchemaGeneration(session.controller());
    session.drain();

    // Exactly one raw document, with exactly these four members, so no operationId.
    const std::vector<std::string> documents = session.takeEvents();
    REQUIRE(documents.size() == 1U);
    INFO(documents.front());
    const nlohmann::json expected = {{"type", "schema_changed"},
                                     {"sequence", earlier.back().sequence + 1},
                                     {"schemaRevision", 1},
                                     {"schemaGeneration", 2}};
    const bool equal = nlohmann::json::parse(documents.front()) == expected;
    CHECK(equal);
    session.drain();
    CHECK(session.takeEvents().empty());

    const Presentation::PresentationSchema schema = must(session.schema().result);
    CHECK(schema.schemaRevision == 1);
    CHECK(schema.schemaGeneration == 2);
    const Presentation::StateReport report = must(session.state().result);
    CHECK(report.schemaRevision == 1);
    CHECK(report.schemaGeneration == 2);

    // A request guarded with the old number is refused, with both values.
    const Presentation::ActionRequest guardedWithOld{
        .elementId = std::string(kGain), .action = ActionType::ClearHighlight, .schemaGeneration = 1};
    const Presentation::ActionResponse refusedAction = session.perform(guardedWithOld);
    static_cast<void>(refused(refusedAction, ErrorCode::SchemaRevisionMismatch));
    CHECK(must(must(refusedAction.error).expectedSchemaGeneration) == 1);
    CHECK(must(must(refusedAction.error).actualSchemaGeneration) == 2);

    const Presentation::StateChangeResponse refusedChange =
        session.setState({.changes = {turnOff(kGain, StateProperty::Highlighted)}, .schemaGeneration = 1});
    REQUIRE(refusedChange.status == OperationStatus::Failed);
    CHECK(must(refusedChange.error).code == ErrorCode::SchemaRevisionMismatch);
    CHECK(must(must(refusedChange.error).expectedSchemaGeneration) == 1);
    CHECK(must(must(refusedChange.error).actualSchemaGeneration) == 2);
    session.drain();
    checkShown(session, {.highlights = {kGain}});

    // One guarded with the current numbers is not.
    const Presentation::ActionRequest guardedWithNew{.elementId = std::string(kGain),
                                                     .action = ActionType::ClearHighlight,
                                                     .schemaRevision = 1,
                                                     .schemaGeneration = 2};
    const OperationId after = accepted(session.perform(guardedWithNew));
    session.drain();
    CHECK(recordOf(session, after).status == OperationStatus::Completed);
    checkDefaultState(session);
}

}}  // namespace KRATE_UNITY_ID

#endif  // KRATE_PRESENTATION_API
