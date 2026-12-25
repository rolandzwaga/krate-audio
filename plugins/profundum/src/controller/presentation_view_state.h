#pragma once

// ==============================================================================
// Profundum - the compact view state of the Presentation API (Krate Demo Phase 11)
// ==============================================================================
// Spec: specs/krate-demo-phase11/spec.md (FR-019, FR-020)
// Plan: specs/krate-demo-phase11/plan.md (section 3.3, PD3)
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

namespace Profundum {

enum class HighlightMark : std::uint8_t { None, Persistent, Timed };

struct PresentationViewState {  // plain, comparable, about 160 bytes
    int page = 0;
    int tab = 0;
    int openPopup = -1;  // row index, the browser included
    int tooltip = -1;    // row index of the tooltip's parent
    std::array<HighlightMark, kNumPresentationRows> highlights{};
    friend bool operator==(const PresentationViewState&, const PresentationViewState&) = default;
};

namespace presentation_state_detail {

/// The row an element stands on: its own, or its parent's for a tooltip. The tooltips follow the rows in the order of
/// their parents, and the rows without a tooltip (tabs, sections) come first in the table.
[[nodiscard]] constexpr std::size_t rowOfElement(std::size_t element) noexcept {
    return element < kNumPresentationRows ? element : element - kNumPresentationTooltips;
}
static_assert(rowOfElement(kNumPresentationElements - 1) == kNumPresentationRows - 1);

/// A tab without a parent is a page. Its segment on the strip is the number of the page or tab.
[[nodiscard]] inline bool isTabSelected(const PresentationRow& tab, const PresentationViewState& state) noexcept {
    return std::cmp_equal(tab.segment, tab.parent.empty() ? state.page : state.tab);
}

}  // namespace presentation_state_detail

/// True when every tab above the element is selected. `element` is an index that findPresentationElement gives.
[[nodiscard]] inline bool elementVisible(std::size_t element, const PresentationViewState& state) noexcept {
    const std::span<const PresentationRow> rows = presentationRows();
    // A tooltip is visible when its parent is: the parent is never a tab.
    const PresentationRow* row = &rows[presentation_state_detail::rowOfElement(element)];
    while (!row->parent.empty()) {
        const std::optional<std::size_t> parent = findPresentationElement(row->parent);
        if (!parent.has_value()) {
            return false;
        }
        row = &rows[*parent];
        if (row->type == Presentation::ElementType::Tab && !presentation_state_detail::isTabSelected(*row, state)) {
            return false;
        }
    }
    return true;
}

/// Equals elementVisible, except that `select` on a tab needs only that its group's parent is visible.
[[nodiscard]] inline bool elementAvailableFor(std::size_t element, Presentation::ActionType action,
                                              const PresentationViewState& state) noexcept {
    if (action == Presentation::ActionType::Select && element < kNumPresentationRows) {
        const PresentationRow& row = presentationRows()[element];
        if (row.type == Presentation::ElementType::Tab) {
            if (row.parent.empty()) {
                return true;
            }
            const std::optional<std::size_t> parent = findPresentationElement(row.parent);
            return parent.has_value() && elementVisible(*parent, state);
        }
    }
    return elementVisible(element, state);
}

/// Every property the element's type carries and no other; `highlighted` is absent without a highlight.
[[nodiscard]] inline Presentation::ElementState elementState(std::size_t element, const PresentationViewState& state) {
    const bool visible = elementVisible(element, state);
    Presentation::ElementState result;
    result.visible = visible;
    result.available = visible;
    if (element >= kNumPresentationRows) {
        result.tooltipVisible = std::cmp_equal(state.tooltip, presentation_state_detail::rowOfElement(element));
        return result;
    }

    const PresentationRow& row = presentationRows()[element];
    if (row.type == Presentation::ElementType::Tab) {
        result.selected = presentation_state_detail::isTabSelected(row, state);
    } else if (row.type == Presentation::ElementType::Popup) {
        result.open = std::cmp_equal(state.openPopup, element);
    }
    if (const HighlightMark mark = state.highlights[element]; mark != HighlightMark::None) {
        result.highlighted =
            Presentation::HighlightState{.style = "demo_focus", .persistent = mark == HighlightMark::Persistent};
    }
    return result;
}

}  // namespace Profundum

#endif  // KRATE_PRESENTATION_API
