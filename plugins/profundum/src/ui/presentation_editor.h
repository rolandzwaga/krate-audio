#pragma once

// ==============================================================================
// Profundum - the open editor as the Presentation API sees it (Krate Demo Phase 11)
// ==============================================================================
// Spec: specs/krate-demo-phase11/spec.md (FR-023, FR-025 to FR-030, FR-042)
// Plan: specs/krate-demo-phase11/plan.md (section 3.11)
//
// The only presentation code that touches views. It exists while an editor is open and reads back what the views show,
// never what was requested. UI thread only; every change calls PresentationUiThreadCheck::note().
//
// Compiled only when KRATE_PRESENTATION_API is ON (Windows presentation builds, never a product build).
// ==============================================================================

#if KRATE_PRESENTATION_API

#include "controller/presentation_schema.h"
#include "controller/presentation_test_seams.h"
#include "controller/presentation_view_state.h"
#include "ui/presentation_bindings.h"
#include "ui/presentation_menus.h"
#include "ui/presentation_overlays.h"

#include "vstgui/lib/crect.h"

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace VSTGUI {
class CFrame;
class CView;       // NOLINT(cppcoreguidelines-virtual-class-destructor): VSTGUI's class, protected virtual dtor by design
class VST3Editor;  // NOLINT(cppcoreguidelines-virtual-class-destructor): VSTGUI's class, protected virtual dtor by design
}  // namespace VSTGUI

namespace Profundum {
class Controller;
}

namespace Profundum::UI {

class PresentationEditor {
public:
    /// `editor` must have a frame, with the preset browser already in it.
    PresentationEditor(Controller& controller, VSTGUI::VST3Editor& editor);
    /// Overlays off, listeners off, bindings forgotten. The frame must be alive, and the owner calls closePopup() first.
    ~PresentationEditor();
    PresentationEditor(const PresentationEditor&) = delete;
    PresentationEditor& operator=(const PresentationEditor&) = delete;
    PresentationEditor(PresentationEditor&&) = delete;
    PresentationEditor& operator=(PresentationEditor&&) = delete;

    /// Lays the tooltip out again when the frame's design area changed.
    void refresh();
    [[nodiscard]] PresentationViewState readState() const;  // from controller, menus and overlays
    [[nodiscard]] bool isBound(std::size_t row) const noexcept;
    void selectPageAndTab(int page, int tab);
    [[nodiscard]] bool openPopup(std::size_t row);  // false = popup_not_shown
    MenuCloseResult closePopup();                   // the open menu or the preset browser
    [[nodiscard]] bool openMenuFullyDrawn() const;
    void setHighlight(std::size_t row, HighlightMark mark);  // None removes the overlay; an unbound row gets none
    void showTooltip(std::size_t row);                       // replaces the one that shows
    void hideTooltip();

private:
    friend struct ::Profundum::PresentationTestAccess;

    // The frame owns the views of both.
    struct Highlight {
        std::size_t row;
        HighlightMark mark;
        PresentationHighlightView* view;
    };
    struct Tooltip {
        std::size_t row;
        std::string text;
        VSTGUI::CRect element;
        VSTGUI::CRect area;  // the design area it was laid out for
        PresentationTooltipView* view;
    };

    void rebind(std::span<const PresentationRow> rows);  // replaces the bindings; no product call
    void addOverlay(VSTGUI::CView* overlay, VSTGUI::CView* before);
    void removeOverlay(VSTGUI::CView* overlay);

    Controller* controller_;
    VSTGUI::CFrame* frame_;
    VSTGUI::CView* browser_ = nullptr;  // the preset browser's view, above every overlay of this class
    std::optional<std::size_t> browserRow_;
    TooltipLook look_;
    PresentationBindings bindings_;
    PresentationMenus menus_;
    std::vector<Highlight> highlights_;
    std::optional<Tooltip> tooltip_;
};

}  // namespace Profundum::UI

#endif  // KRATE_PRESENTATION_API
