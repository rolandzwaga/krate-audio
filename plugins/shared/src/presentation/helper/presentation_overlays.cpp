// ==============================================================================
// Presentation helper - the highlight, shade and tooltip views (Krate Demo Phase 17, plan section 3.8; Phase 23, 3.2)
// ==============================================================================

#include "presentation/helper/presentation_overlays.h"

#include "ui/preset_description_layout.h"  // plugins/shared/src/ui: wrapDescriptionLines

#include "vstgui/lib/cdrawcontext.h"
#include "vstgui/lib/cstring.h"
#include "vstgui/lib/platform/iplatformfont.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

namespace Krate::Plugins::Presentation {

namespace {

constexpr VSTGUI::CColor kOutlineColor(0x40, 0xE0, 0xFF);  // the style demo_focus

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
      start_(clock_()) {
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

// Always false in T020, where no look moves. T061 adds the redraw after the end.
bool PresentationHighlightView::refreshMovement() {
    if (!highlightDrawingAt(look_, clock_() - start_).moving) {
        return false;
    }
    invalid();
    return true;
}

void PresentationHighlightView::draw(VSTGUI::CDrawContext* context) {
    const HighlightDrawing drawing = highlightDrawingAt(look_, clock_() - start_);
    VSTGUI::CRect line = elementRect_;
    line.inset(drawing.frameWidth / 2.0, drawing.frameWidth / 2.0);
    // A stroked drawRect ends 1 short at the right and the bottom (VSTGUI d2dgraphicscontext.cpp, drawRect), which
    // places a line of width 1 inside its rectangle. This line is already inset, so it takes that unit back.
    line.right += 1.0;
    line.bottom += 1.0;
    context->setDrawMode(VSTGUI::kAliasing);
    context->setLineStyle(VSTGUI::kLineSolid);
    context->setLineWidth(drawing.frameWidth);
    context->setFrameColor(kOutlineColor);
    context->drawRect(line, VSTGUI::kDrawStroked);
    setDirty(false);
}

// ==============================================================================
// Shade
// ==============================================================================

PresentationShadeView::PresentationShadeView(const VSTGUI::CRect& frameRect, PresentationHighlightView::Clock clock)
    : CView(frameRect), clock_(std::move(clock)), start_(clock_()) {
    setMouseEnabled(false);
}

void PresentationShadeView::setClearRects(const VSTGUI::CRect& frameRect, std::vector<VSTGUI::CRect> clear) {
    invalid();  // where it was
    setViewSize(frameRect);
    clear_ = std::move(clear);
    invalid();
}

// As above: always false in T020.
bool PresentationShadeView::refreshMovement() {
    if (!highlightDrawingAt(HighlightLook::Spotlight, clock_() - start_).moving) {
        return false;
    }
    invalid();
    return true;
}

// Draws nothing in T020, and no editor makes a shade yet (T061, T062).
void PresentationShadeView::draw(VSTGUI::CDrawContext* /*context*/) { setDirty(false); }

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
