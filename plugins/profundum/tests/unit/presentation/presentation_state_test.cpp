// Krate Demo Phase 11: state, reset, operations and events of the Presentation API
// (SC-012, SC-013, SC-014, SC-031, SC-035).
//
// The expected events of a step are built here, never asked from the code under test: a model of the state starts from
// the live views (the oracle), each step is written down as the changes it must make, and the consequences of a tab
// change are what the live views differ in afterwards.
//
// The order that the cases expect:
//   - per changed element: presentation_state_changed, then selected_tab_changed when it became the selected tab, then
//     element_visibility_changed when `visible` or `available` flipped (contract, emission rules 1 and 2);
//   - the elements of one change in schema order;
//   - what leaves the screen first: the popup, the tooltip, the highlights in schema order, each a change of its own,
//     then the tab change as one change (FR-024). A reset runs the same sequence.

#include "presentation_conformance_checks.h"
#include "presentation_oracle.h"
#include "presentation_session.h"
#include "presentation_test_access.h"
#include "presentation_test_window.h"

#include "controller/controller.h"
#include "presentation/presentation_contract.h"

#include "vstgui/lib/cframe.h"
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

using namespace ProfundumPluginTest;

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

/// One line per element, in the order of the document, after the line of the top-level tab.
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

/// Equal lists, or the first line that differs: a tab change alone sends several hundred events.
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

/// The set properties of a state, written by hand in the cases. Two tabs are always selected: one per group.
struct Shown {
    std::string_view page = "page.main";
    std::string_view tab = "page.sections";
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
    std::string text = "selected" + joinSorted({std::string(shown.page), std::string(shown.tab)});
    text += "; open";
    text += shown.popup.empty() ? std::string() : " " + std::string(shown.popup);
    text += "; tooltip";
    text += shown.tooltip.empty() ? std::string() : " " + std::string(shown.tooltip);
    return text + "; highlighted" + joinSorted({shown.highlights.begin(), shown.highlights.end()});
}

