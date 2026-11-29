#pragma once

// ==============================================================================
// Editor zoom - steps, design rectangles, the per-plugin store (specs/ui-zoom/plan.md section 3.2)
// ==============================================================================
// Every Krate editor offers the same five zoom steps (R1). The chosen step is remembered per plugin, per computer
// (R2), in Platform::getAppSettingsDirectory(pluginName) / "ui_state.json" as {"zoom_percent": 150}, beside the
// update checker's update_state.json. It is never a parameter and never part of the project or preset state.
//
// A zoomed frame carries a scale transform: frame->getViewSize() is in zoomed pixels while every child view uses the
// unzoomed design coordinates. Code that sizes a child from the frame (an overlay, a popup bound) uses
// frameDesignRect(), never frame->getViewSize(); code that asks the host for a size (requestResize) passes the design
// size through frameWindowSize().
//
// UI thread only. Nothing here is reachable from the audio thread.
// ==============================================================================

#include "vstgui/lib/cframe.h"
#include "vstgui/lib/cgraphicstransform.h"
#include "vstgui/lib/crect.h"

#include <array>
#include <cstddef>
#include <string>

namespace Krate::Plugins {

inline constexpr std::array<double, 5> kEditorZoomSteps{1.0, 1.25, 1.5, 1.75, 2.0};
inline constexpr int kEditorZoomStepCount = static_cast<int>(kEditorZoomSteps.size());

/// Index of the step nearest to `factor` (the lower one on an exact tie).
[[nodiscard]] inline int nearestEditorZoomStep(double factor) noexcept {
    int best = 0;
    double bestDistance = factor > kEditorZoomSteps[0] ? factor - kEditorZoomSteps[0] : kEditorZoomSteps[0] - factor;
    for (int i = 1; i < kEditorZoomStepCount; ++i) {
        const double step = kEditorZoomSteps[static_cast<std::size_t>(i)];
        const double distance = factor > step ? factor - step : step - factor;
        if (distance < bestDistance) {
            best = i;
            bestDistance = distance;
        }
    }
    return best;
}

/// `viewSize` with the scale of `transform` undone: the rectangle a child view must use to cover the editor.
[[nodiscard]] inline VSTGUI::CRect designRectOf(const VSTGUI::CRect& viewSize,
                                               const VSTGUI::CGraphicsTransform& transform) {
    VSTGUI::CRect design = viewSize;
    transform.inverse().transform(design);
    return design;
}

/// The frame's area in design coordinates. Divides by the frame's transform, not CFrame::getZoom(): a zoom applied
/// when the editor opens sets the transform without updating getZoom() (vst3editor.cpp:2079-2081).
[[nodiscard]] inline VSTGUI::CRect frameDesignRect(const VSTGUI::CFrame& frame) {
    return designRectOf(frame.getViewSize(), frame.getTransform());
}

/// `designSize` with the scale of `transform` applied: the window size for an editor area of that design size.
[[nodiscard]] inline VSTGUI::CPoint windowSizeOf(const VSTGUI::CPoint& designSize,
                                                const VSTGUI::CGraphicsTransform& transform) {
    VSTGUI::CRect window(0, 0, designSize.x, designSize.y);
    transform.transform(window);
    return {window.getWidth(), window.getHeight()};
}

/// The window size for an editor area of `designSize` in `frame`: what VST3Editor::requestResize takes, since it asks
/// the host for window pixels. An editor that sizes itself (Disrumpo) passes its design size through this.
[[nodiscard]] inline VSTGUI::CPoint frameWindowSize(const VSTGUI::CFrame& frame, const VSTGUI::CPoint& designSize) {
    return windowSizeOf(designSize, frame.getTransform());
}

/// The remembered step for `pluginName`; 0 (100 %) when nothing is stored or the file is unreadable or invalid.
/// A stored percent snaps to the nearest step.
[[nodiscard]] int loadEditorZoomStep(const std::string& pluginName);

/// Stores `step` (clamped to the steps) for `pluginName`, keeping any other key of ui_state.json.
void saveEditorZoomStep(const std::string& pluginName, int step);

/// Tests only: true keeps the store in memory for this process, starting empty, so no test reads or writes the
/// user's settings; false goes back to the file. Use Krate::TestSupport::ScopedInMemoryEditorZoomStore.
void useInMemoryEditorZoomStoreForTest(bool on);

/// A view that shows the editor's zoom step. KrateVST3Editor calls it after every step change.
class IEditorZoomControl {
public:
    virtual ~IEditorZoomControl() = default;
    virtual void refreshZoomDisplay() = 0;

protected:
    IEditorZoomControl() = default;
    IEditorZoomControl(const IEditorZoomControl&) = default;
    IEditorZoomControl& operator=(const IEditorZoomControl&) = default;
    IEditorZoomControl(IEditorZoomControl&&) = default;
    IEditorZoomControl& operator=(IEditorZoomControl&&) = default;
};

}  // namespace Krate::Plugins
