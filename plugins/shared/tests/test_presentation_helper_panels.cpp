// ==============================================================================
// Shared presentation helper - panels (Krate Demo Phase 17)
// ==============================================================================
// Spec: specs/krate-demo-phase17/spec.md (FR-058, SC-035)
// Plan: specs/krate-demo-phase17/plan.md (sections 3.7, 3.9, 7.2)
//
// Everything goes through the provider, with one explicit tick per request. Every rectangle that is expected is
// written down by hand, in design coordinates of a frame of 1000 x 700.
// ==============================================================================

#include "presentation_helper_editor.h"

#include "presentation/helper/presentation_highlight_styles.h"
#include "presentation/helper/presentation_overlays.h"
#include "presentation/helper/presentation_test_seams.h"
#include "presentation/presentation_contract.h"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Krate::Plugins::Presentation;
using namespace SharedPresentationTest;
using VSTGUI::CRect;

constexpr CRect kNothing{0, 0, 0, 0};

/// The value of an optional that the case needs. A copy: clang-tidy cannot see that a failed REQUIRE ends the case.
template <typename T>
[[nodiscard]] T must(const std::optional<T>& value) {
    REQUIRE(value.has_value());
    return value.value_or(T{});
}

// ==============================================================================
// Tables and view marks
// ==============================================================================

/// `viewLabel` is the uidesc label of the panel's container.
[[nodiscard]] constexpr ElementRow panelRow(std::string_view id, std::string_view viewLabel, bool expandedByDefault) {
    ElementRow row{};
    row.id = id;
    row.type = ElementType::Panel;
    row.label = "A panel";
    row.description = "A panel of the made-up editor.";
    row.expandedByDefault = expandedByDefault;
    row.key.label = viewLabel;
    return row;
}

/// A control or a popup, found by its tag.
[[nodiscard]] constexpr ElementRow taggedRow(std::string_view id, ElementType type, std::string_view parent,
                                             std::int32_t tag) {
    ElementRow row{};
    row.id = id;
    row.type = type;
    row.parent = parent;
    row.label = "An element";
    row.description = "An element of the made-up editor.";
    row.key.controlTag = tag;
    return row;
}

[[nodiscard]] ElementTable tableOf(std::span<const ElementRow> rows) {
    ElementTable table;
    table.pluginId = "made_up";
    for (const Capability capability :
         {Capability::PopupControl, Capability::PanelExpansion, Capability::Highlighting, Capability::TooltipControl,
          Capability::StateInspection, Capability::StateRestoration, Capability::AsyncCompletion,
          Capability::EventNotifications}) {
        table.capabilities.addCapability(capability);
    }
    table.maxHighlights = 8;
    table.rows = rows;
    return table;
}

[[nodiscard]] ViewMarks withTag(std::int32_t tag) {
    ViewMarks marks;
    marks.tag = tag;
    return marks;
}

[[nodiscard]] ViewMarks withLabel(std::string_view label) {
    ViewMarks marks;
    marks.label = label;
    return marks;
}

// ==============================================================================
// Rectangles
// ==============================================================================

[[nodiscard]] std::string textOf(const CRect& rect) {
    return "x " + std::to_string(rect.left) + " to " + std::to_string(rect.right) + ", y " + std::to_string(rect.top) +
           " to " + std::to_string(rect.bottom);
}

/// Each edge within 0.01. An empty rectangle equals every other empty one.
void checkRect(const CRect& actual, const CRect& expected) {
    constexpr double kTolerance = 0.01;
    const bool same = expected.isEmpty() ? actual.isEmpty()
                                         : std::abs(actual.left - expected.left) <= kTolerance &&
                                               std::abs(actual.top - expected.top) <= kTolerance &&
                                               std::abs(actual.right - expected.right) <= kTolerance &&
                                               std::abs(actual.bottom - expected.bottom) <= kTolerance;
    INFO("actual:   " << textOf(actual));
    INFO("expected: " << textOf(expected));
    CHECK(same);
}

/// The overlays of one class that are drawn; a hidden one is not.
template <typename Overlay>
[[nodiscard]] std::vector<const Overlay*> drawnOverlays(const VSTGUI::CFrame& frame) {
    std::vector<const Overlay*> drawn;
    frame.forEachChild([&drawn](VSTGUI::CView* child) {
        const auto* const overlay = dynamic_cast<const Overlay*>(child);
        if (overlay != nullptr && overlay->isVisible()) {
            drawn.push_back(overlay);
        }
    });
    return drawn;
}

