#pragma once

// ==============================================================================
// Presentation look probe: how a highlight looks in the drawn editor (Krate Demo Phase 23, SC-018, SC-020, SC-021)
// ==============================================================================
// The bodies that the look cases of every plugin share. Each one draws the editor off screen, through hooks, and judges
// the pixels. All numbers of the criteria stand here and nowhere else.
//
//   checkHighlightLooks    SC-018: each look at 0, 150, 300 and 600 ms, its rest until 5000 ms, and the clearing
//   checkMeasuringStyles   SC-020: the dark and the light fill, at every zoom step and content scale
//   checkHighlightPairs    SC-021: two highlights at once, side by side and one inside the other
//   checkChangedStyles     SC-021: another style on a highlighted element is reported and drawn
//   checkCoveringViews     SC-021: a menu or a tooltip looks the same with and without a highlight below it
//   checkPartialRedraw     plan section 7.2: drawing a part of the frame once more changes nothing
//
// This header includes no header of a plugin, of the shared presentation helper or of the fixture. So the expected
// numbers come from the spec and never from the code under test.
//
// Before a call the editor is open, the elements show, nothing is highlighted, and the presentation clock stands still.
// Afterwards nothing is highlighted and the zoom is 100 %. UI thread only.
// ==============================================================================

#include "presentation_conformance_highlight.h"

#include "vstgui/lib/ccolor.h"
#include "vstgui/lib/crect.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace Krate::TestSupport {

// ==============================================================================
// What a caller gives
// ==============================================================================

/// The frame's design area, drawn off screen.
struct LookPicture {
    int width = 0;  // pixels
    int height = 0;
    std::vector<VSTGUI::CColor> pixels;  // row by row from the top left
};

/// A hook that a check uses must not be empty. Rectangles are in design units.
struct HighlightLookHooks {
    /// The whole frame with its overlays, at so many pixels per design unit.
    std::function<LookPicture(double scale)> render;
    /// The same, and then, onto the same bitmap, once more with every child's clip bounded by `part`, as a container does
    /// for an update region.
    std::function<LookPicture(double scale, const VSTGUI::CRect& part)> renderWithPartAgain;
    std::function<void(std::chrono::milliseconds)> advanceClock;  // the presentation clock, without a tick
    std::function<void()> tick;
    /// Highlights persistently, with ticks until the operation has completed. The clock does not move meanwhile.
    std::function<void(const std::string& elementId, const std::string& style)> highlight;
    std::function<void()> clear;  // clear_all_highlights, with ticks until it has completed
    std::function<std::optional<std::string>(const std::string& elementId)> reportedStyle;
    std::function<VSTGUI::CRect(const std::string& elementId)> elementRect;  // from the live views
    std::function<std::size_t()> overlayViews;     // the views in the frame that draw a highlight or its darkness
    std::function<std::uint64_t()> overlayRedraws;  // how often a redraw was asked for
    std::variant<std::monostate, NoZoom, ZoomHooks> zoom;
};

/// The four looks of FR-001 by what they draw.
enum class LookDrawing : std::uint8_t {
    Shade,         // `spotlight`
    Halo,          // `glow`
    ClosingFrame,  // `snap`
    Tint           // `tint`
};

/// One style that the plugin declares, and the look that it must have.
struct JudgedLook {
    std::string_view style;
    LookDrawing drawing;
};

/// Elements that show at the same time.
struct HighlightPairs {
    std::pair<std::string, std::string> sideBySide;
    std::pair<std::string, std::string> nested;  // the outer one first
};

/// A view that stays above every highlight: an open menu, a tooltip, the preset browser.
struct CoveringView {
    std::string name;          // for the text of a failure
    std::string elementBelow;  // the view covers a part of this element's edge
    std::function<void()> show, hide;  // return when the view is drawn fully, or is gone
    std::function<VSTGUI::CRect()> rect;  // its opaque part, asked while it shows
};

namespace detail::LookPart {

using std::chrono::milliseconds;

// ==============================================================================
// The numbers (FR-001, FR-003, FR-027, SC-018, SC-020, SC-021)
// ==============================================================================

inline constexpr VSTGUI::CColor kFrameColor(0x40, 0xE0, 0xFF);
inline constexpr VSTGUI::CColor kShadeColor(0x00, 0x00, 0x00);

inline constexpr double kShadeFrameWidth = 3.0;  // design units
inline constexpr double kFrameWidth = 4.0;       // of the three other looks
inline constexpr double kShadeAmount = 0.55;
inline constexpr double kHaloWidth = 12.0;
inline constexpr double kFirstOutset = 40.0;  // of the closing frame
inline constexpr double kFirstTint = 0.45;
inline constexpr double kLastTint = 0.20;

// The times after the start at which a look is judged. From kRest on nothing moves.
inline constexpr milliseconds kEarly{150};
inline constexpr milliseconds kLate{300};
inline constexpr milliseconds kRest{600};
inline constexpr milliseconds kStillAtRest{2500};
inline constexpr milliseconds kLongAtRest{5000};

inline constexpr int kColorTolerance = 2;        // of 255 code values
inline constexpr int kPlaceTolerance = 1;        // pixels
inline constexpr int kFrameDifference = 60;      // a pixel of the frame differs by more than this
inline constexpr double kFrameShare = 0.95;      // of the frame's pixels
/// How well an amount can be read from a dark picture, where one code value is up to 2 % of a pixel.
inline constexpr double kAmountTolerance = 0.02;

inline constexpr double kDarkLuma = 40.0;    // at most, in the dark picture
inline constexpr double kLightLuma = 215.0;  // at least, in the light one
inline constexpr double kFilledShare = 0.98;

inline constexpr std::string_view kMeasureDark = "measure_dark";
inline constexpr std::string_view kMeasureLight = "measure_light";

inline constexpr double kPartWidth = 30.0;  // design units
inline constexpr double kPartHeight = 20.0;
inline constexpr int kPartZoomPercent = 125;

// ==============================================================================
// Places
// ==============================================================================

/// Half-open, in pixels.
struct PixelBox {
    int left = 0;
    int top = 0;
    int right = 0;
    int bottom = 0;

