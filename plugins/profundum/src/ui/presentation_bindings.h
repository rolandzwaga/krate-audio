#pragma once

// ==============================================================================
// Profundum - which live view each element of the Presentation API is (Krate Demo Phase 11)
// ==============================================================================
// Spec: specs/krate-demo-phase11/spec.md (DS2, FR-018)
// Plan: specs/krate-demo-phase11/plan.md (section 3.8)
//
// One walk over the open editor's view tree. A row binds only when exactly one view matches its key. UI thread only.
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
class CFrame;  // NOLINT(cppcoreguidelines-virtual-class-destructor): VSTGUI's class, protected virtual dtor by design
class CView;   // NOLINT(cppcoreguidelines-virtual-class-destructor): VSTGUI's class, protected virtual dtor by design
}  // namespace VSTGUI

namespace Profundum::UI {

struct BoundView {
    VSTGUI::CView* view = nullptr;  // a tab: its strip; nullptr for the union of a section's children (DS9)
    VSTGUI::CRect designRect;       // of the row, not of the strip
};

class PresentationBindings {
public:
    /// Product code passes no rows. A test passes a copy with one wrong key. `rows` is read here and not kept.
    static PresentationBindings bind(VSTGUI::CFrame& frame, std::span<const PresentationRow> rows = presentationRows());
    [[nodiscard]] const BoundView* find(std::size_t row) const noexcept;  // nullptr = view_not_bound
    [[nodiscard]] std::vector<std::size_t> unboundRows() const;           // row indexes, for the tests

private:
    std::vector<std::optional<BoundView>> bound_;  // by row; nullopt = no view or more than one matched
};

}  // namespace Profundum::UI

#endif  // KRATE_PRESENTATION_API