/// Exactly one highlight is drawn, on the element's shown part `expected`; none when that is empty. The view itself is
/// larger by what its look draws outside the element.
void checkHighlightDrawn(const VSTGUI::CFrame& frame, const CRect& expected) {
    const std::vector<const PresentationHighlightView*> drawn = drawnOverlays<PresentationHighlightView>(frame);
    if (expected.isEmpty()) {
        CHECK(drawn.empty());
        return;
    }
    REQUIRE(drawn.size() == 1);
    const PresentationHighlightView& highlight = *drawn.front();
    checkRect(highlight.elementRect(), expected);
    const double reach = highlightReach(highlight.look());
    checkRect(highlight.getViewSize(), CRect(expected).extend(reach, reach));
}

// ==============================================================================
// A served editor and its provider
// ==============================================================================

class PanelEventLog final : public IPresentationEventSink {
public:
    void onPresentationEvent(const PresentationEvent& event) noexcept override { events.push_back(event); }

    std::vector<PresentationEvent> events;
};

/// Usage: add the views and the panels, serveEditor(), then the requests. `rows` must outlive it.
class PanelSession {
public:
    explicit PanelSession(std::span<const ElementRow> rows)
        : model_(tableOf(rows)), provider_(model_, std::this_thread::get_id(), 1, seams_) {
        PresentationUiThreadCheck::setUiThread(std::this_thread::get_id());
        seams_.clock = clock_.source();
    }
    // No case leaves a popup open, so the facade can go without closeOpenPopup().
    ~PanelSession() { provider_.shutdownProvider(); }
    PanelSession(const PanelSession&) = delete;
    PanelSession& operator=(const PanelSession&) = delete;
    PanelSession(PanelSession&&) = delete;
    PanelSession& operator=(PanelSession&&) = delete;

    [[nodiscard]] MadeUpEditor& editor() noexcept { return editor_; }
    [[nodiscard]] MadeUpAdapter& adapter() noexcept { return adapter_; }

    void serveEditor() {
        PresentationEditor& facade = facade_.emplace(model_, editor_.frame(), madeUpLook(), adapter_, seams_);
        provider_.setPresentationEventSink(&log_);
        provider_.onEditorOpened(facade);
    }

    /// What shows of the row with the panels at the positions asked for, wherever they are now.
    [[nodiscard]] ShownPart shownPart(std::size_t row, const std::vector<bool>& expanded) const {
        REQUIRE(facade_.has_value());
        return facade_.has_value() ? PresentationTestAccess::bindingsOf(*facade_).shownPart(row, adapter_, expanded)
                                   : ShownPart{};
    }

    // Each request: sent, one tick, its final record.
    [[nodiscard]] OperationRecord perform(std::string_view elementId, ActionType action) {
        ActionRequest request;
        request.elementId = elementId;
        request.action = action;
        log_.events.clear();
        return settle(provider_.performPresentationAction(request).operationId);
    }
    [[nodiscard]] OperationRecord setState(const std::vector<StateChange>& changes) {
        StateChangeRequest request;
        request.changes = changes;
        log_.events.clear();
        return settle(provider_.setPresentationState(request).operationId);
    }
    [[nodiscard]] OperationRecord resetState() {
        log_.events.clear();
        return settle(provider_.resetPresentationState(OperationOptions{}).operationId);
    }

    /// The elements whose state the last request changed, in the order of its events.
    [[nodiscard]] std::vector<std::string> changedElements() const {
        std::vector<std::string> ids;
        for (const PresentationEvent& event : log_.events) {
            if (event.type == EventType::PresentationStateChanged) {
                ids.push_back(event.elementId.value_or("(no element)"));
            }
        }
        return ids;
    }

    /// The complete reported state, as a capture takes it.
    [[nodiscard]] PresentationState captureState() {
        return must(provider_.getPresentationState(StateQuery{}).result).state;
    }
    [[nodiscard]] ElementState stateOf(std::string_view elementId) {
        INFO("the state of " << elementId);
        StateQuery query;
        query.elementIds = std::vector<std::string>{std::string(elementId)};
        const PresentationState state = must(provider_.getPresentationState(query).result).state;
        REQUIRE(state.elements.size() == 1);
        REQUIRE(state.elements.front().elementId == elementId);
        return state.elements.front().state;
    }

private:
    /// Exactly one terminal event, of the kind that the record says, and after every other event.
    [[nodiscard]] OperationRecord settle(OperationId id) {
        PresentationTestAccess::tickProvider(provider_);
        OperationRecord record = must(provider_.getOperationStatus(id).result);
        std::size_t completed = 0;
        std::size_t failed = 0;
        for (const PresentationEvent& event : log_.events) {
            completed += event.type == EventType::ActionCompleted ? 1U : 0U;
            failed += event.type == EventType::ActionFailed ? 1U : 0U;
        }
        const bool isCompleted = record.status == OperationStatus::Completed;
        CHECK(completed == (isCompleted ? 1U : 0U));
        CHECK(failed == (isCompleted ? 0U : 1U));
        REQUIRE_FALSE(log_.events.empty());
        CHECK(log_.events.back().operationId == std::optional<OperationId>(id));
        CHECK(log_.events.back().status == std::optional<OperationStatus>(record.status));
        return record;
    }

