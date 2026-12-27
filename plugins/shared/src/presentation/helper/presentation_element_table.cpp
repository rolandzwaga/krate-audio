// ==============================================================================
// Presentation helper - the element table, its check and its model (Krate Demo Phase 17, plan section 3.1)
// ==============================================================================

#include "presentation/helper/presentation_element_table.h"

#include "presentation/helper/presentation_highlight_styles.h"

#include <algorithm>
#include <set>

namespace Krate::Plugins::Presentation {

namespace {

namespace Limits = PresentationLimits;

constexpr std::string_view kTooltipSuffix = ".tooltip";
constexpr std::string_view kTooltipLabelSuffix = " tooltip";

/// Every style, for the schema and the capabilities alike.
[[nodiscard]] std::vector<std::string> declaredStyles() {
    std::vector<std::string> names;
    for (const HighlightStyle& style : highlightStyles()) {
        names.emplace_back(style.name);
    }
    return names;
}

[[nodiscard]] std::string tooltipNameOf(const ElementRow& row) {
    return std::string(row.id) + std::string(kTooltipSuffix);
}

// ------------------------------------------------------------------------------
// Texts
// ------------------------------------------------------------------------------

/// nullptr for an unused parameter and for one without a text.
[[nodiscard]] const ParameterText* parameterText(const ElementTable& table, std::int32_t parameter) noexcept {
    if (parameter < 0) {
        return nullptr;
    }
    const auto found = std::ranges::find(table.parameterTexts, parameter, &ParameterText::parameter);
    return found == table.parameterTexts.end() ? nullptr : &*found;
}

[[nodiscard]] std::string_view labelOf(const ElementTable& table, const ElementRow& row) noexcept {
    if (!row.label.empty()) {
        return row.label;
    }
    const ParameterText* const text = parameterText(table, row.parameters[0]);
    return text == nullptr ? std::string_view{} : text->title;
}

[[nodiscard]] std::string descriptionOf(const ElementTable& table, const ElementRow& row) {
    std::string description(row.description);
    if (description.empty()) {
        if (const ParameterText* const text = parameterText(table, row.parameters[0]); text != nullptr) {
            description = text->description;
        }
    }
    if (!row.note.empty()) {
        if (!description.empty()) {
            description += ' ';
        }
        description += row.note;
    }
    return description;
}

// ------------------------------------------------------------------------------
// Rows
// ------------------------------------------------------------------------------

/// By row. A name that two rows have means the first of them. nullopt = no parent, or an unknown one.
[[nodiscard]] std::vector<std::optional<std::size_t>> parentRowsOf(std::span<const ElementRow> rows) {
    std::map<std::string_view, std::size_t> rowsByName;
    for (std::size_t row = 0; row < rows.size(); ++row) {
        rowsByName.emplace(rows[row].id, row);
    }
    std::vector<std::optional<std::size_t>> parents(rows.size());
    for (std::size_t row = 0; row < rows.size(); ++row) {
        if (rows[row].parent.empty()) {
            continue;
        }
        if (const auto found = rowsByName.find(rows[row].parent); found != rowsByName.end()) {
            parents[row] = found->second;
        }
    }
    return parents;
}

/// True for a row on a cycle, false for one that only hangs below it.
[[nodiscard]] bool isOnCycle(std::span<const std::optional<std::size_t>> parents, std::size_t row) noexcept {
    std::optional<std::size_t> above = parents[row];
    for (std::size_t steps = 0; above.has_value() && steps < parents.size(); ++steps) {
        if (*above == row) {
            return true;
        }
        above = parents[*above];
    }
    return false;
}

/// False for a key without any part: it fits no view.
[[nodiscard]] bool hasKey(const ViewKey& key) noexcept {
    return key.controlTag != kNoTag || !key.customViewName.empty() || !key.label.empty() || key.viewClass != nullptr ||
           !key.inside.label.empty() || key.inside.container != nullptr;
}

/// The seven types that a table and its tooltips can have. A tooltip is derived and never a row.
[[nodiscard]] bool isServedRowType(ElementType type) noexcept {
    return !toWireName(type).empty() && type != ElementType::ScrollContainer && type != ElementType::Tooltip;
}

// ------------------------------------------------------------------------------
// The check: one function for each rule that needs more than a row
// ------------------------------------------------------------------------------

void addProblem(std::vector<TableProblem>& problems, const ElementRow& row, TableRule rule) {
    problems.push_back({.elementId = std::string(row.id), .rule = rule});
}

/// A row must also not have the name of a derived tooltip.
void checkDuplicates(std::span<const ElementRow> rows, std::vector<TableProblem>& problems) {
    std::set<std::string, std::less<>> tooltipNames;
    for (const ElementRow& row : rows) {
        if (row.hasTooltip) {
            tooltipNames.insert(tooltipNameOf(row));
        }
    }
    std::set<std::string_view> names;
    for (const ElementRow& row : rows) {
        if (!names.insert(row.id).second || tooltipNames.contains(row.id)) {
            addProblem(problems, row, TableRule::IdentifierDuplicate);
        }
    }
}

/// No default: the first tab of the group. Several: every one after the first.
void checkTabGroupDefaults(std::span<const ElementRow> rows, std::vector<TableProblem>& problems) {
    std::map<std::string_view, std::size_t> defaultsByParent;
    for (const ElementRow& row : rows) {
        if (row.type == ElementType::Tab) {
            defaultsByParent[row.parent] += row.selectedByDefault ? 1 : 0;
        }
    }
    std::set<std::string_view> seenGroups;
    std::set<std::string_view> groupsWithDefault;
    for (const ElementRow& row : rows) {
        if (row.type != ElementType::Tab) {
            continue;
        }
        const bool isFirstTab = seenGroups.insert(row.parent).second;
        const bool isExtraDefault = row.selectedByDefault && !groupsWithDefault.insert(row.parent).second;
        if (isExtraDefault || (isFirstTab && defaultsByParent[row.parent] == 0)) {
            addProblem(problems, row, TableRule::TabGroupDefault);
        }
    }
}

/// A row with a view serves the composite it is a child of, and a composite around that one.
void checkComposites(std::span<const ElementRow> rows, std::span<const std::optional<std::size_t>> parents,
                     std::vector<TableProblem>& problems) {
    std::vector<bool> served(rows.size(), false);
    for (std::size_t row = 0; row < rows.size(); ++row) {
        if (rows[row].rect == RectSource::UnionOfChildren || !hasKey(rows[row].key)) {
            continue;
        }
        for (std::optional<std::size_t> above = parents[row];
             above.has_value() && rows[*above].rect == RectSource::UnionOfChildren && !served[*above];
             above = parents[*above]) {
            served[*above] = true;
        }
    }
    for (std::size_t row = 0; row < rows.size(); ++row) {
        if (rows[row].rect == RectSource::UnionOfChildren && !served[row]) {
            addProblem(problems, rows[row], TableRule::CompositeWithoutView);
        }
    }
}

/// Also the preset browser, which is one popup.
void checkTypes(std::span<const ElementRow> rows, std::vector<TableProblem>& problems) {
    bool hasBrowser = false;
    for (const ElementRow& row : rows) {
        const bool isWrongBrowser = row.isPresetBrowser && (row.type != ElementType::Popup || hasBrowser);
        if (!isServedRowType(row.type) || isWrongBrowser) {
            addProblem(problems, row, TableRule::UnsupportedType);
        }
        hasBrowser = hasBrowser || row.isPresetBrowser;
    }
}

/// Names the row that is one too many, or the row whose tooltip is.
void checkElementCount(std::span<const ElementRow> rows, std::vector<TableProblem>& problems) {
    if (rows.size() > Limits::kMaxSchemaElements) {
        addProblem(problems, rows[Limits::kMaxSchemaElements], TableRule::TooManyElements);
        return;
    }
    std::size_t count = rows.size();
    for (const ElementRow& row : rows) {
        if (row.hasTooltip && ++count > Limits::kMaxSchemaElements) {
            addProblem(problems, row, TableRule::TooManyElements);
            return;
        }
    }
}

// ------------------------------------------------------------------------------
// Documents
// ------------------------------------------------------------------------------

/// In the contract's order. The contract also allows `open` and `close` on a panel and `expand` and `collapse` on a
/// section; the helper offers neither (PresentationProvider refuses them as well).
[[nodiscard]] std::vector<ActionType> actionsOf(ElementType type, const CapabilitySet& capabilities) {
    std::vector<ActionType> actions;
    for (std::size_t i = 0; i < WireNameTable<ActionType>::kNames.size(); ++i) {
        const auto action = static_cast<ActionType>(i);
        if (type == ElementType::Panel && (action == ActionType::Open || action == ActionType::Close)) {
            continue;
        }
        if (type == ElementType::Section && (action == ActionType::Expand || action == ActionType::Collapse)) {
            continue;
        }
        const std::optional<Capability> capability = capabilityForAction(type, action);
        if (capability.has_value() && capabilities.hasCapability(*capability)) {
            actions.push_back(action);
        }
    }
    return actions;
}

[[nodiscard]] ElementDefinition rowElement(const ElementTable& table, const ElementRow& row) {
    ElementDefinition element;
    element.elementId = row.id;
    element.type = row.type;
    element.label = labelOf(table, row);
    if (std::string description = descriptionOf(table, row); !description.empty()) {
        element.description = std::move(description);
    }
    if (!row.parent.empty()) {
        element.parent = std::string(row.parent);
    }
    element.actions = actionsOf(row.type, table.capabilities);
    for (const std::int32_t parameter : row.parameters) {
        if (const ParameterText* const text = parameterText(table, parameter); text != nullptr) {
            element.relatedParameters.emplace_back(text->semanticId);
        }
    }
    if (row.type == ElementType::Tab) {
        element.defaultState = ElementDefault{.selected = row.selectedByDefault, .expanded = std::nullopt};
    } else if (row.type == ElementType::Panel) {
        element.defaultState = ElementDefault{.selected = std::nullopt, .expanded = row.expandedByDefault};
    }
    return element;
}

/// The label names the row and says "tooltip" where that still fits.
[[nodiscard]] ElementDefinition tooltipElement(const ElementTable& table, const ElementRow& row) {
    const std::string rowLabel(labelOf(table, row));
    ElementDefinition element;
    element.elementId = tooltipNameOf(row);
    element.type = ElementType::Tooltip;
    element.label = rowLabel;
    if (detail::presentationCodePointCount(rowLabel) + kTooltipLabelSuffix.size() <= Limits::kMaxLabelLength) {
        element.label += kTooltipLabelSuffix;
    }
    element.description = "Shows the editor's own help text for " + rowLabel + ".";
    element.parent = std::string(row.id);
    element.actions = actionsOf(ElementType::Tooltip, table.capabilities);
    return element;
}

}  // namespace

// ==============================================================================
// The check
// ==============================================================================

std::string_view toText(TableRule rule) noexcept {
    switch (rule) {
    case TableRule::IdentifierInvalid:
        return "the identifier breaks the contract's rules";
    case TableRule::IdentifierDuplicate:
        return "the identifier appears twice";
    case TableRule::ParentUnknown:
        return "the parent is not in the table";
    case TableRule::ParentCycle:
        return "the element is its own ancestor";
    case TableRule::TabGroupDefault:
        return "a tab group has exactly one tab that is selected by default";
    case TableRule::LabelBounds:
        return "the label is missing or too long";
    case TableRule::DescriptionBounds:
        return "the description is too long";
    case TableRule::TooltipWithoutText:
        return "the element has a tooltip but no description";
    case TableRule::CompositeWithoutView:
        return "no child of the composite has a view";
    case TableRule::UnsupportedType:
        return "the helper does not serve this type of element";
    case TableRule::TooManyElements:
        return "the table has too many elements";
    }
    return {};
}

std::vector<TableProblem> checkElementTable(const ElementTable& table) {
    const std::span<const ElementRow> rows = table.rows;
    const std::vector<std::optional<std::size_t>> parents = parentRowsOf(rows);
    std::vector<TableProblem> problems;

    // The order of TableRule. The identifier of a tooltip is longer than its row's and has one segment more.
    for (const ElementRow& row : rows) {
        if (!isValidElementId(row.id) || (row.hasTooltip && !isValidElementId(tooltipNameOf(row)))) {
            addProblem(problems, row, TableRule::IdentifierInvalid);
        }
    }
    checkDuplicates(rows, problems);
    for (std::size_t row = 0; row < rows.size(); ++row) {
        if (!rows[row].parent.empty() && !parents[row].has_value()) {
            addProblem(problems, rows[row], TableRule::ParentUnknown);
        }
    }
    for (std::size_t row = 0; row < rows.size(); ++row) {
        if (isOnCycle(parents, row)) {
            addProblem(problems, rows[row], TableRule::ParentCycle);
        }
    }
    checkTabGroupDefaults(rows, problems);
    for (const ElementRow& row : rows) {
        const std::size_t length = detail::presentationCodePointCount(labelOf(table, row));
        if (length < Limits::kMinLabelLength || length > Limits::kMaxLabelLength) {
            addProblem(problems, row, TableRule::LabelBounds);
        }
    }
    for (const ElementRow& row : rows) {
        if (detail::presentationCodePointCount(descriptionOf(table, row)) > Limits::kMaxDescriptionLength) {
            addProblem(problems, row, TableRule::DescriptionBounds);
        }
    }
    for (const ElementRow& row : rows) {
        if (row.hasTooltip && descriptionOf(table, row).empty()) {
            addProblem(problems, row, TableRule::TooltipWithoutText);
        }
    }
    checkComposites(rows, parents, problems);
    checkTypes(rows, problems);
    checkElementCount(rows, problems);
    return problems;
}

// ==============================================================================
// The model
// ==============================================================================

struct ElementModel::Internals {
    static void addToTabGroup(ElementModel& model, std::size_t row) {
        const std::optional<std::size_t> parent = model.parents_[row];
        auto group = std::ranges::find(model.tabGroups_, parent, &TabGroup::parent);
        if (group == model.tabGroups_.end()) {
            if (!parent.has_value()) {
                model.topLevelGroup_ = model.tabGroups_.size();
            }
            group = model.tabGroups_.insert(group, TabGroup{.parent = parent, .tabs = {}, .defaultTab = row});
        }
        group->tabs.push_back(row);
        if (model.table_.rows[row].selectedByDefault) {
            group->defaultTab = row;
        }
    }

