// ==============================================================================
// Presentation helper - the served editor as the provider sees it (Krate Demo Phase 17, plan section 3.9)
// ==============================================================================

#include "presentation/helper/presentation_editor.h"

#include "presentation/helper/presentation_highlight_styles.h"
#include "ui/editor_zoom.h"  // plugins/shared/src/ui: frameDesignRect

#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/coptionmenu.h"
#include "vstgui/lib/cview.h"

#include <algorithm>
#include <chrono>
#include <string_view>
#include <utility>

namespace Krate::Plugins::Presentation {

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

}  // namespace

struct PresentationEditor::Internals {
    /// The name the adapter knows a tab group by: its parent's identifier, "" = top level.
    [[nodiscard]] static std::string_view groupName(const PresentationEditor& editor,
                                                    std::optional<std::size_t> parent) {
        return parent.has_value() ? editor.model_->rows()[*parent].id : std::string_view{};
    }

    /// Where each panel is now, in the order of ElementModel::panels.
    [[nodiscard]] static std::vector<bool> livePositions(const PresentationEditor& editor) {
        std::vector<bool> expanded;
        expanded.reserve(editor.model_->panels().size());
        for (const std::size_t panel : editor.model_->panels()) {
            expanded.push_back(editor.adapter_->panelIsExpanded(editor.model_->rows()[panel].id));
        }
        return expanded;
    }

    /// What an overlay of the row covers now; empty when nothing shows or the rest is not one rectangle.
    [[nodiscard]] static VSTGUI::CRect overlayRect(const PresentationEditor& editor, std::size_t row) {
        const ShownPart part = editor.bindings_.shownPart(row, *editor.adapter_, livePositions(editor));
        return part.served ? part.rect : VSTGUI::CRect();
    }

    /// Judged by the live view as well: the adapter's own flag can change before a moving panel arrives.
    [[nodiscard]] static bool panelIsAt(const PresentationEditor& editor, std::size_t panelRow, bool expanded) {
        const std::string_view panel = editor.model_->rows()[panelRow].id;
        if (editor.adapter_->panelIsExpanded(panel) != expanded) {
            return false;
        }
        VSTGUI::CRect live = editor.bindings_.liveRect(panelRow);
        const VSTGUI::CRect area = editor.adapter_->panelArea(panel, expanded);
        if (!area.isEmpty()) {
            return live == area;
        }
        // The panel must cover nothing: its view is hidden or lies outside the frame.
        const VSTGUI::CView* const view = editor.bindings_.viewOfRow(panelRow);
        VSTGUI::CRect frameArea = Krate::Plugins::frameDesignRect(*editor.frame_);
        frameArea.inset(0.01, 0.01);  // what the frame's inverse transform may add at an edge
        return view != nullptr && (!view->isVisible() || live.bound(frameArea).isEmpty());
    }

    /// The adapter alone knows how: a browser may have to stay in the frame, hidden, because its own mouse handler can
    /// be on the stack (its file dialog pumps messages).
    static MenuCloseResult closeBrowser(PresentationEditor& editor) {
        if (!editor.adapter_->presetBrowserIsOpen()) {
            return MenuCloseResult::NothingOpen;
        }
        PresentationUiThreadCheck::note();
        editor.adapter_->closePresetBrowser();
        return editor.adapter_->presetBrowserIsOpen() ? MenuCloseResult::NotClosed : MenuCloseResult::Closed;
    }

    /// The clock of the provider's durations, the test seam in front.
    [[nodiscard]] static PresentationHighlightView::Clock overlayClock(const PresentationEditor& editor) {
        return [seams = editor.seams_] { return seams->clock ? seams->clock() : std::chrono::steady_clock::now(); };
    }

    static void hideOverlay(VSTGUI::CView& overlay) {
        if (overlay.isVisible()) {
            PresentationUiThreadCheck::note();
            overlay.setVisible(false);
        }
    }

    static void refreshHighlight(const PresentationEditor& editor, const Highlight& highlight) {
        PresentationHighlightView* const view = highlight.view;
        const VSTGUI::CRect shown = overlayRect(editor, highlight.row);
        if (shown.isEmpty()) {
            hideOverlay(*view);
            return;
        }
        if (view->isVisible() && view->elementRect() == shown) {
            return;
        }
        PresentationUiThreadCheck::note();
        view->setElementRect(shown);
        view->setVisible(true);
        view->invalid();
    }

    static void refreshTooltip(PresentationEditor& editor) {
        if (!editor.tooltip_.has_value()) {
            return;
        }
        Tooltip& tooltip = *editor.tooltip_;
        const VSTGUI::CRect shown = overlayRect(editor, tooltip.row);
        if (shown.isEmpty()) {
            hideOverlay(*tooltip.view);
            return;
        }
        const VSTGUI::CRect area = Krate::Plugins::frameDesignRect(*editor.frame_);
        if (shown != tooltip.element || area != tooltip.area) {
            PresentationUiThreadCheck::note();
            tooltip.element = shown;
            tooltip.area = area;
            tooltip.view->setLayout(layoutTooltip(editor.tooltipTexts_[tooltip.row], shown, area, editor.look_));
        }
        if (!tooltip.view->isVisible()) {
            PresentationUiThreadCheck::note();
            tooltip.view->setVisible(true);
        }
    }