    FakeClock clock_;
    PresentationTestSeams seams_;
    MadeUpEditor editor_;
    MadeUpAdapter adapter_;
    ElementModel model_;
    PanelEventLog log_;
    std::optional<PresentationEditor> facade_;
    PresentationProvider provider_;
};

void requireCompleted(const OperationRecord& record) {
    INFO("reason: " << record.error.value_or(PresentationError{}).reason.value_or("(none)"));
    REQUIRE(record.status == OperationStatus::Completed);
    CHECK_FALSE(record.error.has_value());
}

void checkFailed(const OperationRecord& record, std::string_view reason) {
    CHECK(record.status == OperationStatus::Failed);
    const PresentationError error = must(record.error);
    CHECK(error.code == ErrorCode::ActionExecutionFailed);
    CHECK(error.reason.value_or("(none)") == reason);
}

[[nodiscard]] ActionType moveAction(bool expanded) { return expanded ? ActionType::Expand : ActionType::Collapse; }

[[nodiscard]] StateChange expandedChange(std::string_view panel, bool expanded) {
    StateChange change;
    change.elementId = panel;
    change.property = StateProperty::Expanded;
    change.value = expanded;
    return change;
}

// ==============================================================================
// Two panels: A comes from below, B from the right and above A
// ==============================================================================

constexpr std::string_view kPanelA = "panel_a";
constexpr std::string_view kPanelB = "panel_b";
constexpr std::string_view kDialA = "panel_a.dial";
constexpr std::string_view kDialB = "panel_b.dial";
constexpr std::string_view kGripA = "grip_a";

constexpr CRect kCollapsedA{0, 660, 1000, 700};
constexpr CRect kExpandedA{0, 400, 1000, 700};
constexpr CRect kCollapsedB{960, 0, 1000, 700};
constexpr CRect kExpandedB{700, 0, 1000, 700};

// In the order of the table: the rows' indices.
constexpr std::size_t kRowDialA = 1;
constexpr std::size_t kRowDialB = 3;
constexpr std::size_t kRowHeader = 4;
constexpr std::size_t kRowFloor = 5;
constexpr std::size_t kRowGripA = 6;

[[nodiscard]] constexpr std::array<ElementRow, 7> twoPanelRows(bool secondExpandedByDefault) {
    return {panelRow(kPanelA, "panel-a", false),
            taggedRow(kDialA, ElementType::Control, kPanelA, 11),
            panelRow(kPanelB, "panel-b", secondExpandedByDefault),
            taggedRow(kDialB, ElementType::Control, kPanelB, 12),
            taggedRow("header.dial", ElementType::Control, "", 13),
            taggedRow("floor.dial", ElementType::Control, "", 14),
            taggedRow(kGripA, ElementType::Control, "", 15)};  // in the view of A, not below A in the table
}

constexpr std::array<ElementRow, 7> kBothCollapsedRows = twoPanelRows(false);
constexpr std::array<ElementRow, 7> kSecondExpandedRows = twoPanelRows(true);

/// true = expanded.
struct Positions {
    bool a;
    bool b;
};

constexpr std::array<Positions, 4> kAllPositions{{
    {.a = false, .b = false},
    {.a = true, .b = false},
    {.a = false, .b = true},
    {.a = true, .b = true},
}};

[[nodiscard]] std::string textOf(const Positions& positions) {
    return std::string("A ") + (positions.a ? "expanded" : "collapsed") + ", B " +
           (positions.b ? "expanded" : "collapsed");
}

class TwoPanels {
public:
    /// Both panels start at their defaults.
    explicit TwoPanels(bool secondExpandedByDefault = false)
        : session(secondExpandedByDefault ? kSecondExpandedRows : kBothCollapsedRows),
          viewA_(&session.editor().addContainer(kCollapsedA, withLabel("panel-a"))),
          viewB_(&session.editor().addContainer(kCollapsedB, withLabel("panel-b"))) {
        MadeUpEditor& editor = session.editor();
        editor.addControl(CRect(650, 50, 750, 150), withTag(11), viewA_);   // expanded: x 650-750, y 450-550
        editor.addControl(CRect(100, 450, 200, 550), withTag(12), viewB_);  // expanded: x 800-900, y 450-550
        editor.addControl(CRect(650, 5, 750, 25), withTag(15), viewA_);  // y 665-685, expanded: y 405-425
        editor.addControl(CRect(650, 100, 750, 200), withTag(13));
        editor.addControl(CRect(100, 500, 200, 600), withTag(14));
        session.adapter().addPanel(std::string(kPanelA), *viewA_, kCollapsedA, kExpandedA, false);
        session.adapter().addPanel(std::string(kPanelB), *viewB_, kCollapsedB, kExpandedB, secondExpandedByDefault);
        session.serveEditor();
    }

