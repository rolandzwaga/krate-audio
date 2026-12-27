// Krate Demo Phase 17: an operation queued behind a closing editor, and two editors on one controller
// (SC-008; FR-016, FR-013 rows 1 and 3).
//
// The editor opened last is served. The oracle reads the session's First editor, so the case with two editors opens the
// Second one before it: kOlder and kNewer name them by the order of opening.

#include "presentation_oracle.h"
#include "presentation_session.h"

#include "presentation/presentation_contract.h"
#include "presentation/presentation_wire_codec.h"
#include "ui/preset_browser_view.h"

#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/controls/csegmentbutton.h"
#include "vstgui/lib/cview.h"
#include "vstgui/lib/cviewcontainer.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_container_properties.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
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
using Presentation::ElementState;
using Presentation::ErrorCode;
using Presentation::EventType;
using Presentation::OperationId;
using Presentation::OperationRecord;
using Presentation::OperationStatus;
using Presentation::PresentationEvent;
using Presentation::PresentationState;

constexpr WhichEditor kOlder = WhichEditor::Second;
constexpr WhichEditor kNewer = WhichEditor::First;

constexpr std::string_view kMainPage = "page.main";
constexpr std::string_view kAdvancedPage = "page.advanced";
constexpr std::string_view kSectionsTab = "page.sections";
constexpr std::string_view kModulationTab = "page.modulation";
constexpr std::string_view kBrowser = "header.preset_browser";
constexpr std::string_view kMainControl = "the_mass.core_depth";  // on MAIN

struct Step {
    std::string_view elementId;
    ActionType action;
};

/// What must still work on the newer editor after the older one has closed.
constexpr std::array<Step, 8> kStepsAfterClose{{
    {.elementId = kMainPage, .action = ActionType::Select},
    {.elementId = kAdvancedPage, .action = ActionType::Select},
    {.elementId = kModulationTab, .action = ActionType::Select},
    {.elementId = "section.motion", .action = ActionType::Highlight},
    {.elementId = "motion.motion_target.tooltip", .action = ActionType::ShowTooltip},
    {.elementId = "motion.motion_target", .action = ActionType::Open},
    {.elementId = kBrowser, .action = ActionType::Open},
    {.elementId = kBrowser, .action = ActionType::Close},
}};

/// The value of an optional that the case needs. A copy: clang-tidy cannot see that a failed REQUIRE ends the case.
template <typename T>
[[nodiscard]] T must(const std::optional<T>& value) {
    REQUIRE(value.has_value());
    return value.value_or(T{});
}

// ------------------------------------------------------------------------------
// The state
// ------------------------------------------------------------------------------

[[nodiscard]] PresentationState reportedState(PresentationSession& session) {
    return must(session.state().result).state;
}

[[nodiscard]] ElementState stateOf(const PresentationState& state, std::string_view elementId) {
    const auto found = std::ranges::find(state.elements, elementId, &Presentation::ElementStateEntry::elementId);
    INFO("the state of " << elementId);
    REQUIRE(found != state.elements.end());
    return found->state;
}

[[nodiscard]] std::string asText(const Presentation::ElementStateEntry& entry) {
    PresentationEvent carrier;  // the codec writes an element's state only inside a document
    carrier.elementId = entry.elementId;
    carrier.state = entry.state;
    return Presentation::Wire::encodePresentationEvent(carrier);
}

/// One line per element that differs; empty = equal.
[[nodiscard]] std::vector<std::string> differences(const PresentationState& expected,
                                                   const PresentationState& actual) {
    std::vector<std::string> lines;
    if (expected.elements.size() != actual.elements.size()) {
        lines.push_back("expected " + std::to_string(expected.elements.size()) + " elements, got " +
                        std::to_string(actual.elements.size()));
        return lines;
    }
    if (expected.selectedTab != actual.selectedTab) {
        lines.emplace_back("selectedTab differs");
    }
    for (std::size_t i = 0; i < expected.elements.size(); ++i) {
        const std::string wanted = asText(expected.elements[i]);
        const std::string got = asText(actual.elements[i]);
        if (wanted != got) {
            std::string line = "expected ";
            line += wanted;
            line += ", got ";
            line += got;
            lines.push_back(std::move(line));
        }
    }
    return lines;
}

/// The reported state is what the editor in the session's First place shows.
void checkReportedEqualsViews(PresentationSession& session) {
    CHECK_THAT(differences(readViews(session), reportedState(session)), Catch::Matchers::IsEmpty());
}

/// MAIN and SECTIONS, which a new editor shows.
void checkDefaultPage(const PresentationState& state) {
    CHECK(state.selectedTab.value_or("") == kMainPage);
    CHECK(stateOf(state, kMainPage).selected == std::optional<bool>(true));
    CHECK(stateOf(state, kSectionsTab).selected == std::optional<bool>(true));
}

