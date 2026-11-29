#pragma once

// ==============================================================================
// Zoom controls - "ZoomSegments" and "ZoomMenu" (specs/ui-zoom/plan.md section 3.4)
// ==============================================================================
// The two views a plugin places in its editor.uidesc to choose the editor zoom:
//
//   <view custom-view-name="ZoomSegments" class="CSegmentButton" origin=".." size="190, 20" .../>   roomy headers
//   <view custom-view-name="ZoomMenu"     class="COptionMenu"    origin=".." size="54, 18"  .../>   dense headers
//
// createCustomView returns them through createZoomControlView. VSTGUI then applies the attributes of the `class`
// named in the uidesc (uidescription.cpp:682-688), so each plugin styles them with its own colours and fonts. Do not
// give them `segment-names`, `control-tag` or a `session-tag`: the entries come from kEditorZoomSteps, and the control
// is bound to no parameter, so it can never reach performEdit.
//
// A pick calls KrateVST3Editor::setZoomStep, which refreshes every zoom control. In an editor that is not a
// KrateVST3Editor, or whose zoom is not enabled, the control shows 100 % and ignores picks. A control keeps a
// non-owning pointer to its editor: the editor destroys its views when it closes, before it is released.
// ==============================================================================

#include "ui/editor_zoom.h"
#include "ui/krate_vst3_editor.h"

#include "vstgui/lib/controls/coptionmenu.h"
#include "vstgui/lib/controls/csegmentbutton.h"
#include "vstgui/uidescription/uiattributes.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>

namespace Krate::Plugins {

namespace ZoomControlDetail {

/// "100%", "125%", ... for step `index`.
[[nodiscard]] inline std::string stepLabel(std::size_t index) {
    return std::to_string(static_cast<int>(kEditorZoomSteps[index] * 100.0 + 0.5)) + "%";
}

/// The editor a zoom control drives, or nullptr when there is none to drive.
[[nodiscard]] inline KrateVST3Editor* activeEditor(KrateVST3Editor* editor) {
    return editor != nullptr && editor->zoomEnabled() ? editor : nullptr;
}

// A control registers for its whole life, not from attached() to removed(): a headless editor (the tests) never
// attaches its views, and VST3Editor::close destroys every view (frame->removeAll) while the editor is still alive.
inline void registerWith(KrateVST3Editor* editor, IEditorZoomControl* control) {
    if (auto* active = activeEditor(editor))
        active->registerZoomControl(control);
}

inline void unregisterFrom(KrateVST3Editor* editor, IEditorZoomControl* control) {
    if (editor != nullptr)
        editor->unregisterZoomControl(control);
}

}  // namespace ZoomControlDetail

/// Segment button with one cell per step.
class ZoomSegmentButton : public VSTGUI::CSegmentButton, public IEditorZoomControl {
public:
    ZoomSegmentButton(const VSTGUI::CRect& size, KrateVST3Editor* editor)
        : CSegmentButton(size, nullptr, -1), editor_(editor) {
        setSelectionMode(SelectionMode::kSingle);
        for (std::size_t i = 0; i < kEditorZoomSteps.size(); ++i) {
            Segment segment;
            segment.name = ZoomControlDetail::stepLabel(i).c_str();
            addSegment(std::move(segment));
        }
        ZoomControlDetail::registerWith(editor_, this);
        showStep();
    }

    ~ZoomSegmentButton() override { ZoomControlDetail::unregisterFrom(editor_, this); }

    ZoomSegmentButton(const ZoomSegmentButton&) = delete;
    ZoomSegmentButton& operator=(const ZoomSegmentButton&) = delete;
    ZoomSegmentButton(ZoomSegmentButton&&) = delete;
    ZoomSegmentButton& operator=(ZoomSegmentButton&&) = delete;

