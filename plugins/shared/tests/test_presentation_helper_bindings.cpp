// ==============================================================================
// Shared presentation helper - rectangle sources and view keys (Krate Demo Phase 17)
// ==============================================================================
// Spec: specs/krate-demo-phase17/spec.md (FR-009, FR-057; SC-003, SC-034)
// Plan: specs/krate-demo-phase17/plan.md (sections 3.1, 3.7, 7.2)

#include "presentation_helper_editor.h"

#include "ui/icon_segment_button.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <editor_lifecycle_harness.h>  // ensureVstguiInitialized

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Krate::Plugins::Presentation;
using namespace SharedPresentationTest;

/// Stands for a plugin's own container class, such as a drawer.
class MadeUpDrawer final : public VSTGUI::CViewContainer {
public:
    explicit MadeUpDrawer(const VSTGUI::CRect& rect) : CViewContainer(rect) {}
};

[[nodiscard]] bool isMadeUpDrawer(const VSTGUI::CView& view) {
    return dynamic_cast<const MadeUpDrawer*>(&view) != nullptr;
}

[[nodiscard]] bool isMadeUpControl(const VSTGUI::CView& view) {
    return dynamic_cast<const MadeUpControl*>(&view) != nullptr;
}

[[nodiscard]] ElementRow controlRow(std::string_view id, const ViewKey& key, std::string_view parent = "") {
    ElementRow row;
    row.id = id;
    row.type = ElementType::Control;
    row.parent = parent;
    row.label = "Element";
    row.description = "An element of the made-up editor.";
    row.key = key;
    return row;
}

/// The first segment is the default tab of its group.
[[nodiscard]] ElementRow segmentRow(std::string_view id, int segment, const ViewKey& strip,
                                    std::string_view parent = "") {
    ElementRow row = controlRow(id, strip, parent);
    row.type = ElementType::Tab;
    row.selectedByDefault = segment == 0;
    row.rect = RectSource::StripSegment;
    row.segment = segment;
    return row;
}

[[nodiscard]] ElementRow unionRow(std::string_view id) {
    ElementRow row = controlRow(id, {});
    row.type = ElementType::Region;
    row.rect = RectSource::UnionOfChildren;
    return row;
}

/// A table that the check accepts, so that a red case is about the bindings.
[[nodiscard]] ElementTable tableOf(std::span<const ElementRow> rows) {
    ElementTable table;
    table.pluginId = "made_up";
    table.capabilities.addCapability(Capability::TabSelection);
    table.capabilities.addCapability(Capability::Highlighting);
    table.maxHighlights = 4;
    table.rows = rows;
    REQUIRE(checkElementTable(table).empty());
    return table;
}

/// Rows with their model and their bindings, which point to both. The editor must outlive this object.
class BoundTable {
public:
    BoundTable(const MadeUpEditor& editor, std::vector<ElementRow> rows, const VSTGUI::CView* skipBelow = nullptr)
        : rows_(std::move(rows)),
          model_(tableOf(rows_)),
          bindings_(PresentationBindings::bindRows(editor.frame(), model_, rows_, skipBelow)) {}
    ~BoundTable() = default;
    BoundTable(const BoundTable&) = delete;
    BoundTable& operator=(const BoundTable&) = delete;
    BoundTable(BoundTable&&) = delete;
    BoundTable& operator=(BoundTable&&) = delete;

    [[nodiscard]] const ElementModel& model() const noexcept { return model_; }
    [[nodiscard]] std::vector<std::size_t> unboundRows() const { return bindings_.unboundRows(); }

    [[nodiscard]] std::size_t rowNamed(std::string_view id) const {
        const auto found = std::ranges::find(rows_, id, &ElementRow::id);
        REQUIRE(found != rows_.end());
        return static_cast<std::size_t>(found - rows_.begin());
    }
    [[nodiscard]] std::vector<std::size_t> rowsNamed(std::initializer_list<std::string_view> ids) const {
        std::vector<std::size_t> rows;
        for (const std::string_view id : ids) {
            rows.push_back(rowNamed(id));
        }
        return rows;
    }