    [[nodiscard]] bool contains(int x, int y) const { return x >= left && x < right && y >= top && y < bottom; }
    [[nodiscard]] bool contains(const PixelBox& other) const {
        return other.left >= left && other.top >= top && other.right <= right && other.bottom <= bottom;
    }
    [[nodiscard]] bool overlaps(const PixelBox& other) const {
        return left < other.right && other.left < right && top < other.bottom && other.top < bottom;
    }
    [[nodiscard]] bool isEmpty() const { return left >= right || top >= bottom; }
    [[nodiscard]] PixelBox grownBy(int pixels) const {
        return {.left = left - pixels, .top = top - pixels, .right = right + pixels, .bottom = bottom + pixels};
    }
};

[[nodiscard]] inline int toPixels(double designUnits, double scale) {
    return static_cast<int>(std::lround(designUnits * scale));
}

/// Each edge at the nearest border between two pixels.
[[nodiscard]] inline PixelBox nearestPixels(const VSTGUI::CRect& rect, double scale) {
    return {.left = toPixels(rect.left, scale),
            .top = toPixels(rect.top, scale),
            .right = toPixels(rect.right, scale),
            .bottom = toPixels(rect.bottom, scale)};
}

/// What a sum of origins may leave on a coordinate that is a whole number.
inline constexpr double kWholeNumber = 1e-6;

/// The pixels that lie in the rectangle with their whole area.
[[nodiscard]] inline PixelBox coveredPixels(const VSTGUI::CRect& rect, double scale) {
    const auto up = [scale](double edge) { return static_cast<int>(std::ceil((edge * scale) - kWholeNumber)); };
    const auto down = [scale](double edge) { return static_cast<int>(std::floor((edge * scale) + kWholeNumber)); };
    return {.left = up(rect.left), .top = up(rect.top), .right = down(rect.right), .bottom = down(rect.bottom)};
}

/// The pixels of which any part lies in the rectangle.
[[nodiscard]] inline PixelBox touchedPixels(const VSTGUI::CRect& rect, double scale) {
    const auto up = [scale](double edge) { return static_cast<int>(std::ceil((edge * scale) - kWholeNumber)); };
    const auto down = [scale](double edge) { return static_cast<int>(std::floor((edge * scale) + kWholeNumber)); };
    return {.left = down(rect.left), .top = down(rect.top), .right = up(rect.right), .bottom = up(rect.bottom)};
}

[[nodiscard]] inline PixelBox boxOf(const LookPicture& picture) {
    return {.left = 0, .top = 0, .right = picture.width, .bottom = picture.height};
}

// ==============================================================================
// Pixels
// ==============================================================================

[[nodiscard]] inline const VSTGUI::CColor& colorAt(const LookPicture& picture, int x, int y) {
    return picture.pixels[(static_cast<std::size_t>(y) * static_cast<std::size_t>(picture.width)) +
                          static_cast<std::size_t>(x)];
}

[[nodiscard]] inline std::array<int, 3> channelsOf(const VSTGUI::CColor& color) {
    return {color.red, color.green, color.blue};
}

/// The largest difference of a channel. The editor is opaque, so alpha says nothing.
[[nodiscard]] inline int differenceOf(const VSTGUI::CColor& a, const VSTGUI::CColor& b) {
    return std::max({std::abs(a.red - b.red), std::abs(a.green - b.green), std::abs(a.blue - b.blue)});
}

[[nodiscard]] inline double lumaOf(const VSTGUI::CColor& color) {
    return (0.2126 * color.red) + (0.7152 * color.green) + (0.0722 * color.blue);
}

inline void requireComparable(const LookPicture& a, const LookPicture& b) {
    REQUIRE(a.width > 0);
    REQUIRE(a.height > 0);
    REQUIRE(a.width == b.width);
    REQUIRE(a.height == b.height);
    REQUIRE(a.pixels.size() == static_cast<std::size_t>(a.width) * static_cast<std::size_t>(a.height));
    REQUIRE(b.pixels.size() == a.pixels.size());
}

/// Every pixel of the picture, for the masks below.
[[nodiscard]] inline bool everywhere(int /*x*/, int /*y*/) { return true; }

[[nodiscard]] inline auto outsideOf(const PixelBox& box) {
    return [box](int x, int y) { return !box.contains(x, y); };
}

/// The pixels with `mask(x, y)` that differ by more than `tolerance` in a channel.
template <class Mask>
[[nodiscard]] std::size_t changedPixels(const LookPicture& a, const LookPicture& b, const Mask& mask,
                                        int tolerance = kColorTolerance) {
    requireComparable(a, b);
    std::size_t changed = 0;
    for (int y = 0; y < a.height; ++y) {
        for (int x = 0; x < a.width; ++x) {
            if (differenceOf(colorAt(a, x, y), colorAt(b, x, y)) > tolerance && mask(x, y)) {
                ++changed;
            }
        }
    }
    return changed;
}

[[nodiscard]] inline std::size_t changedPixels(const LookPicture& a, const LookPicture& b) {
    return changedPixels(a, b, everywhere);
}

/// The smallest box around the pixels for which `matches(x, y)` holds; empty when there is none.
template <class Matches>
[[nodiscard]] PixelBox boxAround(const LookPicture& picture, const Matches& matches) {
    PixelBox box{.left = picture.width, .top = picture.height, .right = 0, .bottom = 0};
    for (int y = 0; y < picture.height; ++y) {
        for (int x = 0; x < picture.width; ++x) {
            if (matches(x, y)) {
                box.left = std::min(box.left, x);
                box.top = std::min(box.top, y);
                box.right = std::max(box.right, x + 1);
                box.bottom = std::max(box.bottom, y + 1);
            }
        }
    }
    return box;
}

/// How much of `color` lies over the pixels with `mask(x, y)`: 0 = none, 1 = only that colour.
template <class Mask>
[[nodiscard]] double amountOf(const VSTGUI::CColor& color, const LookPicture& before, const LookPicture& now,
                              const Mask& mask) {
    requireComparable(before, now);
    const std::array<int, 3> full = channelsOf(color);
    double part = 0.0;
    double whole = 0.0;
    for (int y = 0; y < before.height; ++y) {
        for (int x = 0; x < before.width; ++x) {
            if (!mask(x, y)) {
                continue;
            }
            const std::array<int, 3> was = channelsOf(colorAt(before, x, y));
            const std::array<int, 3> is = channelsOf(colorAt(now, x, y));
            for (std::size_t i = 0; i < full.size(); ++i) {
                const double distance = full.at(i) - was.at(i);
                part += (is.at(i) - was.at(i)) * distance;
                whole += distance * distance;
            }
        }
    }
    REQUIRE(whole > 0.0);  // else the picture has this colour already and cannot show an amount
    return part / whole;
}

/// The pixels with `mask(x, y)` that are not what `amount` of `color` makes of them.
template <class Mask>
[[nodiscard]] std::size_t wrongMixes(const VSTGUI::CColor& color, double amount, const LookPicture& before,
                                     const LookPicture& now, const Mask& mask) {
    requireComparable(before, now);
    const std::array<int, 3> full = channelsOf(color);
    std::size_t wrong = 0;
    for (int y = 0; y < before.height; ++y) {
        for (int x = 0; x < before.width; ++x) {
            if (!mask(x, y)) {
                continue;
            }
            const std::array<int, 3> was = channelsOf(colorAt(before, x, y));
            const std::array<int, 3> is = channelsOf(colorAt(now, x, y));
            bool right = true;
            for (std::size_t i = 0; i < full.size(); ++i) {
                const double expected = was.at(i) + ((full.at(i) - was.at(i)) * amount);
                right = right && std::abs(is.at(i) - expected) <= kColorTolerance;
            }
            wrong += right ? 0 : 1;
        }
    }
    return wrong;
}

/// This amount of the colour, everywhere in the mask, and enough of it to be seen.
template <class Mask>
void checkMix(const VSTGUI::CColor& color, double amount, const LookPicture& before, const LookPicture& now,
              const Mask& mask) {
    CHECK(changedPixels(before, now, mask) > 0U);
    CHECK(wrongMixes(color, amount, before, now, mask) == 0U);
}

// ==============================================================================
// The hooks, as steps
// ==============================================================================

inline void passTime(const HighlightLookHooks& hooks, milliseconds duration) {
    hooks.advanceClock(duration);
    hooks.tick();
}

inline void highlightUntilRest(const HighlightLookHooks& hooks, const std::string& elementId, std::string_view style) {
    hooks.highlight(elementId, std::string(style));
    passTime(hooks, kRest);
}

inline void useScale(const HighlightLookHooks& hooks, int percent, double contentScale) {
    if (const auto* const zoom = std::get_if<ZoomHooks>(&hooks.zoom); zoom != nullptr) {
        zoom->setZoom(percent);
        zoom->setContentScale(contentScale);
        hooks.tick();
    }
}

[[nodiscard]] inline bool hasZoom(const HighlightLookHooks& hooks) {
    REQUIRE_FALSE(std::holds_alternative<std::monostate>(hooks.zoom));  // the caller says NoZoom when there is none
    return std::holds_alternative<ZoomHooks>(hooks.zoom);
}

/// The element in a picture at scale 1.
[[nodiscard]] inline PixelBox elementBox(const HighlightLookHooks& hooks, const std::string& elementId,
                                         const LookPicture& picture) {
    const PixelBox box = nearestPixels(hooks.elementRect(elementId), 1.0);
    REQUIRE(boxOf(picture).contains(box));
    return box;
}

// ==============================================================================
// The frame of a look
// ==============================================================================

[[nodiscard]] constexpr double frameWidthOf(LookDrawing drawing) {
    return drawing == LookDrawing::Shade ? kShadeFrameWidth : kFrameWidth;
}

/// One highlight at rest. Its frame lies just inside the element's edge.
struct RestingLook {
    PixelBox element;
    LookDrawing drawing;

