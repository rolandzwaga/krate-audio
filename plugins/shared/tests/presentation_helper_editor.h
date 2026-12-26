#pragma once

// ==============================================================================
// Shared presentation tests - a made-up editor for the cases of the helper (Krate Demo Phase 17, T031)
// ==============================================================================
// Spec: specs/krate-demo-phase17/spec.md (FR-009, FR-057, FR-058; SC-003, SC-034, SC-035)
// Plan: specs/krate-demo-phase17/plan.md (section 7.2)
//
// The helper takes a CFrame, so a made-up editor is a frame with views and needs no plugin and no window. As in a
// product's headless editor, its views are not attached. Each case declares its own element table.
//
// Order in a case: clock and seams, MadeUpEditor, MadeUpAdapter, then the PresentationEditor under test, which so goes
// first. UI thread only.
// ==============================================================================

#include "presentation/helper/presentation_bindings.h"
#include "presentation/helper/presentation_editor.h"
#include "presentation/helper/presentation_editor_adapter.h"
#include "presentation/helper/presentation_element_table.h"
#include "presentation/helper/presentation_menus.h"
#include "presentation/helper/presentation_provider.h"

#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/cbuttons.h"
#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/controls/coptionmenu.h"
#include "vstgui/lib/controls/csegmentbutton.h"
#include "vstgui/lib/controls/ctextlabel.h"
#include "vstgui/lib/crect.h"
#include "vstgui/lib/cview.h"
#include "vstgui/lib/cviewcontainer.h"

#include <chrono>
#include <cstdint>
#include <functional>
#include <map>
#include <span>
#include <string>
#include <string_view>

namespace Krate::Plugins::Presentation {

/// shared_tests' own friend of the helper's classes.
struct PresentationTestAccess {
    /// One timer tick of a provider that no service drives.
    static void tickProvider(PresentationProvider& provider);
    /// PresentationEditor::rebindRows; `rows` must outlive the editor.
    static void rebindRows(PresentationEditor& editor, std::span<const ElementRow> rows);
    /// PresentationEditor::bindings_: live rectangles and shown parts.
    [[nodiscard]] static const PresentationBindings& bindingsOf(const PresentationEditor& editor);
};

}  // namespace Krate::Plugins::Presentation

namespace SharedPresentationTest {

/// What a ViewKey can ask about a view. A default member leaves the view without it.
struct ViewMarks {
    std::int32_t tag = Krate::Plugins::Presentation::kNoTag;  // controls only
    std::string customViewName;                               // as custom-view-name in an editor.uidesc
    std::string label;                                        // as uidesc-label in an editor.uidesc
};

/// A control of no VSTGUI class, for a key's class test. It draws nothing.
class MadeUpControl final : public VSTGUI::CControl {
public:
    explicit MadeUpControl(const VSTGUI::CRect& rect);
    void draw(VSTGUI::CDrawContext* context) override;
    CLASS_METHODS(MadeUpControl, CControl)
};

/// A frame of 1000 x 700 without a window. In every function below, `inside` is the container that gets the view,
/// nullptr = the frame, and `rect` is in the coordinates of that container. The frame owns all views.
class MadeUpEditor {
public:
    MadeUpEditor();

    [[nodiscard]] VSTGUI::CFrame& frame() const noexcept;

    VSTGUI::CTextButton& addButton(const VSTGUI::CRect& rect, const ViewMarks& marks = {},
                                   VSTGUI::CViewContainer* inside = nullptr);
    /// `segments` must be 2 or more: VSTGUI divides by one less.
    VSTGUI::CSegmentButton& addStrip(const VSTGUI::CRect& rect, int segments, const ViewMarks& marks = {},
                                     VSTGUI::CViewContainer* inside = nullptr);
    VSTGUI::COptionMenu& addOptionMenu(const VSTGUI::CRect& rect, int entries, const ViewMarks& marks = {},
                                       VSTGUI::CViewContainer* inside = nullptr);
    VSTGUI::CTextLabel& addLabel(const VSTGUI::CRect& rect, const std::string& text, const ViewMarks& marks = {},
                                 VSTGUI::CViewContainer* inside = nullptr);
    VSTGUI::CViewContainer& addContainer(const VSTGUI::CRect& rect, const ViewMarks& marks = {},
                                         VSTGUI::CViewContainer* inside = nullptr);
    MadeUpControl& addControl(const VSTGUI::CRect& rect, const ViewMarks& marks = {},
                              VSTGUI::CViewContainer* inside = nullptr);
    /// Any other view, for example an IconSegmentButton; the case calls ensureVstguiInitialized() before it makes one.
    /// Takes over the reference that `view` was created with.
    void placeView(VSTGUI::CView* view, const ViewMarks& marks = {}, VSTGUI::CViewContainer* inside = nullptr);

private:
    VSTGUI::SharedPointer<VSTGUI::CFrame> frame_;
};

/// The plugin's half for a MadeUpEditor. A question about a group or a panel that the case did not add fails the case.
/// The views must outlive this object.
class MadeUpAdapter final : public Krate::Plugins::Presentation::EditorAdapter {
public:
    /// `group` = the identifier of the tabs' parent, "" = top level. The strip holds the selection.
    void addTabGroup(std::string group, VSTGUI::CSegmentButton& strip);
    /// `view` must be a child of the frame; it goes to one of the two positions at once. They must differ.
    void addPanel(std::string panel, VSTGUI::CViewContainer& view, const VSTGUI::CRect& collapsed,
                  const VSTGUI::CRect& expanded, bool startsExpanded = false);
    /// While true, movePanel() leaves this panel where it is.
    void setPanelStays(std::string_view panel, bool stays);

    // EditorAdapter:
    [[nodiscard]] int selectedSegment(std::string_view group) const override;
    void selectSegment(std::string_view group, int segment) override;
    [[nodiscard]] bool panelIsExpanded(std::string_view panel) const override;  // from the live view
    void movePanel(std::string_view panel, bool expanded) override;
    [[nodiscard]] VSTGUI::CRect panelArea(std::string_view panel, bool expanded) const override;

private:
    struct Panel {
        VSTGUI::CViewContainer* view;
        VSTGUI::CRect collapsed;
        VSTGUI::CRect expanded;
        bool stays;
    };

    [[nodiscard]] VSTGUI::CSegmentButton* stripOf(std::string_view group) const;  // nullptr after a failed check
    [[nodiscard]] const Panel* panelNamed(std::string_view panel) const;          // the same

    std::map<std::string, VSTGUI::CSegmentButton*, std::less<>> strips_;
    std::map<std::string, Panel, std::less<>> panels_;
};

/// A clock that moves only when the case says so. It must outlive every object that uses source().
class FakeClock {
public:
    FakeClock() = default;
    ~FakeClock() = default;
    FakeClock(const FakeClock&) = delete;  // source() keeps the address
    FakeClock& operator=(const FakeClock&) = delete;
    FakeClock(FakeClock&&) = delete;
    FakeClock& operator=(FakeClock&&) = delete;

    void advance(std::chrono::milliseconds time);
    /// For PresentationTestSeams::clock.
    [[nodiscard]] std::function<std::chrono::steady_clock::time_point()> source() const;

private:
    std::chrono::steady_clock::time_point now_{std::chrono::hours{1}};
};

/// A look for a PresentationEditor: VSTGUI's menu theme, and a tooltip with a font of its own.
[[nodiscard]] Krate::Plugins::Presentation::EditorLook madeUpLook();

}  // namespace SharedPresentationTest