    void checkBoundTo(std::string_view id, const VSTGUI::CView& view) const {
        INFO("row " << id);
        const std::size_t row = rowNamed(id);
        CHECK(bindings_.isBound(row));
        CHECK(bindings_.viewOfRow(row) == &view);
    }
    void checkUnbound(std::string_view id) const {
        INFO("row " << id);
        const std::size_t row = rowNamed(id);
        CHECK_FALSE(bindings_.isBound(row));
        CHECK(bindings_.viewOfRow(row) == nullptr);
        CHECK(bindings_.liveRect(row).isEmpty());
    }
    /// A composite has a rectangle and no view of its own.
    void checkComposite(std::string_view id) const {
        INFO("row " << id);
        const std::size_t row = rowNamed(id);
        CHECK(bindings_.isBound(row));
        CHECK(bindings_.viewOfRow(row) == nullptr);
    }
    void checkRect(std::string_view id, const VSTGUI::CRect& expected) const {
        using Catch::Matchers::WithinAbs;
        INFO("row " << id);
        const VSTGUI::CRect rect = bindings_.liveRect(rowNamed(id));
        CHECK_THAT(rect.left, WithinAbs(expected.left, kRectTolerance));
        CHECK_THAT(rect.top, WithinAbs(expected.top, kRectTolerance));
        CHECK_THAT(rect.right, WithinAbs(expected.right, kRectTolerance));
        CHECK_THAT(rect.bottom, WithinAbs(expected.bottom, kRectTolerance));
    }

private:
    static constexpr double kRectTolerance = 0.01;  // design units

    std::vector<ElementRow> rows_;
    ElementModel model_;
    PresentationBindings bindings_;
};

// ==============================================================================
// Rectangle sources (SC-003, third bullet)
// ==============================================================================

