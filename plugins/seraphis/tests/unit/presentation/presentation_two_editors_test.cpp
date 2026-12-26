// Two-editor cases, SC-027 (specs/krate-demo-phase13/plan.md section 7.2).
//
// The controller keeps one set of view pointers for both editors: the first editor's handle and tabs act on the second
// one's drawer, and closing either editor closes the preset browser and forgets the pointers (spec DS12). The API must
// serve the editor that opened last all the same (FR-051). So every section compares the reported state with the live
// views of the served editor, and looks at the views of the other one.

#include "presentation_oracle.h"
#include "presentation_session.h"
#include "presentation_test_access.h"
#include "presentation_test_window.h"

#include "presentation/presentation_contract.h"
#include "presentation/presentation_wire_codec.h"
#include "ui/drawer_container.h"

#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/crect.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_container_properties.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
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
using Presentation::ElementState;
using Presentation::ErrorCode;
using Presentation::EventType;
using Presentation::OperationRecord;
using Presentation::OperationStatus;
using Presentation::PresentationEvent;
using Presentation::PresentationState;
using ::Seraphis::UI::DrawerContainer;

constexpr WhichEditor kFirst = WhichEditor::First;
constexpr WhichEditor kSecond = WhichEditor::Second;

constexpr std::string_view kDrawer = "drawer";
constexpr std::string_view kBrowser = "header.preset_browser";
constexpr std::string_view kBodyMenu = "body.body_material";

struct Step {
    std::string_view elementId;
    ActionType action;
};

/// What SC-027 asks of the second editor after the first one has closed.
constexpr std::array<Step, 8> kStepsAfterClose{{
    {.elementId = kDrawer, .action = ActionType::Collapse},
    {.elementId = kDrawer, .action = ActionType::Expand},
    {.elementId = "page.morph", .action = ActionType::Select},
    {.elementId = "morph.morph_entropy", .action = ActionType::Highlight},
    {.elementId = "morph.morph_bloom.tooltip", .action = ActionType::ShowTooltip},
    {.elementId = "morph.morph_travel_mode", .action = ActionType::Open},
    {.elementId = kBrowser, .action = ActionType::Open},
    {.elementId = kBrowser, .action = ActionType::Close},
}};

/// The value of an optional that the case needs. A copy: clang-tidy cannot see that a failed REQUIRE ends the case.
template <typename T>
[[nodiscard]] T must(const std::optional<T>& value) {
    REQUIRE(value.has_value());
    return value.value_or(T{});
}

// ---- The state ----

[[nodiscard]] PresentationState reportedState(PresentationSession& session) {
    return must(session.state().result).state;
}

[[nodiscard]] ElementState stateOf(const PresentationState& state, std::string_view elementId) {
    const auto found = std::ranges::find(state.elements, elementId, &Presentation::ElementStateEntry::elementId);
    INFO("the state of " << elementId);
    REQUIRE(found != state.elements.end());
    return found->state;
}

