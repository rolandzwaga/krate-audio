#pragma once

// ==============================================================================
// Seraphis - the compact view state of the Presentation API (Krate Demo Phase 13)
// ==============================================================================
// Spec: specs/krate-demo-phase13/spec.md (DS2, DS9, FR-020, FR-021)
// Plan: specs/krate-demo-phase13/plan.md (section 3.3)
//
// What the editor shows, small enough to copy and compare on every tick. The contract's element states are built from
// it on the calling thread.
//
// Compiled only when KRATE_PRESENTATION_API is ON (Windows presentation builds, never a product build).
// ==============================================================================

#if KRATE_PRESENTATION_API

#include "controller/presentation_schema.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>

namespace Seraphis {

enum class HighlightMark : std::uint8_t { None, Persistent, Timed };

struct PresentationViewState {  // plain, comparable, about 150 bytes
    int page = 0;
    bool expanded = false;
    int openPopup = -1;  // row, the browser included
    int tooltip = -1;    // row of the tooltip's parent
    std::array<HighlightMark, kNumPresentationRows> highlights{};
    friend bool operator==(const PresentationViewState&, const PresentationViewState&) = default;
};

// In all three functions `element` is an index that findPresentationElement gives.

/// True when every tab above the element is selected. Never reads `expanded`: an element of the selected page stays
/// visible while the drawer is collapsed (FR-021).
[[nodiscard]] inline bool elementVisible(std::size_t element, const PresentationViewState& view) noexcept {
    const std::span<const PresentationRow> rows = presentationRows();
    // A tooltip is visible when its parent is: the parent is never a tab (FR-016).
    const PresentationRow* row = &rows[rowOfElement(element)];
    while (!row->parent.empty()) {
        const std::optional<std::size_t> parent = findPresentationElement(row->parent);
        if (!parent.has_value()) {
            return false;
        }
        row = &rows[*parent];
        if (row->type == Presentation::ElementType::Tab && row->segment != view.page) {
            return false;
        }
    }
    return true;
}

/// Equals elementVisible, except that `select` on a tab is always available.
[[nodiscard]] inline bool elementAvailableFor(std::size_t element, Presentation::ActionType action,
                                              const PresentationViewState& view) noexcept {
    if (action == Presentation::ActionType::Select &&
        presentationRows()[rowOfElement(element)].type == Presentation::ElementType::Tab) {
        return true;
    }
    return elementVisible(element, view);
}

/// Every property the element's type carries and no other; `highlighted` is absent without a highlight.
[[nodiscard]] inline Presentation::ElementState elementState(std::size_t element, const PresentationViewState& view) {
    const bool visible = elementVisible(element, view);
    Presentation::ElementState state;
    state.visible = visible;
    state.available = visible;
    if (element >= kNumPresentationRows) {
        state.tooltipVisible = std::cmp_equal(view.tooltip, rowOfElement(element));
        return state;
    }

    const PresentationRow& row = presentationRows()[element];
    if (row.type == Presentation::ElementType::Panel) {
        state.expanded = view.expanded;
    } else if (row.type == Presentation::ElementType::Tab) {
        state.selected = row.segment == view.page;
    } else if (row.type == Presentation::ElementType::Popup) {
        state.open = std::cmp_equal(view.openPopup, element);
    }
    if (const HighlightMark mark = view.highlights[element]; mark != HighlightMark::None) {
        state.highlighted =
            Presentation::HighlightState{.style = "demo_focus", .persistent = mark == HighlightMark::Persistent};
    }
    return state;
}

}  // namespace Seraphis

#endif  // KRATE_PRESENTATION_API
