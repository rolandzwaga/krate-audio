#pragma once

// ==============================================================================
// ADSRExpandedOverlayView - Full-width ADSR envelope editor overlay
// ==============================================================================
// Modal overlay that hosts a large ADSRDisplay spanning the plugin width.
// Opened by the plugin (an expand button next to a compact ADSR display),
// closed via the Close button or by clicking the backdrop outside the panel.
// The plugin wires the large display to the same envelope parameters as its
// inline display. Title and colours are configurable per envelope.
//
// Shared by Membrum, Ruinae and Innexus (Membrum audit T6.6, MB-114).
// ==============================================================================

#include "ui/adsr_display.h"
#include "ui/outline_button.h"

#include "vstgui/lib/cviewcontainer.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/cdrawcontext.h"
#include "vstgui/lib/cgraphicspath.h"
#include "vstgui/lib/controls/ctextlabel.h"
#include "vstgui/lib/events.h"

#include <functional>
#include <utility>

namespace Krate::Plugins {

class ADSRExpandedOverlayView : public VSTGUI::CViewContainer
{
public:
    using CloseCallback = std::function<void()>;

    explicit ADSRExpandedOverlayView(const VSTGUI::CRect& frameSize,
                                     const char* initialTitle = "ADSR Envelope")
        : CViewContainer(frameSize)
    {
        setTransparency(true);
        setVisible(false);
        createChildViews(frameSize, initialTitle);
    }

    void open()  { setVisible(true);  invalid(); }
    void close() { setVisible(false); if (closeCallback_) closeCallback_(); }
    [[nodiscard]] bool isOpen() const { return isVisible(); }

    ADSRDisplay* getDisplay() { return adsrDisplay_; }

    void setCloseCallback(CloseCallback cb) { closeCallback_ = std::move(cb); }

    void setTitle(const char* title)
    {
        if (titleLabel_) titleLabel_->setText(title);
    }

    void setColors(const VSTGUI::CColor& stroke,
                   const VSTGUI::CColor& fill,
                   const VSTGUI::CColor& controlPoint)
    {
        if (adsrDisplay_)
        {
            adsrDisplay_->setStrokeColor(stroke);
            adsrDisplay_->setFillColor(fill);
            adsrDisplay_->setControlPointColor(controlPoint);
        }
    }

    // Dimmed backdrop + rounded panel frame.
    void drawBackgroundRect(VSTGUI::CDrawContext* context,
                            const VSTGUI::CRect& /*rect*/) override
    {
        auto r = getViewSize();
        context->setFillColor(VSTGUI::CColor(0, 0, 0, 180));
        context->drawRect(r, VSTGUI::kDrawFilled);

        context->setFillColor(VSTGUI::CColor(26, 26, 46, 255)); // bg-primary
        context->drawRect(panelRect_, VSTGUI::kDrawFilled);

        if (auto path = VSTGUI::owned(context->createGraphicsPath()))
        {
            path->addRoundRect(panelRect_, 4.0);
            context->setFrameColor(VSTGUI::CColor(85, 85, 102)); // text-dim
            context->setLineWidth(1.0);
            context->drawGraphicsPath(path, VSTGUI::CDrawContext::kPathStroked);
        }
    }

    // Children (Close button, display) get the click first. A click no child
    // takes closes the overlay when it lands on the backdrop outside the panel,
    // and is consumed either way: the overlay is modal and transparent, so an
    // unconsumed click would fall through to the editor underneath.
    // (The event override is needed: CViewContainer has no legacy onMouseDown,
    // so an onMouseDown override returns kMouseEventNotImplemented from the base
    // and never reaches its backdrop branch.)
    void onMouseDownEvent(VSTGUI::MouseDownEvent& event) override
    {
        CViewContainer::onMouseDownEvent(event);
        if (event.consumed)
            return;

        VSTGUI::CPoint local(event.mousePosition);
        local.offset(-getViewSize().left, -getViewSize().top);
        if (!panelRect_.pointInside(local))
            close();

        event.consumed = true;
        event.ignoreFollowUpMoveAndUpEvents(true);
    }

private:
    static constexpr float kPanelMarginX   = 10.0f;
    static constexpr float kPanelMarginTop = 160.0f;
    static constexpr float kPanelHeight    = 330.0f;
    static constexpr float kDisplayMargin  = 15.0f;
    static constexpr float kTitleBarHeight = 30.0f;

    void createChildViews(const VSTGUI::CRect& frameSize, const char* initialTitle)
    {
        const float panelW = static_cast<float>(frameSize.getWidth()) - 2 * kPanelMarginX;
        const float panelX = kPanelMarginX;
        const float panelY = kPanelMarginTop;
        panelRect_ = VSTGUI::CRect(panelX, panelY,
                                    panelX + panelW, panelY + kPanelHeight);

        VSTGUI::CRect titleRect(panelX + kDisplayMargin, panelY + 6,
                                 panelX + 240, panelY + 24);
        titleLabel_ = new VSTGUI::CTextLabel(titleRect);
        titleLabel_->setTransparency(true);
        titleLabel_->setText(initialTitle);
        titleLabel_->setFontColor(VSTGUI::CColor(224, 224, 240)); // text-primary
        titleLabel_->setFont(
            VSTGUI::makeOwned<VSTGUI::CFontDesc>("Arial", 12, VSTGUI::kBoldFace));
        titleLabel_->setHoriAlign(VSTGUI::kLeftText);
        addView(titleLabel_);

        VSTGUI::CRect closeRect(panelX + panelW - 65, panelY + 5,
                                 panelX + panelW - 10, panelY + 25);
        auto* closeBtn = new OutlineActionButton(closeRect, "Close",
            [this]() { close(); });
        addView(closeBtn);

        const float displayX = panelX + kDisplayMargin;
        const float displayY = panelY + kTitleBarHeight + 5;
        const float displayW = panelW - 2 * kDisplayMargin;
        const float displayH = kPanelHeight - kTitleBarHeight - kDisplayMargin - 5;

        VSTGUI::CRect displayRect(displayX, displayY,
                                   displayX + displayW, displayY + displayH);
        adsrDisplay_ = new ADSRDisplay(displayRect, nullptr, -1);
        addView(adsrDisplay_);
    }

    ADSRDisplay*        adsrDisplay_ = nullptr;
    VSTGUI::CTextLabel* titleLabel_  = nullptr;
    VSTGUI::CRect       panelRect_;
    CloseCallback       closeCallback_;
};

} // namespace Krate::Plugins
