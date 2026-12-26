// ==============================================================================
// Profundum - the plugin's half of the served editor (Krate Demo Phase 17, plan section 3.11)
// ==============================================================================

#include "ui/presentation_adapter.h"

#if KRATE_PRESENTATION_API

#include "controller/controller.h"
#include "ui/panel_sub_controller.h"  // the session tags
#include "ui/preset_browser_view.h"   // plugins/shared/src/ui

#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/csegmentbutton.h"

#include <cstdint>
#include <vector>

namespace Profundum::UI {

namespace {

// The parent of each group's tabs in the element table.
constexpr std::string_view kPages;  // empty: they have no parent
constexpr std::string_view kAdvancedTabs = "page.advanced";

}  // namespace

PresentationAdapter::PresentationAdapter(Controller& controller, VSTGUI::CFrame& frame) : controller_(&controller) {
    std::vector<VSTGUI::CSegmentButton*> strips;
    frame.getChildViewsOfType<VSTGUI::CSegmentButton>(strips, true);
    for (VSTGUI::CSegmentButton* const strip : strips) {
        const std::int32_t tag = strip->getTag();
        if (tag == kPageStripTag) {
            pageStrip_ = strip;
        } else if (tag == kTabStripTag) {
            tabStrip_ = strip;
        }
    }
    std::vector<Krate::Plugins::PresetBrowserView*> browsers;
    frame.getChildViewsOfType<Krate::Plugins::PresetBrowserView>(browsers);
    if (!browsers.empty()) {
        browser_ = browsers.front();
    }
}

// ==============================================================================
// Pages and tabs
// ==============================================================================

int PresentationAdapter::selectedSegment(std::string_view group) const {
    const VSTGUI::CSegmentButton* const strip = group == kAdvancedTabs ? tabStrip_ : pageStrip_;
    return strip == nullptr ? 0 : static_cast<int>(strip->getSelectedSegment());
}

void PresentationAdapter::selectSegment(std::string_view group, int segment) {
    const bool isTab = group == kAdvancedTabs;
    controller_->showPageAndTab(isTab ? selectedSegment(kPages) : segment,
                                isTab ? segment : selectedSegment(kAdvancedTabs));
    // That sets the strips' values, but a CSegmentButton marks the segment it draws only in its own valueChanged, which
    // a click reaches and a value set from outside does not. The page and tab reported to the controller are the same.
    for (VSTGUI::CSegmentButton* const strip : {pageStrip_, tabStrip_}) {
        if (strip != nullptr) {
            strip->valueChanged();
        }
    }
}

// ==============================================================================
// Preset browser
// ==============================================================================

VSTGUI::CView* PresentationAdapter::presetBrowserView() const { return browser_; }

bool PresentationAdapter::presetBrowserIsOpen() const { return browser_ != nullptr && browser_->isOpen(); }

void PresentationAdapter::openPresetBrowser() { controller_->openPresetBrowser(); }

void PresentationAdapter::closePresetBrowser() { controller_->closePresetBrowser(); }

}  // namespace Profundum::UI

#endif  // KRATE_PRESENTATION_API