TEST_CASE("Shared_PresentationRectSources", "[presentation][helper]") {
    constexpr std::int32_t kFirstTag = 10;
    constexpr std::int32_t kSecondTag = 11;
    constexpr std::int32_t kOtherTag = 12;
    constexpr std::int32_t kAbsentTag = 13;  // no view has it
    MadeUpEditor editor;

    SECTION("OwnView: the view's own rectangle, through all its containers") {
        VSTGUI::CViewContainer& outer = editor.addContainer({100, 50, 500, 450});
        VSTGUI::CViewContainer& inner = editor.addContainer({20, 30, 320, 330}, {}, &outer);
        MadeUpControl& knob = editor.addControl({10, 15, 60, 75}, {.tag = kFirstTag}, &inner);
        const BoundTable table(editor, {controlRow("surface.knob", {.controlTag = kFirstTag})});

        CHECK(table.unboundRows().empty());
        table.checkBoundTo("surface.knob", knob);
        table.checkRect("surface.knob", {130, 95, 180, 155});

        // The same bindings after a move of the view, then of each container.
        knob.setViewSize({40, 45, 100, 125});
        table.checkRect("surface.knob", {160, 125, 220, 205});
        inner.setViewSize({120, 130, 420, 430});
        table.checkRect("surface.knob", {260, 225, 320, 305});
        outer.setViewSize({0, 0, 400, 400});
        table.checkRect("surface.knob", {160, 175, 220, 255});
    }

    SECTION("StripSegment: a CSegmentButton with 5 segments") {
        VSTGUI::CSegmentButton& strip = editor.addStrip({100, 20, 600, 60}, 5, {.tag = kFirstTag});
        const ViewKey key{.controlTag = kFirstTag};
        const BoundTable table(editor, {segmentRow("page.one", 0, key), segmentRow("page.two", 1, key),
                                        segmentRow("page.three", 2, key), segmentRow("page.four", 3, key),
                                        segmentRow("page.five", 4, key)});

        CHECK(table.unboundRows().empty());
        table.checkBoundTo("page.one", strip);
        table.checkBoundTo("page.five", strip);
        table.checkRect("page.one", {100, 20, 200, 60});
        table.checkRect("page.two", {200, 20, 300, 60});
        table.checkRect("page.three", {300, 20, 400, 60});
        table.checkRect("page.four", {400, 20, 500, 60});
        table.checkRect("page.five", {500, 20, 600, 60});

        strip.setViewSize({200, 30, 450, 80});  // another place and another width
        table.checkRect("page.one", {200, 30, 250, 80});
        table.checkRect("page.four", {350, 30, 400, 80});
        table.checkRect("page.five", {400, 30, 450, 80});
    }

    SECTION("StripSegment: an IconSegmentButton with 3 segments, in a container") {
        VSTGUI::CViewContainer& side = editor.addContainer({700, 100, 1000, 400});
        Krate::TestSupport::ensureVstguiInitialized();
        auto* const strip = new Krate::Plugins::IconSegmentButton({10, 20, 110, 50}, nullptr, kNoTag);
        strip->setSegmentNames("Gear,Funnel,Other");
        editor.placeView(strip, {.tag = kFirstTag}, &side);
        const ViewKey key{.controlTag = kFirstTag};
        const BoundTable table(editor, {segmentRow("page.gear", 0, key), segmentRow("page.funnel", 1, key),
                                        segmentRow("page.other", 2, key)});

        CHECK(table.unboundRows().empty());
        table.checkBoundTo("page.gear", *strip);
        table.checkBoundTo("page.other", *strip);
        table.checkRect("page.gear", {710, 120, 743.3333, 150});
        table.checkRect("page.funnel", {743.3333, 120, 776.6667, 150});
        table.checkRect("page.other", {776.6667, 120, 810, 150});

        side.setViewSize({600, 300, 900, 600});
        table.checkRect("page.gear", {610, 320, 643.3333, 350});
        table.checkRect("page.other", {676.6667, 320, 710, 350});
    }

    SECTION("UnionOfChildren: every child is bound") {
        editor.addControl({100, 100, 150, 180}, {.tag = kFirstTag});
        VSTGUI::CViewContainer& box = editor.addContainer({50, 50, 550, 350});
        editor.addControl({300, 60, 380, 120}, {.tag = kSecondTag}, &box);
        editor.addControl({800, 600, 900, 650}, {.tag = kOtherTag});  // no child of the composite
        const BoundTable table(editor, {unionRow("group"),
                                        controlRow("group.first", {.controlTag = kFirstTag}, "group"),
                                        controlRow("group.second", {.controlTag = kSecondTag}, "group"),
                                        controlRow("other", {.controlTag = kOtherTag})});

        CHECK(table.unboundRows().empty());
        table.checkComposite("group");
        table.checkRect("group", {100, 100, 430, 180});

        box.setViewSize({0, 0, 500, 300});
        table.checkRect("group", {100, 60, 380, 180});
    }

    SECTION("UnionOfChildren: one bound child of two is enough") {
        MadeUpControl& first = editor.addControl({100, 100, 150, 180}, {.tag = kFirstTag});
        const BoundTable table(editor, {unionRow("group"),
                                        controlRow("group.first", {.controlTag = kFirstTag}, "group"),
                                        controlRow("group.second", {.controlTag = kAbsentTag}, "group")});

        CHECK(table.unboundRows() == table.rowsNamed({"group.second"}));
        table.checkComposite("group");
        table.checkBoundTo("group.first", first);
        table.checkUnbound("group.second");
        table.checkRect("group", {100, 100, 150, 180});
    }

    SECTION("UnionOfChildren: without a bound child it is not bound") {
        MadeUpControl& other = editor.addControl({800, 600, 900, 650}, {.tag = kOtherTag});
        const BoundTable table(editor,
                               {unionRow("group"), controlRow("group.first", {.controlTag = kAbsentTag}, "group"),
                                controlRow("group.second", {.controlTag = kAbsentTag}, "group"),
                                controlRow("other", {.controlTag = kOtherTag})});

        CHECK(table.unboundRows() == table.rowsNamed({"group", "group.first", "group.second"}));
        table.checkUnbound("group");
        table.checkBoundTo("other", other);
    }
}

// ==============================================================================
// View keys (SC-034, first half)
// ==============================================================================