    /// The panel's own row does not count: a panel in a panel has the outer one around it.
    [[nodiscard]] static std::optional<std::size_t> innermostPanel(const ElementModel& model, std::size_t row) {
        std::optional<std::size_t> above = model.parents_[row];
        while (above.has_value() && model.table_.rows[*above].type != ElementType::Panel) {
            above = model.parents_[*above];
        }
        return above;
    }
};

ElementModel::ElementModel(const ElementTable& table) : table_(table), parents_(parentRowsOf(table.rows)) {
    const std::span<const ElementRow> rows = table_.rows;
    for (std::size_t row = 0; row < rows.size(); ++row) {
        elementsByName_.emplace(rows[row].id, row);
        panelsAround_.push_back(Internals::innermostPanel(*this, row));
        if (rows[row].type == ElementType::Tab) {
            Internals::addToTabGroup(*this, row);
        } else if (rows[row].type == ElementType::Panel) {
            panels_.push_back(row);
        }
        if (rows[row].isPresetBrowser) {
            browserRow_ = row;
        }
        if (rows[row].hasTooltip) {
            tooltipRows_.push_back(row);
        }
    }
    for (std::size_t i = 0; i < tooltipRows_.size(); ++i) {
        elementsByName_.emplace(tooltipNameOf(rows[tooltipRows_[i]]), rows.size() + i);
    }
}

std::span<const ElementRow> ElementModel::rows() const noexcept { return table_.rows; }

std::size_t ElementModel::elementCount() const noexcept { return table_.rows.size() + tooltipRows_.size(); }

std::size_t ElementModel::rowOfElement(std::size_t element) const noexcept {
    return element < table_.rows.size() ? element : tooltipRows_[element - table_.rows.size()];
}

std::optional<std::size_t> ElementModel::elementNamed(std::string_view id) const noexcept {
    const auto found = elementsByName_.find(id);
    return found == elementsByName_.end() ? std::nullopt : std::optional(found->second);
}

std::optional<std::size_t> ElementModel::parentRow(std::size_t row) const noexcept { return parents_[row]; }

std::span<const TabGroup> ElementModel::tabGroups() const noexcept { return tabGroups_; }

std::optional<std::size_t> ElementModel::topLevelGroup() const noexcept { return topLevelGroup_; }

std::span<const std::size_t> ElementModel::panels() const noexcept { return panels_; }

std::optional<std::size_t> ElementModel::panelAround(std::size_t row) const noexcept { return panelsAround_[row]; }

std::optional<std::size_t> ElementModel::browserRow() const noexcept { return browserRow_; }

PresentationSchema ElementModel::schemaDocument(std::int64_t generation) const {
    PresentationSchema schema;
    schema.pluginId = table_.pluginId;
    schema.schemaRevision = table_.schemaRevision;
    schema.schemaGeneration = generation;
    schema.elements.reserve(elementCount());
    for (const ElementRow& row : table_.rows) {
        schema.elements.push_back(rowElement(table_, row));
    }
    for (const std::size_t row : tooltipRows_) {
        schema.elements.push_back(tooltipElement(table_, table_.rows[row]));
    }
    // The union over the elements, in the contract's order.
    for (std::size_t i = 0; i < WireNameTable<ActionType>::kNames.size(); ++i) {
        const auto action = static_cast<ActionType>(i);
        if (std::ranges::any_of(schema.elements, [action](const ElementDefinition& element) {
                return std::ranges::find(element.actions, action) != element.actions.end();
            })) {
            schema.actionTypes.push_back(action);
        }
    }
    schema.capabilities = table_.capabilities;
    schema.highlightStyles = declaredStyles();
    return schema;
}

PresentationCapabilities ElementModel::capabilityDocument() const {
    PresentationCapabilities report;
    report.pluginId = table_.pluginId;
    report.capabilities = table_.capabilities;
    report.highlightStyles = declaredStyles();
    report.maxHighlights = table_.maxHighlights;
    report.editorIndependentOperations = {
        PresentationOperation::NegotiatePresentationVersion, PresentationOperation::GetPresentationCapabilities,
        PresentationOperation::GetLifecycleStatus,           PresentationOperation::GetPresentationSchema,
        PresentationOperation::GetOperationStatus,           PresentationOperation::CancelOperation};
    return report;
}

}  // namespace Krate::Plugins::Presentation
