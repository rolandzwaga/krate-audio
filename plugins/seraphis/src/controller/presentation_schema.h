#pragma once

// ==============================================================================
// Seraphis - the element table and schema of the Presentation API (Krate Demo Phase 13)
// ==============================================================================
// Spec: specs/krate-demo-phase13/spec.md (FR-009, FR-011 to FR-018)
// Plan: specs/krate-demo-phase13/plan.md (section 3.2, PD2, PD3)
//
// One declared table of 128 rows (the panel, tabs, controls, popups, regions); the 117 tooltips are derived from it.
// Everything here is a pure function over that table.
//
// Compiled only when KRATE_PRESENTATION_API is ON (Windows presentation builds, never a product build).
// ==============================================================================

#if KRATE_PRESENTATION_API

#include "presentation/presentation_contract.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace Seraphis {

namespace Presentation = Krate::Plugins::Presentation;

/// Where a view lies. Page0..Page6 are the drawer's pages in the order of DrawerContainer::tabPage.
enum class ViewPlace : std::uint8_t { Surface, Drawer, Page0, Page1, Page2, Page3, Page4, Page5, Page6 };
enum class ViewKeyKind : std::uint8_t { ControlTag, SessionTag, ViewType };
/// Views without a tag, found by their C++ class.
enum class ViewType : std::uint8_t { None, CloudView, DrawerContainer, ZoomOptionMenu, UpdateCheckButton };

struct ViewKey {  // never leaves the plugin
    ViewPlace place;
    ViewKeyKind kind;
    std::int32_t tag;  // ControlTag: a ParamID; SessionTag: a session tag of ui/edit_sub_controller.h
    ViewType type;
};

struct PresentationRow {
    std::string_view id;
    Presentation::ElementType type;
    std::string_view parent;              // "" = none
    std::string_view label, description;  // "" = the text of `parameter`
    std::int32_t parameter;               // VST ID, -1 = none; at most one per view (FR-013)
    int segment;                          // tabs: page number and segment of the strip; else -1
    bool hasTooltip;
    ViewKey key;
};

inline constexpr std::size_t kNumPresentationRows = 128;  // 1 panel, 7 tabs, 96 controls, 15 popups, 9 regions
inline constexpr std::size_t kNumPresentationTooltips = 117;
inline constexpr std::size_t kNumPresentationElements = 245;
inline constexpr std::int64_t kPresentationSchemaRevision = 1;  // FR-018

[[nodiscard]] std::span<const PresentationRow> presentationRows() noexcept;
/// The rows with a tooltip, in row order: element 128 + i is the tooltip of row tooltipRows()[i].
[[nodiscard]] std::span<const std::uint16_t> tooltipRows() noexcept;
/// An element's own row, or its parent's for a tooltip.
[[nodiscard]] std::size_t rowOfElement(std::size_t element) noexcept;
/// Element index: 0..127 a row, 128..244 a tooltip; nullopt when unknown.
[[nodiscard]] std::optional<std::size_t> findPresentationElement(std::string_view id) noexcept;
[[nodiscard]] Presentation::PresentationSchema buildPresentationSchema(std::int64_t generation);
[[nodiscard]] Presentation::PresentationCapabilities presentationCapabilities();

}  // namespace Seraphis

#endif  // KRATE_PRESENTATION_API
