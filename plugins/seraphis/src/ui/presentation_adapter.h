#pragma once

// ==============================================================================
// Seraphis - the plugin's half of the served editor (Krate Demo Phase 17)
// ==============================================================================
// Spec: specs/krate-demo-phase17/spec.md (FR-005, FR-012)
// Plan: specs/krate-demo-phase17/plan.md (sections 3.6, 3.11)
//
// Seraphis has one tab group and one panel, and both are named `drawer`: the pages are the tabs of the drawer. So no
// function below has to ask which group or panel is meant. UI thread only.
//
// Compiled only when KRATE_PRESENTATION_API is ON (Windows presentation builds, never a product build).
// ==============================================================================

#if KRATE_PRESENTATION_API

#include "presentation/helper/presentation_editor_adapter.h"  // plugins/shared/src

#include "vstgui/lib/crect.h"

#include <string_view>

namespace VSTGUI {
class CControl;  // NOLINT(cppcoreguidelines-virtual-class-destructor): VSTGUI's class, protected virtual dtor by design
class CFrame;    // NOLINT(cppcoreguidelines-virtual-class-destructor): VSTGUI's class, protected virtual dtor by design
class CView;     // NOLINT(cppcoreguidelines-virtual-class-destructor): VSTGUI's class, protected virtual dtor by design
}  // namespace VSTGUI

namespace Krate::Plugins {
class PresetBrowserView;  // plugins/shared/src/ui/preset_browser_view.h
}

namespace Seraphis {
class Controller;
}

namespace Seraphis::UI {

class DrawerContainer;  // ui/drawer_container.h

class PresentationAdapter final : public Krate::Plugins::Presentation::EditorAdapter {
public:
    /// `frame` is the served editor's own, with its views; it and `controller` must outlive this object.
    PresentationAdapter(Controller& controller, VSTGUI::CFrame& frame);

    [[nodiscard]] int selectedSegment(std::string_view group) const override;
    void selectSegment(std::string_view group, int segment) override;  // never opens the drawer

    [[nodiscard]] bool panelIsExpanded(std::string_view panel) const override;
    void movePanel(std::string_view panel, bool expanded) override;  // also sets the drawer's handle
    [[nodiscard]] VSTGUI::CRect panelArea(std::string_view panel, bool expanded) const override;

    [[nodiscard]] VSTGUI::CView* presetBrowserView() const override;
    [[nodiscard]] bool presetBrowserIsOpen() const override;
    void openPresetBrowser() override;
    void closePresetBrowser() override;  // hides it; no code of this class removes a browser from a frame
    [[nodiscard]] bool reopenHiddenPresetBrowser() override;

private:
    /// This frame's, open or hidden; nullptr = none. Never the one the controller holds: that can be another editor's.
    [[nodiscard]] Krate::Plugins::PresetBrowserView* findBrowser() const;

    Controller* controller_;
    VSTGUI::CFrame* frame_;
    // This frame's own, never Controller::drawer(). nullptr = the editor has none.
    DrawerContainer* drawer_ = nullptr;
    VSTGUI::CControl* handle_ = nullptr;
    VSTGUI::CControl* tabStrip_ = nullptr;
};

}  // namespace Seraphis::UI

#endif  // KRATE_PRESENTATION_API