/// The same text for a state that was read.
[[nodiscard]] std::string shownIn(const Presentation::PresentationState& state) {
    std::vector<std::string> selected;
    std::vector<std::string> open;
    std::vector<std::string> tooltips;
    std::vector<std::string> highlighted;
    for (const Presentation::ElementStateEntry& entry : state.elements) {
        if (entry.state.selected.value_or(false)) {
            selected.push_back(entry.elementId);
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
    return "selected" + joinSorted(std::move(selected)) + "; open" + joinSorted(std::move(open)) + "; tooltip" +
           joinSorted(std::move(tooltips)) + "; highlighted" + joinSorted(std::move(highlighted));
}

/// The reported state and the live views both show exactly this.
void checkShown(PresentationSession& session, const Shown& expected) {
    CHECK(shownIn(readViews(session)) == describe(expected));
    CHECK(shownIn(must(session.state().result).state) == describe(expected));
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
    /// The tab change of the step: every element in which the live views still differ from the model, as one change.
    void tabChange(const Cause& cause) { advanceTo(readViews(session_), cause); }

    void completed(OperationId id) { expected_.push_back(completedLine(id)); }
    void failed(OperationId id, ErrorCode code) {
        expected_.push_back(failedLine(id, OperationStatus::Failed, code));
    }
    void cancelled(OperationId id) {
        expected_.push_back(failedLine(id, OperationStatus::Cancelled, ErrorCode::OperationCancelled));
    }

    /// The events since the last call are exactly those written down, numbered without a gap, and the model, the live
    /// views and the reported state are the same.
    void verify() {
        std::vector<std::string> actual;
        for (const Presentation::PresentationEvent& event : session_.takeEvents()) {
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
    }

    /// Forgets the events of a preparation and starts again from the live views.
    void restart() {
        for (const Presentation::PresentationEvent& event : session_.takeEvents()) {
            noteSequence(event);
        }
        expected_.clear();
        model_ = readViews(session_);
    }

    /// The operations whose terminal event has arrived, in that order. A second event for one shows twice.
    [[nodiscard]] const std::vector<OperationId>& terminals() const { return terminals_; }

private:
    void noteSequence(const Presentation::PresentationEvent& event) {
        CHECK(event.sequence == sequence_ + 1);
        sequence_ = event.sequence;
    }

    template <typename Change>
    void change(std::string_view id, const Cause& cause, const Change& apply) {
        Presentation::PresentationState after = model_;
        const auto entry = std::ranges::find(after.elements, id, &Presentation::ElementStateEntry::elementId);
        REQUIRE(entry != after.elements.end());
        apply(entry->state);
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

// ==============================================================================
// set_presentation_state
// ==============================================================================

[[nodiscard]] Presentation::StateChange turnOn(std::string_view id, StateProperty property) {
    return {.elementId = std::string(id), .property = property, .value = true};
}

[[nodiscard]] Presentation::StateChange turnOff(std::string_view id, StateProperty property) {
    return {.elementId = std::string(id), .property = property, .value = false};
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

// ==============================================================================
// The start states of SC-013
// ==============================================================================

constexpr std::array<std::string_view, 2> kPages{"page.main", "page.advanced"};
constexpr std::array<std::string_view, 3> kTabs{"page.sections", "page.modulation", "page.settings"};
constexpr std::string_view kBrowser = "header.preset_browser";

/// What one visible page offers: 8 elements to highlight, a tooltip and an option menu ("" = the page has none).
struct Scene {
    std::array<std::string_view, 8> highlights;
    std::string_view tooltip;
    std::string_view menu;
};

constexpr Scene kMainScene{
    .highlights = {"page.main", "page.advanced", "section.the_mass", "section.bass_morph", "the_mass.core_depth",
                   "the_anchor.anchor_waveform", "bass_morph.compare", "header.zoom"},
    .tooltip = "the_anchor.anchor_waveform.tooltip",
    .menu = "the_anchor.anchor_waveform"};

constexpr std::array<Scene, 3> kAdvancedScenes{{
    {.highlights = {"page.sections", "section.sub_anchor", "core_spectrum.core_depth",
                    "core_spectrum.harmonic_display", "sub_anchor.anchor_waveform", "stereo_output.spread_curve",
                    "morph_behaviour.compare", "advanced.tab_switch"},
     .tooltip = "sub_anchor.anchor_waveform.tooltip",
     .menu = "sub_anchor.anchor_waveform"},
    {.highlights = {"page.modulation", "section.motion", "section.morph_modulation", "motion.motion_target",
                    "motion.motion_cycle_shape", "morph_modulation.morph_mod_source",
                    "morph_modulation.morph_mod_cycle_shape", "header.page_switch"},
     .tooltip = "motion.motion_target.tooltip",
     .menu = "motion.motion_target"},
    {.highlights = {"page.advanced", "page.settings", "section.header", "header.page_switch", "header.zoom",
                    "advanced.tab_switch", "settings.zoom", "settings.update_check"},
     .tooltip = "settings.zoom.tooltip",
     .menu = ""},
}};

[[nodiscard]] const Scene& sceneOf(std::size_t page, std::size_t tab) {
    return page == 0 ? kMainScene : kAdvancedScenes[tab];
}

enum class StartExtra : std::uint8_t { Nothing, Overlays, Browser, Menu };

/// Puts the editor, which is in the default state, into a start state. Returns what must show.
[[nodiscard]] Shown enterStartState(PresentationSession& session, std::size_t page, std::size_t tab,
                                    StartExtra extra) {
    const Scene& scene = sceneOf(page, tab);
    // A nested tab can be selected while MAIN shows (FR-020), so the page comes last.
    std::vector<Presentation::StateChange> changes{turnOn(kTabs[tab], StateProperty::Selected),
                                                   turnOn(kPages[page], StateProperty::Selected)};
    Shown shown{.page = kPages[page], .tab = kTabs[tab], .popup = "", .tooltip = "", .highlights = {}};
    switch (extra) {
    case StartExtra::Nothing:
        break;
    case StartExtra::Overlays:
        shown.highlights.assign(scene.highlights.begin(), scene.highlights.end());
        shown.tooltip = scene.tooltip;
        for (const std::string& id : inSchemaOrder(readViews(session), shown.highlights)) {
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

/// The default state of FR-031, read from the state, the controller and the frame.
void checkDefaultState(PresentationSession& session) {
    checkShown(session, Shown{});
    CHECK(session.controller().activePage() == 0);
    CHECK(session.controller().activeTab() == 0);
    CHECK_FALSE(session.controller().presetBrowserIsOpen());
    CHECK(session.frame()->getModalView() == nullptr);
    CHECK(overlayCount(session.frame()) == 0U);
}

/// Each tab with its `selected` value, from the reported state: a capture.
[[nodiscard]] std::vector<std::pair<std::string, bool>> selectedValues(PresentationSession& session) {
    std::vector<std::pair<std::string, bool>> values;
    const Presentation::StateReport report = must(session.state().result);
    for (const Presentation::ElementStateEntry& entry : report.state.elements) {
        if (entry.state.selected.has_value()) {
            values.emplace_back(entry.elementId, entry.state.selected.value_or(false));
        }
    }
    return values;
}

/// The contract's restore: the ancestor of the nested tabs, then the captured selections, the top-level one last.
void restoreSelection(PresentationSession& session, const std::vector<std::pair<std::string, bool>>& captured) {
    std::vector<Presentation::StateChange> changes{turnOn(kPages[1], StateProperty::Selected)};
    const auto addSelected = [&captured, &changes](bool topLevel) {
        for (const auto& [id, selected] : captured) {
            if (selected && (std::ranges::find(kPages, std::string_view(id)) != kPages.end()) == topLevel) {
                changes.push_back(turnOn(id, StateProperty::Selected));
            }
        }
    };
    addSelected(false);
    addSelected(true);
    const Presentation::OperationRecord record = applyChanges(session, changes);
    CHECK(record.status == OperationStatus::Completed);
    checkResults(record.results, changes, {ChangeOutcome::Applied, ChangeOutcome::Applied, ChangeOutcome::Applied});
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
    hooks.takeEvents = [&session] { return session.takeEvents(); };
    return hooks;
}

}  // namespace

// ==============================================================================
// SC-012
// ==============================================================================

TEST_CASE("Profundum_PresentationStateAndEvents", "[profundum][presentation]") {
    PresentationSession session;

    SECTION("the reported state equals the views") { checkStateEqualsViews(hooksFor(session)); }

    SECTION("the emission rules") { checkEventRules(hooksFor(session)); }

    SECTION("a scripted sequence of host requests and user-side changes") {
        EventScript script(session);
        session.drain();
        script.verify();  // opening an editor sends nothing
        checkShown(session, Shown{});

        // The host highlights a control.
        OperationId id = accepted(session.perform("the_mass.core_depth", ActionType::Highlight));
        session.drain();
        script.highlight("the_mass.core_depth", true, id);
        script.completed(id);
        script.verify();
        checkShown(session, {.highlights = {"the_mass.core_depth"}});

        // The user leaves the page: the highlight goes first. One drain is enough.
        userSelectPage(session, 1);
        session.drain();
        script.highlight("the_mass.core_depth", false, std::nullopt);
        script.tabChange(std::nullopt);
        script.verify();
        checkShown(session, {.page = "page.advanced"});

        userSelectTab(session, 1);
        session.drain();
        script.tabChange(std::nullopt);
        script.verify();
        checkShown(session, {.page = "page.advanced", .tab = "page.modulation"});

        id = accepted(session.perform("motion.motion_target.tooltip", ActionType::ShowTooltip));
        session.drain();
        script.tooltip("motion.motion_target.tooltip", true, id);
        script.completed(id);
        script.verify();

        // A menu that the host opens is reported complete once it is fully drawn.
        id = pending(session.perform("motion.motion_target", ActionType::Open));
        settle(session, id);
        script.open("motion.motion_target", true, id);
        script.completed(id);
        script.verify();

        id = accepted(session.perform("motion.motion_cycle_shape", ActionType::Highlight));
        session.drain();
        script.highlight("motion.motion_cycle_shape", true, id);
        script.completed(id);
        script.verify();
        checkShown(session, {.page = "page.advanced",
                             .tab = "page.modulation",
                             .popup = "motion.motion_target",
                             .tooltip = "motion.motion_target.tooltip",
                             .highlights = {"motion.motion_cycle_shape"}});

        // The user picks a row in the menu that the host opened.
        userPickRow(session, 1);
        waitUntilMenuIsGone(session);
        session.drain();
        script.open("motion.motion_target", false, std::nullopt);
        script.verify();

        // The user opens a second menu above the host's: the first one closes and is reported first.
        id = pending(session.perform("motion.motion_cycle_shape", ActionType::Open));
        settle(session, id);
        script.open("motion.motion_cycle_shape", true, id);
        script.completed(id);
        script.verify();
        userOpenMenu(session, "morph_modulation.morph_mod_source");
        session.drain();
        script.open("motion.motion_cycle_shape", false, std::nullopt);
        script.open("morph_modulation.morph_mod_source", true, std::nullopt);
        script.verify();

        // The host opens the preset browser: the same rule, now with its operation.
        id = accepted(session.perform(kBrowser, ActionType::Open));
        session.drain();
        script.open("morph_modulation.morph_mod_source", false, id);
        script.open(kBrowser, true, id);
        script.completed(id);
        script.verify();

        // A request for what already is: only the terminal event.
        id = accepted(session.perform(kBrowser, ActionType::Open));
        session.drain();
        script.completed(id);
        script.verify();

        // The host leaves the page. The browser belongs to the header, which stays, so it stays open.
        id = accepted(session.perform("page.main", ActionType::Select));
        session.drain();
        script.tooltip("motion.motion_target.tooltip", false, id);
        script.highlight("motion.motion_cycle_shape", false, id);
        script.tabChange(id);
        script.completed(id);
        script.verify();
        checkShown(session, {.tab = "page.modulation", .popup = kBrowser});

        // The browser closes the way its own close button closes it.
        session.controller().closePresetBrowser();
        session.drain();
        script.open(kBrowser, false, std::nullopt);
        script.verify();

        // The user opens a menu and dismisses it.
        userOpenMenu(session, "the_anchor.anchor_waveform");
        session.drain();
        script.open("the_anchor.anchor_waveform", true, std::nullopt);
        script.verify();
        userDismissMenu(session);
        waitUntilMenuIsGone(session);
        session.drain();
        script.open("the_anchor.anchor_waveform", false, std::nullopt);
        script.verify();

        // A request that fails in its own response still has its terminal event, and changes nothing.
        id = refused(session.perform("the_mass.no_such_control", ActionType::Highlight), ErrorCode::UnknownElement);
        session.drain();
        script.failed(id, ErrorCode::UnknownElement);
        script.verify();

        id = accepted(session.clearAll());
        session.drain();
        script.completed(id);
        script.verify();

        // The nested selection was kept while MAIN showed.
        userSelectPage(session, 1);
        session.drain();
        script.tabChange(std::nullopt);
        script.verify();
        checkShown(session, {.page = "page.advanced", .tab = "page.modulation"});

        id = accepted(session.reset());
        session.drain();
        script.tabChange(id);
        script.completed(id);
        script.verify();
        checkDefaultState(session);

        // One terminal event per operation, in the order in which the operations ended.
        std::vector<OperationId> ended;
        for (const Presentation::OperationRecord& record : session.endedOperations()) {
            ended.push_back(record.operationId);
        }
        CHECK(script.terminals() == ended);
        CHECK(ended.size() == 11U);
    }
}

// ==============================================================================
// SC-013
// ==============================================================================

TEST_CASE("Profundum_PresentationResetAndRestore", "[profundum][presentation]") {
    PresentationSession session;

    SECTION("a reset from each of the 23 start states") {
        EventScript script(session);
        int startStates = 0;
        for (std::size_t page = 0; page < kPages.size(); ++page) {
            for (std::size_t tab = 0; tab < kTabs.size(); ++tab) {
                for (const StartExtra extra :
                     {StartExtra::Nothing, StartExtra::Overlays, StartExtra::Browser, StartExtra::Menu}) {
                    if (extra == StartExtra::Menu && sceneOf(page, tab).menu.empty()) {
                        continue;  // ADVANCED / SETTINGS shows no option menu
                    }
                    ++startStates;
                    CAPTURE(page, tab, static_cast<int>(extra));
                    const Shown start = enterStartState(session, page, tab, extra);
                    checkShown(session, start);
                    script.restart();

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
                    script.tabChange(id);
                    script.completed(id);
                    script.verify();
                    checkDefaultState(session);
                    CHECK(recordOf(session, id).status == OperationStatus::Completed);
                }
            }
        }
        CHECK(startStates == 23);
    }

    SECTION("a reset in the default state sends only its terminal event") {
        EventScript script(session);
        const OperationId id = accepted(session.reset());
        session.drain();
        script.completed(id);
        script.verify();
        checkDefaultState(session);
    }

    SECTION("a reset while an open is still pending") {
        EventScript script(session);
        const std::string_view menu = "the_anchor.anchor_waveform";
        const OperationId opening = pending(session.perform(menu, ActionType::Open));

        SECTION("with the menu on screen") {
            session.drain();
            holdFadeIn(session);
            REQUIRE(recordOf(session, opening).status == OperationStatus::Pending);
        }
        SECTION("in the same drain") {}

        const OperationId resetting = accepted(session.reset());
        session.drain();
        script.open(menu, true, opening);
        script.open(menu, false, resetting);
        script.cancelled(opening);
        script.completed(resetting);
        script.verify();
        checkDefaultState(session);

        const Presentation::OperationRecord superseded = recordOf(session, opening);
        CHECK(superseded.status == OperationStatus::Cancelled);
        CHECK(must(superseded.error).code == ErrorCode::OperationCancelled);
        CHECK(must(must(superseded.error).reason) == "superseded");
        CHECK(recordOf(session, resetting).status == OperationStatus::Completed);

        session.drain();
        script.verify();  // nothing comes later
    }

    SECTION("capture and restore") {
        for (std::size_t page = 0; page < kPages.size(); ++page) {
            for (std::size_t tab = 0; tab < kTabs.size(); ++tab) {
                CAPTURE(page, tab);
                const Shown shown = enterStartState(session, page, tab, StartExtra::Nothing);
                const std::vector<std::pair<std::string, bool>> captured = selectedValues(session);
                CHECK(captured.size() == 5U);

                // In the same editor.
                const OperationId id = accepted(session.reset());
                session.drain();
                CHECK(recordOf(session, id).status == OperationStatus::Completed);
                checkDefaultState(session);
                restoreSelection(session, captured);
                CHECK(selectedValues(session) == captured);
                checkShown(session, shown);

                // In a new one, which starts in the default state.
                session.closeEditor();
                REQUIRE(session.openEditor());
                session.drain();
                checkDefaultState(session);
                restoreSelection(session, captured);
                CHECK(selectedValues(session) == captured);
                checkShown(session, shown);

                static_cast<void>(accepted(session.reset()));
                session.drain();
            }
        }
    }
}

// ==============================================================================
// SC-014
// ==============================================================================

TEST_CASE("Profundum_PresentationOperations", "[profundum][presentation]") {
    SECTION("an operation that is not applied within its timeout fails and changes nothing") {
        PresentationSession session;
        EventScript script(session);
        session.setClock(std::chrono::steady_clock::now());
        const Presentation::ActionRequest shortRequest{
            .elementId = "the_mass.core_depth", .action = ActionType::Highlight, .timeoutMs = 100};
        const Presentation::ActionRequest longRequest{
            .elementId = "the_mass.harmonic_display", .action = ActionType::Highlight, .timeoutMs = 1000};
        const OperationId late = accepted(session.perform(shortRequest));
        const OperationId inTime = accepted(session.perform(longRequest));
        session.advanceClock(std::chrono::milliseconds(101));
        session.drain();
        script.failed(late, ErrorCode::OperationTimeout);
        script.highlight("the_mass.harmonic_display", true, inTime);
        script.completed(inTime);
        script.verify();
        checkShown(session, {.highlights = {"the_mass.harmonic_display"}});

        const Presentation::OperationRecord record = recordOf(session, late);
        CHECK(record.status == OperationStatus::Failed);
        CHECK(must(record.error).code == ErrorCode::OperationTimeout);
    }

    SECTION("cancellation") {
        PresentationSession session;
        EventScript script(session);
        const OperationId id = accepted(session.perform("the_mass.core_depth", ActionType::Highlight));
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
            waiting.push_back(accepted(session.perform("the_mass.core_depth", ActionType::Highlight)));
        }
        CHECK(must(session.lifecycle().result).nonTerminalOperations == 256);

        const Presentation::ActionResponse oneMore = session.perform("the_mass.core_depth", ActionType::Highlight);
        const OperationId surplus = refused(oneMore, ErrorCode::ActionExecutionFailed);
        CHECK(must(must(oneMore.error).reason) == "too_many_pending_operations");
        CHECK(must(session.lifecycle().result).nonTerminalOperations == 256);

        // The refused one has ended already, so its event waits in front of the others.
        session.drain();
        script.failed(surplus, ErrorCode::ActionExecutionFailed);
        script.highlight("the_mass.core_depth", true, waiting.front());
        for (const OperationId id : waiting) {
            script.completed(id);
        }
        script.verify();
        CHECK(must(session.lifecycle().result).nonTerminalOperations == 0);

        const OperationId next = accepted(session.clearAll());
        session.drain();
        script.highlight("the_mass.core_depth", false, next);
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
            ids.push_back(session.perform("the_mass.core_depth", ActionType::Highlight).operationId);
            ids.push_back(session.clearAll().operationId);
        };
        issueTwo();
        session.drain();
        session.closeEditor();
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

        REQUIRE(ids.size() == 10U);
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
                ids.push_back(refused(session.perform("the_mass.core_depth", ActionType::Highlight),
                                      ErrorCode::EditorUnavailable));
                break;
            case 1: {
                const Presentation::StateChangeResponse response =
                    session.setState({.changes = {turnOn("page.advanced", StateProperty::Selected)}});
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
        const OperationId next = accepted(session.perform("the_mass.core_depth", ActionType::Highlight));
        session.drain();
        for (const OperationId id : ids) {
            script.failed(id, ErrorCode::EditorUnavailable);
        }
        script.highlight("the_mass.core_depth", true, next);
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
        const std::vector<Presentation::PresentationEvent> events = session.takeEvents();
        REQUIRE(events.size() == 1U);
        CHECK(describe(events.front()) == completedLine(id));
    }
}

// ==============================================================================
// SC-031
// ==============================================================================

TEST_CASE("Profundum_PresentationSetState", "[profundum][presentation]") {
    PresentationSession session;
    const std::string_view menu = "the_anchor.anchor_waveform";

    SECTION("valid changes are applied in order, each against the state the earlier ones left") {
        const std::vector<Presentation::StateChange> changes{
            turnOn("page.advanced", StateProperty::Selected), turnOn("page.modulation", StateProperty::Selected),
            turnOn("motion.motion_target", StateProperty::Highlighted)};
        const Presentation::StateChangeResponse response = session.setState({.changes = changes});
        REQUIRE(response.status == OperationStatus::Accepted);
        CHECK(response.results.empty());
        session.drain();

        const Presentation::OperationRecord record = recordOf(session, response.operationId);
        CHECK(record.operation == Presentation::OperationKind::SetPresentationState);
        CHECK(record.status == OperationStatus::Completed);
        checkResults(record.results, changes, {ChangeOutcome::Applied, ChangeOutcome::Applied, ChangeOutcome::Applied});
        checkShown(session, {.page = "page.advanced",
                             .tab = "page.modulation",
                             .popup = "",
                             .tooltip = "",
                             .highlights = {"motion.motion_target"}});

        // Every event belongs to the operation, and the one terminal event is the last.
        const std::vector<Presentation::PresentationEvent> events = session.takeEvents();
        REQUIRE_FALSE(events.empty());
        CHECK(describe(events.back()) == completedLine(response.operationId));
        CHECK(std::ranges::all_of(events, [&response](const Presentation::PresentationEvent& event) {
            return event.operationId == Cause(response.operationId);
        }));
        CHECK(std::ranges::count(events, EventType::ActionCompleted, &Presentation::PresentationEvent::type) == 1);
    }

    SECTION("one invalid change: nothing is applied") {
        EventScript script(session);
        const std::vector<Presentation::StateChange> changes{
            turnOn("page.advanced", StateProperty::Selected),
            turnOn("the_mass.no_such_control", StateProperty::Highlighted),
            turnOn("the_mass.core_depth", StateProperty::Highlighted)};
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
            turnOn("section.header", StateProperty::Expanded),  // a section carries it, this one does not offer it
            turnOn("page.advanced", StateProperty::Selected),
            turnOn("the_mass.core_depth", StateProperty::Open)};  // a control has no such property
        const Presentation::StateChangeResponse response = session.setState({.changes = changes});
        REQUIRE(response.status == OperationStatus::Failed);
        const ErrorCode requestCode = must(response.error).code;
        checkResults(response.results, changes,
                     {ChangeOutcome::Failed, ChangeOutcome::NotApplied, ChangeOutcome::Failed});
        CHECK(must(response.results[0].error).code == ErrorCode::UnsupportedAction);
        CHECK(must(response.results[2].error).code == ErrorCode::InvalidActionArguments);

        session.drain();
        script.failed(response.operationId, requestCode);
        script.verify();
        checkDefaultState(session);
    }

    SECTION("a change that fails while the request runs stops it, and the earlier ones stay") {
        EventScript script(session);
        const std::vector<Presentation::StateChange> changes{
            turnOn("page.advanced", StateProperty::Selected),
            turnOn("the_mass.core_depth", StateProperty::Highlighted),  // hidden by then
            turnOn("core_spectrum.core_depth", StateProperty::Highlighted)};
        const Presentation::StateChangeResponse response = session.setState({.changes = changes});
        REQUIRE(response.status == OperationStatus::Accepted);
        session.drain();

        const Presentation::OperationRecord record = recordOf(session, response.operationId);
        CHECK(record.status == OperationStatus::Failed);
        checkResults(record.results, changes,
                     {ChangeOutcome::Applied, ChangeOutcome::Failed, ChangeOutcome::NotApplied});
        CHECK(must(record.results[1].error).code == ErrorCode::ElementUnavailable);
        script.tabChange(response.operationId);
        script.failed(response.operationId, must(record.error).code);
        script.verify();
        checkShown(session, {.page = "page.advanced"});
        CHECK(overlayCount(session.frame()) == 0U);
    }

    SECTION("a change after an open does not wait for the menu") {
        EventScript script(session);
        const std::vector<Presentation::StateChange> changes{turnOn(menu, StateProperty::Open),
                                                             turnOn("the_mass.core_depth", StateProperty::Highlighted)};
        const Presentation::StateChangeResponse response = session.setState({.changes = changes});
        REQUIRE_FALSE(isTerminal(response.status));
        const OperationId id = response.operationId;

        // One drain: both view changes are made, the menu still fades in and the operation waits for it.
        session.drain();
        CHECK(openMenuAlpha(session) < 1.0F);
        CHECK(recordOf(session, id).status == OperationStatus::Pending);
        checkShown(session, {.popup = menu, .highlights = {"the_mass.core_depth"}});
        CHECK(overlayRects(session.frame()).size() == 1U);

        settle(session, id);
        CHECK(openMenuAlpha(session) == 1.0F);
        const Presentation::OperationRecord record = recordOf(session, id);
        CHECK(record.status == OperationStatus::Completed);
        checkResults(record.results, changes, {ChangeOutcome::Applied, ChangeOutcome::Applied});
        script.open(menu, true, id);
        script.highlight("the_mass.core_depth", true, id);
        script.completed(id);
        script.verify();
    }

    SECTION("a menu that one request opens and closes again") {
        EventScript script(session);
        const std::vector<Presentation::StateChange> changes{turnOn(menu, StateProperty::Open),
                                                             turnOff(menu, StateProperty::Open)};
        const Presentation::StateChangeResponse response = session.setState({.changes = changes});
        REQUIRE_FALSE(isTerminal(response.status));
        const OperationId id = response.operationId;
        session.drain();

        const Presentation::OperationRecord record = recordOf(session, id);
        CHECK(record.status == OperationStatus::Completed);
        checkResults(record.results, changes, {ChangeOutcome::Applied, ChangeOutcome::Applied});
        script.open(menu, true, id);
        script.open(menu, false, id);
        script.completed(id);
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
                changes.push_back({{"elementId", "the_mass.core_depth"}, {"property", "highlighted"}, {"value", true}});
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

    SECTION("a request-level failure marks every change not_applied") {
        const std::vector<Presentation::StateChange> changes{
            turnOn("page.advanced", StateProperty::Selected), turnOn("page.modulation", StateProperty::Selected),
            turnOn("motion.motion_target", StateProperty::Highlighted)};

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
// SC-035
// ==============================================================================

TEST_CASE("Profundum_PresentationSchemaChanged", "[profundum][presentation]") {
    PresentationSession session;

    // An operation first, so that the next sequence number is not the first one.
    const OperationId before = accepted(session.perform("the_mass.core_depth", ActionType::Highlight));
    session.drain();
    const std::vector<Presentation::PresentationEvent> earlier = session.takeEvents();
    REQUIRE_FALSE(earlier.empty());
    CHECK(describe(earlier.back()) == completedLine(before));
    const std::size_t documentsBefore = session.eventDocuments().size();
    CHECK(must(session.schema().result).schemaGeneration == 1);

    ::Profundum::PresentationTestAccess::raiseSchemaGeneration(session.controller());
    session.drain();

    // The raw document: exactly these four members, so no operationId.
    const std::vector<std::string> documents = session.eventDocuments();
    REQUIRE(documents.size() == documentsBefore + 1);
    INFO(documents.back());
    const nlohmann::json expected = {{"type", "schema_changed"},
                                     {"sequence", earlier.back().sequence + 1},
                                     {"schemaRevision", 1},
                                     {"schemaGeneration", 2}};
    const bool equal = nlohmann::json::parse(documents.back()) == expected;
    CHECK(equal);

    const Presentation::PresentationSchema schema = must(session.schema().result);
    CHECK(schema.schemaRevision == 1);
    CHECK(schema.schemaGeneration == 2);
    const Presentation::StateReport report = must(session.state().result);
    CHECK(report.schemaRevision == 1);
    CHECK(report.schemaGeneration == 2);

    // A request guarded with the old number is refused, with both values.
    const Presentation::ActionRequest guardedWithOld{
        .elementId = "the_mass.core_depth", .action = ActionType::ClearHighlight, .schemaGeneration = 1};
    const Presentation::ActionResponse refusedAction = session.perform(guardedWithOld);
    static_cast<void>(refused(refusedAction, ErrorCode::SchemaRevisionMismatch));
    CHECK(must(must(refusedAction.error).expectedSchemaGeneration) == 1);
    CHECK(must(must(refusedAction.error).actualSchemaGeneration) == 2);

    const Presentation::StateChangeResponse refusedChange = session.setState(
        {.changes = {turnOff("the_mass.core_depth", StateProperty::Highlighted)}, .schemaGeneration = 1});
    REQUIRE(refusedChange.status == OperationStatus::Failed);
    CHECK(must(refusedChange.error).code == ErrorCode::SchemaRevisionMismatch);
    CHECK(must(must(refusedChange.error).expectedSchemaGeneration) == 1);
    CHECK(must(must(refusedChange.error).actualSchemaGeneration) == 2);
    session.drain();
    checkShown(session, {.highlights = {"the_mass.core_depth"}});

    // One guarded with the current numbers is not.
    const Presentation::ActionRequest guardedWithNew{.elementId = "the_mass.core_depth",
                                                     .action = ActionType::ClearHighlight,
                                                     .schemaRevision = 1,
                                                     .schemaGeneration = 2};
    const OperationId after = accepted(session.perform(guardedWithNew));
    session.drain();
    CHECK(recordOf(session, after).status == OperationStatus::Completed);
    checkDefaultState(session);
}

}} // namespace KRATE_UNITY_ID

#endif  // KRATE_PRESENTATION_API