    /// What a new tooltip goes below: the browser, else a menu's modal view, else nullptr. A highlight goes below the
    /// tooltip when there is one. So the drawing order is: the editor, highlights, the tooltip, the preset browser, an
    /// open menu's modal view. Looked up at every insert, because the browser can come into the frame at its first
    /// opening.
    [[nodiscard]] static VSTGUI::CView* viewAboveTooltip(const PresentationEditor& editor) {
        if (VSTGUI::CView* const browser = editor.adapter_->presetBrowserView(); browser != nullptr) {
            return browser;
        }
        return editor.frame_->getModalView();
    }

    /// The frame takes the reference.
    static void addOverlay(const PresentationEditor& editor, VSTGUI::CView* overlay, VSTGUI::CView* before) {
        PresentationUiThreadCheck::note();
        editor.frame_->addView(overlay, before);
    }

    static void removeOverlay(const PresentationEditor& editor, VSTGUI::CView* overlay) {
        PresentationUiThreadCheck::note();
        editor.frame_->removeView(overlay);
    }
};

PresentationEditor::PresentationEditor(const ElementModel& model, VSTGUI::CFrame& frame, EditorLook look,
                                       EditorAdapter& adapter, const PresentationTestSeams& seams)
    : model_(&model),
      frame_(&frame),
      adapter_(&adapter),
      seams_(&seams),
      look_(std::move(look.tooltip)),
      bindings_(PresentationBindings::bindRows(frame, model, model.rows(), adapter.presetBrowserView())),
      menus_(frame, [this] { Internals::closeBrowser(*this); }) {
    const std::span<const ElementRow> rows = model.rows();
    tooltipTexts_.resize(rows.size());
    for (std::size_t row = 0; row < rows.size(); ++row) {
        VSTGUI::CView* const view = bindings_.viewOfRow(row);
        if (view == nullptr) {
            continue;
        }
        // Now, because some views replace their text while the mouse is over them.
        tooltipTexts_[row] = tooltipTextOf(*view);
        if (rows[row].type != ElementType::Popup || rows[row].isPresetBrowser) {
            continue;
        }
        if (auto* const menu = dynamic_cast<VSTGUI::COptionMenu*>(view); menu != nullptr) {
            menus_.addMenu(row, *menu);
        }
    }
    menus_.installTheme(look.menu);
}

PresentationEditor::~PresentationEditor() {
    removeTooltip();
    for (const Highlight& highlight : highlights_) {
        Internals::removeOverlay(*this, highlight.view);
    }
    // menus_ takes its listeners off, then bindings_ goes.
}

// ==============================================================================
// State
// ==============================================================================

PresentationViewState PresentationEditor::readViewState() const {
    const std::span<const ElementRow> rows = model_->rows();
    PresentationViewState state;
    for (const TabGroup& group : model_->tabGroups()) {
        const int segment = adapter_->selectedSegment(Internals::groupName(*this, group.parent));
        const auto selected = std::ranges::find_if(
            group.tabs, [&rows, segment](std::size_t tab) { return rows[tab].segment == segment; });
        state.selectedTabs.push_back(selected != group.tabs.end() ? *selected : group.defaultTab);
    }
    state.expanded = Internals::livePositions(*this);
    state.openPopup = menus_.openRow();
    if (const std::optional<std::size_t> browser = model_->browserRow();
        state.openPopup < 0 && browser.has_value() && adapter_->presetBrowserIsOpen()) {
        state.openPopup = static_cast<int>(*browser);
    }
    if (tooltip_.has_value()) {
        state.tooltip = static_cast<int>(tooltip_->row);
    }
    state.highlights.resize(rows.size());
    for (const Highlight& highlight : highlights_) {
        state.highlights[highlight.row] = highlight.entry;
    }
    return state;
}

bool PresentationEditor::isBound(std::size_t row) const noexcept { return bindings_.isBound(row); }

ShownResult PresentationEditor::shownNow(std::size_t row) const {
    return shownWith(row, Internals::livePositions(*this));
}

ShownResult PresentationEditor::shownWith(std::size_t row, const std::vector<bool>& expanded) const {
    const ShownPart part = bindings_.shownPart(row, *adapter_, expanded);
    if (!part.served) {
        return ShownResult::ShapeNotServed;
    }
    return part.rect.isEmpty() ? ShownResult::NotShown : ShownResult::Shown;
}

std::vector<std::size_t> PresentationEditor::unboundRows() const { return bindings_.unboundRows(); }

void PresentationEditor::rebindRows(std::span<const ElementRow> rows) {
    bindings_ = PresentationBindings::bindRows(*frame_, *model_, rows, adapter_->presetBrowserView());
}