    [[nodiscard]] int frameWidth() const { return toPixels(frameWidthOf(drawing), 1.0); }
    [[nodiscard]] bool isFrame(int x, int y) const {
        return element.contains(x, y) && !element.grownBy(-frameWidth()).contains(x, y);
    }
    [[nodiscard]] bool isHalo(int x, int y) const {
        return drawing == LookDrawing::Halo && !element.contains(x, y) &&
               element.grownBy(toPixels(kHaloWidth, 1.0)).contains(x, y);
    }
    /// Inside the frame, without the pixels next to it.
    [[nodiscard]] PixelBox inner() const { return element.grownBy(-(frameWidth() + kPlaceTolerance)); }
};

/// The 95 % bar of SC-018 for the frame's pixels that `isLeftOut(x, y)` does not name.
template <class IsLeftOut>
void checkFrame(const LookPicture& before, const LookPicture& now, const RestingLook& look,
                const IsLeftOut& isLeftOut) {
    requireComparable(before, now);
    std::size_t judged = 0;
    std::size_t different = 0;
    for (int y = look.element.top; y < look.element.bottom; ++y) {
        for (int x = look.element.left; x < look.element.right; ++x) {
            if (!look.isFrame(x, y) || isLeftOut(x, y)) {
                continue;
            }
            ++judged;
            different += differenceOf(colorAt(before, x, y), colorAt(now, x, y)) > kFrameDifference ? 1 : 0;
        }
    }
    CAPTURE(judged, different);
    REQUIRE(judged > 0U);
    CHECK(static_cast<double>(different) >= kFrameShare * static_cast<double>(judged));
}

inline void checkFrame(const LookPicture& before, const LookPicture& now, const RestingLook& look) {
    checkFrame(before, now, look, [](int, int) { return false; });
}

// ==============================================================================
// SC-018: a look over time
// ==============================================================================

/// One element with one look, drawn at the times of the spec's table.
struct LookOverTime {
    LookPicture before, atStart, atEarly, atLate, atRest;
};

/// How far the drawing goes beyond the element, in pixels, for each side of the element that has more room than that:
/// left, top, right, bottom. REQUIREs two such sides.
[[nodiscard]] inline std::vector<int> reachOf(const LookPicture& before, const LookPicture& now,
                                              const PixelBox& element, double farthest) {
    requireComparable(before, now);
    const PixelBox drawn = boxAround(now, [&before, &now](int x, int y) {
        return differenceOf(colorAt(before, x, y), colorAt(now, x, y)) > kColorTolerance;
    });
    REQUIRE_FALSE(drawn.isEmpty());
    const int room = toPixels(farthest, 1.0) + kPlaceTolerance + 1;
    std::vector<int> reach;
    if (element.left >= room) {
        reach.push_back(element.left - drawn.left);
    }
    if (element.top >= room) {
        reach.push_back(element.top - drawn.top);
    }
    if (now.width - element.right >= room) {
        reach.push_back(drawn.right - element.right);
    }
    if (now.height - element.bottom >= room) {
        reach.push_back(drawn.bottom - element.bottom);
    }
    REQUIRE(reach.size() >= 2U);  // the caller chose an element too near to the editor's edge
    return reach;
}

inline void checkReachIs(const std::vector<int>& reach, double expected) {
    CAPTURE(reach, expected);
    CHECK(std::all_of(reach.begin(), reach.end(), [expected](int side) {
        return std::abs(side - toPixels(expected, 1.0)) <= kPlaceTolerance;
    }));
}

/// On every side, by more than the tolerance of a place.
inline void checkReachIsLess(const std::vector<int>& reach, const std::vector<int>& other) {
    CAPTURE(reach, other);
    REQUIRE(reach.size() == other.size());
    CHECK(std::equal(reach.begin(), reach.end(), other.begin(),
                     [](int side, int otherSide) { return side < otherSide - kPlaceTolerance; }));
}

inline void checkShadeOverTime(const LookOverTime& seen, const RestingLook& look) {
    const auto outside = outsideOf(look.element.grownBy(kPlaceTolerance));
    CHECK(changedPixels(seen.before, seen.atStart, outside) == 0U);

    const double early = amountOf(kShadeColor, seen.before, seen.atEarly, outside);
    CAPTURE(early);
    CHECK(early > kAmountTolerance);
    CHECK(early < kShadeAmount - kAmountTolerance);
    checkMix(kShadeColor, early, seen.before, seen.atEarly, outside);

    checkMix(kShadeColor, kShadeAmount, seen.before, seen.atLate, outside);
    checkMix(kShadeColor, kShadeAmount, seen.before, seen.atRest, outside);
    CHECK(changedPixels(seen.atLate, seen.atRest) == 0U);

    const PixelBox inner = look.inner();
    const auto inside = [&inner](int x, int y) { return inner.contains(x, y); };
    for (const LookPicture* const picture : {&seen.atStart, &seen.atEarly, &seen.atLate}) {
        CHECK(changedPixels(seen.before, *picture, inside) == 0U);
    }
}

inline void checkHaloOverTime(const LookOverTime& seen, const RestingLook& look) {
    CHECK(changedPixels(seen.before, seen.atStart, outsideOf(look.element.grownBy(kPlaceTolerance))) == 0U);

    const std::vector<int> atStart = reachOf(seen.before, seen.atStart, look.element, kHaloWidth);
    const std::vector<int> atEarly = reachOf(seen.before, seen.atEarly, look.element, kHaloWidth);
    const std::vector<int> atLate = reachOf(seen.before, seen.atLate, look.element, kHaloWidth);
    checkReachIsLess(atStart, atEarly);
    checkReachIsLess(atEarly, atLate);
    checkReachIs(atLate, kHaloWidth);  // so nothing has changed beyond it
    CHECK(changedPixels(seen.atLate, seen.atRest) == 0U);
}

inline void checkClosingFrameOverTime(const LookOverTime& seen, const RestingLook& look) {
    const std::vector<int> atStart = reachOf(seen.before, seen.atStart, look.element, kFirstOutset);
    const std::vector<int> atEarly = reachOf(seen.before, seen.atEarly, look.element, kFirstOutset);
    const std::vector<int> atLate = reachOf(seen.before, seen.atLate, look.element, kFirstOutset);
    checkReachIs(atStart, kFirstOutset);
    checkReachIsLess(atEarly, atStart);
    checkReachIsLess(atLate, atEarly);
    checkReachIs(reachOf(seen.before, seen.atRest, look.element, kFirstOutset), 0.0);

    // It is a frame also while it is outside: nothing has changed within it.
    const PixelBox within = look.inner().grownBy(toPixels(kFirstOutset, 1.0));
    CHECK(changedPixels(seen.before, seen.atStart, [&within](int x, int y) { return within.contains(x, y); }) == 0U);
}

inline void checkTintOverTime(const LookOverTime& seen, const RestingLook& look) {
    const PixelBox inner = look.inner();
    const auto inside = [&inner](int x, int y) { return inner.contains(x, y); };
    const double early = amountOf(kFrameColor, seen.before, seen.atEarly, inside);
    const double late = amountOf(kFrameColor, seen.before, seen.atLate, inside);
    CAPTURE(early, late);
    CHECK(early < kFirstTint - kAmountTolerance);
    CHECK(late < early - kAmountTolerance);
    CHECK(late > kLastTint + kAmountTolerance);

    checkMix(kFrameColor, kFirstTint, seen.before, seen.atStart, inside);
    checkMix(kFrameColor, early, seen.before, seen.atEarly, inside);
    checkMix(kFrameColor, late, seen.before, seen.atLate, inside);
    checkMix(kFrameColor, kLastTint, seen.before, seen.atRest, inside);

    const auto outside = outsideOf(look.element.grownBy(kPlaceTolerance));
    for (const LookPicture* const picture : {&seen.atStart, &seen.atEarly, &seen.atLate, &seen.atRest}) {
        CHECK(changedPixels(seen.before, *picture, outside) == 0U);
    }
}

inline void checkLookOverTime(const LookOverTime& seen, const RestingLook& look) {
    REQUIRE_FALSE(look.inner().isEmpty());
    switch (look.drawing) {
        case LookDrawing::Shade: checkShadeOverTime(seen, look); break;
        case LookDrawing::Halo: checkHaloOverTime(seen, look); break;
        case LookDrawing::ClosingFrame: checkClosingFrameOverTime(seen, look); break;
        case LookDrawing::Tint: checkTintOverTime(seen, look); break;
    }

    checkFrame(seen.before, seen.atRest, look);
    if (look.drawing != LookDrawing::Tint) {
        const PixelBox inner = look.inner();
        CHECK(changedPixels(seen.before, seen.atRest, [&inner](int x, int y) { return inner.contains(x, y); }) == 0U);
    }
}

inline void checkLookOnElement(const HighlightLookHooks& hooks, const JudgedLook& judged,
                               const std::string& elementId) {
    LookOverTime seen;
    seen.before = hooks.render(1.0);
    const RestingLook look{.element = elementBox(hooks, elementId, seen.before), .drawing = judged.drawing};

    hooks.highlight(elementId, std::string(judged.style));
    seen.atStart = hooks.render(1.0);
    const std::uint64_t redrawsAtStart = hooks.overlayRedraws();
    passTime(hooks, kEarly);
    CHECK(hooks.overlayRedraws() > redrawsAtStart);  // else the window would not show the movement
    seen.atEarly = hooks.render(1.0);
    passTime(hooks, kLate - kEarly);
    seen.atLate = hooks.render(1.0);
    passTime(hooks, kRest - kLate);
    seen.atRest = hooks.render(1.0);
    checkLookOverTime(seen, look);

    const std::uint64_t redrawsAtRest = hooks.overlayRedraws();
    passTime(hooks, kStillAtRest - kRest);
    CHECK(changedPixels(seen.atRest, hooks.render(1.0), everywhere, 0) == 0U);
    passTime(hooks, kLongAtRest - kStillAtRest);
    CHECK(changedPixels(seen.atRest, hooks.render(1.0), everywhere, 0) == 0U);
    CHECK(hooks.overlayRedraws() == redrawsAtRest);

    hooks.clear();
    CHECK(changedPixels(seen.before, hooks.render(1.0)) == 0U);
    CHECK(hooks.overlayViews() == 0U);
}

// ==============================================================================
// SC-020: the measuring styles
// ==============================================================================

inline void checkMeasuringStylesOn(const HighlightLookHooks& hooks, const std::string& elementId,
                                   const LookPicture& before, double scale) {
    // Without a tick in between: a fill does not move.
    hooks.highlight(elementId, std::string(kMeasureDark));
    const LookPicture dark = hooks.render(scale);
    hooks.highlight(elementId, std::string(kMeasureLight));
    const LookPicture light = hooks.render(scale);
    hooks.clear();
    requireComparable(before, dark);
    requireComparable(dark, light);

    // At a scale such as 1.25 an edge can lie within a pixel. Such a pixel may be filled or not, but nothing between.
    const VSTGUI::CRect rect = hooks.elementRect(elementId);
    const PixelBox covered = coveredPixels(rect, scale);
    const PixelBox touched = touchedPixels(rect, scale);
    REQUIRE_FALSE(covered.isEmpty());
    REQUIRE(boxOf(dark).contains(touched));

    const auto isFilled = [&dark, &light](int x, int y) {
        return lumaOf(colorAt(dark, x, y)) <= kDarkLuma && lumaOf(colorAt(light, x, y)) >= kLightLuma;
    };
    std::size_t filled = 0;
    for (int y = covered.top; y < covered.bottom; ++y) {
        for (int x = covered.left; x < covered.right; ++x) {
            filled += isFilled(x, y) ? 1 : 0;
        }
    }
    const double all = static_cast<double>(covered.right - covered.left) * (covered.bottom - covered.top);
    CAPTURE(filled, all);
    CHECK(static_cast<double>(filled) >= kFilledShare * all);

    // Which is what a measurement reads (FR-027): a fill that is a pixel too small can still pass the 98 %.
    const PixelBox found = boxAround(dark, isFilled);
    CAPTURE(found.left, found.top, found.right, found.bottom);
    CHECK(found.contains(covered));
    CHECK(touched.contains(found));

    // No pixel outside is different, so none can cross both limits.
    CHECK(changedPixels(dark, light, outsideOf(touched)) == 0U);
    CHECK(changedPixels(before, dark, outsideOf(touched)) == 0U);
}

// ==============================================================================
// SC-021: two highlights
// ==============================================================================

inline void checkPair(const HighlightLookHooks& hooks, const JudgedLook& judged,
                      const std::pair<std::string, std::string>& elementIds) {
    const LookPicture before = hooks.render(1.0);
    const RestingLook first{.element = elementBox(hooks, elementIds.first, before), .drawing = judged.drawing};
    const RestingLook second{.element = elementBox(hooks, elementIds.second, before), .drawing = judged.drawing};
    hooks.highlight(elementIds.first, std::string(judged.style));
    hooks.highlight(elementIds.second, std::string(judged.style));
    passTime(hooks, kRest);
    const LookPicture both = hooks.render(1.0);

    // Left out is where the other one's frame or halo lies. The other one's tint is not left out: it has the frame's own
    // colour, and over an outer element it would leave nothing of the inner frame to judge.
    const auto drawnBy = [](const RestingLook& look) {
        return [&look](int x, int y) { return look.isFrame(x, y) || look.isHalo(x, y); };
    };
    {
        INFO(elementIds.first);
        checkFrame(before, both, first, drawnBy(second));
    }
    {
        INFO(elementIds.second);
        checkFrame(before, both, second, drawnBy(first));
    }

    if (judged.drawing == LookDrawing::Shade) {
        const auto isNearFrame = [](const RestingLook& look, int x, int y) {
            return look.element.grownBy(kPlaceTolerance).contains(x, y) && !look.inner().contains(x, y);
        };
        const auto isClear = [&](int x, int y) {
            return (first.element.contains(x, y) || second.element.contains(x, y)) && !isNearFrame(first, x, y) &&
                   !isNearFrame(second, x, y);
        };
        CHECK(changedPixels(before, both, isClear) == 0U);
        checkMix(kShadeColor, kShadeAmount, before, both, [&](int x, int y) {
            return !first.element.grownBy(kPlaceTolerance).contains(x, y) &&
                   !second.element.grownBy(kPlaceTolerance).contains(x, y);
        });
    }

    hooks.clear();
    CHECK(changedPixels(before, hooks.render(1.0)) == 0U);
    CHECK(hooks.overlayViews() == 0U);
}

// ==============================================================================
// The redraw of a part
// ==============================================================================

[[nodiscard]] inline VSTGUI::CRect partAt(double left, double top) {
    return {std::floor(left), std::floor(top), std::floor(left) + kPartWidth, std::floor(top) + kPartHeight};
}

/// A part that neither the element nor anything drawn around it touches: in look `spotlight` it holds the darkness only.
[[nodiscard]] inline VSTGUI::CRect partBeside(const VSTGUI::CRect& element, const VSTGUI::CRect& area) {
    constexpr double kGap = kHaloWidth + 4.0;
    const std::array<VSTGUI::CRect, 4> places{partAt(element.left - kGap - kPartWidth, element.top),
                                              partAt(element.right + kGap + 1.0, element.top),
                                              partAt(element.left, element.top - kGap - kPartHeight),
                                              partAt(element.left, element.bottom + kGap + 1.0)};
    const auto place = std::find_if(places.begin(), places.end(), [&area](const VSTGUI::CRect& candidate) {
        return candidate.left >= area.left && candidate.top >= area.top && candidate.right <= area.right &&
               candidate.bottom <= area.bottom;
    });
    REQUIRE(place != places.end());  // the caller chose an element that leaves no room on any side
    return *place;
}

/// A part with its middle on the element's left edge, or on the right one where the left has no room.
[[nodiscard]] inline VSTGUI::CRect partAcrossEdge(const VSTGUI::CRect& element, const VSTGUI::CRect& area) {
    const double half = kPartWidth / 2.0;
    const double edge = element.left - half >= area.left ? element.left : element.right;
    const double top = std::clamp(((element.top + element.bottom) - kPartHeight) / 2.0, area.top,
                                  area.bottom - kPartHeight);
    const VSTGUI::CRect part = partAt(edge - half, top);
    REQUIRE(part.left >= area.left);
    REQUIRE(part.right <= area.right);
    return part;
}

}  // namespace detail::LookPart