    /// A user pick (a click, a key, or setSelectedSegment, which all edit) changes the zoom.
    void valueChanged() override {
        CSegmentButton::valueChanged();
        if (!isEditing())
            return;
        if (auto* editor = ZoomControlDetail::activeEditor(editor_))
            editor->setZoomStep(static_cast<int>(getSelectedSegment()));
        else
            refreshZoomDisplay();
    }

    void refreshZoomDisplay() override { showStep(); }

private:
    /// Shows the editor's step without editing, so it never calls back into the editor.
    void showStep() {
        const auto* editor = ZoomControlDetail::activeEditor(editor_);
        const int step = editor != nullptr ? editor->zoomStep() : 0;
        setValueNormalized(static_cast<float>(step) / static_cast<float>(kEditorZoomSteps.size() - 1));
        CSegmentButton::valueChanged();  // updates the selected cell; the control has no listener
        invalid();
    }

    KrateVST3Editor* editor_ = nullptr;  // non-owning; the editor outlives its views
};

/// Compact dropdown that shows the current step and opens the five steps.
class ZoomOptionMenu : public VSTGUI::COptionMenu, public IEditorZoomControl {
public:
    ZoomOptionMenu(const VSTGUI::CRect& size, KrateVST3Editor* editor)
        : COptionMenu(size, nullptr, -1, nullptr, nullptr, kCheckStyle), editor_(editor) {
        for (std::size_t i = 0; i < kEditorZoomSteps.size(); ++i)
            addEntry(ZoomControlDetail::stepLabel(i).c_str());
        ZoomControlDetail::registerWith(editor_, this);
        showStep();
    }

    ~ZoomOptionMenu() override { ZoomControlDetail::unregisterFrom(editor_, this); }

    ZoomOptionMenu(const ZoomOptionMenu&) = delete;
    ZoomOptionMenu& operator=(const ZoomOptionMenu&) = delete;
    ZoomOptionMenu(ZoomOptionMenu&&) = delete;
    ZoomOptionMenu& operator=(ZoomOptionMenu&&) = delete;

    /// A pick in the popup (coptionmenu.cpp:563-573 edits around it) changes the zoom.
    void valueChanged() override {
        COptionMenu::valueChanged();
        if (!isEditing())
            return;
        if (auto* editor = ZoomControlDetail::activeEditor(editor_))
            editor->setZoomStep(getCurrentIndex());
        else
            refreshZoomDisplay();
    }

    void refreshZoomDisplay() override { showStep(); }

private:
    void showStep() {
        const auto* editor = ZoomControlDetail::activeEditor(editor_);
        setValue(static_cast<float>(editor != nullptr ? editor->zoomStep() : 0));
        invalid();
    }

    KrateVST3Editor* editor_ = nullptr;  // non-owning; the editor outlives its views
};

/// The zoom control for "ZoomSegments" or "ZoomMenu"; nullptr for any other name. Call it from createCustomView next
/// to createSharedEditorView. `editor` is the editor createCustomView receives.
[[nodiscard]] inline VSTGUI::CView* createZoomControlView(VSTGUI::UTF8StringPtr name,
                                                         const VSTGUI::UIAttributes& attributes,
                                                         VSTGUI::VST3Editor* editor) {
    if (name == nullptr)
        return nullptr;
    const std::string_view viewName(name);
    if (viewName != "ZoomSegments" && viewName != "ZoomMenu")
        return nullptr;

    VSTGUI::CPoint origin(0, 0);
    VSTGUI::CPoint size(viewName == "ZoomSegments" ? 190 : 54, viewName == "ZoomSegments" ? 20 : 18);
    attributes.getPointAttribute("origin", origin);
    attributes.getPointAttribute("size", size);
    const VSTGUI::CRect rect(origin.x, origin.y, origin.x + size.x, origin.y + size.y);

    auto* krateEditor = dynamic_cast<KrateVST3Editor*>(editor);
    if (viewName == "ZoomSegments")
        return new ZoomSegmentButton(rect, krateEditor);
    return new ZoomOptionMenu(rect, krateEditor);
}

}  // namespace Krate::Plugins
