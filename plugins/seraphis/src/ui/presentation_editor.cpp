// ==============================================================================
// Seraphis - the served editor as the Presentation API sees it (Krate Demo Phase 13, plan section 3.9)
// ==============================================================================

#include "ui/presentation_editor.h"

#if KRATE_PRESENTATION_API

#include "controller/controller.h"
#include "ui/drawer_container.h"
#include "ui/editor_zoom.h"          // plugins/shared/src/ui: frameDesignRect
#include "ui/preset_browser_view.h"  // plugins/shared/src/ui

#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/controls/coptionmenu.h"
#include "vstgui/lib/cview.h"
#include "vstgui/plugin-bindings/vst3editor.h"
#include "vstgui/uidescription/uidescription.h"

#include <algorithm>
#include <cstdint>
#include <string_view>

namespace Seraphis::UI {

namespace {

/// The view's VSTGUI tooltip attribute, "" when it has none.
[[nodiscard]] std::string tooltipTextOf(const VSTGUI::CView& view) {
    std::uint32_t size = 0;
    if (!view.getAttributeSize(VSTGUI::kCViewTooltipAttribute, size) || size == 0) {
        return {};
    }
    std::string text(size, '\0');
    std::uint32_t written = 0;
    if (!view.getAttribute(VSTGUI::kCViewTooltipAttribute, size, text.data(), written)) {
        return {};
    }
    return text.substr(0, text.find('\0'));  // VSTGUI stores the terminator too
}

/// The same colours and font as the menus.
[[nodiscard]] TooltipLook makeTooltipLook(const VSTGUI::IUIDescription& description) {
    const VSTGUI::GenericOptionMenuTheme theme = makeMenuTheme(description);
    return {.panel = theme.backgroundColor,
            .text = theme.textColor,
            .accent = theme.selectedBackgroundColor,
            .font = theme.font};
}

/// Open, and really at the open rectangle.
[[nodiscard]] bool isExpanded(const DrawerContainer& drawer) {
    return drawer.isOpen() && drawer.getViewSize() == DrawerContainer::kOpenRect;
}

/// Shows `value` (0 to 1) on one of the drawer's two session controls. That calls no listener, so nothing else follows.
void showValue(const PresentationBindings& bindings, std::string_view elementId, float value) {
    const std::optional<std::size_t> row = findPresentationElement(elementId);
    const BoundView* const bound = row.has_value() ? bindings.find(*row) : nullptr;
    if (auto* const control = bound == nullptr ? nullptr : dynamic_cast<VSTGUI::CControl*>(bound->view)) {
        control->setValueNormalized(value);
        control->invalid();
    }
}

}  // namespace

PresentationEditor::PresentationEditor(Controller& controller, VSTGUI::VST3Editor& editor,
                                       const PresentationTestSeams& seams)
    : controller_(&controller),
      frame_(editor.getFrame()),
      seams_(&seams),
      look_(makeTooltipLook(*editor.getUIDescription())),
      bindings_(PresentationBindings::bind(*frame_)),
      menus_(*frame_, [this] { closeBrowser(); }) {
    const std::span<const PresentationRow> rows = presentationRows();
    tooltipTexts_.resize(rows.size());
    for (std::size_t row = 0; row < rows.size(); ++row) {
        const BoundView* const bound = bindings_.find(row);
        if (bound != nullptr) {
            // Now, because the tab strip and the slot selector replace their text while the mouse is over them (PD4).
            tooltipTexts_[row] = tooltipTextOf(*bound->view);
        }
        if (rows[row].type != Presentation::ElementType::Popup) {
            continue;
        }
        if (rows[row].key.kind != ViewKeyKind::ControlTag) {
            browserRow_ = row;  // the one popup that is not a menu: its button belongs to no parameter
            continue;
        }
        if (auto* const menu = bound == nullptr ? nullptr : dynamic_cast<VSTGUI::COptionMenu*>(bound->view)) {
            menus_.addMenu(row, *menu);
        }
    }
    menus_.installTheme(*editor.getUIDescription());
}

PresentationEditor::~PresentationEditor() {
    hideTooltip();
    for (const Highlight& highlight : highlights_) {
        removeOverlay(highlight.view);
    }
    // menus_ takes its listeners off, then bindings_ goes.
}

// ==============================================================================
// State
// ==============================================================================

PresentationViewState PresentationEditor::readState() const {
    PresentationViewState state;
    if (const DrawerContainer* const drawer = bindings_.drawer()) {
        state.page = drawer->activeTab();
        state.expanded = isExpanded(*drawer);
    }
    state.openPopup = menus_.openRow();
    if (state.openPopup < 0 && browserRow_.has_value()) {
        const Krate::Plugins::PresetBrowserView* const browser = findBrowser();
        if (browser != nullptr && browser->isOpen()) {
            state.openPopup = static_cast<int>(*browserRow_);
        }
    }
    if (tooltip_.has_value()) {
        state.tooltip = static_cast<int>(tooltip_->row);
    }
    for (const Highlight& highlight : highlights_) {
        state.highlights[highlight.row] = highlight.mark;
    }
    return state;
}

bool PresentationEditor::isBound(std::size_t row) const noexcept { return bindings_.find(row) != nullptr; }

bool PresentationEditor::isShown(std::size_t row) const { return !bindings_.shownPart(row).isEmpty(); }

bool PresentationEditor::isShownWith(std::size_t row, bool drawerOpen) const {
    const VSTGUI::CRect& drawer = drawerOpen ? DrawerContainer::kOpenRect : DrawerContainer::kCollapsedRect;
    return !bindings_.shownPart(row, drawer).isEmpty();
}

// ==============================================================================
// Drawer and pages
// ==============================================================================

bool PresentationEditor::setDrawerOpen(bool open) {
    DrawerContainer* const drawer = bindings_.drawer();
    if (drawer == nullptr) {
        return false;
    }
    PresentationUiThreadCheck::note();
    if (!seams_->holdDrawer) {
        drawer->setOpen(open);
    }
    // From where the drawer is, not from `open`: the chevron is right after a refused move too (FR-025). Also set when
    // nothing moved, because a user's tab click opens the drawer and leaves the handle as it was (PD5).
    showValue(bindings_, "drawer.handle", isExpanded(*drawer) ? 1.0F : 0.0F);
    refresh();
    return drawer->getViewSize() == (open ? DrawerContainer::kOpenRect : DrawerContainer::kCollapsedRect);
}

void PresentationEditor::selectPage(int page) {
    DrawerContainer* const drawer = bindings_.drawer();
    if (drawer == nullptr) {
        return;
    }
    PresentationUiThreadCheck::note();
    drawer->setActiveTab(page);
    showValue(bindings_, "drawer.tab_switch",
              static_cast<float>(drawer->activeTab()) / static_cast<float>(DrawerContainer::kTabCount - 1));
}

// ==============================================================================
// Popups
// ==============================================================================

bool PresentationEditor::openPopup(std::size_t row) {
    PresentationUiThreadCheck::note();
    if (browserRow_ == row) {
        const Krate::Plugins::PresetBrowserView* const browser =
            controller_->openPresetBrowserIn(*frame_, findBrowser());
        return browser != nullptr && browser->isOpen();
    }
    return menus_.open(row);
}

MenuCloseResult PresentationEditor::closePopup() {
    if (menus_.openRow() >= 0) {
        PresentationUiThreadCheck::note();
        return menus_.close();
    }
    return closeBrowser();
}

bool PresentationEditor::reopenHiddenBrowser() {
    Krate::Plugins::PresetBrowserView* const hidden = findBrowser();
    if (hidden == nullptr || hidden->isOpen()) {
        return false;
    }
    PresentationUiThreadCheck::note();
    const Krate::Plugins::PresetBrowserView* const browser = controller_->openPresetBrowserIn(*frame_, hidden);
    return browser != nullptr && browser->isOpen();
}

bool PresentationEditor::openMenuFullyDrawn() const { return menus_.fullyDrawn(); }

Krate::Plugins::PresetBrowserView* PresentationEditor::findBrowser() const {
    Krate::Plugins::PresetBrowserView* browser = nullptr;
    frame_->forEachChild([&browser](VSTGUI::CView* child) {
        if (auto* const found = dynamic_cast<Krate::Plugins::PresetBrowserView*>(child)) {
            browser = found;
        }
    });
    return browser;
}

// The browser stays in the frame. Its Import dialog pumps messages, so this can run in a timer tick while the browser's
// own mouse handler is on the stack: taking the view out here would destroy it under that handler (PD8).
MenuCloseResult PresentationEditor::closeBrowser() {
    Krate::Plugins::PresetBrowserView* const browser = findBrowser();
    if (browser == nullptr || !browser->isOpen()) {
        return MenuCloseResult::NothingOpen;
    }
    PresentationUiThreadCheck::note();
    browser->close();
    controller_->forgetPresetBrowser(browser);  // so one press of the Presets button opens it again
    return browser->isOpen() ? MenuCloseResult::NotClosed : MenuCloseResult::Closed;
}

// ==============================================================================
// Overlays
// ==============================================================================

void PresentationEditor::refresh() {
    for (const Highlight& highlight : highlights_) {
        refreshHighlight(highlight);
    }
    refreshTooltip();
}

void PresentationEditor::refreshHighlight(const Highlight& highlight) {
    PresentationHighlightView* const view = highlight.view;
    const VSTGUI::CRect shown = bindings_.shownPart(highlight.row);
    if (shown.isEmpty()) {
        if (view->isVisible()) {
            PresentationUiThreadCheck::note();
            view->setVisible(false);
        }
        return;
    }
    if (view->isVisible() && view->getViewSize() == shown) {
        return;
    }
    PresentationUiThreadCheck::note();
    view->invalid();  // where it was
    view->setViewSize(shown);
    view->setVisible(true);
    view->invalid();
}

void PresentationEditor::refreshTooltip() {
    if (!tooltip_.has_value()) {
        return;
    }
    PresentationTooltipView* const view = tooltip_->view;
    const VSTGUI::CRect shown = bindings_.shownPart(tooltip_->row);
    if (shown.isEmpty()) {
        if (view->isVisible()) {
            PresentationUiThreadCheck::note();
            view->setVisible(false);
        }
        return;
    }
    const VSTGUI::CRect area = Krate::Plugins::frameDesignRect(*frame_);
    if (shown != tooltip_->element || area != tooltip_->area) {
        PresentationUiThreadCheck::note();
        tooltip_->element = shown;
        tooltip_->area = area;
        view->setLayout(layoutTooltip(tooltipTexts_[tooltip_->row], shown, area, look_));
    }
    if (!view->isVisible()) {
        PresentationUiThreadCheck::note();
        view->setVisible(true);
    }
}

void PresentationEditor::setHighlight(std::size_t row, HighlightMark mark) {
    const auto existing = std::find_if(highlights_.begin(), highlights_.end(),
                                       [row](const Highlight& highlight) { return highlight.row == row; });
    if (mark == HighlightMark::None) {
        if (existing != highlights_.end()) {
            removeOverlay(existing->view);
            highlights_.erase(existing);
        }
        return;
    }
    if (existing != highlights_.end()) {
        existing->mark = mark;  // there is one style, so the overlay stays as it is
        return;
    }
    if (!isBound(row)) {
        return;
    }
    auto* view = new PresentationHighlightView(bindings_.shownPart(row));
    addOverlay(view, tooltip_.has_value() ? tooltip_->view : viewAboveTooltip());
    highlights_.push_back({.row = row, .mark = mark, .view = view});
    refreshHighlight(highlights_.back());  // hides it when its element does not show
}

void PresentationEditor::showTooltip(std::size_t row) {
    hideTooltip();
    if (!isBound(row)) {
        return;
    }
    const VSTGUI::CRect shown = bindings_.shownPart(row);
    const VSTGUI::CRect area = Krate::Plugins::frameDesignRect(*frame_);
    auto* view = new PresentationTooltipView(look_, layoutTooltip(tooltipTexts_[row], shown, area, look_));
    addOverlay(view, viewAboveTooltip());
    tooltip_ = Tooltip{.row = row, .element = shown, .area = area, .view = view};
    refreshTooltip();  // hides it when its element does not show
}

void PresentationEditor::hideTooltip() {
    if (tooltip_.has_value()) {
        removeOverlay(tooltip_->view);
        tooltip_.reset();
    }
}

// Drawing order (plan section 3.9): the editor, highlights, the tooltip, the preset browser, an open menu's modal view.
// Looked up at every insert, because the browser is in the frame only after its first opening.
VSTGUI::CView* PresentationEditor::viewAboveTooltip() const {
    if (VSTGUI::CView* const browser = findBrowser()) {
        return browser;
    }
    return frame_->getModalView();
}

// The frame takes the reference.
void PresentationEditor::addOverlay(VSTGUI::CView* overlay, VSTGUI::CView* before) {
    PresentationUiThreadCheck::note();
    frame_->addView(overlay, before);
}

void PresentationEditor::removeOverlay(VSTGUI::CView* overlay) {
    PresentationUiThreadCheck::note();
    frame_->removeView(overlay);
}

void PresentationEditor::rebind(std::span<const PresentationRow> rows) {
    bindings_ = PresentationBindings::bind(*frame_, rows);
}

}  // namespace Seraphis::UI

#endif  // KRATE_PRESENTATION_API