// ==============================================================================
// The bodies
// ==============================================================================

/// SC-018, each look on each element. An element has at least 42 design units of room on two sides, so that the closing
/// frame shows there, and is larger than its frame.
inline void checkHighlightLooks(const HighlightLookHooks& hooks, std::span<const JudgedLook> looks,
                                std::span<const std::string> elementIds) {
    REQUIRE_FALSE(looks.empty());
    REQUIRE_FALSE(elementIds.empty());
    for (const JudgedLook& look : looks) {
        for (const std::string& elementId : elementIds) {
            INFO(look.style << " on " << elementId);
            detail::LookPart::checkLookOnElement(hooks, look, elementId);
        }
    }
}

/// SC-020, at every scale of the conformance probe, or at the one scale of an editor without a zoom.
inline void checkMeasuringStyles(const HighlightLookHooks& hooks, std::span<const std::string> elementIds) {
    REQUIRE_FALSE(elementIds.empty());
    const std::span<const detail::HighlightPart::ScaleStep> all = detail::HighlightPart::kScaleSteps;
    const auto steps = detail::LookPart::hasZoom(hooks) ? all : all.first(1);
    for (const detail::HighlightPart::ScaleStep& step : steps) {
        detail::LookPart::useScale(hooks, step.percent, step.contentScale);
        const double scale = step.percent / 100.0 * step.contentScale;
        const LookPicture before = hooks.render(scale);
        for (const std::string& elementId : elementIds) {
            INFO(elementId << " at zoom " << step.percent << " %, content scale " << step.contentScale);
            detail::LookPart::checkMeasuringStylesOn(hooks, elementId, before, scale);
        }
    }
    detail::LookPart::useScale(hooks, all.front().percent, all.front().contentScale);
}