/// `state` with the popup `elementId` closed.
[[nodiscard]] PresentationState withClosed(PresentationState state, std::string_view elementId) {
    const auto found = std::ranges::find(state.elements, elementId, &Presentation::ElementStateEntry::elementId);
    REQUIRE(found != state.elements.end());
    found->state.open = false;
    return state;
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

/// The API serves `which`, its state equals that editor's live views, and the frame holds at most one browser.
void checkServed(PresentationSession& session, WhichEditor which) {
    REQUIRE(session.editor(which) != nullptr);
    const bool served =
        Presentation::PresentationTestAccess::servedEditor(session.controller()) == session.editor(which);
    REQUIRE(served);
    CHECK(must(session.lifecycle().result).editorExists);

    PresentationState reported = reportedState(session);
    for (Presentation::ElementStateEntry& entry : reported.elements) {
        // A highlight that the drawer hides stays in the state (DS10), but readViews cannot tell whose it is.
        if (entry.state.highlighted.has_value() && expectedShownPart(session, entry.elementId, which).isEmpty()) {
            entry.state.highlighted.reset();
        }
    }
    CHECK_THAT(differences(readViews(session, which), reported), Catch::Matchers::IsEmpty());
    CHECK(browserCount(session.frame(which)) <= 1);
}

// ---- Operations ----

/// Whether `state` shows what `action` asks for.
[[nodiscard]] bool showsEffect(const ElementState& state, ActionType action) {
    switch (action) {
        case ActionType::Select: return state.selected == std::optional<bool>(true);
        case ActionType::Open: return state.open == std::optional<bool>(true);
        case ActionType::Close: return state.open == std::optional<bool>(false);
        case ActionType::Expand: return state.expanded == std::optional<bool>(true);
        case ActionType::Collapse: return state.expanded == std::optional<bool>(false);
        case ActionType::Highlight: return state.highlighted.has_value();
        case ActionType::ShowTooltip: return state.tooltipVisible == std::optional<bool>(true);
        default: return false;  // no step uses another action
    }
}

/// Sends one action, waits until its operation has ended, and checks that it completed and took effect.
void complete(PresentationSession& session, std::string_view elementId, ActionType action) {
    INFO(Presentation::toWireName(action) << " on " << elementId);
    const Presentation::ActionResponse response = session.perform(elementId, action);
    REQUIRE_FALSE(response.error.has_value());

    std::optional<OperationRecord> ended;
    const bool hasEnded = pumpUntil([&session, &ended, id = response.operationId] {
        for (const OperationRecord& record : session.endedOperations()) {
            if (record.operationId == id) {
                ended = record;
            }
        }
        return ended.has_value();
    });
    REQUIRE(hasEnded);
    REQUIRE(must(ended).status == OperationStatus::Completed);
    CHECK(showsEffect(stateOf(reportedState(session), elementId), action));
}

/// The served editor with the drawer open on `page.body`, a highlight and a tooltip there, and `popup` open.
void fillBodyPage(PresentationSession& session, std::string_view popup) {
    complete(session, "page.body", ActionType::Select);
    complete(session, kDrawer, ActionType::Expand);
    complete(session, "body.body_damping", ActionType::Highlight);
    complete(session, "body.body_width.tooltip", ActionType::ShowTooltip);
    complete(session, popup, ActionType::Open);
}

// ---- Events ----

[[nodiscard]] std::vector<PresentationEvent> eventsOf(PresentationSession& session) {
    return decodeEvents(session.takeEvents());
}

/// Exactly one state event came, for `elementId` and not from an operation. Returns the state it carries.
[[nodiscard]] ElementState theOneOutsideChange(PresentationSession& session, std::string_view elementId) {
    const std::vector<PresentationEvent> events = eventsOf(session);
    REQUIRE(events.size() == 1);
    const PresentationEvent& event = events.front();
    CHECK(event.type == EventType::PresentationStateChanged);
    CHECK(must(event.elementId) == elementId);
    CHECK_FALSE(event.operationId.has_value());
    return must(event.state);
}

// ---- The two editors ----

[[nodiscard]] VSTGUI::CRect drawerRect(PresentationSession& session, WhichEditor which) {
    return viewOf(session, kDrawer, which)->getViewSize();
}

/// The first editor closes while the second is filled and has `popup` open. Of the second one only a preset browser may
/// change: it closes, and that is reported once and without an operation.
void checkFirstCloses(std::string_view popup) {
    PresentationSession session;
    REQUIRE(session.negotiate().result.has_value());
    REQUIRE(session.openSecondEditor());
    fillBodyPage(session, popup);
    checkServed(session, kSecond);

    VSTGUI::CFrame* const frame = session.frame(kSecond);
    const PresentationState stateBefore = reportedState(session);
    const PresentationState viewsBefore = readViews(session, kSecond);
    const std::vector<VSTGUI::CRect> highlightsBefore = overlayRects(frame);
    const auto* const tooltipBefore = tooltipView(frame);
    REQUIRE(highlightsBefore.size() == 1);
    REQUIRE(tooltipBefore != nullptr);
    REQUIRE(drawerRect(session, kSecond) == DrawerContainer::kOpenRect);
    static_cast<void>(session.takeEvents());

    session.closeEditor(kFirst);
    REQUIRE(session.editor(kFirst) == nullptr);
    session.drain();

    const bool browser = popup == kBrowser;
    if (browser) {
        CHECK(theOneOutsideChange(session, kBrowser).open == std::optional<bool>(false));
    } else {
        CHECK(session.takeEvents().empty());
        CHECK(frame->getModalView() != nullptr);
    }
    const PresentationState stateExpected = browser ? withClosed(stateBefore, kBrowser) : stateBefore;
    const PresentationState viewsExpected = browser ? withClosed(viewsBefore, kBrowser) : viewsBefore;
    CHECK_THAT(differences(stateExpected, reportedState(session)), Catch::Matchers::IsEmpty());
    CHECK_THAT(differences(viewsExpected, readViews(session, kSecond)), Catch::Matchers::IsEmpty());
    CHECK(overlayRects(frame) == highlightsBefore);
    CHECK(tooltipView(frame) == tooltipBefore);
    CHECK(drawerRect(session, kSecond) == DrawerContainer::kOpenRect);
    checkServed(session, kSecond);

    session.drain();
    CHECK(session.takeEvents().empty());  // reported once

    for (const Step& step : kStepsAfterClose) {
        INFO("after " << Presentation::toWireName(step.action) << " on " << step.elementId);
        complete(session, step.elementId, step.action);
        checkServed(session, kSecond);
    }
    CHECK(session.edits().empty());
}

}  // namespace