    /// What is reported and what the live views show.
    void checkPositions(const Positions& expected) {
        INFO("expected: " << textOf(expected));
        CHECK(must(session.stateOf(kPanelA).expanded) == expected.a);
        CHECK(must(session.stateOf(kPanelB).expanded) == expected.b);
        checkRect(viewA_->getViewSize(), expected.a ? kExpandedA : kCollapsedA);
        checkRect(viewB_->getViewSize(), expected.b ? kExpandedB : kCollapsedB);
    }

    void moveTo(const Positions& positions) {
        INFO("move to: " << textOf(positions));
        requireCompleted(session.perform(kPanelA, moveAction(positions.a)));
        requireCompleted(session.perform(kPanelB, moveAction(positions.b)));
        checkPositions(positions);
    }

    PanelSession session;

private:
    VSTGUI::CViewContainer* viewA_;
    VSTGUI::CViewContainer* viewB_;
};

/// Every change of the request was made, in its order.
void checkAllApplied(const OperationRecord& record, const std::vector<StateChange>& changes) {
    requireCompleted(record);
    REQUIRE(record.results.size() == changes.size());
    for (std::size_t i = 0; i < changes.size(); ++i) {
        CHECK(record.results[i].elementId == changes[i].elementId);
        CHECK(record.results[i].property == StateProperty::Expanded);
        CHECK(record.results[i].outcome == ChangeOutcome::Applied);
        CHECK_FALSE(record.results[i].error.has_value());
    }
}

/// The changes that restore a captured state: `expanded` is the one restorable property of this table.
[[nodiscard]] std::vector<StateChange> restoringChanges(const PresentationState& captured) {
    std::vector<StateChange> changes;
    for (const ElementStateEntry& entry : captured.elements) {
        if (entry.state.expanded.has_value()) {
            changes.push_back(expandedChange(entry.elementId, entry.state.expanded.value_or(false)));
        }
    }
    return changes;
}

/// One line per element, so that a difference reads as text.
[[nodiscard]] std::vector<std::string> linesOf(const PresentationState& state) {
    const auto flag = [](const std::optional<bool>& value) {
        if (!value.has_value()) {
            return std::string("-");
        }
        return std::string(value.value_or(false) ? "1" : "0");
    };
    std::vector<std::string> lines;
    lines.reserve(state.elements.size());
    for (const ElementStateEntry& entry : state.elements) {
        lines.push_back(entry.elementId + " expanded " + flag(entry.state.expanded) + " visible " +
                        flag(entry.state.visible) + " available " + flag(entry.state.available) + " highlighted " +
                        (entry.state.highlighted.has_value() ? "1" : "0"));
    }
    return lines;
}