/// SC-021, two highlights of one look at once.
inline void checkHighlightPairs(const HighlightLookHooks& hooks, std::span<const JudgedLook> looks,
                                const HighlightPairs& pairs) {
    REQUIRE_FALSE(looks.empty());
    const auto pixelsOf = [&hooks](const std::string& elementId) {
        return detail::LookPart::nearestPixels(hooks.elementRect(elementId), 1.0);
    };
    REQUIRE_FALSE(pixelsOf(pairs.sideBySide.first).overlaps(pixelsOf(pairs.sideBySide.second)));
    REQUIRE(pixelsOf(pairs.nested.first).contains(pixelsOf(pairs.nested.second)));
    for (const JudgedLook& look : looks) {
        INFO(look.style);
        {
            INFO("side by side");
            detail::LookPart::checkPair(hooks, look, pairs.sideBySide);
        }
        {
            INFO("one inside the other");
            detail::LookPart::checkPair(hooks, look, pairs.nested);
        }
    }
}

/// SC-021, one style after the other on one element without a clearing: the looks, then a measuring style. Each is
/// reported, and drawn as on an element that was not highlighted before.
inline void checkChangedStyles(const HighlightLookHooks& hooks, std::span<const JudgedLook> looks,
                               const std::string& elementId) {
    REQUIRE_FALSE(looks.empty());
    std::vector<std::string> styles;
    for (const JudgedLook& look : looks) {
        styles.emplace_back(look.style);
    }
    styles.emplace_back(detail::LookPart::kMeasureDark);

    std::vector<LookPicture> alone;
    for (const std::string& style : styles) {
        detail::LookPart::highlightUntilRest(hooks, elementId, style);
        alone.push_back(hooks.render(1.0));
        hooks.clear();
    }

    detail::LookPart::highlightUntilRest(hooks, elementId, styles.front());
    for (std::size_t i = 1; i < styles.size(); ++i) {
        INFO(styles[i] << " after " << styles[i - 1] << " on " << elementId);
        detail::LookPart::highlightUntilRest(hooks, elementId, styles[i]);
        CHECK(hooks.reportedStyle(elementId) == std::optional<std::string>(styles[i]));
        const LookPicture changed = hooks.render(1.0);
        CHECK(detail::LookPart::changedPixels(changed, alone[i]) == 0U);
        CHECK(detail::LookPart::changedPixels(changed, alone[i - 1]) > 0U);
    }
    hooks.clear();
}

