#pragma once

// ==============================================================================
// Presentation helper - the served editor as the provider sees it (Krate Demo Phase 17)
// ==============================================================================
// Spec: specs/krate-demo-phase17/spec.md (FR-003, FR-008, FR-011, FR-013, FR-058)
// Plan: specs/krate-demo-phase17/plan.md (sections 3.9, 5)
//
// The only presentation code that changes views, itself or through the plugin's adapter. It exists while an editor is
// served and reads back what the views show, never what was requested.
//
// Thread: UI thread only; every change calls PresentationUiThreadCheck::note().
// ==============================================================================

#include "presentation/helper/presentation_bindings.h"
#include "presentation/helper/presentation_editor_adapter.h"
#include "presentation/helper/presentation_element_table.h"
#include "presentation/helper/presentation_menus.h"
#include "presentation/helper/presentation_overlays.h"
#include "presentation/helper/presentation_test_seams.h"
#include "presentation/helper/presentation_view_state.h"

#include "vstgui/lib/crect.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace Krate::Plugins::Presentation {

/// NotShown = element_not_shown, ShapeNotServed = panel_shape_not_served. Plain data; UI thread.
enum class ShownResult : std::uint8_t { Shown, NotShown, ShapeNotServed };
/// NotMoved = panel_not_moved, ShapeNotServed = panel_shape_not_served. Plain data; UI thread.
enum class PanelMove : std::uint8_t { AtPosition, NotMoved, ShapeNotServed };

/// UI thread.
class PresentationEditor {
public:
    /// All but `look` must outlive this object.
    PresentationEditor(const ElementModel& model, VSTGUI::CFrame& frame, EditorLook look, EditorAdapter& adapter,
                       const PresentationTestSeams& seams);
    /// Overlays off, listeners off. The frame must be alive, and the owner calls closeOpenPopup() first.
    ~PresentationEditor();
    PresentationEditor(const PresentationEditor&) = delete;
    PresentationEditor& operator=(const PresentationEditor&) = delete;
    PresentationEditor(PresentationEditor&&) = delete;
    PresentationEditor& operator=(PresentationEditor&&) = delete;

    /// Brings every overlay to its element's current shown part. One whose element does not show is hidden, not
    /// removed.
    void refreshOverlays();
    [[nodiscard]] PresentationViewState readViewState() const;  // from the live views, never from a request
    [[nodiscard]] bool isBound(std::size_t row) const noexcept;
    [[nodiscard]] ShownResult shownNow(std::size_t row) const;
    /// With the panels at the positions `expanded` names, whatever they are now.
    [[nodiscard]] ShownResult shownWith(std::size_t row, const std::vector<bool>& expanded) const;
    void selectTabRow(std::size_t row);
    /// Asks first whether every highlighted element, the tooltip's and the open menu's are served at that position.
    [[nodiscard]] PanelMove movePanelTo(std::size_t panelRow, bool expanded);
    [[nodiscard]] bool openPopupRow(std::size_t row);  // false = popup_not_shown
    MenuCloseResult closeOpenPopup();                  // the open menu or the preset browser
    /// Shows this frame's hidden preset browser again. false = the frame has none, or it did not open.
    [[nodiscard]] bool reopenHiddenBrowser();
    [[nodiscard]] bool openMenuFullyDrawn() const;
    void setHighlight(std::size_t row, HighlightEntry entry);  // None removes the overlay; an unbound row gets none
    void presentTooltip(std::size_t row);                      // replaces the one that shows
    void removeTooltip();
    [[nodiscard]] std::vector<std::size_t> unboundRows() const;
    [[nodiscard]] std::uint64_t overlayRedraws() const noexcept;  // test access only: how often a redraw was asked for

private:
    friend struct PresentationTestAccess;
    struct Internals;  // the private helpers, defined in the .cpp

    // The frame owns the views of all three.
    struct Highlight {
        std::size_t row = 0;
        HighlightEntry entry;
        PresentationHighlightView* view = nullptr;
    };
    struct Shade {
        VSTGUI::CRect area;                // the design area it covers
        std::vector<VSTGUI::CRect> clear;  // what shows of the elements it leaves out
        PresentationShadeView* view;
    };
    struct Tooltip {
        std::size_t row;
        VSTGUI::CRect element;  // the shown part and the design area it was laid out for
        VSTGUI::CRect area;
        PresentationTooltipView* view;
    };

    /// Replaces the bindings by those of other rows, which must outlive the editor; the model stays. A test seam; no
    /// product call.
    void rebindRows(std::span<const ElementRow> rows);

    const ElementModel* model_;
    VSTGUI::CFrame* frame_;
    EditorAdapter* adapter_;
    const PresentationTestSeams* seams_;
    TooltipLook look_;
    std::vector<std::string> tooltipTexts_;  // by row, read once in the constructor
    PresentationBindings bindings_;
    PresentationMenus menus_;
    std::vector<Highlight> highlights_;  // the lowest in the frame first
    std::optional<Shade> shade_;         // while an element in the look Spotlight shows
    std::optional<Tooltip> tooltip_;
    std::uint64_t overlayRedraws_ = 0;
};

}  // namespace Krate::Plugins::Presentation