TEST_CASE("Shared_PresentationPanels", "[presentation][helper]") {
    SECTION("one panel moves and the other stays") {
        struct Move {
            std::string_view panel;
            bool expanded;
            Positions after;
        };
        constexpr std::array<Move, 8> kMoves{{
            {.panel = kPanelA, .expanded = true, .after = {.a = true, .b = false}},
            {.panel = kPanelB, .expanded = true, .after = {.a = true, .b = true}},
            {.panel = kPanelA, .expanded = false, .after = {.a = false, .b = true}},
            {.panel = kPanelA, .expanded = true, .after = {.a = true, .b = true}},
            {.panel = kPanelB, .expanded = false, .after = {.a = true, .b = false}},
            {.panel = kPanelA, .expanded = false, .after = {.a = false, .b = false}},
            {.panel = kPanelB, .expanded = true, .after = {.a = false, .b = true}},
            {.panel = kPanelB, .expanded = false, .after = {.a = false, .b = false}},
        }};
        TwoPanels editor;
        editor.checkPositions({.a = false, .b = false});
        for (const Move& move : kMoves) {
            INFO((move.expanded ? "expand " : "collapse ") << move.panel);
            requireCompleted(editor.session.perform(move.panel, moveAction(move.expanded)));
            CHECK(editor.session.changedElements() == std::vector<std::string>{std::string(move.panel)});
            editor.checkPositions(move.after);
        }
    }

    SECTION("the content of a panel depends on that panel alone") {
        TwoPanels editor;
        for (const Positions& positions : kAllPositions) {
            editor.moveTo(positions);
            INFO(textOf(positions));
            for (const std::string_view dial : {kDialA, kDialB}) {
                INFO("content " << dial);
                // The contract: a collapsed panel does not hide its content from the state, only from the screen.
                CHECK(must(editor.session.stateOf(dial).visible));
                CHECK(must(editor.session.stateOf(dial).available));

                const bool ownPanelExpanded = dial == kDialA ? positions.a : positions.b;
                const OperationRecord highlighted = editor.session.perform(dial, ActionType::Highlight);
                if (ownPanelExpanded) {
                    requireCompleted(highlighted);
                    CHECK(editor.session.stateOf(dial).highlighted.has_value());
                    requireCompleted(editor.session.perform(dial, ActionType::ClearHighlight));
                } else {
                    checkFailed(highlighted, "element_not_shown");
                    CHECK_FALSE(editor.session.stateOf(dial).highlighted.has_value());
                }
                checkHighlightDrawn(editor.session.editor().frame(), kNothing);
            }
        }
    }

    SECTION("set_presentation_state moves the panels it names") {
        TwoPanels editor;
        const std::vector<StateChange> expandB{expandedChange(kPanelB, true)};
        checkAllApplied(editor.session.setState(expandB), expandB);
        editor.checkPositions({.a = false, .b = true});

        const std::vector<StateChange> expandA{expandedChange(kPanelA, true)};
        checkAllApplied(editor.session.setState(expandA), expandA);
        editor.checkPositions({.a = true, .b = true});

        const std::vector<StateChange> collapseB{expandedChange(kPanelB, false)};
        checkAllApplied(editor.session.setState(collapseB), collapseB);
        editor.checkPositions({.a = true, .b = false});

        const std::vector<StateChange> swapBoth{expandedChange(kPanelA, false), expandedChange(kPanelB, true)};
        checkAllApplied(editor.session.setState(swapBoth), swapBoth);
        editor.checkPositions({.a = false, .b = true});
    }

    SECTION("a captured state is restored, for both panels and for one") {
        TwoPanels editor;
        for (const Positions& positions : kAllPositions) {
            const Positions opposite{.a = !positions.a, .b = !positions.b};
            editor.moveTo(positions);
            INFO("captured: " << textOf(positions));
            const PresentationState captured = editor.session.captureState();
            const std::vector<StateChange> changes = restoringChanges(captured);
            REQUIRE(changes.size() == 2);  // in schema order: A, B
            CHECK(changes.front().elementId == kPanelA);
            CHECK(changes.back().elementId == kPanelB);

            editor.moveTo(opposite);
            checkAllApplied(editor.session.setState(changes), changes);
            editor.checkPositions(positions);
            CHECK(linesOf(editor.session.captureState()) == linesOf(captured));

            editor.moveTo(opposite);
            const std::vector<StateChange> onlyA{changes.front()};
            checkAllApplied(editor.session.setState(onlyA), onlyA);
            editor.checkPositions({.a = positions.a, .b = opposite.b});

            editor.moveTo(opposite);
            const std::vector<StateChange> onlyB{changes.back()};
            checkAllApplied(editor.session.setState(onlyB), onlyB);
            editor.checkPositions({.a = opposite.a, .b = positions.b});
        }
    }

    SECTION("a reset brings each panel to its own default") {
        TwoPanels editor(true);
        editor.checkPositions({.a = false, .b = true});
        for (const Positions& positions : kAllPositions) {
            editor.moveTo(positions);
            INFO("reset from: " << textOf(positions));
            std::vector<std::string> away;
            if (positions.a) {
                away.emplace_back(kPanelA);
            }
            if (!positions.b) {
                away.emplace_back(kPanelB);
            }
            requireCompleted(editor.session.resetState());
            CHECK(editor.session.changedElements() == away);
            editor.checkPositions({.a = false, .b = true});
        }
    }

    SECTION("the shown part at every position") {
        struct ShownRow {
            std::string_view name;
            std::size_t row;
            std::array<CRect, 4> shown;  // in the order of kAllPositions
        };
        constexpr CRect kDialAWhole{650, 450, 750, 550};
        constexpr CRect kDialBWhole{800, 450, 900, 550};  // B lies above A, so A never covers it
        constexpr CRect kHeaderWhole{650, 100, 750, 200};
        constexpr CRect kFloorWhole{100, 500, 200, 600};
        constexpr std::array<ShownRow, 5> kShownRows{{
            {.name = "an element of A",
             .row = kRowDialA,
             .shown = {kNothing, kDialAWhole, kNothing, CRect(650, 450, 700, 550)}},
            {.name = "an element of B", .row = kRowDialB, .shown = {kNothing, kNothing, kDialBWhole, kDialBWhole}},
            {.name = "an element outside both, below B",
             .row = kRowHeader,
             .shown = {kHeaderWhole, kHeaderWhole, CRect(650, 100, 700, 200), CRect(650, 100, 700, 200)}},
            {.name = "an element outside both, below A",
             .row = kRowFloor,
             .shown = {kFloorWhole, kNothing, kFloorWhole, kNothing}},
            {.name = "a control in the view of A that the table does not put below A",
             .row = kRowGripA,
             .shown = {CRect(650, 665, 750, 685), CRect(650, 405, 750, 425), CRect(650, 665, 700, 685),
                       CRect(650, 405, 700, 425)}},
        }};

        TwoPanels editor;
        for (const Positions& live : kAllPositions) {
            editor.moveTo(live);  // the answer is for the positions asked for, wherever the panels are
            INFO("live: " << textOf(live));
            for (const ShownRow& row : kShownRows) {
                INFO(row.name);
                for (std::size_t i = 0; i < kAllPositions.size(); ++i) {
                    INFO("asked: " << textOf(kAllPositions[i]));
                    const ShownPart part = editor.session.shownPart(row.row, {kAllPositions[i].a, kAllPositions[i].b});
                    CHECK(part.served);
                    checkRect(part.rect, row.shown[i]);
                }
            }
        }
    }

    SECTION("a highlight follows what shows of its element") {
        TwoPanels editor;
        const VSTGUI::CFrame& frame = editor.session.editor().frame();
        requireCompleted(editor.session.perform(kPanelA, ActionType::Expand));
        requireCompleted(editor.session.perform(kDialA, ActionType::Highlight));
        checkHighlightDrawn(frame, CRect(650, 450, 750, 550));

        requireCompleted(editor.session.perform(kPanelB, ActionType::Expand));
        checkHighlightDrawn(frame, CRect(650, 450, 700, 550));

        requireCompleted(editor.session.perform(kPanelB, ActionType::Collapse));
        checkHighlightDrawn(frame, CRect(650, 450, 750, 550));

        requireCompleted(editor.session.perform(kPanelA, ActionType::Collapse));
        checkHighlightDrawn(frame, kNothing);
        CHECK(editor.session.stateOf(kDialA).highlighted.has_value());  // set, and not drawn

        requireCompleted(editor.session.perform(kPanelA, ActionType::Expand));
        checkHighlightDrawn(frame, CRect(650, 450, 750, 550));
    }

    SECTION("a highlight on a control that only the view tree puts in a panel") {
        TwoPanels editor;
        const VSTGUI::CFrame& frame = editor.session.editor().frame();
        requireCompleted(editor.session.perform(kGripA, ActionType::Highlight));
        checkHighlightDrawn(frame, CRect(650, 665, 750, 685));

        requireCompleted(editor.session.perform(kPanelA, ActionType::Expand));
        checkHighlightDrawn(frame, CRect(650, 405, 750, 425));
    }

    SECTION("a panel that stays fails the operation") {
        TwoPanels editor;
        editor.session.adapter().setPanelStays(kPanelA, true);
        checkFailed(editor.session.perform(kPanelA, ActionType::Expand), "panel_not_moved");
        CHECK(editor.session.changedElements().empty());
        editor.checkPositions({.a = false, .b = false});

        const OperationRecord refused = editor.session.setState({expandedChange(kPanelA, true)});
        checkFailed(refused, "panel_not_moved");
        REQUIRE(refused.results.size() == 1);
        CHECK(refused.results.front().outcome == ChangeOutcome::Failed);
        CHECK(must(refused.results.front().error).reason.value_or("(none)") == "panel_not_moved");
        CHECK(editor.session.changedElements().empty());
        editor.checkPositions({.a = false, .b = false});

        requireCompleted(editor.session.perform(kPanelB, ActionType::Expand));  // the other one still moves
        editor.checkPositions({.a = false, .b = true});

        editor.session.adapter().setPanelStays(kPanelB, true);
        checkFailed(editor.session.perform(kPanelB, ActionType::Collapse), "panel_not_moved");
        CHECK(editor.session.changedElements().empty());
        editor.checkPositions({.a = false, .b = true});

        editor.session.adapter().setPanelStays(kPanelA, false);
        requireCompleted(editor.session.perform(kPanelA, ActionType::Expand));
        editor.checkPositions({.a = true, .b = true});
    }
}