/// SC-021, "above": each look below each covering view.
inline void checkCoveringViews(const HighlightLookHooks& hooks, std::span<const JudgedLook> looks,
                               std::span<const CoveringView> covers) {
    REQUIRE_FALSE(looks.empty());
    REQUIRE_FALSE(covers.empty());
    for (const CoveringView& cover : covers) {
        cover.show();
        const LookPicture without = hooks.render(1.0);
        const detail::LookPart::PixelBox covered = detail::LookPart::coveredPixels(cover.rect(), 1.0);
        const detail::LookPart::PixelBox element =
            detail::LookPart::elementBox(hooks, cover.elementBelow, without);
        for (const JudgedLook& judged : looks) {
            INFO(judged.style << " below " << cover.name);
            const detail::LookPart::RestingLook look{.element = element, .drawing = judged.drawing};
            const detail::LookPart::PixelBox coveredFrame =
                detail::LookPart::boxAround(without, [&covered, &look](int x, int y) {
                    return covered.contains(x, y) && look.isFrame(x, y);
                });
            REQUIRE_FALSE(coveredFrame.isEmpty());  // else a highlight above the view would not be seen here

            detail::LookPart::highlightUntilRest(hooks, cover.elementBelow, judged.style);
            const LookPicture with = hooks.render(1.0);
            CHECK(detail::LookPart::changedPixels(
                      without, with, [&covered](int x, int y) { return covered.contains(x, y); }) == 0U);
            CHECK(detail::LookPart::changedPixels(without, with, detail::LookPart::outsideOf(covered)) > 0U);
            hooks.clear();
        }
        cover.hide();
    }
}

