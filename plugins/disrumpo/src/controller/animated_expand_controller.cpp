// ==============================================================================
// BandExpandAnimator Implementation
// ==============================================================================
// FR-005: Transition <= 300ms
// FR-006: Mid-animation state change handled smoothly
// ==============================================================================

#include "controller/animated_expand_controller.h"
#include "controller/visibility_controllers.h"
#include "vstgui/lib/animation/animations.h"
#include "vstgui/lib/animation/animator.h"
#include "vstgui/lib/animation/timingfunctions.h"

#include <algorithm>
#include <cstdint>
#include <utility>

namespace Disrumpo {

namespace {

constexpr std::int32_t kFirstPanelTag = 9100;  // Band1ExpandedContainer in editor.uidesc
constexpr VSTGUI::CCoord kExpandedHeight = 290.0;
constexpr float kExpandedWidth = 690.0f;  // as in editor.uidesc
constexpr std::uint32_t kAnimationMs = 250;

/// FR-006: an animation with the same view and name cancels the one before it. That is
/// built-in VSTGUI behavior and handles a reversal in mid-animation.
void animateHeight(VSTGUI::CFrame& frame, VSTGUI::CViewContainer* panel, VSTGUI::CCoord height,
                   VSTGUI::Animation::DoneFunction done) {
    auto targetRect = panel->getViewSize();
    targetRect.setHeight(height);
    frame.getAnimator()->addAnimation(
        panel,
        "expandCollapse",
        new VSTGUI::Animation::ViewSizeAnimation(targetRect, true),
        new VSTGUI::Animation::CubicBezierTimingFunction(
            VSTGUI::Animation::CubicBezierTimingFunction::easyInOut(kAnimationMs)),
        std::move(done)
    );
}

}  // namespace

void BandExpandAnimator::showExpanded(VSTGUI::CFrame& frame, bool expanded, int bandCount) const {
    // FR-004: no invisible layout changes for a hidden band
    if (expanded && bandIndex_ >= bandCount) return;

    auto* panel = findPanel(frame);
    if (!panel) return;

    if (expanded) {
        if (animationsEnabled_) {
            animateExpand(frame, panel);
        } else {
            instantExpand(panel);
        }
    } else {
        if (animationsEnabled_) {
            animateCollapse(frame, panel);
        } else {
            panel->setVisible(false);
        }
    }
}

void BandExpandAnimator::showBandCount(VSTGUI::CFrame& frame, bool expanded, int bandCount) const {
    auto* panel = findPanel(frame);
    if (!panel) return;
    const bool shouldShow = expanded && bandIndex_ < bandCount;
    if (shouldShow == panel->isVisible()) return;
    if (shouldShow) {
        instantExpand(panel);
    } else {
        panel->setVisible(false);
    }
}

VSTGUI::CViewContainer* BandExpandAnimator::findPanel(VSTGUI::CFrame& frame) const {
    return findContainerHolding(frame, kFirstPanelTag + bandIndex_);
}

void BandExpandAnimator::positionPanelForBand(VSTGUI::CViewContainer* panel) const {
    // Position expanded panel left-aligned to the triggering band, clamped to parent bounds.
    constexpr float kBandSpacing = 240.0f;
    float targetX = static_cast<float>(bandIndex_) * kBandSpacing;

    if (auto* parent = panel->getParentView()) {
        auto parentWidth = static_cast<float>(parent->getViewSize().getWidth());
        targetX = std::min(targetX, parentWidth - kExpandedWidth);
    }
    targetX = std::max(0.0f, targetX);

    auto rect = panel->getViewSize();
    rect.left = static_cast<VSTGUI::CCoord>(targetX);
    rect.right = rect.left + static_cast<VSTGUI::CCoord>(kExpandedWidth);
    panel->setViewSize(rect);
}

void BandExpandAnimator::animateExpand(VSTGUI::CFrame& frame, VSTGUI::CViewContainer* panel) const {
    // Move to band position first, then animate height
    positionPanelForBand(panel);
    panel->setVisible(true);
    animateHeight(frame, panel, kExpandedHeight, nullptr);
}

void BandExpandAnimator::animateCollapse(VSTGUI::CFrame& frame, VSTGUI::CViewContainer* panel) {
    // On completion, hide the panel
    animateHeight(frame, panel, 0.0,
                  [](VSTGUI::CView* view, const VSTGUI::IdStringPtr, VSTGUI::Animation::IAnimationTarget*) {
                      view->setVisible(false);
                  });
}

void BandExpandAnimator::instantExpand(VSTGUI::CViewContainer* panel) const {
    positionPanelForBand(panel);
    auto rect = panel->getViewSize();
    rect.setHeight(kExpandedHeight);
    panel->setViewSize(rect);
    panel->setVisible(true);
}

} // namespace Disrumpo