TEST_CASE("Shared_PresentationViewKeys", "[presentation][helper]") {
    MadeUpEditor editor;

    SECTION("each key alone, among decoys") {
        VSTGUI::CTextButton& tagged = editor.addButton({0, 0, 40, 20}, {.tag = 101});
        VSTGUI::CTextButton& named = editor.addButton({50, 0, 90, 20}, {.customViewName = "morph.view"});
        VSTGUI::CTextLabel& labelled = editor.addLabel({100, 0, 140, 20}, "Title", {.label = "title.text"});
        VSTGUI::CViewContainer& box = editor.addContainer({0, 100, 200, 200}, {.label = "scope.box"});
        VSTGUI::CTextButton& inBox = editor.addButton({10, 10, 50, 30}, {}, &box);
        MadeUpControl& ofClass = editor.addControl({150, 0, 190, 20});

        // Decoys: a longer or shorter word, the right word in the wrong attribute, the wrong place.
        editor.addButton({0, 30, 40, 50});
        editor.addButton({50, 30, 90, 50}, {.tag = 1010});
        editor.addButton({100, 30, 140, 50}, {.tag = 10, .customViewName = "morph.view.large"});
        editor.addButton({150, 30, 190, 50}, {.customViewName = "title.text", .label = "morph.view"});
        VSTGUI::CViewContainer& otherBox =
            editor.addContainer({300, 100, 500, 200}, {.customViewName = "scope.box", .label = "scope.box.large"});
        editor.addButton({10, 10, 50, 30}, {}, &otherBox);

        const BoundTable table(editor, {controlRow("by.tag", {.controlTag = 101}),
                                        controlRow("by.name", {.customViewName = "morph.view"}),
                                        controlRow("by.label", {.label = "title.text"}),
                                        controlRow("by.place", {.inside = {.label = "scope.box"}}),
                                        controlRow("by.label_of_container", {.label = "scope.box"}),
                                        controlRow("by.view_class", {.viewClass = isMadeUpControl})});

        CHECK(table.unboundRows().empty());
        table.checkBoundTo("by.tag", tagged);
        table.checkBoundTo("by.name", named);
        table.checkBoundTo("by.label", labelled);
        table.checkBoundTo("by.place", inBox);  // below the box, so not the box
        table.checkBoundTo("by.label_of_container", box);
        table.checkBoundTo("by.view_class", ofClass);
    }

    SECTION("two combinations: every part must hold") {
        MadeUpControl& tagAndClass = editor.addControl({0, 0, 40, 20}, {.tag = 201});
        editor.addButton({50, 0, 90, 20}, {.tag = 201});    // the tag only
        editor.addControl({100, 0, 140, 20}, {.tag = 202});  // the class only

        VSTGUI::CViewContainer& left = editor.addContainer({0, 100, 200, 200}, {.label = "left"});
        VSTGUI::CViewContainer& right = editor.addContainer({300, 100, 500, 200}, {.label = "right"});
        editor.addButton({10, 10, 50, 30}, {.customViewName = "display"}, &left);  // the name only
        VSTGUI::CTextButton& nameAndPlace = editor.addButton({10, 10, 50, 30}, {.customViewName = "display"}, &right);
        editor.addButton({60, 10, 100, 30}, {.customViewName = "meter"}, &right);  // the place only

        const BoundTable table(
            editor, {controlRow("by.tag_and_class", {.controlTag = 201, .viewClass = isMadeUpControl}),
                     controlRow("by.name_and_place", {.customViewName = "display", .inside = {.label = "right"}})});

        CHECK(table.unboundRows().empty());
        table.checkBoundTo("by.tag_and_class", tagAndClass);
        table.checkBoundTo("by.name_and_place", nameAndPlace);
    }

    SECTION("the enclosing place by label: the nearest labelled ancestor counts") {
        constexpr std::int32_t kTag = 210;
        editor.addButton({0, 0, 40, 20}, {.tag = kTag});  // in no labelled container
        VSTGUI::CViewContainer& outer = editor.addContainer({0, 100, 400, 400}, {.label = "outer"});
        VSTGUI::CViewContainer& plain = editor.addContainer({0, 0, 100, 100}, {}, &outer);
        VSTGUI::CTextButton& inOuter = editor.addButton({10, 10, 50, 30}, {.tag = kTag}, &plain);
        VSTGUI::CViewContainer& inner = editor.addContainer({200, 0, 300, 100}, {.label = "inner"}, &outer);
        VSTGUI::CTextButton& inInner = editor.addButton({10, 10, 50, 30}, {.tag = kTag}, &inner);

        const BoundTable table(
            editor, {controlRow("knob.outer", {.controlTag = kTag, .inside = {.label = "outer"}}),
                     controlRow("knob.inner", {.controlTag = kTag, .inside = {.label = "inner"}})});

        CHECK(table.unboundRows().empty());
        table.checkBoundTo("knob.outer", inOuter);
        table.checkBoundTo("knob.inner", inInner);
    }

    SECTION("the enclosing place by container, by its child number and outside it") {
        constexpr std::int32_t kPageTag = 220;    // on the surface and on every page
        constexpr std::int32_t kDrawerTag = 221;  // on the surface and once in the drawer
        VSTGUI::CTextButton& pageTagOutside = editor.addButton({0, 0, 40, 20}, {.tag = kPageTag});
        VSTGUI::CTextButton& drawerTagOutside = editor.addButton({50, 0, 90, 20}, {.tag = kDrawerTag});

        // Only child containers are pages, so the two controls between them do not count.
        auto* const drawer = new MadeUpDrawer({0, 300, 1000, 700});
        editor.placeView(drawer);
        editor.addControl({0, 0, 1000, 20}, {}, drawer);
        VSTGUI::CViewContainer& firstPage = editor.addContainer({0, 20, 1000, 400}, {}, drawer);
        VSTGUI::CTextButton& drawerTagInside = editor.addButton({900, 0, 940, 20}, {.tag = kDrawerTag}, drawer);
        VSTGUI::CViewContainer& secondPage = editor.addContainer({0, 20, 1000, 400}, {}, drawer);
        VSTGUI::CViewContainer& thirdPage = editor.addContainer({0, 20, 1000, 400}, {}, drawer);
        VSTGUI::CTextButton& onFirst = editor.addButton({10, 10, 50, 30}, {.tag = kPageTag}, &firstPage);
        VSTGUI::CViewContainer& nested = editor.addContainer({100, 100, 300, 300}, {}, &secondPage);
        VSTGUI::CTextButton& onSecond = editor.addButton({10, 10, 50, 30}, {.tag = kPageTag}, &nested);
        VSTGUI::CTextButton& onThird = editor.addButton({10, 10, 50, 30}, {.tag = kPageTag}, &thirdPage);

        const auto onPage = [](int page) {
            return ViewKey{.controlTag = kPageTag, .inside = {.container = isMadeUpDrawer, .childOfContainer = page}};
        };
        const BoundTable table(
            editor,
            {controlRow("drawer.switch", {.controlTag = kDrawerTag, .inside = {.container = isMadeUpDrawer}}),
             controlRow("surface.switch",
                        {.controlTag = kDrawerTag, .inside = {.container = isMadeUpDrawer, .outsideContainer = true}}),
             controlRow("page.first", onPage(0)), controlRow("page.second", onPage(1)),
             controlRow("page.third", onPage(2)), controlRow("page.fourth", onPage(3)),
             controlRow("page.outside",
                        {.controlTag = kPageTag, .inside = {.container = isMadeUpDrawer, .outsideContainer = true}}),
             controlRow("page.any", {.controlTag = kPageTag, .inside = {.container = isMadeUpDrawer}})});

        table.checkBoundTo("drawer.switch", drawerTagInside);
        table.checkBoundTo("surface.switch", drawerTagOutside);
        table.checkBoundTo("page.first", onFirst);
        table.checkBoundTo("page.second", onSecond);
        table.checkBoundTo("page.third", onThird);
        table.checkBoundTo("page.outside", pageTagOutside);
        table.checkUnbound("page.fourth");  // there is no fourth page
        table.checkUnbound("page.any");     // one on each page
        CHECK(table.unboundRows() == table.rowsNamed({"page.fourth", "page.any"}));
    }

    SECTION("a key that fits none or two, and an empty key, leave the row unbound") {
        VSTGUI::CTextButton& single = editor.addButton({0, 0, 40, 20}, {.tag = 301});
        editor.addButton({50, 0, 90, 20}, {.tag = 302});
        editor.addButton({100, 0, 140, 20}, {.tag = 302});
        editor.addControl({150, 0, 190, 20}, {.tag = 303});

        const BoundTable table(
            editor, {controlRow("fits.none", {.controlTag = 999}), controlRow("fits.one", {.controlTag = 301}),
                     controlRow("fits.two", {.controlTag = 302}), controlRow("key.empty", {}),
                     controlRow("fits.in_parts", {.controlTag = 301, .viewClass = isMadeUpControl})});

        CHECK(table.unboundRows() == table.rowsNamed({"fits.none", "fits.two", "key.empty", "fits.in_parts"}));
        table.checkBoundTo("fits.one", single);
        table.checkUnbound("fits.none");
        table.checkUnbound("fits.two");
        table.checkUnbound("key.empty");
        table.checkUnbound("fits.in_parts");

        // An action on such a row. No service runs here, so the case names the UI thread itself.
        PresentationUiThreadCheck::setUiThread(std::this_thread::get_id());
        const PresentationTestSeams seams;
        MadeUpAdapter adapter;
        PresentationEditor served(table.model(), editor.frame(), madeUpLook(), adapter, seams);
        CHECK(served.unboundRows() == table.unboundRows());
        PresentationProvider provider(table.model(), std::this_thread::get_id(), 1, seams);
        provider.onEditorOpened(served);

        const auto recordOfHighlight = [&provider](std::string_view id) {
            const ActionResponse response =
                provider.performPresentationAction({.elementId = std::string(id), .action = ActionType::Highlight});
            CHECK_FALSE(response.error.has_value());  // only the UI thread knows the views
            PresentationTestAccess::tickProvider(provider);
            const OperationStatusResponse status = provider.getOperationStatus(response.operationId);
            REQUIRE(status.result.has_value());
            return *status.result;
        };
        for (const std::string_view id : {"fits.none", "fits.two", "key.empty", "fits.in_parts"}) {
            INFO("highlight of " << id);
            const OperationRecord record = recordOfHighlight(id);
            CHECK(toWireName(record.status) == "failed");
            REQUIRE(record.error.has_value());
            const PresentationError error = record.error.value_or(PresentationError{});
            CHECK(toWireName(error.code) == "action_execution_failed");
            CHECK(error.reason.value_or("") == "view_not_bound");
        }
        CHECK(toWireName(recordOfHighlight("fits.one").status) == "completed");  // so the rows were the cause
        provider.shutdownProvider();
    }

    SECTION("an empty key does not fit even the only view") {
        VSTGUI::CTextButton& only = editor.addButton({0, 0, 40, 20}, {.tag = 310});
        const BoundTable table(editor, {controlRow("key.empty", {}), controlRow("key.tag", {.controlTag = 310})});

        CHECK(table.unboundRows() == table.rowsNamed({"key.empty"}));
        table.checkUnbound("key.empty");
        table.checkBoundTo("key.tag", only);
    }

    SECTION("views below skipBelow are never bound") {
        constexpr std::int32_t kBothTag = 401;
        constexpr std::int32_t kBrowserTag = 402;
        VSTGUI::CTextButton& outside = editor.addButton({0, 0, 40, 20}, {.tag = kBothTag});
        VSTGUI::CViewContainer& browser = editor.addContainer({100, 100, 900, 600});
        editor.addButton({10, 10, 50, 30}, {.tag = kBothTag}, &browser);
        VSTGUI::CViewContainer& list = editor.addContainer({100, 100, 700, 400}, {}, &browser);
        VSTGUI::CTextButton& deepInside = editor.addButton({10, 10, 50, 30}, {.tag = kBrowserTag}, &list);
        const std::vector<ElementRow> rows{controlRow("knob.both", {.controlTag = kBothTag}),
                                           controlRow("knob.browser", {.controlTag = kBrowserTag})};

        const BoundTable skipping(editor, rows, &browser);
        CHECK(skipping.unboundRows() == skipping.rowsNamed({"knob.browser"}));
        skipping.checkBoundTo("knob.both", outside);
        skipping.checkUnbound("knob.browser");

        // Without it the same views count.
        const BoundTable whole(editor, rows);
        CHECK(whole.unboundRows() == whole.rowsNamed({"knob.both"}));
        whole.checkUnbound("knob.both");
        whole.checkBoundTo("knob.browser", deepInside);
    }
}

}} // namespace KRATE_UNITY_ID
