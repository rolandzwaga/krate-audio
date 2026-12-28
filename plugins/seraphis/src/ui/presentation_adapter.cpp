// ==============================================================================
// Seraphis - the plugin's half of the served editor (Krate Demo Phase 17, plan section 3.11)
// ==============================================================================

#include "ui/presentation_adapter.h"

#if KRATE_PRESENTATION_API

#include "controller/controller.h"
#include "ui/drawer_container.h"
#include "ui/edit_sub_controller.h"  // the session tags
#include "ui/preset_overlays.h"      // plugins/shared/src/ui

#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/cviewcontainer.h"

#include <cstdint>
#include <vector>

namespace Seraphis::UI {

namespace {

/// Shows `value` (0 to 1) on one of the drawer's two session controls. That calls no listener, so nothing else follows.
void showValue(VSTGUI::CControl* control, float value) {
    if (control != nullptr) {
        control->setValueNormalized(value);
        control->invalid();
    }
}

}  // namespace

PresentationAdapter::PresentationAdapter(Controller& controller, VSTGUI::CFrame& frame)
    : controller_(&controller), frame_(&frame) {
    std::vector<DrawerContainer*> drawers;
    frame.getChildViewsOfType<DrawerContainer>(drawers, true);
    if (drawers.empty()) {
        return;
    }
    drawer_ = drawers.front();
    std::vector<VSTGUI::CControl*> controls;  // the drawer's own strip, not the controls on its pages
    drawer_->getChildViewsOfType<VSTGUI::CControl>(controls);
    for (VSTGUI::CControl* const control : controls) {
        const std::int32_t tag = control->getTag();
        if (tag == kDrawerHandleTag) {
            handle_ = control;
        } else if (tag == kTabBarTag) {
            tabStrip_ = control;
        }
    }
}

// ==============================================================================
// Pages and drawer
// ==============================================================================

int PresentationAdapter::selectedSegment(std::string_view /*group*/) const {
    return drawer_ == nullptr ? 0 : drawer_->activeTab();
}

void PresentationAdapter::selectSegment(std::string_view /*group*/, int segment) {
    if (drawer_ == nullptr) {
        return;
    }
    drawer_->setActiveTab(segment);
    showValue(tabStrip_, static_cast<float>(drawer_->activeTab()) / static_cast<float>(DrawerContainer::kTabCount - 1));
}

// Open, and really at the open rectangle.
bool PresentationAdapter::panelIsExpanded(std::string_view /*panel*/) const {
    return drawer_ != nullptr && drawer_->isOpen() && drawer_->getViewSize() == DrawerContainer::kOpenRect;
}

void PresentationAdapter::movePanel(std::string_view panel, bool expanded) {
    if (drawer_ == nullptr) {
        return;
    }
    drawer_->setOpen(expanded);
    // From where the drawer is, not from `expanded`: the chevron is right after a refused move too.
    showValue(handle_, panelIsExpanded(panel) ? 1.0F : 0.0F);
}

VSTGUI::CRect PresentationAdapter::panelArea(std::string_view /*panel*/, bool expanded) const {
    if (drawer_ == nullptr) {
        return {};
    }
    // Design coordinates, because the drawer is a direct child of the template root (drawer_container.h, D-4).
    return expanded ? DrawerContainer::kOpenRect : DrawerContainer::kCollapsedRect;
}

// ==============================================================================
// Preset browser
// ==============================================================================

// Looked up at each use, because the browser is in the frame only after its first opening.
VSTGUI::CView* PresentationAdapter::presetBrowserView() const { return Krate::Plugins::presetBrowserIn(frame_); }

bool PresentationAdapter::presetBrowserIsOpen() const {
    const auto* const browser = Krate::Plugins::presetBrowserIn(frame_);
    return browser != nullptr && browser->isOpen();
}

void PresentationAdapter::openPresetBrowser() { controller_->openPresetBrowserIn(*frame_); }

// The browser stays in the frame. Its Import dialog pumps messages, so this can run in a timer tick while the browser's
// own mouse handler is on the stack: taking the view out here would destroy it under that handler.
void PresentationAdapter::closePresetBrowser() { Krate::Plugins::closePresetBrowserIn(frame_); }

bool PresentationAdapter::reopenHiddenPresetBrowser() {
    const auto* const hidden = Krate::Plugins::presetBrowserIn(frame_);
    return hidden != nullptr && !hidden->isOpen() && controller_->openPresetBrowserIn(*frame_);
}

}  // namespace Seraphis::UI

#endif  // KRATE_PRESENTATION_API
