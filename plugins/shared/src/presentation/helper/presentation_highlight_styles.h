#pragma once

// ==============================================================================
// Presentation helper - the looks of a highlight (Krate Demo Phase 23)
// ==============================================================================
// Spec: specs/krate-demo-phase23/spec.md (FR-001, FR-003, FR-005)
// Plan: specs/krate-demo-phase23/plan.md (section 3.1)
//
// Which styles there are, and what each draws at one moment. Pure data and arithmetic: no view, no clock.
//
// Thread: any; everything here is pure.
// ==============================================================================

#include <chrono>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace Krate::Plugins::Presentation {

/// How a highlight is drawn. Before lane S23 all of them; afterwards the chosen look, the kept ones and the two fills.
enum class HighlightLook : std::uint8_t { Frame, Spotlight, Glow, Snap, Tint, MeasureDark, MeasureLight };

/// Plain data; any thread.
struct HighlightStyle {
    std::string_view name;  // the contract's
    HighlightLook look;
};

/// `demo_focus` first. The provider declares exactly these names.
[[nodiscard]] std::span<const HighlightStyle> highlightStyles() noexcept;
/// An index into highlightStyles().
[[nodiscard]] std::optional<std::uint8_t> highlightStyleNamed(std::string_view name) noexcept;

/// What to draw at one moment. Sizes in design units. Plain data; any thread.
struct HighlightDrawing {
    double frameWidth = 0.0;   // 0 = no frame
    double frameOutset = 0.0;  // `snap`: how far outside the element the frame still is
    double haloWidth = 0.0;    // `glow`
    double tint = 0.0;         // 0 to 1, over the element
    double shade = 0.0;        // 0 to 1, over everything else
    bool moving = false;
};
[[nodiscard]] HighlightDrawing highlightDrawingAt(HighlightLook look, std::chrono::nanoseconds sinceStart) noexcept;
/// The farthest that the look ever draws outside the element: 12 for `glow`, 44 for `snap`, else 0.
[[nodiscard]] double highlightReach(HighlightLook look) noexcept;

}  // namespace Krate::Plugins::Presentation