// ==============================================================================
// One panel over a control and a menu that lie at the same place
// ==============================================================================

constexpr std::string_view kCover = "cover";
constexpr std::string_view kTarget = "target";
constexpr std::string_view kTargetTooltip = "target.tooltip";
constexpr std::string_view kChoice = "choice";

constexpr CRect kParked{0, 680, 20, 700};  // the collapsed panel: away from every element below

[[nodiscard]] constexpr std::array<ElementRow, 3> coverRows() {
    ElementRow target = taggedRow(kTarget, ElementType::Control, "", 21);
    target.hasTooltip = true;
    return {panelRow(kCover, "cover", false), target, taggedRow(kChoice, ElementType::Popup, "", 22)};
}

constexpr std::array<ElementRow, 3> kCoverRows = coverRows();

class CoveredTarget {
public:
    CoveredTarget(const CRect& element, const CRect& expandedPanel)
        : session(kCoverRows),
          element_(element),
          expanded_(expandedPanel),
          panel_(&session.editor().addContainer(kParked, withLabel("cover"))) {
        session.editor().addControl(element, withTag(21)).setTooltipText("What the target does.");
        session.editor().addOptionMenu(element, 3, withTag(22));
        session.adapter().addPanel(std::string(kCover), *panel_, kParked, expandedPanel);
        session.serveEditor();
    }

