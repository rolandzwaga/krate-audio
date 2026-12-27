// ==============================================================================
// Presentation helper - the looks of a highlight (Krate Demo Phase 23, plan section 3.1)
// ==============================================================================

#include "presentation/helper/presentation_highlight_styles.h"

#include <algorithm>
#include <array>

namespace Krate::Plugins::Presentation {

namespace {

using std::chrono::milliseconds;
using std::chrono::nanoseconds;

constexpr std::array<HighlightStyle, 7> kStyles{{
    {.name = "demo_focus", .look = HighlightLook::Frame},  // until the user has chosen a look (lane S23)
    {.name = "spotlight", .look = HighlightLook::Spotlight},
    {.name = "glow", .look = HighlightLook::Glow},
    {.name = "snap", .look = HighlightLook::Snap},
    {.name = "tint", .look = HighlightLook::Tint},
    {.name = "measure_dark", .look = HighlightLook::MeasureDark},
    {.name = "measure_light", .look = HighlightLook::MeasureLight},
}};

// The sizes and times of FR-001, in design units of the editor. No movement may be longer than 600 ms (FR-003).
constexpr double kFocusFrameWidth = 2.0;

constexpr double kSpotlightFrameWidth = 3.0;
constexpr double kSpotlightShade = 0.55;
constexpr milliseconds kSpotlightTime{300};

constexpr double kGlowFrameWidth = 4.0;
constexpr double kGlowHaloWidth = 12.0;
constexpr milliseconds kGlowTime{300};

constexpr double kSnapFrameWidth = 4.0;
constexpr double kSnapOutset = 40.0;
constexpr milliseconds kSnapTime{400};

constexpr double kTintFrameWidth = 4.0;
constexpr double kTintAtStart = 0.45;
constexpr double kTintAtEnd = 0.20;
constexpr milliseconds kTintTime{500};

/// Linear from `first` to `last` over `length`. Both ends are returned as they are, not computed.
[[nodiscard]] constexpr double valueAt(nanoseconds sinceStart, nanoseconds length, double first, double last) noexcept {
    if (sinceStart <= nanoseconds::zero()) {
        return first;
    }
    if (sinceStart >= length) {
        return last;
    }
    const double part = static_cast<double>(sinceStart.count()) / static_cast<double>(length.count());
    return first + ((last - first) * part);
}

}  // namespace

std::span<const HighlightStyle> highlightStyles() noexcept { return kStyles; }

std::optional<std::uint8_t> highlightStyleNamed(std::string_view name) noexcept {
    const auto style = std::ranges::find(kStyles, name, &HighlightStyle::name);
    if (style == kStyles.end()) {
        return std::nullopt;
    }
    return static_cast<std::uint8_t>(style - kStyles.begin());
}

HighlightDrawing highlightDrawingAt(HighlightLook look, std::chrono::nanoseconds sinceStart) noexcept {
    switch (look) {
        case HighlightLook::Frame:
            return {.frameWidth = kFocusFrameWidth};
        case HighlightLook::Spotlight:
            return {.frameWidth = kSpotlightFrameWidth,
                    .shade = valueAt(sinceStart, kSpotlightTime, 0.0, kSpotlightShade),
                    .moving = sinceStart < kSpotlightTime};
        case HighlightLook::Glow:
            return {.frameWidth = kGlowFrameWidth,
                    .haloWidth = valueAt(sinceStart, kGlowTime, 0.0, kGlowHaloWidth),
                    .moving = sinceStart < kGlowTime};
        case HighlightLook::Snap:
            return {.frameWidth = kSnapFrameWidth,
                    .frameOutset = valueAt(sinceStart, kSnapTime, kSnapOutset, 0.0),
                    .moving = sinceStart < kSnapTime};
        case HighlightLook::Tint:
            return {.frameWidth = kTintFrameWidth,
                    .tint = valueAt(sinceStart, kTintTime, kTintAtStart, kTintAtEnd),
                    .moving = sinceStart < kTintTime};
        case HighlightLook::MeasureDark:
        case HighlightLook::MeasureLight:
            break;  // only the fill of the element, which the view draws
    }
    return {};
}

double highlightReach(HighlightLook look) noexcept {
    switch (look) {
        case HighlightLook::Glow:
            return kGlowHaloWidth;
        case HighlightLook::Snap:
            return kSnapOutset + kSnapFrameWidth;
        case HighlightLook::Frame:
        case HighlightLook::Spotlight:
        case HighlightLook::Tint:
        case HighlightLook::MeasureDark:
        case HighlightLook::MeasureLight:
            break;
    }
    return 0.0;
}

}  // namespace Krate::Plugins::Presentation