[[nodiscard]] bool editorExists(PresentationSession& session) {
    return must(session.lifecycle().result).editorExists;
}

// ------------------------------------------------------------------------------
// The views of a frame that the oracle does not read
// ------------------------------------------------------------------------------

struct ViewLook {
    const VSTGUI::CView* view = nullptr;  // compared only
    bool visible = false;
    float value = 0.0F;         // of a control
    std::uint32_t segment = 0;  // of a strip
    friend bool operator==(const ViewLook&, const ViewLook&) = default;
};

void collectLooks(const VSTGUI::CViewContainer& container, std::vector<ViewLook>& looks) {
    const std::uint32_t count = container.getNbViews();
    for (std::uint32_t i = 0; i < count; ++i) {
        VSTGUI::CView* const view = container.getView(i);
        ViewLook look{.view = view, .visible = view->isVisible()};
        if (const auto* control = dynamic_cast<const VSTGUI::CControl*>(view)) {
            look.value = control->getValue();
        }
        if (const auto* strip = dynamic_cast<const VSTGUI::CSegmentButton*>(view)) {
            look.segment = strip->getSelectedSegment();
        }
        looks.push_back(look);
        if (const VSTGUI::CViewContainer* child = view->asViewContainer()) {
            collectLooks(*child, looks);
        }
    }
}

/// Every view of the frame with what a page or tab change, a popup or an overlay alters in it.
[[nodiscard]] std::vector<ViewLook> looksOf(const VSTGUI::CFrame* frame) {
    REQUIRE(frame != nullptr);
    std::vector<ViewLook> looks;
    collectLooks(*frame, looks);
    return looks;
}

[[nodiscard]] std::size_t openBrowsers(const VSTGUI::CFrame* frame) {
    REQUIRE(frame != nullptr);
    std::size_t open = 0;
    const std::uint32_t count = frame->getNbViews();
    for (std::uint32_t i = 0; i < count; ++i) {
        const auto* browser = dynamic_cast<const Krate::Plugins::PresetBrowserView*>(frame->getView(i));
        if (browser != nullptr && browser->isOpen()) {
            ++open;
        }
    }
    return open;
}

// ------------------------------------------------------------------------------
// Operations
// ------------------------------------------------------------------------------

/// Sends an action that must be admitted. It waits in the queue until the next tick.
[[nodiscard]] OperationId start(PresentationSession& session, std::string_view elementId, ActionType action) {
    const Presentation::ActionResponse response = session.perform(elementId, action);
    REQUIRE_FALSE(response.error.has_value());
    return response.operationId;
}

[[nodiscard]] OperationRecord recordOf(PresentationSession& session, OperationId id) {
    return must(session.operation(id).result);
}

/// Whether `state` shows what `action` asks for.
[[nodiscard]] bool showsEffect(const ElementState& state, ActionType action) {
    switch (action) {
        case ActionType::Select: return state.selected == std::optional<bool>(true);
        case ActionType::Open: return state.open == std::optional<bool>(true);
        case ActionType::Close: return state.open == std::optional<bool>(false);
        case ActionType::Highlight: return state.highlighted.has_value();
        case ActionType::ShowTooltip: return state.tooltipVisible == std::optional<bool>(true);
        default: return false;  // no step uses another action
    }
}

/// Sends one action, waits until its operation has ended, and checks that it completed and took effect.
void complete(PresentationSession& session, std::string_view elementId, ActionType action) {
    INFO(Presentation::toWireName(action) << " on " << elementId);
    const OperationId id = start(session, elementId, action);
    const bool ended = pumpUntil([&session, id] {
        const std::vector<OperationRecord> records = session.endedOperations();
        return std::ranges::find(records, id, &OperationRecord::operationId) != records.end();
    });
    REQUIRE(ended);
    REQUIRE(recordOf(session, id).status == OperationStatus::Completed);
    CHECK(showsEffect(stateOf(reportedState(session), elementId), action));
}

void checkEndedByClosing(const OperationRecord& record) {
    CHECK(record.status == OperationStatus::Cancelled);
    const Presentation::PresentationError error = must(record.error);
    CHECK(error.code == ErrorCode::OperationCancelled);
    CHECK(error.reason.value_or("") == "editor_closed");
}

[[nodiscard]] bool isTerminalEventOf(const PresentationEvent& event, OperationId id) {
    return event.operationId == id &&
           (event.type == EventType::ActionCompleted || event.type == EventType::ActionFailed);
}

/// The older editor on ADVANCED / MODULATION, which no new editor shows, and then the newer one.
void openBoth(PresentationSession& session) {
    REQUIRE(session.openSecondEditor());
    REQUIRE(session.negotiate().result.has_value());
    complete(session, kAdvancedPage, ActionType::Select);
    complete(session, kModulationTab, ActionType::Select);
    REQUIRE(session.openEditor());
}

}  // namespace

