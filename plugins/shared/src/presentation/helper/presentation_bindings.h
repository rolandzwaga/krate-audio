#pragma once

// ==============================================================================
// Presentation helper - which live view each row is, and what of it shows (Krate Demo Phase 17)
// ==============================================================================
// Spec: specs/krate-demo-phase17/spec.md (FR-003, FR-009, FR-057, FR-058)
// Plan: specs/krate-demo-phase17/plan.md (section 3.7)
//
// One walk over the open editor's view tree. A row binds only when exactly one view passes its whole key. Rectangles
// are read from the live views each time, in design coordinates.
//
// Thread: UI thread only, while the frame is alive; cutAway is pure.
// ==============================================================================

#include "presentation/helper/presentation_editor_adapter.h"
#include "presentation/helper/presentation_element_table.h"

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

namespace Krate::Plugins::Presentation {

/// Plain data; UI thread.
struct ShownPart {
    VSTGUI::CRect rect;  // design coordinates; empty and served = nothing of the element shows
    bool served = true;  // false = the part that shows is not one rectangle
};

/// UI thread.
class PresentationBindings {
public:
    /// Binds `rows`, which stand for the rows of `model` one by one. `model` and what `rows` points to must outlive the
    /// result. Views below `skipBelow` (the preset browser; nullptr = none) are never bound.
    [[nodiscard]] static PresentationBindings bindRows(VSTGUI::CFrame& frame, const ElementModel& model,
                                                       std::span<const ElementRow> rows,
                                                       const VSTGUI::CView* skipBelow);
    [[nodiscard]] bool isBound(std::size_t row) const noexcept;
    [[nodiscard]] VSTGUI::CView* viewOfRow(std::size_t row) const noexcept;  // a tab: the strip; a composite: nullptr
    /// Design coordinates, read now. This and shownPart are empty for an unbound row.
    [[nodiscard]] VSTGUI::CRect liveRect(std::size_t row) const;
    /// What shows with the panels at the positions `expanded` names, by panel in the order of ElementModel::panels.
    [[nodiscard]] ShownPart shownPart(std::size_t row, const EditorAdapter& adapter,
                                      const std::vector<bool>& expanded) const;
    [[nodiscard]] std::vector<std::size_t> unboundRows() const;

private:
    struct Internals;  // the private helpers, defined in the .cpp

    struct BoundView {
        VSTGUI::CView* view = nullptr;                          // a tab: the strip; UnionOfChildren: nullptr
        std::vector<const VSTGUI::CViewContainer*> containers;  // from the frame's child down to the view's parent
        int segment = -1;                                       // StripSegment
        std::vector<std::size_t> children;                      // UnionOfChildren: the bound rows below it
    };

    const ElementModel* model_ = nullptr;
    std::span<const ElementRow> rows_;
    std::vector<std::optional<BoundView>> bound_;  // by row; nullopt = no view or more than one passed the key
};

/// What `panel` leaves of `element`: a rectangle, an empty one, or nullopt when the rest is not one rectangle. Pure;
/// any thread.
[[nodiscard]] std::optional<VSTGUI::CRect> cutAway(const VSTGUI::CRect& element, const VSTGUI::CRect& panel) noexcept;

}  // namespace Krate::Plugins::Presentation
