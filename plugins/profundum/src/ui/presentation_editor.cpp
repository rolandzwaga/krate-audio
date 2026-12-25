// ==============================================================================
// Profundum - the open editor as the Presentation API sees it (Krate Demo Phase 11, plan section 3.11)
// ==============================================================================

#include "ui/presentation_editor.h"

#if KRATE_PRESENTATION_API

#include "controller/controller.h"
#include "ui/editor_zoom.h"          // plugins/shared/src/ui: frameDesignRect
#include "ui/preset_browser_view.h"  // plugins/shared/src/ui

#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/coptionmenu.h"
#include "vstgui/lib/controls/csegmentbutton.h"
#include "vstgui/lib/cview.h"
#include "vstgui/plugin-bindings/vst3editor.h"
#include "vstgui/uidescription/uidescription.h"

#include <algorithm>
#include <cstdint>
#include <string_view>
#include <utility>

namespace Profundum::UI {

namespace {

/// The view's VSTGUI tooltip attribute, "" when it has none (FR-030).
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

/// The same colours and font as the menus (FR-059).
[[nodiscard]] TooltipLook makeTooltipLook(const VSTGUI::IUIDescription& description) {
    const VSTGUI::GenericOptionMenuTheme theme = makeMenuTheme(description);
    return {.panel = theme.backgroundColor,
            .text = theme.textColor,
            .accent = theme.selectedBackgroundColor,
            .font = theme.font};
}

MenuCloseResult closeBrowser(Controller& controller) {
    if (!controller.presetBrowserIsOpen()) {
        return MenuCloseResult::NothingOpen;
    }
    PresentationUiThreadCheck::note();
    controller.closePresetBrowser();
    return controller.presetBrowserIsOpen() ? MenuCloseResult::NotClosed : MenuCloseResult::Closed;
}

}  // namespace

PresentationEditor::PresentationEditor(Controller& controller, VSTGUI::VST3Editor& editor)
    : controller_(&controller),
      frame_(editor.getFrame()),
      look_(makeTooltipLook(*editor.getUIDescription())),
      bindings_(PresentationBindings::bind(*frame_)),
      menus_(*frame_, [&controller] { closeBrowser(controller); }) {
    frame_->forEachChild([this](VSTGUI::CView* child) {
        if (dynamic_cast<Krate::Plugins::PresetBrowserView*>(child) != nullptr) {
            browser_ = child;
        }
    });

    const std::span<const PresentationRow> rows = presentationRows();
    for (std::size_t row = 0; row < rows.size(); ++row) {
        if (rows[row].type != Presentation::ElementType::Popup) {
            continue;
        }
        if (rows[row].key.viewClass != ViewClass::OptionMenu) {
            browserRow_ = row;  // the one popup that is not a menu
            continue;
        }
        const BoundView* bound = bindings_.find(row);
        auto* menu = bound == nullptr ? nullptr : dynamic_cast<VSTGUI::COptionMenu*>(bound->view);
        if (menu != nullptr) {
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

void PresentationEditor::refresh() {
    if (!tooltip_) {
        return;
    }
    const VSTGUI::CRect area = Krate::Plugins::frameDesignRect(*frame_);
    if (area == tooltip_->area) {
        return;
    }
    PresentationUiThreadCheck::note();
    tooltip_->area = area;
    tooltip_->view->setLayout(layoutTooltip(tooltip_->text, tooltip_->element, area, look_));
}

PresentationViewState PresentationEditor::readState() const {
    PresentationViewState state;
    state.page = controller_->activePage();
    state.tab = controller_->activeTab();
    state.openPopup = menus_.openRow();
    if (state.openPopup < 0 && browserRow_ && controller_->presetBrowserIsOpen()) {
        state.openPopup = static_cast<int>(*browserRow_);
    }
    if (tooltip_) {
        state.tooltip = static_cast<int>(tooltip_->row);
    }
    for (const Highlight& highlight : highlights_) {
        state.highlights[highlight.row] = highlight.mark;
    }
    return state;
}

bool PresentationEditor::isBound(std::size_t row) const noexcept { return bindings_.find(row) != nullptr; }

void PresentationEditor::selectPageAndTab(int page, int tab) {
    PresentationUiThreadCheck::note();
    controller_->showPageAndTab(page, tab);
    // That sets the strips' values, but a CSegmentButton marks the segment it draws only in its own valueChanged, which a
    // click reaches and a value set from outside does not. The page and tab it reports to the controller are the same.
    for (const std::string_view strip : {"header.page_switch", "advanced.tab_switch"}) {
        const std::optional<std::size_t> row = findPresentationElement(strip);
        const BoundView* bound = row ? bindings_.find(*row) : nullptr;
        if (auto* segments = bound == nullptr ? nullptr : dynamic_cast<VSTGUI::CSegmentButton*>(bound->view)) {
            segments->valueChanged();
        }
    }
}

bool PresentationEditor::openPopup(std::size_t row) {
    PresentationUiThreadCheck::note();
    if (browserRow_ == row) {
        controller_->openPresetBrowser();
        return controller_->presetBrowserIsOpen();
    }
    return menus_.open(row);
}

MenuCloseResult PresentationEditor::closePopup() {
    if (menus_.openRow() >= 0) {
        PresentationUiThreadCheck::note();
        return menus_.close();
    }
    return closeBrowser(*controller_);
}

bool PresentationEditor::openMenuFullyDrawn() const { return menus_.fullyDrawn(); }

void PresentationEditor::setHighlight(std::size_t row, HighlightMark mark) {
    const auto shown = std::find_if(highlights_.begin(), highlights_.end(),
                                    [row](const Highlight& highlight) { return highlight.row == row; });
    if (mark == HighlightMark::None) {
        if (shown != highlights_.end()) {
            removeOverlay(shown->view);
            highlights_.erase(shown);
        }
        return;
    }
    if (shown != highlights_.end()) {
        shown->mark = mark;  // there is one style, so the overlay stays as it is
        return;
    }
    const BoundView* bound = bindings_.find(row);
    if (bound == nullptr) {
        return;
    }
    auto* view = new PresentationHighlightView(bound->designRect);
    addOverlay(view, tooltip_ ? tooltip_->view : browser_);
    highlights_.push_back({.row = row, .mark = mark, .view = view});
}

void PresentationEditor::showTooltip(std::size_t row) {
    hideTooltip();
    const BoundView* bound = bindings_.find(row);
    if (bound == nullptr) {
        return;
    }
    const VSTGUI::CRect area = Krate::Plugins::frameDesignRect(*frame_);
    std::string text = tooltipTextOf(*bound->view);
    auto* view = new PresentationTooltipView(look_, layoutTooltip(text, bound->designRect, area, look_));
    addOverlay(view, browser_);
    tooltip_ = Tooltip{.row = row, .text = std::move(text), .element = bound->designRect, .area = area, .view = view};
}

void PresentationEditor::hideTooltip() {
    if (tooltip_) {
        removeOverlay(tooltip_->view);
        tooltip_.reset();
    }
}

void PresentationEditor::rebind(std::span<const PresentationRow> rows) {
    bindings_ = PresentationBindings::bind(*frame_, rows);
}

// The frame takes the reference. Drawing order (plan section 3.10): the editor, highlights, the tooltip, the preset
// browser, an open menu's modal view. So an overlay goes in before the lowest view that has to cover it.
void PresentationEditor::addOverlay(VSTGUI::CView* overlay, VSTGUI::CView* before) {
    PresentationUiThreadCheck::note();
    frame_->addView(overlay, before);
}

void PresentationEditor::removeOverlay(VSTGUI::CView* overlay) {
    PresentationUiThreadCheck::note();
    frame_->removeView(overlay);
}

}  // namespace Profundum::UI

#endif  // KRATE_PRESENTATION_API
