#pragma once

// ==============================================================================
// Presentation helper - the plugin's half of the served editor (Krate Demo Phase 17)
// ==============================================================================
// Spec: specs/krate-demo-phase17/spec.md (FR-003, FR-008, FR-012, FR-058)
// Plan: specs/krate-demo-phase17/plan.md (section 3.6)
//
// What the helper cannot know: how this plugin's editor changes its tabs, moves its panels and opens its preset
// browser. There is no parameter function and no access to a component handler. A tab strip or a panel is named by its
// element identifier.
//
// Thread: UI thread only.
// ==============================================================================

#include "vstgui/lib/crect.h"

#include <string_view>

namespace VSTGUI {
class CView;  // NOLINT(cppcoreguidelines-virtual-class-destructor): VSTGUI's class, protected virtual dtor by design
}

namespace Krate::Plugins::Presentation {

/// One per served editor; it must touch only that editor's own frame. UI thread.
class EditorAdapter {
public:
    virtual ~EditorAdapter() = default;

    /// The segment that shows, read from the live views. `group` = the identifier of the tabs' parent, "" = top level.
    [[nodiscard]] virtual int selectedSegment(std::string_view group) const = 0;
    virtual void selectSegment(std::string_view group, int segment) = 0;  // also marks the strip

    // Panels. A plugin without one leaves these.
    [[nodiscard]] virtual bool panelIsExpanded(std::string_view /*panel*/) const { return false; }
    virtual void movePanel(std::string_view /*panel*/, bool /*expanded*/) {}
    /// Design coordinates of the part of the frame the panel covers at that position; empty = nothing.
    [[nodiscard]] virtual VSTGUI::CRect panelArea(std::string_view /*panel*/, bool /*expanded*/) const { return {}; }

    // The preset browser. A plugin without one leaves these.
    [[nodiscard]] virtual VSTGUI::CView* presetBrowserView() const { return nullptr; }  // this frame's, open or hidden
    [[nodiscard]] virtual bool presetBrowserIsOpen() const { return false; }
    virtual void openPresetBrowser() {}
    virtual void closePresetBrowser() {}
    [[nodiscard]] virtual bool reopenHiddenPresetBrowser() { return false; }  // false = there was none to show again
};

}  // namespace Krate::Plugins::Presentation