/// Plan section 7.2, "redraw of a part": each look at rest, a part beside the element and one across its edge, at 100 %
/// and, where there is a zoom, at 125 %. An element leaves 46 design units of width or 36 of height free on one side.
inline void checkPartialRedraw(const HighlightLookHooks& hooks, std::span<const JudgedLook> looks,
                               std::span<const std::string> elementIds) {
    REQUIRE_FALSE(looks.empty());
    REQUIRE_FALSE(elementIds.empty());
    std::vector<int> percents{100};
    if (detail::LookPart::hasZoom(hooks)) {
        percents.push_back(detail::LookPart::kPartZoomPercent);
    }
    for (const JudgedLook& look : looks) {
        for (const std::string& elementId : elementIds) {
            detail::LookPart::highlightUntilRest(hooks, elementId, look.style);
            for (const int percent : percents) {
                INFO(look.style << " on " << elementId << " at zoom " << percent << " %");
                detail::LookPart::useScale(hooks, percent, 1.0);
                const double scale = percent / 100.0;
                const LookPicture whole = hooks.render(scale);
                const VSTGUI::CRect area(0.0, 0.0, std::floor(whole.width / scale), std::floor(whole.height / scale));
                const VSTGUI::CRect element = hooks.elementRect(elementId);
                {
                    INFO("a part beside the element");
                    const VSTGUI::CRect part = detail::LookPart::partBeside(element, area);
                    CHECK(detail::LookPart::changedPixels(whole, hooks.renderWithPartAgain(scale, part)) == 0U);
                }
                {
                    INFO("a part across the element's edge");
                    const VSTGUI::CRect part = detail::LookPart::partAcrossEdge(element, area);
                    CHECK(detail::LookPart::changedPixels(whole, hooks.renderWithPartAgain(scale, part)) == 0U);
                }
            }
            detail::LookPart::useScale(hooks, 100, 1.0);
            hooks.clear();
        }
    }
}

}  // namespace Krate::TestSupport
