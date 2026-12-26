// ==============================================================================
// Seraphis - the plugin's half of the served editor (Krate Demo Phase 17, plan section 3.11)
// ==============================================================================

#include "ui/presentation_adapter.h"

#if KRATE_PRESENTATION_API

#include "controller/controller.h"
#include "ui/drawer_container.h"
#include "ui/edit_sub_controller.h"  // the session tags
#include "ui/preset_browser_view.h"  // plugins/shared/src/ui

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
    // From where the drawer is, not from `expanded`: the chevron is right after a refused move too. Also set when
    // nothing moved, because a user's tab click opens the drawer and leaves the handle as it was.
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
Krate::Plugins::PresetBrowserView* PresentationAdapter::findBrowser() const {
    std::vector<Krate::Plugins::PresetBrowserView*> browsers;
    frame_->getChildViewsOfType<Krate::Plugins::PresetBrowserView>(browsers);
    return browsers.empty() ? nullptr : browsers.back();
}

VSTGUI::CView* PresentationAdapter::presetBrowserView() const { return findBrowser(); }

bool PresentationAdapter::presetBrowserIsOpen() const {
    const Krate::Plugins::PresetBrowserView* const browser = findBrowser();
    return browser != nullptr && browser->isOpen();
}

void PresentationAdapter::openPresetBrowser() { controller_->openPresetBrowserIn(*frame_, findBrowser()); }

// The browser stays in the frame. Its Import dialog pumps messages, so this can run in a timer tick while the browser's
// own mouse handler is on the stack: taking the view out here would destroy it under that handler.
void PresentationAdapter::closePresetBrowser() {
    Krate::Plugins::PresetBrowserView* const browser = findBrowser();
    if (browser == nullptr) {
        return;
    }
    browser->close();
    controller_->forgetPresetBrowser(browser);  // so one press of the Presets button opens it again
}

bool PresentationAdapter::reopenHiddenPresetBrowser() {
    Krate::Plugins::PresetBrowserView* const hidden = findBrowser();
    if (hidden == nullptr || hidden->isOpen()) {
        return false;
    }
    return controller_->openPresetBrowserIn(*frame_, hidden) != nullptr;
}

}  // namespace Seraphis::UI

#endif  // KRATE_PRESENTATION_API
