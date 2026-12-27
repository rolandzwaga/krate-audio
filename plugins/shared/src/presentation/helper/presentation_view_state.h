#pragma once

// ==============================================================================
// Presentation helper - the compact view state (Krate Demo Phase 17)
// ==============================================================================
// Spec: specs/krate-demo-phase17/spec.md (FR-003, FR-006, FR-058)
// Plan: specs/krate-demo-phase17/plan.md (section 3.2)
//
// What the editor shows, small enough to copy and compare on every tick. The contract's element states are built from
// it on the calling thread.
//
// Thread: any; everything here is pure.
// ==============================================================================

#include "presentation/helper/presentation_element_table.h"
#include "presentation/presentation_contract.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace Krate::Plugins::Presentation {

/// Plain data; any thread.
enum class HighlightMark : std::uint8_t { None, Persistent, Timed };

/// Plain data; any thread.
struct HighlightEntry {
    HighlightMark mark = HighlightMark::None;
    std::uint8_t style = 0;  // an index into highlightStyles(); 0 with None
    friend bool operator==(const HighlightEntry&, const HighlightEntry&) = default;
};

/// Plain data; any thread.
struct PresentationViewState {
    std::vector<std::size_t> selectedTabs;   // by tab group: a row
    std::vector<bool> expanded;              // by panel, in the order of ElementModel::panels
    int openPopup = -1;                      // a row, the preset browser included; at most one
    int tooltip = -1;                        // the row that has it; at most one
    std::vector<HighlightEntry> highlights;  // by row
    friend bool operator==(const PresentationViewState&, const PresentationViewState&) = default;
};

// In the functions below `element` is an index that ElementModel::elementNamed gives.

/// What a new editor shows. Any thread.
[[nodiscard]] PresentationViewState defaultViewState(const ElementModel& model);
/// True when every tab above the element is selected in its own group. Never reads `expanded`: the content of a
/// collapsed panel stays visible. Any thread.
[[nodiscard]] bool elementVisible(const ElementModel& model, std::size_t element,
                                  const PresentationViewState& view) noexcept;
/// Equals elementVisible, except that `select` on a tab needs only that its group's parent is visible. Any thread.
[[nodiscard]] bool elementAvailableFor(const ElementModel& model, std::size_t element, ActionType action,
                                       const PresentationViewState& view) noexcept;
/// Every property the element's type carries and no other; `highlighted` is absent without a highlight. Any thread.
[[nodiscard]] ElementState elementStateOf(const ElementModel& model, std::size_t element,
                                          const PresentationViewState& view);
/// The complete state, or the elements the query names; the provider has checked the names. Any thread.
[[nodiscard]] PresentationState stateDocument(const ElementModel& model, const PresentationViewState& view,
                                              const StateQuery& query);

}  // namespace Krate::Plugins::Presentation
