#pragma once

// ==============================================================================
// Profundum - the plugin's half of the served editor (Krate Demo Phase 17)
// ==============================================================================
// Spec: specs/krate-demo-phase17/spec.md (FR-005, FR-012)
// Plan: specs/krate-demo-phase17/plan.md (sections 3.6, 3.11)
//
// Profundum has two tab groups and no panel: the pages (group "") and the tabs of the Advanced page (group
// `page.advanced`). UI thread only.
//
// Compiled only when KRATE_PRESENTATION_API is ON (Windows presentation builds, never a product build).
// ==============================================================================

#if KRATE_PRESENTATION_API

#include "presentation/helper/presentation_editor_adapter.h"  // plugins/shared/src

#include <string_view>

namespace VSTGUI {
class CFrame;          // NOLINT(cppcoreguidelines-virtual-class-destructor): VSTGUI's class, protected virtual dtor
class CSegmentButton;  // NOLINT(cppcoreguidelines-virtual-class-destructor): VSTGUI's class, protected virtual dtor
class CView;           // NOLINT(cppcoreguidelines-virtual-class-destructor): VSTGUI's class, protected virtual dtor
}  // namespace VSTGUI

namespace Krate::Plugins {
class PresetBrowserView;  // plugins/shared/src/ui/preset_browser_view.h
}

namespace Profundum {
class Controller;
}

namespace Profundum::UI {

class PresentationAdapter final : public Krate::Plugins::Presentation::EditorAdapter {
public:
    /// `frame` is the served editor's own, with its views and its preset browser; it and `controller` must outlive this
    /// object.
    PresentationAdapter(Controller& controller, VSTGUI::CFrame& frame);

    [[nodiscard]] int selectedSegment(std::string_view group) const override;
    void selectSegment(std::string_view group, int segment) override;  // the other group stays as it is

    [[nodiscard]] VSTGUI::CView* presetBrowserView() const override;
    [[nodiscard]] bool presetBrowserIsOpen() const override;
    void openPresetBrowser() override;
    void closePresetBrowser() override;

private:
    Controller* controller_;
    // This frame's own; nullptr = the editor has none.
    VSTGUI::CSegmentButton* pageStrip_ = nullptr;
    VSTGUI::CSegmentButton* tabStrip_ = nullptr;
    Krate::Plugins::PresetBrowserView* browser_ = nullptr;  // in the frame from didOpen on, open or hidden
};

}  // namespace Profundum::UI

#endif  // KRATE_PRESENTATION_API
