// Krate Demo fixture: in-frame overlay views (plan §3.3 row fixture_overlays, "Editor"; DS8, FR-035, FR-036, FR-061).
// Every view here is drawn by the plugin through CDrawContext and receives the mouse through VSTGUI's own dispatch, so
// nothing reaches a platform window or a platform menu (a headless frame works).

#include "fixture_overlays.h"

#include "vstgui/lib/cbuttonstate.h"
#include "vstgui/lib/ccolor.h"
#include "vstgui/lib/cdrawcontext.h"
#include "vstgui/lib/cdrawdefs.h"
#include "vstgui/lib/cfont.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/clinestyle.h"
#include "vstgui/lib/cpoint.h"
#include "vstgui/lib/vstguibase.h"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

namespace Krate::DemoFixture {

namespace {

std::atomic<int>& popupOpens() noexcept {
    static std::atomic<int> opens{0};
    return opens;
}

std::atomic<int>& popupCloses() noexcept {
    static std::atomic<int> closes{0};
    return closes;
}

constexpr VSTGUI::CCoord kTextInset = 6.0;
constexpr VSTGUI::CCoord kHighlightLineWidth = 2.0;
constexpr VSTGUI::CCoord kFillOverlap = 2.0;   // how far a fill reaches past its clip

constexpr VSTGUI::CColor kPopupBackground{40, 40, 46, 255};
constexpr VSTGUI::CColor kPopupBorder{150, 150, 160, 255};
constexpr VSTGUI::CColor kPopupText{230, 230, 235, 255};
constexpr VSTGUI::CColor kTooltipBackground{250, 245, 200, 255};
constexpr VSTGUI::CColor kTooltipBorder{90, 90, 90, 255};
constexpr VSTGUI::CColor kTooltipText{20, 20, 20, 255};

// A style is data (the provider's highlightStyles), so its colour comes from its name: FNV-1a into a fixed palette.
constexpr std::array<VSTGUI::CColor, 4> kHighlightPalette{{
    {255, 200, 0, 255}, {0, 190, 255, 255}, {255, 80, 120, 255}, {120, 230, 90, 255}}};

VSTGUI::CColor highlightColour(const std::string& style) noexcept {
    std::uint32_t hash = 2166136261u;
    for (const char c : style) {
        hash ^= static_cast<std::uint8_t>(c);
        hash *= 16777619u;
    }
    return kHighlightPalette[hash % kHighlightPalette.size()];
}

// The two measuring styles fill the view; every other style is a frame.
std::optional<VSTGUI::CColor> measuringFill(const std::string& style) noexcept {
    if (style == "measure_dark")
        return VSTGUI::CColor{0, 0, 0, 255};
    if (style == "measure_light")
        return VSTGUI::CColor{255, 255, 255, 255};
    return std::nullopt;
}

} // namespace

// ---------------------------------------------------------------------------------------------------------------------
// FixtureOverlayPopup

FixtureOverlayPopup::FixtureOverlayPopup(const VSTGUI::CRect& size, std::vector<std::string> options,
                                         std::function<void(int)> onPick)
    : CViewContainer(size), options_(std::move(options)), onPick_(std::move(onPick)) {
    popupOpens().fetch_add(1, std::memory_order_acq_rel);
}

int FixtureOverlayPopup::openCount() noexcept {
    return popupOpens().load(std::memory_order_acquire);
}

int FixtureOverlayPopup::closeCount() noexcept {
    return popupCloses().load(std::memory_order_acquire);
}

// The context is already translated to this container's origin (CViewContainer::drawRect), so the rows are drawn in
// local coordinates.
void FixtureOverlayPopup::drawBackgroundRect(VSTGUI::CDrawContext* context, const VSTGUI::CRect& /*updateRect*/) {
    const VSTGUI::CCoord width = getViewSize().getWidth();
    const VSTGUI::CCoord height = getViewSize().getHeight();
    const VSTGUI::CRect local(0.0, 0.0, width, height);

    context->setDrawMode(VSTGUI::kAliasing);
    context->setLineWidth(1.0);
    context->setFillColor(kPopupBackground);
    context->setFrameColor(kPopupBorder);
    context->drawRect(local, VSTGUI::kDrawFilledAndStroked);

    if (options_.empty())
        return;
    const VSTGUI::CCoord rowHeight = height / static_cast<VSTGUI::CCoord>(options_.size());
    context->setFont(VSTGUI::kNormalFontSmall);
    context->setFontColor(kPopupText);
    for (std::size_t row = 0; row < options_.size(); ++row) {
        const VSTGUI::CCoord top = rowHeight * static_cast<VSTGUI::CCoord>(row);
        if (row > 0)
            context->drawLine(VSTGUI::CPoint(0.0, top), VSTGUI::CPoint(width, top));
        VSTGUI::CRect textRect(kTextInset, top, width - kTextInset, top + rowHeight);
        context->drawString(options_[row].c_str(), textRect, VSTGUI::kLeftText);
    }
}

// `where` is in the parent's coordinates (CViewContainer::onMouseDownEvent passes the position before offsetting it).
int FixtureOverlayPopup::rowAt(const VSTGUI::CPoint& where) const noexcept {
    const VSTGUI::CRect& size = getViewSize();
    if (options_.empty() || !size.pointInside(where) || size.getHeight() <= 0.0)
        return -1;
    const VSTGUI::CCoord rowHeight = size.getHeight() / static_cast<VSTGUI::CCoord>(options_.size());
    const auto row = static_cast<std::size_t>((where.y - size.top) / rowHeight);
    return row < options_.size() ? static_cast<int>(row) : -1;
}

VSTGUI::CMouseEventResult FixtureOverlayPopup::onMouseDown(VSTGUI::CPoint& where,
                                                           const VSTGUI::CButtonState& buttons) {
    const int row = buttons.isLeftButton() ? rowAt(where) : -1;
    if (row < 0 || !onPick_)
        return CViewContainer::onMouseDown(where, buttons);
    // The pick may detach this popup from the frame (a close), and the frame's dispatch loop still reads its child
    // entry after this returns, so the pick runs after the event, with the popup kept alive (VSTGUI's own pattern,
    // coptionmenu.cpp:433-436).
    auto self = VSTGUI::shared(this);
    VSTGUI::CFrame* frame = getFrame();
    if (frame == nullptr || !frame->doAfterEventProcessing([self, row]() { self->onPick_(row); }))
        onPick_(row);
    return VSTGUI::kMouseDownEventHandledButDontNeedMovedOrUpEvents;
}

bool FixtureOverlayPopup::removed(VSTGUI::CView* parent) {
    if (isAttached())
        popupCloses().fetch_add(1, std::memory_order_acq_rel);
    return CViewContainer::removed(parent);
}

// ---------------------------------------------------------------------------------------------------------------------
// FixtureHighlightOverlay: a frame or a fill over the highlighted view, transparent to the mouse (the container's
// dispatch skips a view whose mouse is disabled) and to drawing (the views beneath it are drawn first).

FixtureHighlightOverlay::FixtureHighlightOverlay(const VSTGUI::CRect& size, std::string style)
    : CView(size), style_(std::move(style)) {
    setMouseEnabled(false);
    setTransparency(true);
}

void FixtureHighlightOverlay::draw(VSTGUI::CDrawContext* context) {
    VSTGUI::CRect frameRect = getViewSize();
    if (frameRect.isEmpty()) {   // the highlighted view is scrolled out of view
        setDirty(false);
        return;
    }
    if (const std::optional<VSTGUI::CColor> fill = measuringFill(style_); fill.has_value()) {
        // The edge comes from the clip, which Direct2D does not smooth, so a pixel is filled or untouched. ConcatClip only
        // narrows the clip that draw() was given: that clip says which part is being repainted.
        const VSTGUI::ConcatClip clip(*context, frameRect);
        frameRect.extend(kFillOverlap, kFillOverlap);
        context->setFillColor(*fill);
        context->drawRect(frameRect, VSTGUI::kDrawFilled);
        setDirty(false);
        return;
    }
    frameRect.inset(kHighlightLineWidth / 2.0, kHighlightLineWidth / 2.0);
    context->setDrawMode(VSTGUI::kAliasing);
    context->setLineStyle(VSTGUI::kLineSolid);
    context->setLineWidth(kHighlightLineWidth);
    context->setFrameColor(highlightColour(style_));
    context->drawRect(frameRect, VSTGUI::kDrawStroked);
    setDirty(false);
}

// ---------------------------------------------------------------------------------------------------------------------
// FixtureTooltipView: a plugin-drawn box with its text, never a platform tooltip.

FixtureTooltipView::FixtureTooltipView(const VSTGUI::CRect& size, std::string text)
    : CView(size), text_(std::move(text)) {}

void FixtureTooltipView::draw(VSTGUI::CDrawContext* context) {
    const VSTGUI::CRect& size = getViewSize();
    context->setDrawMode(VSTGUI::kAliasing);
    context->setLineWidth(1.0);
    context->setFillColor(kTooltipBackground);
    context->setFrameColor(kTooltipBorder);
    context->drawRect(size, VSTGUI::kDrawFilledAndStroked);
    VSTGUI::CRect textRect = size;
    textRect.inset(kTextInset, 0.0);
    context->setFont(VSTGUI::kNormalFontSmall);
    context->setFontColor(kTooltipText);
    context->drawString(text_.c_str(), textRect, VSTGUI::kLeftText);
    setDirty(false);
}

// ---------------------------------------------------------------------------------------------------------------------
// FixtureTabPage: a plain container; the controller shows one page at a time.

FixtureTabPage::FixtureTabPage(const VSTGUI::CRect& size) : CViewContainer(size) {}

} // namespace Krate::DemoFixture
