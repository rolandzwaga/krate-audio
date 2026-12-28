// ==============================================================================
// BandExpandAnimator
// ==============================================================================
// Shows and hides the detail panel of one band in one editor window, with a
// smooth animation. The window's watcher of Expanded and Band Count calls it.
//
// FR-005: Transition <= 300ms
// FR-006: Mid-animation state change handled smoothly
// FR-028/FR-029: Disabled when reduced motion is active
// ==============================================================================

#pragma once

#include "vstgui/lib/cframe.h"
#include "vstgui/lib/cviewcontainer.h"

namespace Disrumpo {

class BandExpandAnimator {
public:
    /// @param bandIndex Band index (0-3): which panel, and its place relative to the band
    /// @param animationsEnabled false = instant transitions
    BandExpandAnimator(int bandIndex, bool animationsEnabled)
        : bandIndex_(bandIndex), animationsEnabled_(animationsEnabled) {}

    /// Expanded changed: animates the panel. The panel of a hidden band does not expand (FR-004).
    void showExpanded(VSTGUI::CFrame& frame, bool expanded, int bandCount) const;

    /// Band Count changed: the panel shows or hides at once, like the band container
    /// itself: shown = expanded AND band visible (D-170).
    void showBandCount(VSTGUI::CFrame& frame, bool expanded, int bandCount) const;

private:
    [[nodiscard]] VSTGUI::CViewContainer* findPanel(VSTGUI::CFrame& frame) const;
    void animateExpand(VSTGUI::CFrame& frame, VSTGUI::CViewContainer* panel) const;
    static void animateCollapse(VSTGUI::CFrame& frame, VSTGUI::CViewContainer* panel);
    void instantExpand(VSTGUI::CViewContainer* panel) const;

    /// Move the panel to the band-relative X position (clamped to parent bounds).
    void positionPanelForBand(VSTGUI::CViewContainer* panel) const;

    int bandIndex_;
    bool animationsEnabled_;
};

} // namespace Disrumpo
