#pragma once

// ==============================================================================
// Profundum - the element table and schema of the Presentation API (Krate Demo Phase 11)
// ==============================================================================
// Spec: specs/krate-demo-phase11/spec.md (DS2, FR-009, FR-011 to FR-018)
// Plan: specs/krate-demo-phase11/plan.md (section 3.2)
//
// One declared table of 147 rows (tabs, sections, controls, popups, regions); the 128 tooltips are derived from it.
// Everything here is a pure function over that table.
//
// Compiled only when KRATE_PRESENTATION_API is ON (Windows presentation builds, never a product build).
// ==============================================================================

#if KRATE_PRESENTATION_API

#include "presentation/presentation_contract.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace Profundum {

namespace Presentation = Krate::Plugins::Presentation;

enum class ViewKeyKind : std::uint8_t { ControlTag, SessionTag, CustomView, Label };
enum class ViewClass : std::uint8_t {
    Container, SegmentButton, ArcKnob, OffsetRingKnob, BipolarSlider, MorphIndicatorSlider, ParamDisplay, AdsrDisplay,
    OptionMenu, TextButton, TextEdit, TextLabel, CustomView
};

struct ViewKey {              // DS2; never leaves the plugin
    std::string_view anchor;  // nearest labelled ancestor, "" when none
    ViewKeyKind kind;
    std::int32_t tag;       // ControlTag, SessionTag
    std::string_view name;  // CustomView, Label
    ViewClass viewClass;
};

enum class RectSource : std::uint8_t { OwnView, StripSegment, UnionOfChildren };

struct PresentationRow {
    std::string_view id;
    Presentation::ElementType type;
    std::string_view parent;                 // "" = none
    std::string_view label, description;     // "" = taken from the parameter text of `parameters[0]`
    std::array<std::int32_t, 7> parameters;  // VST IDs, -1 = unused; 7 only for the ADSRDisplay
    std::optional<bool> defaultSelected;     // tabs
    RectSource rectSource;
    std::uint8_t segment;  // StripSegment
    ViewKey key;           // unused for UnionOfChildren
};

inline constexpr std::size_t kNumPresentationRows = 147;      // 5 + 14 + 96 + 14 + 18
inline constexpr std::size_t kNumPresentationTooltips = 128;  // one per control, popup and region
inline constexpr std::size_t kNumPresentationElements = 275;
inline constexpr std::int64_t kPresentationSchemaRevision = 1;  // FR-017

[[nodiscard]] std::span<const PresentationRow> presentationRows() noexcept;
[[nodiscard]] Presentation::PresentationSchema buildPresentationSchema(std::int64_t generation);
[[nodiscard]] Presentation::PresentationCapabilities presentationCapabilities();
/// Element index: 0..146 a row, 147..274 the tooltip of a control, popup or region; nullopt when unknown.
[[nodiscard]] std::optional<std::size_t> findPresentationElement(std::string_view id) noexcept;

}  // namespace Profundum

#endif  // KRATE_PRESENTATION_API
