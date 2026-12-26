#pragma once

// ==============================================================================
// Seraphis - which live view each element of the Presentation API is, and what of it shows (Krate Demo Phase 13)
// ==============================================================================
// Spec: specs/krate-demo-phase13/spec.md (DS8, DS9, FR-034, FR-037, FR-051)
// Plan: specs/krate-demo-phase13/plan.md (sections 2.5, 3.8, PD2)
//
// One walk over the open editor's view tree. A row binds only when exactly one view matches its key. Rectangles are read
// from the live views each time, in design coordinates. UI thread only; the frame must be alive.
//
// Compiled only when KRATE_PRESENTATION_API is ON (Windows presentation builds, never a product build).
// ==============================================================================

#if KRATE_PRESENTATION_API

#include "controller/presentation_schema.h"

#include "vstgui/lib/crect.h"

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace VSTGUI {
class CFrame;          // NOLINT(cppcoreguidelines-virtual-class-destructor): VSTGUI's class, protected virtual dtor by design
class CView;           // NOLINT(cppcoreguidelines-virtual-class-destructor): VSTGUI's class, protected virtual dtor by design
class CViewContainer;  // NOLINT(cppcoreguidelines-virtual-class-destructor): VSTGUI's class, protected virtual dtor by design
}  // namespace VSTGUI

namespace Seraphis::UI {

class DrawerContainer;  // ui/drawer_container.h

struct BoundView {
    VSTGUI::CView* view = nullptr;                          // a tab: the strip
    std::vector<const VSTGUI::CViewContainer*> containers;  // from the frame's child down to the view's parent
    int segment = -1;                                       // tabs
    bool insideDrawer = false;                              // the drawer itself, or below it
};

class PresentationBindings {
public:
    /// Product code passes no rows. A test passes a copy with one wrong key. `rows` is read here and not kept.
    static PresentationBindings bind(VSTGUI::CFrame& frame, std::span<const PresentationRow> rows = presentationRows());
    [[nodiscard]] const BoundView* find(std::size_t row) const noexcept;  // nullptr = view_not_bound
    /// The drawer of this frame, never Controller::drawer(). Found by its class, also when its row is not bound.
    [[nodiscard]] DrawerContainer* drawer() const noexcept;
    /// Design coordinates, read now; a tab: its segment of the strip. This and shownPart are empty for an unbound row.
    [[nodiscard]] VSTGUI::CRect liveRect(std::size_t row) const;
    [[nodiscard]] VSTGUI::CRect shownPart(std::size_t row) const;  // empty = the element does not show
    /// What would show with the drawer at `drawerRect`: the views inside the drawer are taken to have moved with it.
    [[nodiscard]] VSTGUI::CRect shownPart(std::size_t row, const VSTGUI::CRect& drawerRect) const;
    [[nodiscard]] std::vector<std::size_t> unboundRows() const;  // for the tests

private:
    std::vector<std::optional<BoundView>> bound_;  // by row; nullopt = no view or more than one matched
    DrawerContainer* drawer_ = nullptr;
    std::vector<const VSTGUI::CViewContainer*> drawerContainers_;  // from the frame's child down to the drawer's parent
};

/// Pure; plan section 2.5. Empty when the width or the height would be 0 or less.
[[nodiscard]] VSTGUI::CRect cutToShown(const VSTGUI::CRect& element, bool insideDrawer,
                                       const VSTGUI::CRect& drawer) noexcept;

}  // namespace Seraphis::UI

#endif  // KRATE_PRESENTATION_API
