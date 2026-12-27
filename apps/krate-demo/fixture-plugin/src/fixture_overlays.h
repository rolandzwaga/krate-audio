#pragma once
// Krate Demo fixture: in-frame overlay views (specs/krate-demo-phase3 plan §3.3 row fixture_overlays, "Editor"; DS8,
// FR-061). The popup, highlight and tooltip are added to the frame at run time and are plugin-drawn VSTGUI views: no
// platform call, so they work in a headless frame. Each popup / highlight / tooltip is counted by its live token.
// Frozen.

#include "fixture_live_objects.h"

#include "vstgui/lib/crect.h"
#include "vstgui/lib/cview.h"
#include "vstgui/lib/cviewcontainer.h"

#include <functional>
#include <string>
#include <vector>

namespace Krate::DemoFixture {

// The mode popup's in-frame realisation: option rows a mouse user can click (DS8); never a COptionMenu.
class FixtureOverlayPopup : public VSTGUI::CViewContainer {
public:
    FixtureOverlayPopup(const VSTGUI::CRect& size, std::vector<std::string> options, std::function<void(int)> onPick);

    // FR-061's positive evidence: how many popups were opened and closed in this process.
    [[nodiscard]] static int openCount() noexcept;
    [[nodiscard]] static int closeCount() noexcept;

private:
    // T086: the CViewContainer overrides (VSTGUI calls them through CView*). drawBackgroundRect draws the option rows;
    // onMouseDown picks the clicked row; removed counts a close.
    void drawBackgroundRect(VSTGUI::CDrawContext* context, const VSTGUI::CRect& updateRect) override;
    VSTGUI::CMouseEventResult onMouseDown(VSTGUI::CPoint& where, const VSTGUI::CButtonState& buttons) override;
    bool removed(VSTGUI::CView* parent) override;
    [[nodiscard]] int rowAt(const VSTGUI::CPoint& where) const noexcept;

    std::vector<std::string> options_;
    std::function<void(int)> onPick_;
    FixtureLiveToken<FixtureLiveKind::OverlayPopup> live_;
};

class FixtureHighlightOverlay : public VSTGUI::CView {
public:
    FixtureHighlightOverlay(const VSTGUI::CRect& size, std::string style);

private:
    // T086: the frame in the style's colour; measure_dark and measure_light fill the view black and white
    // (specs/krate-demo-phase23 FR-008).
    void draw(VSTGUI::CDrawContext* context) override;

    std::string style_;
    FixtureLiveToken<FixtureLiveKind::HighlightOverlay> live_;
};

class FixtureTooltipView : public VSTGUI::CView {
public:
    FixtureTooltipView(const VSTGUI::CRect& size, std::string text);

private:
    void draw(VSTGUI::CDrawContext* context) override;   // T086: the plugin-drawn box and its text

    std::string text_;
    FixtureLiveToken<FixtureLiveKind::TooltipView> live_;
};

class FixtureTabPage : public VSTGUI::CViewContainer {
public:
    explicit FixtureTabPage(const VSTGUI::CRect& size);
};

} // namespace Krate::DemoFixture
