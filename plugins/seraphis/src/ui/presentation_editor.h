#pragma once

// ==============================================================================
// Seraphis - the served editor as the Presentation API sees it (Krate Demo Phase 13)
// ==============================================================================
// Spec: specs/krate-demo-phase13/spec.md (FR-020, FR-024 to FR-029, FR-032 to FR-037, FR-051)
// Plan: specs/krate-demo-phase13/plan.md (section 3.9, PD4, PD5, PD8)
//
// The only presentation code that touches views. It exists while an editor is served and reads back what the views show,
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

namespace Krate::Plugins {
class PresetBrowserView;  // plugins/shared/src/ui/preset_browser_view.h
}

namespace Seraphis {
class Controller;
}

namespace Seraphis::UI {

class PresentationEditor {
public:
    /// `editor` must have a frame. `seams` must outlive this object.
    PresentationEditor(Controller& controller, VSTGUI::VST3Editor& editor, const PresentationTestSeams& seams);
    /// Overlays off, listeners off. The frame must be alive, and the owner calls closePopup() first.
    ~PresentationEditor();
    PresentationEditor(const PresentationEditor&) = delete;
    PresentationEditor& operator=(const PresentationEditor&) = delete;
    PresentationEditor(PresentationEditor&&) = delete;
    PresentationEditor& operator=(PresentationEditor&&) = delete;

    /// Brings every overlay to its element's current shown part; one whose element does not show is hidden, not removed.
    void refresh();
    [[nodiscard]] PresentationViewState readState() const;  // from this frame's drawer, menus, browser and overlays
    [[nodiscard]] bool isBound(std::size_t row) const noexcept;
    [[nodiscard]] bool isShown(std::size_t row) const;
    [[nodiscard]] bool isShownWith(std::size_t row, bool drawerOpen) const;  // whatever the drawer's position is now
    /// Also sets the handle's value, from where the drawer then is. false = the target rectangle was not reached.
    [[nodiscard]] bool setDrawerOpen(bool open);
    void selectPage(int page);                      // never opens the drawer (DS7)
    [[nodiscard]] bool openPopup(std::size_t row);  // false = popup_not_shown
    MenuCloseResult closePopup();                   // the open menu or the preset browser
    /// Opens this frame's hidden preset browser again. false = the frame has none, or it did not open. For
    /// PresentationService::presetBrowserOpening.
    [[nodiscard]] bool reopenHiddenBrowser();
    [[nodiscard]] bool openMenuFullyDrawn() const;
    void setHighlight(std::size_t row, HighlightMark mark);  // None removes the overlay; an unbound row gets none
    void showTooltip(std::size_t row);                       // replaces the one that shows
    void hideTooltip();

private:
    friend struct ::Seraphis::PresentationTestAccess;

    // The frame owns the views of both.
    struct Highlight {
        std::size_t row;
        HighlightMark mark;
        PresentationHighlightView* view;
    };
    struct Tooltip {
        std::size_t row;
        VSTGUI::CRect element;  // the shown part and the design area it was laid out for
        VSTGUI::CRect area;
        PresentationTooltipView* view;
    };

    void rebind(std::span<const PresentationRow> rows);  // replaces the bindings; no product call
    /// This frame's preset browser, open or hidden; nullptr = none. Never the one the controller holds (DS12).
    [[nodiscard]] Krate::Plugins::PresetBrowserView* findBrowser() const;
    MenuCloseResult closeBrowser();  // hides it; no code of this class removes a browser from a frame (PD8)
    void refreshHighlight(const Highlight& highlight);
    void refreshTooltip();
    /// What a new tooltip goes below: the browser, else a menu's modal view, else nullptr. A highlight goes below the
    /// tooltip when there is one.
    [[nodiscard]] VSTGUI::CView* viewAboveTooltip() const;
    void addOverlay(VSTGUI::CView* overlay, VSTGUI::CView* before);
    void removeOverlay(VSTGUI::CView* overlay);

    Controller* controller_;
    VSTGUI::CFrame* frame_;
    const PresentationTestSeams* seams_;
    TooltipLook look_;
    std::vector<std::string> tooltipTexts_;  // by row, read once in the constructor (PD4)
    std::optional<std::size_t> browserRow_;
    PresentationBindings bindings_;
    PresentationMenus menus_;
    std::vector<Highlight> highlights_;
    std::optional<Tooltip> tooltip_;
};

}  // namespace Seraphis::UI

#endif  // KRATE_PRESENTATION_API