    /// Requires that the panel arrives.
    void moveCover(bool expanded) {
        requireCompleted(session.perform(kCover, moveAction(expanded)));
        checkCover(expanded);
    }
    void checkCover(bool expanded) {
        CHECK(must(session.stateOf(kCover).expanded) == expanded);
        checkRect(panel_->getViewSize(), expanded ? expanded_ : kParked);
    }

    /// The three actions that need the element on the screen fail with the reason, and nothing is drawn or opened.
    void checkNothingCanShow(std::string_view reason) {
        checkFailed(session.perform(kTarget, ActionType::Highlight), reason);
        checkFailed(session.perform(kTargetTooltip, ActionType::ShowTooltip), reason);
        checkFailed(session.perform(kChoice, ActionType::Open), reason);
        checkHighlight(false, kNothing);
        checkTooltip(false);
        CHECK_FALSE(must(session.stateOf(kChoice).open));
    }

    void checkHighlight(bool set, const CRect& drawn) {
        CHECK(session.stateOf(kTarget).highlighted.has_value() == set);
        checkHighlightDrawn(session.editor().frame(), drawn);
    }
    void checkTooltip(bool shows) {
        CHECK(must(session.stateOf(kTargetTooltip).tooltipVisible) == shows);
        CHECK(drawnOverlays<PresentationTooltipView>(session.editor().frame()).size() == (shows ? 1U : 0U));
    }

    [[nodiscard]] const CRect& element() const noexcept { return element_; }

    PanelSession session;

private:
    CRect element_;
    CRect expanded_;
    VSTGUI::CViewContainer* panel_;
};

struct Shape {
    std::string_view name;
    CRect element;
    CRect panel;
    CRect rest;  // unused where the rest is not one rectangle
};

constexpr CRect kElement{400, 300, 600, 400};

/// One rectangle is left, or the whole element.
constexpr std::array<Shape, 10> kServedShapes{{
    {.name = "from below", .element = kElement, .panel = {0, 350, 1000, 700}, .rest = {400, 300, 600, 350}},
    {.name = "from above", .element = kElement, .panel = {0, 0, 1000, 350}, .rest = {400, 350, 600, 400}},
    {.name = "from the left", .element = kElement, .panel = {0, 0, 450, 700}, .rest = {450, 300, 600, 400}},
    {.name = "from the right", .element = kElement, .panel = {550, 0, 1000, 700}, .rest = {400, 300, 550, 400}},
    {.name = "from below, as wide as the element",
     .element = kElement,
     .panel = {400, 350, 600, 700},
     .rest = {400, 300, 600, 350}},
    {.name = "a side panel",
     .element = {650, 100, 750, 200},
     .panel = {700, 0, 900, 600},
     .rest = {650, 100, 700, 200}},
    {.name = "covers nothing", .element = kElement, .panel = {0, 500, 1000, 700}, .rest = kElement},
    {.name = "touches the lower edge", .element = kElement, .panel = {0, 400, 1000, 700}, .rest = kElement},
    {.name = "touches the right edge", .element = kElement, .panel = {600, 0, 1000, 700}, .rest = kElement},
    {.name = "beside the element at its height", .element = kElement, .panel = {700, 320, 900, 380}, .rest = kElement},
}};

constexpr std::array<Shape, 2> kCoveringShapes{{
    {.name = "covers more than all", .element = kElement, .panel = {300, 200, 700, 500}, .rest = kNothing},
    {.name = "covers exactly all", .element = kElement, .panel = kElement, .rest = kNothing},
}};

