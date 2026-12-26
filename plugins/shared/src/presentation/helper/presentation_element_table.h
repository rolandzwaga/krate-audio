#pragma once

// ==============================================================================
// Presentation helper - the element table a plugin declares, its check and its model (Krate Demo Phase 17)
// ==============================================================================
// Spec: specs/krate-demo-phase17/spec.md (FR-003 to FR-006, FR-009, FR-057)
// Plan: specs/krate-demo-phase17/plan.md (section 3.1); specs/krate-demo-phase17/tasks.md (correction 1)
//
// A plugin declares rows, parameter texts and capabilities. Tooltips, action types, tab groups and the documents of the
// contract are derived from them. A key never leaves the plugin.
//
// Thread: any; everything here is pure. A ViewClassTest is the exception: the bindings call it on the UI thread.
// ==============================================================================

#include "presentation/presentation_contract.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace VSTGUI {
class CView;  // NOLINT(cppcoreguidelines-virtual-class-destructor): VSTGUI's class, protected virtual dtor by design
}

namespace Krate::Plugins::Presentation {

inline constexpr std::int32_t kNoTag = -1;
inline constexpr std::size_t kMaxRowParameters = 7;  // an envelope display edits seven

/// Where a row's rectangle comes from. Plain data; any thread.
enum class RectSource : std::uint8_t { OwnView, StripSegment, UnionOfChildren };

/// Supplied by the plugin; has no state. UI thread.
using ViewClassTest = bool (*)(const VSTGUI::CView& view);

/// Where the view lies. Every part that is set must hold. Plain data; any thread.
struct EnclosingPlace {
    std::string_view label;             // the nearest ancestor with a uidesc label has this one
    ViewClassTest container = nullptr;  // below the one container that passes the test
    int childOfContainer = -1;          // and below this child container of it (a page), counted from 0
    bool outsideContainer = false;      // instead: not below any container that passes the test
};

/// Every part that is set must hold; a key without a part fits nothing. Plain data; any thread.
struct ViewKey {
    std::int32_t controlTag = kNoTag;  // CControl::getTag(): a parameter or a session tag
    std::string_view customViewName;   // the uidesc attribute custom-view-name
    std::string_view label;            // the uidesc attribute uidesc-label
    EnclosingPlace inside;
    ViewClassTest viewClass = nullptr;
};

/// One element as the plugin declares it. Plain data; any thread.
struct ElementRow {
    std::string_view id;
    ElementType type = ElementType::Control;
    std::string_view parent;              // "" = none
    std::string_view label, description;  // "" = the text of parameters[0]
    std::string_view note;                // added to the description after a space
    std::array<std::int32_t, kMaxRowParameters> parameters{-1, -1, -1, -1, -1, -1, -1};  // VST IDs, -1 = unused
    bool selectedByDefault = false;                                                      // tabs
    bool expandedByDefault = false;                                                      // panels
    bool hasTooltip = false;
    bool isPresetBrowser = false;  // a popup that is the preset browser and not an option menu
    RectSource rect = RectSource::OwnView;
    int segment = -1;  // StripSegment
    ViewKey key;       // unused for UnionOfChildren
};

/// The texts of one VST parameter. Plain data; any thread.
struct ParameterText {
    std::int32_t parameter = -1;
    std::string_view semanticId, title, description;
};

/// The names of the colours and the font in the plugin's editor.uidesc. Plain data; any thread.
struct LookNames {
    std::string_view panel = "panel", text = "text", accent = "accent", font = "label-font";
};

/// All a plugin declares. The spans point to its static data. Plain data; any thread.
struct ElementTable {
    std::string_view pluginId;
    std::int64_t schemaRevision = 1;
    CapabilitySet capabilities;
    std::int64_t maxHighlights = 0;
    LookNames look;
    std::span<const ElementRow> rows;
    std::span<const ParameterText> parameterTexts;
};

/// The rules a table must meet. Plain data; any thread.
enum class TableRule : std::uint8_t {
    IdentifierInvalid, IdentifierDuplicate, ParentUnknown, ParentCycle, TabGroupDefault, LabelBounds, DescriptionBounds,
    TooltipWithoutText, CompositeWithoutView, UnsupportedType, TooManyElements
};

/// One broken rule. Plain data; any thread.
struct TableProblem {
    std::string elementId;
    TableRule rule = TableRule::IdentifierInvalid;
};

/// The rule's name for a message; "" for a value outside the enum. Any thread.
[[nodiscard]] std::string_view toText(TableRule rule) noexcept;
/// Every problem, in the order of TableRule. Empty = the table is served. Any thread.
[[nodiscard]] std::vector<TableProblem> checkElementTable(const ElementTable& table);

/// The tabs that share a parent. All members but `parent` are rows; so is that one. Plain data; any thread.
struct TabGroup {
    std::optional<std::size_t> parent;
    std::vector<std::size_t> tabs;
    std::size_t defaultTab = 0;
};

/// Built once from a table that has no problem; immutable afterwards, so any thread reads it.
/// An element is a row, or a tooltip that is derived from one: the tooltips follow all rows, in row order.
class ElementModel {
public:
    explicit ElementModel(const ElementTable& table);

    // All below: any thread.
    [[nodiscard]] std::span<const ElementRow> rows() const noexcept;
    [[nodiscard]] std::size_t elementCount() const noexcept;                     // rows, then the derived tooltips
    [[nodiscard]] std::size_t rowOfElement(std::size_t element) const noexcept;  // a tooltip: the row that has it
    [[nodiscard]] std::optional<std::size_t> elementNamed(std::string_view id) const noexcept;
    [[nodiscard]] std::optional<std::size_t> parentRow(std::size_t row) const noexcept;
    [[nodiscard]] std::span<const TabGroup> tabGroups() const noexcept;
    [[nodiscard]] std::optional<std::size_t> topLevelGroup() const noexcept;  // its state is `selectedTab`
    [[nodiscard]] std::span<const std::size_t> panels() const noexcept;       // in drawing order, lowest first
    [[nodiscard]] std::optional<std::size_t> panelAround(std::size_t row) const noexcept;  // the innermost; a row
    [[nodiscard]] std::optional<std::size_t> browserRow() const noexcept;
    [[nodiscard]] PresentationSchema schemaDocument(std::int64_t generation) const;
    [[nodiscard]] PresentationCapabilities capabilityDocument() const;

private:
    struct Internals;  // the private helpers, defined in the .cpp

    ElementTable table_;
    std::vector<std::optional<std::size_t>> parents_;       // by row
    std::vector<std::optional<std::size_t>> panelsAround_;  // by row
    std::vector<std::size_t> tooltipRows_;                  // element rows().size() + i is the tooltip of this row
    std::map<std::string, std::size_t, std::less<>> elementsByName_;
    std::vector<TabGroup> tabGroups_;
    std::optional<std::size_t> topLevelGroup_;
    std::vector<std::size_t> panels_;
    std::optional<std::size_t> browserRow_;
};

}  // namespace Krate::Plugins::Presentation