// ==============================================================================
// Tabs and panels
// ==============================================================================

void PresentationEditor::selectTabRow(std::size_t row) {
    PresentationUiThreadCheck::note();
    adapter_->selectSegment(Internals::groupName(*this, model_->parentRow(row)), model_->rows()[row].segment);
}

PanelMove PresentationEditor::movePanelTo(std::size_t panelRow, bool expanded) {
    const std::span<const std::size_t> panels = model_->panels();
    const auto panel = std::ranges::find(panels, panelRow);
    if (panel == panels.end()) {
        return PanelMove::NotMoved;
    }

    std::vector<bool> asked = Internals::livePositions(*this);
    asked[static_cast<std::size_t>(panel - panels.begin())] = expanded;
    const auto notServed = [this, &asked](std::size_t row) {
        return shownWith(row, asked) == ShownResult::ShapeNotServed;
    };
    const int openMenu = menus_.openRow();
    if (std::ranges::any_of(highlights_, notServed, &Highlight::row) ||
        (tooltip_.has_value() && notServed(tooltip_->row)) ||
        (openMenu >= 0 && notServed(static_cast<std::size_t>(openMenu)))) {
        return PanelMove::ShapeNotServed;
    }

    PresentationUiThreadCheck::note();
    const std::string_view id = model_->rows()[panelRow].id;
    // Also when the panel is there already: the adapter then still sets the panel's handle right.
    adapter_->movePanel(id, seams_->holdPanels ? adapter_->panelIsExpanded(id) : expanded);
    refreshOverlays();
    return Internals::panelIsAt(*this, panelRow, expanded) ? PanelMove::AtPosition : PanelMove::NotMoved;
}

// ==============================================================================
// Popups
// ==============================================================================

bool PresentationEditor::openPopupRow(std::size_t row) {
    PresentationUiThreadCheck::note();
    if (model_->browserRow() == row) {
        adapter_->openPresetBrowser();
        return adapter_->presetBrowserIsOpen();
    }
    return menus_.openMenu(row);
}

MenuCloseResult PresentationEditor::closeOpenPopup() {
    if (menus_.openRow() >= 0) {
        PresentationUiThreadCheck::note();
        return menus_.closeMenu();
    }
    return Internals::closeBrowser(*this);
}

bool PresentationEditor::reopenHiddenBrowser() {
    if (adapter_->presetBrowserView() == nullptr || adapter_->presetBrowserIsOpen()) {
        return false;
    }
    PresentationUiThreadCheck::note();
    return adapter_->reopenHiddenPresetBrowser() && adapter_->presetBrowserIsOpen();
}

bool PresentationEditor::openMenuFullyDrawn() const { return menus_.fullyDrawn(); }

// ==============================================================================
// Overlays
// ==============================================================================

std::uint64_t PresentationEditor::overlayRedraws() const noexcept { return overlayRedraws_; }  // counted from T062 on

void PresentationEditor::refreshOverlays() {
    for (const Highlight& highlight : highlights_) {
        Internals::refreshHighlight(*this, highlight);
    }
    Internals::refreshTooltip(*this);
}

void PresentationEditor::setHighlight(std::size_t row, HighlightEntry entry) {
    const auto existing = std::ranges::find(highlights_, row, &Highlight::row);
    if (entry.mark == HighlightMark::None) {
        if (existing != highlights_.end()) {
            Internals::removeOverlay(*this, existing->view);
            highlights_.erase(existing);
        }
        return;
    }
    if (existing != highlights_.end()) {
        existing->entry = entry;  // there is one style until T062, so the overlay stays as it is
        return;
    }
    if (!isBound(row)) {
        return;
    }
    auto* const view = new PresentationHighlightView(
        Internals::overlayRect(*this, row), highlightStyles()[entry.style].look, Internals::overlayClock(*this));
    Internals::addOverlay(*this, view, tooltip_.has_value() ? tooltip_->view : Internals::viewAboveTooltip(*this));
    highlights_.push_back({.row = row, .entry = entry, .view = view});
    Internals::refreshHighlight(*this, highlights_.back());  // hides it when its element does not show
}

void PresentationEditor::presentTooltip(std::size_t row) {
    removeTooltip();
    if (!isBound(row)) {
        return;
    }
    const VSTGUI::CRect shown = Internals::overlayRect(*this, row);
    const VSTGUI::CRect area = Krate::Plugins::frameDesignRect(*frame_);
    auto* const view = new PresentationTooltipView(look_, layoutTooltip(tooltipTexts_[row], shown, area, look_));
    Internals::addOverlay(*this, view, Internals::viewAboveTooltip(*this));
    tooltip_ = Tooltip{.row = row, .element = shown, .area = area, .view = view};
    Internals::refreshTooltip(*this);  // hides it when its element does not show
}

void PresentationEditor::removeTooltip() {
    if (tooltip_.has_value()) {
        Internals::removeOverlay(*this, tooltip_->view);
        tooltip_.reset();
    }
}

}  // namespace Krate::Plugins::Presentation