/// What is left is not one rectangle.
constexpr std::array<Shape, 8> kUnservedShapes{{
    {.name = "the lower right corner", .element = kElement, .panel = {500, 350, 1000, 700}, .rest = kNothing},
    {.name = "the upper left corner", .element = kElement, .panel = {0, 0, 500, 350}, .rest = kNothing},
    {.name = "a strip across the middle", .element = kElement, .panel = {0, 330, 1000, 370}, .rest = kNothing},
    {.name = "a strip down the middle", .element = kElement, .panel = {480, 0, 520, 700}, .rest = kNothing},
    {.name = "a hole", .element = kElement, .panel = {450, 330, 550, 370}, .rest = kNothing},
    {.name = "a notch from below", .element = kElement, .panel = {450, 350, 550, 700}, .rest = kNothing},
    {.name = "a notch from the right", .element = kElement, .panel = {550, 330, 1000, 370}, .rest = kNothing},
    {.name = "a corner of a side panel",
     .element = {650, 100, 750, 200},
     .panel = {700, 0, 900, 150},
     .rest = kNothing},
}};

TEST_CASE("Shared_PresentationPanelShapes", "[presentation][helper]") {
    SECTION("cutAway") {
        for (const Shape& shape : kServedShapes) {
            INFO(shape.name);
            checkRect(must(cutAway(shape.element, shape.panel)), shape.rest);
        }
        for (const Shape& shape : kCoveringShapes) {
            INFO(shape.name);
            CHECK(must(cutAway(shape.element, shape.panel)).isEmpty());
        }
        for (const Shape& shape : kUnservedShapes) {
            INFO(shape.name);
            CHECK_FALSE(cutAway(shape.element, shape.panel).has_value());
        }
        INFO("a panel that covers nothing of the frame");  // what EditorAdapter::panelArea gives for it
        checkRect(must(cutAway(kElement, kNothing)), kElement);
    }

    SECTION("a highlight has the rectangle that is left") {
        for (const Shape& shape : kServedShapes) {
            INFO(shape.name);
            CoveredTarget editor(shape.element, shape.panel);

            editor.moveCover(true);  // the panel first, then the highlight
            requireCompleted(editor.session.perform(kTarget, ActionType::Highlight));
            editor.checkHighlight(true, shape.rest);

            editor.moveCover(false);  // the highlight first, then the panel
            editor.checkHighlight(true, shape.element);
            editor.moveCover(true);
            editor.checkHighlight(true, shape.rest);
        }
    }

    SECTION("an element that is wholly covered does not show") {
        for (const Shape& shape : kCoveringShapes) {
            INFO(shape.name);
            CoveredTarget editor(shape.element, shape.panel);

            editor.moveCover(true);
            editor.checkNothingCanShow("element_not_shown");

            // Nothing of the element is left, which is served: the panel moves, and the highlight stays set.
            editor.moveCover(false);
            requireCompleted(editor.session.perform(kTarget, ActionType::Highlight));
            requireCompleted(editor.session.perform(kTargetTooltip, ActionType::ShowTooltip));
            editor.checkHighlight(true, editor.element());
            editor.checkTooltip(true);
            editor.moveCover(true);
            editor.checkHighlight(true, kNothing);
            editor.checkTooltip(false);
            editor.moveCover(false);
            editor.checkHighlight(true, editor.element());
            editor.checkTooltip(false);
        }
    }

    SECTION("a rest that is not one rectangle is refused") {
        for (const Shape& shape : kUnservedShapes) {
            INFO(shape.name);
            CoveredTarget editor(shape.element, shape.panel);

            editor.moveCover(true);
            editor.checkNothingCanShow("panel_shape_not_served");
            editor.moveCover(false);

            requireCompleted(editor.session.perform(kTarget, ActionType::Highlight));
            checkFailed(editor.session.perform(kCover, ActionType::Expand), "panel_shape_not_served");
            CHECK(editor.session.changedElements().empty());
            editor.checkCover(false);
            editor.checkHighlight(true, editor.element());
            requireCompleted(editor.session.perform(kTarget, ActionType::ClearHighlight));

            requireCompleted(editor.session.perform(kTargetTooltip, ActionType::ShowTooltip));
            checkFailed(editor.session.perform(kCover, ActionType::Expand), "panel_shape_not_served");
            CHECK(editor.session.changedElements().empty());
            editor.checkCover(false);
            editor.checkTooltip(true);

            // With neither, nothing holds the panel.
            requireCompleted(editor.session.perform(kTargetTooltip, ActionType::HideTooltip));
            editor.moveCover(true);
        }
    }
}

}} // namespace KRATE_UNITY_ID
