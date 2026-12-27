// ==============================================================================
// Presentation helper - the compact view state (Krate Demo Phase 17, plan section 3.2)
// ==============================================================================

#include "presentation/helper/presentation_view_state.h"

#include "presentation/helper/presentation_highlight_styles.h"

#include <algorithm>
#include <optional>
#include <span>
#include <string>
#include <utility>

namespace Krate::Plugins::Presentation {

namespace {

/// The tooltips follow all rows.
bool isDerivedTooltip(const ElementModel& model, std::size_t element) noexcept {
    return element >= model.rows().size();
}

/// A tab is in one group only, so it is selected when any group names it.
bool isTabSelected(std::size_t tabRow, const PresentationViewState& view) noexcept {
    return std::ranges::find(view.selectedTabs, tabRow) != view.selectedTabs.end();
}

bool isPanelExpanded(const ElementModel& model, std::size_t panelRow, const PresentationViewState& view) {
    const std::span<const std::size_t> panels = model.panels();
    for (std::size_t panel = 0; panel < panels.size(); ++panel) {
        if (panels[panel] == panelRow) {
            return view.expanded[panel];
        }
    }
    return false;
}

std::string identifierOf(const ElementModel& model, std::size_t element) {
    std::string id(model.rows()[model.rowOfElement(element)].id);
    if (isDerivedTooltip(model, element)) {
        id += ".tooltip";
    }
    return id;
}

}  // namespace

PresentationViewState defaultViewState(const ElementModel& model) {
    PresentationViewState view;
    for (const TabGroup& group : model.tabGroups()) {
        view.selectedTabs.push_back(group.defaultTab);
    }
    for (const std::size_t panel : model.panels()) {
        view.expanded.push_back(model.rows()[panel].expandedByDefault);
    }
    view.highlights.assign(model.rows().size(), HighlightEntry{});
    return view;
}

bool elementVisible(const ElementModel& model, std::size_t element, const PresentationViewState& view) noexcept {
    const std::span<const ElementRow> rows = model.rows();
    const std::size_t row = model.rowOfElement(element);
    // The parent of a tooltip is the row that has it.
    std::optional<std::size_t> above = isDerivedTooltip(model, element) ? row : model.parentRow(row);
    while (above.has_value()) {
        if (rows[*above].type == ElementType::Tab && !isTabSelected(*above, view)) {
            return false;
        }
        above = model.parentRow(*above);
    }
    return true;
}

bool elementAvailableFor(const ElementModel& model, std::size_t element, ActionType action,
                         const PresentationViewState& view) noexcept {
    if (action == ActionType::Select && !isDerivedTooltip(model, element) &&
        model.rows()[element].type == ElementType::Tab) {
        const std::optional<std::size_t> groupParent = model.parentRow(element);
        return !groupParent.has_value() || elementVisible(model, *groupParent, view);
    }
    return elementVisible(model, element, view);
}

ElementState elementStateOf(const ElementModel& model, std::size_t element, const PresentationViewState& view) {
    const bool visible = elementVisible(model, element, view);
    ElementState state;
    state.visible = visible;
    state.available = visible;
    if (isDerivedTooltip(model, element)) {
        state.tooltipVisible = std::cmp_equal(view.tooltip, model.rowOfElement(element));
        return state;
    }

    const ElementType type = model.rows()[element].type;
    if (type == ElementType::Panel) {
        state.expanded = isPanelExpanded(model, element, view);
    } else if (type == ElementType::Tab) {
        state.selected = isTabSelected(element, view);
    } else if (type == ElementType::Popup) {
        state.open = std::cmp_equal(view.openPopup, element);
    }
    if (const HighlightEntry entry = view.highlights[element]; entry.mark != HighlightMark::None) {
        state.highlighted = HighlightState{.style = std::string(highlightStyles()[entry.style].name),
                                           .persistent = entry.mark == HighlightMark::Persistent};
    }
    return state;
}

PresentationState stateDocument(const ElementModel& model, const PresentationViewState& view,
                                const StateQuery& query) {
    // The elements are in schema order, whatever the order of the query.
    std::vector<bool> wanted(model.elementCount(), !query.elementIds.has_value());
    if (query.elementIds.has_value()) {
        for (const std::string& id : *query.elementIds) {
            if (const std::optional<std::size_t> element = model.elementNamed(id); element.has_value()) {
                wanted[*element] = true;
            }
        }
    }

    PresentationState state;
    if (const std::optional<std::size_t> group = model.topLevelGroup(); group.has_value()) {
        state.selectedTab = std::string(model.rows()[view.selectedTabs[*group]].id);
    }
    for (std::size_t element = 0; element < wanted.size(); ++element) {
        if (wanted[element]) {
            state.elements.push_back(
                {.elementId = identifierOf(model, element), .state = elementStateOf(model, element, view)});
        }
    }
    return state;
}

}  // namespace Krate::Plugins::Presentation
