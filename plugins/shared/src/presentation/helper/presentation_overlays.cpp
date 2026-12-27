// ==============================================================================
// Presentation helper - the highlight, shade and tooltip views (Krate Demo Phase 17, plan section 3.8; Phase 23, 3.2)
// ==============================================================================

#include "presentation/helper/presentation_overlays.h"

#include "ui/preset_description_layout.h"  // plugins/shared/src/ui: wrapDescriptionLines

#include "vstgui/lib/cdrawcontext.h"
#include "vstgui/lib/cgraphicspath.h"
#include "vstgui/lib/cstring.h"
#include "vstgui/lib/platform/iplatformfont.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

namespace Krate::Plugins::Presentation {

namespace {

constexpr VSTGUI::CColor kOutlineColor(0x40, 0xE0, 0xFF);  // of frame, halo and tint
constexpr VSTGUI::CColor kShadeColor(0x00, 0x00, 0x00);

constexpr double kHaloStrength = 0.6;         // next to the element; it falls to 0 at the halo's outer edge
constexpr VSTGUI::CCoord kFillOverlap = 2.0;  // how far a fill without a smoothed edge reaches past its clip

constexpr VSTGUI::CCoord kTooltipMaxWidth = 320.0;  // the whole box
constexpr VSTGUI::CCoord kTooltipFrame = 1.0;
constexpr VSTGUI::CCoord kTooltipPadding = 6.0;
constexpr VSTGUI::CCoord kTooltipBorder = kTooltipFrame + kTooltipPadding;  // from the box's edge to the text
constexpr VSTGUI::CCoord kTooltipGap = 2.0;                                 // between the element and the box
// What the frame's inverse transform may leave in the area: a box that fits exactly must not change sides for it.
constexpr VSTGUI::CCoord kFitTolerance = 1e-6;

/// The rectangle of the view that draws `look` on an element.
[[nodiscard]] VSTGUI::CRect withReach(VSTGUI::CRect elementRect, HighlightLook look) {
    const VSTGUI::CCoord reach = highlightReach(look);
    return elementRect.extend(reach, reach);
}

/// `amount` of the colour, 0 to 1.
[[nodiscard]] VSTGUI::CColor withAmount(VSTGUI::CColor color, double amount) {
    color.alpha = static_cast<std::uint8_t>(std::lround(std::clamp(amount, 0.0, 1.0) * 255.0));
    return color;
}

/// The colour with which a measuring look covers the element; the other looks have none.
[[nodiscard]] std::optional<VSTGUI::CColor> measuringFill(HighlightLook look) {
    switch (look) {
        case HighlightLook::MeasureDark: return VSTGUI::CColor(0, 0, 0);
        case HighlightLook::MeasureLight: return VSTGUI::CColor(255, 255, 255);
        default: return std::nullopt;
    }
}

/// Fills what lies in `outer` and closer than `width` to its edge. A filled path, because where a stroked drawRect
/// lies depends on its line width being odd (VSTGUI d2dgraphicscontext.cpp, lineWidthTransformMatrixOffset).
void drawRing(VSTGUI::CDrawContext& context, const VSTGUI::CRect& outer, VSTGUI::CCoord width,
              const VSTGUI::CColor& color) {
    if (width <= 0.0) {
        return;
    }
    const auto path = VSTGUI::owned(context.createGraphicsPath());
    if (!path) {
        return;
    }
    path->addRect(outer);
    VSTGUI::CRect inner = outer;
    inner.inset(width, width);
    if (!inner.isEmpty()) {
        path->addRect(inner);
    }
    context.setFillColor(color);
    context.drawGraphicsPath(path, VSTGUI::CDrawContext::kPathFilledEvenOdd);
}

/// The halo around the element, in rings of one unit whose strength falls outwards.
void drawHalo(VSTGUI::CDrawContext& context, const VSTGUI::CRect& element, double haloWidth) {
    const int rings = static_cast<int>(std::ceil(haloWidth));
    for (int i = 0; i < rings; ++i) {
        const VSTGUI::CCoord inside = i;
        const VSTGUI::CCoord width = std::min(1.0, haloWidth - inside);  // the last one may be narrower
        const double distance = (inside + (width / 2.0)) / haloWidth;    // 0 at the element, 1 at the halo's end
        VSTGUI::CRect ring = element;
        ring.extend(inside + width, inside + width);
        drawRing(context, ring, width, withAmount(kOutlineColor, kHaloStrength * (1.0 - distance)));
    }
}

/// `area` without the union of `clear`, cut into rows. The pieces share edges and never overlap.
[[nodiscard]] std::vector<VSTGUI::CRect> shadePieces(const VSTGUI::CRect& area, std::vector<VSTGUI::CRect> clear) {
    for (VSTGUI::CRect& rect : clear) {
        rect.bound(area);
    }
    std::erase_if(clear, [](const VSTGUI::CRect& rect) { return rect.isEmpty(); });
    std::ranges::sort(clear, {}, &VSTGUI::CRect::left);

    // Between two neighbouring edges, every line crosses the same clear rectangles.
    std::vector<VSTGUI::CCoord> edges{area.top, area.bottom};
    for (const VSTGUI::CRect& rect : clear) {
        edges.push_back(rect.top);
        edges.push_back(rect.bottom);
    }
    std::ranges::sort(edges);

    std::vector<VSTGUI::CRect> pieces;
    for (std::size_t i = 1; i < edges.size(); ++i) {
        const VSTGUI::CCoord top = edges[i - 1];
        const VSTGUI::CCoord bottom = edges[i];
        if (top >= bottom) {
            continue;
        }
        VSTGUI::CCoord left = area.left;  // the row is done up to here
        for (const VSTGUI::CRect& rect : clear) {
            if (rect.top >= bottom || rect.bottom <= top) {
                continue;
            }
            if (rect.left > left) {
                pieces.emplace_back(left, top, rect.left, bottom);
            }
            left = std::max(left, rect.right);
        }
        if (left < area.right) {
            pieces.emplace_back(left, top, area.right, bottom);
        }
    }
    return pieces;
}

/// Room for the ascent and descent of the editor's font (Arial: about 1.12 of its size).
[[nodiscard]] VSTGUI::CCoord lineHeight(const VSTGUI::CFontDesc& font) { return std::ceil(font.getSize() * 1.25); }

}  // namespace

// ==============================================================================
// Highlight
// ==============================================================================

PresentationHighlightView::PresentationHighlightView(const VSTGUI::CRect& elementRect, HighlightLook look, Clock clock)
    : CView(withReach(elementRect, look)),
      elementRect_(elementRect),
      look_(look),
      clock_(std::move(clock)),
      start_(clock_()),
      moving_(highlightDrawingAt(look, {}).moving) {
    setMouseEnabled(false);
}

void PresentationHighlightView::setElementRect(const VSTGUI::CRect& elementRect) {
    invalid();  // where it was
    elementRect_ = elementRect;
    setViewSize(withReach(elementRect, look_));
    invalid();
}

const VSTGUI::CRect& PresentationHighlightView::elementRect() const noexcept { return elementRect_; }

HighlightLook PresentationHighlightView::look() const noexcept { return look_; }

bool PresentationHighlightView::refreshMovement() {
    const bool wasMoving = std::exchange(moving_, highlightDrawingAt(look_, clock_() - start_).moving);
    if (!moving_ && !wasMoving) {
        return false;
    }
    invalid();
    return true;
}

void PresentationHighlightView::draw(VSTGUI::CDrawContext* context) {
    context->setDrawMode(VSTGUI::kAliasing);
    if (const std::optional<VSTGUI::CColor> fill = measuringFill(look_); fill.has_value()) {
        // Direct2D smooths the edges of a fill but not those of a clip (VSTGUI d2dgraphicscontext.cpp, drawRect and
        // doInContext). This view is exactly the element and its container clips it, so that clip alone makes the edge.
        VSTGUI::CRect beyond = elementRect_;
        beyond.extend(kFillOverlap, kFillOverlap);
        context->setFillColor(*fill);
        context->drawRect(beyond, VSTGUI::kDrawFilled);
        setDirty(false);
        return;
    }

    const HighlightDrawing drawing = highlightDrawingAt(look_, clock_() - start_);
    if (drawing.tint > 0.0) {
        context->setFillColor(withAmount(kOutlineColor, drawing.tint));
        context->drawRect(elementRect_, VSTGUI::kDrawFilled);
    }
    drawHalo(*context, elementRect_, drawing.haloWidth);
    VSTGUI::CRect frame = elementRect_;
    frame.extend(drawing.frameOutset, drawing.frameOutset);
    drawRing(*context, frame, drawing.frameWidth, kOutlineColor);
    setDirty(false);
}

// ==============================================================================
// Shade
// ==============================================================================

PresentationShadeView::PresentationShadeView(const VSTGUI::CRect& frameRect, PresentationHighlightView::Clock clock)
    : CView(frameRect),
      clock_(std::move(clock)),
      start_(clock_()),
      moving_(highlightDrawingAt(HighlightLook::Spotlight, {}).moving) {
    setMouseEnabled(false);
}

void PresentationShadeView::setClearRects(const VSTGUI::CRect& frameRect, std::vector<VSTGUI::CRect> clear) {
    invalid();  // where it was
    setViewSize(frameRect);
    clear_ = std::move(clear);
    invalid();
}

bool PresentationShadeView::refreshMovement() {
    const bool wasMoving =
        std::exchange(moving_, highlightDrawingAt(HighlightLook::Spotlight, clock_() - start_).moving);
    if (!moving_ && !wasMoving) {
        return false;
    }
    invalid();
    return true;
}

// Each piece is a clip over one larger fill, as in a measuring view, so neighbours neither overlap nor leave a gap.
// drawClipped (a ConcatClip) only narrows the clip that draw() gets. That one says which part is being repainted, and
// a wider one would darken the pixels around that part a second time.
void PresentationShadeView::draw(VSTGUI::CDrawContext* context) {
    const VSTGUI::CRect area = getViewSize();
    VSTGUI::CRect beyond = area;
    beyond.extend(kFillOverlap, kFillOverlap);
    const double shade = highlightDrawingAt(HighlightLook::Spotlight, clock_() - start_).shade;
    context->setDrawMode(VSTGUI::kAliasing);
    context->setFillColor(withAmount(kShadeColor, shade));
    for (const VSTGUI::CRect& piece : shadePieces(area, clear_)) {
        VSTGUI::drawClipped(context, piece, [&] { context->drawRect(beyond, VSTGUI::kDrawFilled); });
    }
    setDirty(false);
}

// ==============================================================================
// Tooltip
// ==============================================================================

TooltipLayout layoutTooltip(const std::string& text, const VSTGUI::CRect& element, const VSTGUI::CRect& area,
                            const TooltipLook& look) {
    const VSTGUI::IFontPainter* painter = look.font ? look.font->getFontPainter() : nullptr;
    if (painter == nullptr) {
        return {};
    }
    const auto measure = [painter](const std::string& s) {
        return painter->getStringWidth(nullptr, VSTGUI::UTF8String(s).getPlatformString(), true);
    };

    // Every line holds at least one character, so a limit of text.size() lines never cuts the text.
    const std::string wrapped =
        wrapDescriptionLines(text, kTooltipMaxWidth - (2.0 * kTooltipBorder), text.size(), measure);
    if (wrapped.empty()) {
        return {};
    }

    TooltipLayout layout;
    VSTGUI::CCoord textWidth = 0.0;
    for (std::size_t begin = 0; begin < wrapped.size();) {
        const std::size_t end = std::min(wrapped.find('\n', begin), wrapped.size());
        layout.lines.push_back(wrapped.substr(begin, end - begin));
        textWidth = std::max(textWidth, measure(layout.lines.back()));
        begin = end + 1;
    }

    const VSTGUI::CCoord width = std::ceil(textWidth) + (2.0 * kTooltipBorder);
    const VSTGUI::CCoord height =
        (static_cast<VSTGUI::CCoord>(layout.lines.size()) * lineHeight(*look.font)) + (2.0 * kTooltipBorder);

    const VSTGUI::CCoord left = std::min(element.left, area.right - width);
    VSTGUI::CCoord top = element.bottom + kTooltipGap;
    if (top + height > area.bottom + kFitTolerance) {
        top = element.top - kTooltipGap - height;
    }
    layout.rect = VSTGUI::CRect(left, top, left + width, top + height);
    return layout;
}

PresentationTooltipView::PresentationTooltipView(TooltipLook look, TooltipLayout layout)
    : CView(layout.rect), look_(std::move(look)), lines_(std::move(layout.lines)) {
    setMouseEnabled(false);
}

void PresentationTooltipView::setLayout(TooltipLayout layout) {
    invalid();  // where it was
    setViewSize(layout.rect);
    lines_ = std::move(layout.lines);
    invalid();
}

const std::vector<std::string>& PresentationTooltipView::lines() const noexcept { return lines_; }

const TooltipLook& PresentationTooltipView::look() const noexcept { return look_; }

void PresentationTooltipView::draw(VSTGUI::CDrawContext* context) {
    const VSTGUI::CRect box = getViewSize();
    context->setDrawMode(VSTGUI::kAliasing);
    context->setLineStyle(VSTGUI::kLineSolid);
    context->setLineWidth(kTooltipFrame);
    context->setFillColor(look_.panel);
    context->setFrameColor(look_.accent);
    context->drawRect(box, VSTGUI::kDrawFilledAndStroked);

    if (look_.font) {
        context->setFont(look_.font);
        context->setFontColor(look_.text);
        const VSTGUI::CCoord height = lineHeight(*look_.font);
        VSTGUI::CRect line(box.left + kTooltipBorder, box.top + kTooltipBorder, box.right - kTooltipBorder,
                           box.top + kTooltipBorder + height);
        for (const std::string& text : lines_) {
            context->drawString(text.c_str(), line, VSTGUI::kLeftText);
            line.offset(0.0, height);
        }
    }
    setDirty(false);
}

}  // namespace Krate::Plugins::Presentation
