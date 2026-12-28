// ==============================================================================
// Controller: Settings Drawer
// ==============================================================================
// Extracted from controller.cpp - the settings drawer of one editor window.
// ==============================================================================

#include "controller.h"
#include "plugin_ids.h"
#include "vstgui/lib/cvstguitimer.h"

#include <algorithm>

namespace Ruinae {

void Controller::toggleSettingsDrawer(EditorWindows::Window& window) {
    DrawerState& drawer = window->overlay.drawer;
    drawer.targetOpen = !drawer.targetOpen;

    // If timer already running (animation in progress), it will naturally
    // reverse direction because we changed the target. No need to restart.
    if (drawer.animation) return;

    drawer.animation = VSTGUI::makeOwned<VSTGUI::CVSTGUITimer>(
        [ref = window.ref()](VSTGUI::CVSTGUITimer*) {
            if (auto* own = ref.get()) stepSettingsDrawer(*own);
        }, 16);  // ~60fps

    // Show or hide the overlay at once
    if (window->overlay.settingsOverlay)
        window->overlay.settingsOverlay->setVisible(drawer.targetOpen);
}

void Controller::stepSettingsDrawer(EditorWindows::Window& window) {
    constexpr float kAnimDuration = 0.16f;   // 160ms
    constexpr float kTimerInterval = 0.016f;  // ~60fps
    constexpr float kStep = kTimerInterval / kAnimDuration;

    OverlayViews& overlay = window->overlay;
    DrawerState& drawer = overlay.drawer;
    if (drawer.targetOpen) {
        drawer.progress = std::min(drawer.progress + kStep, 1.0f);
    } else {
        drawer.progress = std::max(drawer.progress - kStep, 0.0f);
    }

    // Ease-out curve: 1 - (1-t)^2
    const float t = drawer.progress;
    const float eased = 1.0f - (1.0f - t) * (1.0f - t);

    // Map eased progress to x position
    constexpr float kClosedX = 1400.0f;
    constexpr float kOpenX = 1180.0f;
    const float x = kClosedX + (kOpenX - kClosedX) * eased;

    if (overlay.settingsDrawer) {
        VSTGUI::CRect r = overlay.settingsDrawer->getViewSize();
        r.moveTo(VSTGUI::CPoint(x, 0));
        overlay.settingsDrawer->setViewSize(r);
        overlay.settingsDrawer->invalid();
    }

    // Check if animation is complete
    const bool done = drawer.targetOpen ? (drawer.progress >= 1.0f) : (drawer.progress <= 0.0f);
    if (!done) return;

    drawer.open = drawer.targetOpen;
    drawer.animation = nullptr;

    // Show/hide overlay
    if (overlay.settingsOverlay) overlay.settingsOverlay->setVisible(drawer.open);

    // Update gear button state
    if (overlay.gearButton) {
        overlay.gearButton->setValue(drawer.open ? 1.0f : 0.0f);
        overlay.gearButton->invalid();
    }
}

} // namespace Ruinae
