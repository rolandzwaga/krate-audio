// ==============================================================================
// Presentation helper - the looks of a highlight (Krate Demo Phase 23, plan section 3.1)
// ==============================================================================
// Placeholder of T020 with the behaviour of Phase 17: one style, a 2-unit frame that never moves. T060 adds the others.
// ==============================================================================

#include "presentation/helper/presentation_highlight_styles.h"

#include <algorithm>
#include <array>

namespace Krate::Plugins::Presentation {

namespace {

constexpr std::array<HighlightStyle, 1> kStyles{{{.name = "demo_focus", .look = HighlightLook::Frame}}};

constexpr double kFrameWidth = 2.0;

}  // namespace

std::span<const HighlightStyle> highlightStyles() noexcept { return kStyles; }

std::optional<std::uint8_t> highlightStyleNamed(std::string_view name) noexcept {
    const auto style = std::ranges::find(kStyles, name, &HighlightStyle::name);
    if (style == kStyles.end()) {
        return std::nullopt;
    }
    return static_cast<std::uint8_t>(style - kStyles.begin());
}

HighlightDrawing highlightDrawingAt(HighlightLook /*look*/, std::chrono::nanoseconds /*sinceStart*/) noexcept {
    return {.frameWidth = kFrameWidth};
}

double highlightReach(HighlightLook /*look*/) noexcept { return 0.0; }

}  // namespace Krate::Plugins::Presentation