// ==============================================================================
// FR-013 row 1
// ==============================================================================

TEST_CASE("Profundum_PresentationQueuedAfterClose", "[profundum][presentation][lifecycle]") {
    PresentationSession session;
    REQUIRE(session.negotiate().result.has_value());
    complete(session, kAdvancedPage, ActionType::Select);

    // MAIN does not show, so perform_presentation_action would refuse a highlight there at once: its availability is
    // checked when the request arrives. That of a set_presentation_state change is checked when its turn comes. A new
    // editor shows MAIN, so an operation that reaches it by mistake leaves its highlight there.
    const OperationId selecting = start(session, kMainPage, ActionType::Select);
    Presentation::StateChangeRequest highlight;
    highlight.changes.push_back({.elementId = std::string(kMainControl),
                                 .property = Presentation::StateProperty::Highlighted,
                                 .value = true});
    const Presentation::StateChangeResponse queued = session.setState(highlight);
    REQUIRE_FALSE(queued.error.has_value());
    static_cast<void>(session.takeEvents());

    // No assertion in the observer: a failed one would throw through the plugin's noexcept delivery.
    bool replaced = false;
    bool reopened = false;
    session.setEventObserver([&session, &replaced, &reopened, selecting](const std::string& document) {
        const auto event = Presentation::Wire::decodePresentationEvent(document).value;
        if (replaced || !event.has_value() || event->operationId != selecting) {
            return;
        }
        replaced = true;
        session.closeEditor();
        reopened = session.openEditor();
    });
    session.drain();
    session.setEventObserver({});
    REQUIRE(replaced);
    REQUIRE(reopened);

    checkEndedByClosing(recordOf(session, queued.operationId));

    const std::vector<PresentationEvent> events = session.takeEvents();
    CHECK(std::ranges::none_of(
        events, [&queued](const PresentationEvent& event) { return isTerminalEventOf(event, queued.operationId); }));

    checkDefaultPage(readViews(session));
    REQUIRE(overlayCount(session.frame()) == 0);

    checkReportedEqualsViews(session);
    CHECK(session.edits().empty());
}

// ==============================================================================
// FR-013 row 3
// ==============================================================================

TEST_CASE("Profundum_PresentationTwoEditors", "[profundum][presentation][lifecycle]") {
    PresentationSession session(PresentationSessionOptions{.editor = SessionEditor::None});
    openBoth(session);

    SECTION("the editor opened last is served, and closing the other changes nothing") {
        CHECK(editorExists(session));

        checkReportedEqualsViews(session);
        checkDefaultPage(reportedState(session));

        const std::vector<ViewLook> olderBefore = looksOf(session.frame(kOlder));
        complete(session, kAdvancedPage, ActionType::Select);
        checkReportedEqualsViews(session);
        CHECK(looksOf(session.frame(kOlder)) == olderBefore);

        // The case ends here, before anything closes, when the newer editor has no preset browser of its own.
        complete(session, kBrowser, ActionType::Open);
        REQUIRE(openBrowsers(session.frame(kNewer)) == 1);
        REQUIRE(openBrowsers(session.frame(kOlder)) == 0);
        checkReportedEqualsViews(session);

        const PresentationState before = reportedState(session);
        session.closeEditor(kOlder);
        REQUIRE(editorExists(session));
        session.drain();
        CHECK_THAT(differences(before, reportedState(session)), Catch::Matchers::IsEmpty());
        checkReportedEqualsViews(session);

        for (const Step& step : kStepsAfterClose) {
            INFO("after " << Presentation::toWireName(step.action) << " on " << step.elementId);
            complete(session, step.elementId, step.action);
            checkReportedEqualsViews(session);
        }

        const OperationId open = start(session, "section.motion", ActionType::ClearHighlight);
        session.closeEditor(kNewer);
        checkEndedByClosing(recordOf(session, open));
        CHECK_FALSE(editorExists(session));
    }

    SECTION("the editor opened last closes first") {
        session.closeEditor(kNewer);
        CHECK_FALSE(editorExists(session));
        // Time for a timer that still runs to touch what is gone.
        static_cast<void>(pumpUntil([] { return false; }, std::chrono::milliseconds(50)));
        // The older editor is not served, and its Presets button still works for the user.
        session.controller().openPresetBrowser(session.editor(kOlder));
        CHECK(openBrowsers(session.frame(kOlder)) == 1);
        session.closeEditor(kOlder);
        CHECK_FALSE(editorExists(session));
    }

    CHECK(session.edits().empty());
}

}}  // namespace KRATE_UNITY_ID

#endif  // KRATE_PRESENTATION_API