// ==============================================================================
// SC-027
// ==============================================================================

TEST_CASE("Seraphis_PresentationTwoEditors", "[seraphis][presentation][lifecycle]") {
    SECTION("the second editor is served and the first one is released") {
        PresentationSession session;
        REQUIRE(session.negotiate().result.has_value());
        // The first editor shows something else than a new one, so a state read from the wrong editor differs.
        complete(session, "page.fx", ActionType::Select);
        complete(session, kDrawer, ActionType::Expand);
        complete(session, "fx.fx_saturation", ActionType::Highlight);
        complete(session, "fx.fx_delay_mix.tooltip", ActionType::ShowTooltip);
        checkServed(session, kFirst);

        REQUIRE(session.openSecondEditor());
        checkServed(session, kSecond);
        const PresentationState state = reportedState(session);
        CHECK(stateOf(state, "page.cloud").selected == std::optional<bool>(true));
        CHECK(stateOf(state, kDrawer).expanded == std::optional<bool>(false));
        CHECK(overlayCount(session.frame(kSecond)) == 0);

        CHECK(overlayCount(session.frame(kFirst)) == 0);
        const PresentationState first = readViews(session, kFirst);
        CHECK(stateOf(first, "page.fx").selected == std::optional<bool>(true));
        CHECK(stateOf(first, kDrawer).expanded == std::optional<bool>(true));

        session.drain();
        checkServed(session, kSecond);
        CHECK(session.edits().empty());
    }

    SECTION("the first editor's handle and tabs act on the second one's drawer") {
        PresentationSession session;
        REQUIRE(session.negotiate().result.has_value());
        REQUIRE(session.openSecondEditor());
        checkServed(session, kSecond);
        const PresentationState firstBefore = readViews(session, kFirst);
        REQUIRE(drawerRect(session, kSecond) == DrawerContainer::kCollapsedRect);
        static_cast<void>(session.takeEvents());

        userPressHandle(session, kFirst);
        CHECK(drawerRect(session, kSecond) == DrawerContainer::kOpenRect);
        session.drain();
        CHECK(theOneOutsideChange(session, kDrawer).expanded == std::optional<bool>(true));
        checkServed(session, kSecond);
        CHECK_THAT(differences(firstBefore, readViews(session, kFirst)), Catch::Matchers::IsEmpty());

        userPressHandle(session, kFirst);
        CHECK(drawerRect(session, kSecond) == DrawerContainer::kCollapsedRect);
        session.drain();
        CHECK(theOneOutsideChange(session, kDrawer).expanded == std::optional<bool>(false));
        checkServed(session, kSecond);

        userPressTab(session, 2, kFirst);
        session.drain();
        const std::vector<PresentationEvent> events = eventsOf(session);
        CHECK_FALSE(events.empty());
        for (const PresentationEvent& event : events) {
            CHECK_FALSE(event.operationId.has_value());
        }
        const PresentationState state = reportedState(session);
        CHECK(stateOf(state, "page.body").selected == std::optional<bool>(true));
        CHECK(stateOf(state, kDrawer).expanded == std::optional<bool>(true));
        checkServed(session, kSecond);
        CHECK_THAT(differences(firstBefore, readViews(session, kFirst)), Catch::Matchers::IsEmpty());
        CHECK(session.edits().empty());
    }

    SECTION("the first editor closes while the second has the preset browser open") { checkFirstCloses(kBrowser); }

    SECTION("the first editor closes while the second has a menu open") { checkFirstCloses(kBodyMenu); }

    SECTION("the second editor closes first") {
        PresentationSession session;
        REQUIRE(session.negotiate().result.has_value());
        REQUIRE(session.openSecondEditor());
        fillBodyPage(session, kBrowser);
        const PresentationState firstBefore = readViews(session, kFirst);

        session.closeEditor(kSecond);
        CHECK(Presentation::PresentationTestAccess::servedEditor(session.controller()) == nullptr);
        CHECK_FALSE(must(session.lifecycle().result).editorExists);
        CHECK(must(session.state().error).code == ErrorCode::EditorUnavailable);
        CHECK(must(session.perform(kDrawer, ActionType::Expand).error).code == ErrorCode::EditorUnavailable);
        static_cast<void>(session.takeEvents());

        // The controller has forgotten its views, so these do nothing any more, as in the published plugin.
        userPressHandle(session, kFirst);
        userPressTab(session, 3, kFirst);
        userPressPresets(session, kFirst);
        // Time for a timer that still runs to touch what is gone.
        static_cast<void>(pumpUntil([] { return false; }, std::chrono::milliseconds(50)));
        CHECK_THAT(differences(firstBefore, readViews(session, kFirst)), Catch::Matchers::IsEmpty());
        CHECK(browserCount(session.frame(kFirst)) == 0);
        CHECK(overlayCount(session.frame(kFirst)) == 0);
        CHECK(session.takeEvents().empty());
        CHECK(session.edits().empty());

        auto* const knob = dynamic_cast<VSTGUI::CControl*>(viewOf(session, "macros.macro_dream", kFirst));
        REQUIRE(knob != nullptr);
        knob->beginEdit();
        knob->setValueNormalized(0.3F);
        knob->valueChanged();
        knob->endEdit();
        const std::vector<HostEdit> edits = session.edits();
        REQUIRE(edits.size() == 3);
        CHECK(edits[0].call == HostEdit::Call::Begin);
        CHECK(edits[1].call == HostEdit::Call::Perform);
        CHECK(edits[2].call == HostEdit::Call::End);
        for (const HostEdit& edit : edits) {
            CHECK(edit.id == ::Seraphis::kMacroDreamId);
        }
        CHECK(edits[1].value == Catch::Approx(0.3).margin(1e-6));

        session.closeEditor(kFirst);
        REQUIRE(session.editor(kFirst) == nullptr);

        REQUIRE(session.openEditor());  // the third editor, in the first one's place
        checkServed(session, kFirst);
        CHECK(stateOf(reportedState(session), "page.cloud").selected == std::optional<bool>(true));
        complete(session, kDrawer, ActionType::Expand);
        CHECK(drawerRect(session, kFirst) == DrawerContainer::kOpenRect);
        checkServed(session, kFirst);
    }
}

}}  // namespace KRATE_UNITY_ID

#endif  // KRATE_PRESENTATION_API
