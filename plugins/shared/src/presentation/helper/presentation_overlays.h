#pragma once

// ==============================================================================
// Presentation helper - the highlight, shade and tooltip views (Krate Demo Phases 17 and 23)
// ==============================================================================
// Spec: specs/krate-demo-phase17/spec.md (FR-003, FR-010, FR-017); specs/krate-demo-phase23/spec.md (FR-001, FR-003)
// Plan: specs/krate-demo-phase17/plan.md (section 3.8); specs/krate-demo-phase23/plan.md (section 3.2)
//
// The helper's only three view classes. All are children of the frame, in design coordinates, so zoom and content
// scale move them without code.
//
// Thread: UI thread only.
// ==============================================================================

#include "presentation/helper/presentation_highlight_styles.h"

#include "vstgui/lib/ccolor.h"
#include "vstgui/lib/cfont.h"
#include "vstgui/lib/crect.h"
#include "vstgui/lib/cview.h"
#include "vstgui/lib/vstguibase.h"

#include <chrono>
#include <functional>
#include <string>
#include <vector>

namespace Krate::Plugins::Presentation {

/// One highlight in its look, whose movement starts when the view is made. UI thread.
class PresentationHighlightView final : public VSTGUI::CView {
public:
    using Clock = std::function<std::chrono::steady_clock::time_point()>;
    PresentationHighlightView(const VSTGUI::CRect& elementRect, HighlightLook look, Clock clock);

    /// The view's own rectangle is this one plus the look's reach.
    void setElementRect(const VSTGUI::CRect& elementRect);
    [[nodiscard]] const VSTGUI::CRect& elementRect() const noexcept;
    [[nodiscard]] HighlightLook look() const noexcept;
    /// Asks for a redraw while the look moves, and once more when it has stopped. True when it asked.
    bool refreshMovement();

private:
    void draw(VSTGUI::CDrawContext* context) override;

    VSTGUI::CRect elementRect_;
    HighlightLook look_;
    Clock clock_;
    std::chrono::steady_clock::time_point start_;
    bool moving_;  // at the last refreshMovement
};

/// The darkening of the look Spotlight. One per frame, below every highlight view, above the editor. UI thread.
class PresentationShadeView final : public VSTGUI::CView {
public:
    PresentationShadeView(const VSTGUI::CRect& frameRect, PresentationHighlightView::Clock clock);

    /// The shade covers `frameRect` without the union of `clear`; those rectangles may overlap.
    void setClearRects(const VSTGUI::CRect& frameRect, std::vector<VSTGUI::CRect> clear);
    /// As PresentationHighlightView::refreshMovement.
    bool refreshMovement();

private:
    void draw(VSTGUI::CDrawContext* context) override;

    PresentationHighlightView::Clock clock_;
    std::chrono::steady_clock::time_point start_;
    bool moving_;  // at the last refreshMovement
    std::vector<VSTGUI::CRect> clear_;
};

/// Plain data; UI thread.
struct TooltipLook {
    VSTGUI::CColor panel, text, accent;
    VSTGUI::SharedPointer<VSTGUI::CFontDesc> font;
};

/// Plain data; UI thread.
struct TooltipLayout {
    VSTGUI::CRect rect;
    std::vector<std::string> lines;
};

/// The wrapped lines and the box: below `element`, above when it does not fit below in `area`, moved left only as far
/// as the right edge of `area` requires. Changes nothing; UI thread, because it measures text.
[[nodiscard]] TooltipLayout layoutTooltip(const std::string& text, const VSTGUI::CRect& element,
                                          const VSTGUI::CRect& area, const TooltipLook& look);

/// The text of an element's tooltip in a box. UI thread.
class PresentationTooltipView final : public VSTGUI::CView {
public:
    PresentationTooltipView(TooltipLook look, TooltipLayout layout);

    void setLayout(TooltipLayout layout);
    [[nodiscard]] const std::vector<std::string>& lines() const noexcept;
    [[nodiscard]] const TooltipLook& look() const noexcept;  // read by the plugins' tooltip cases

private:
    void draw(VSTGUI::CDrawContext* context) override;

    TooltipLook look_;
    std::vector<std::string> lines_;
};

}  // namespace Krate::Plugins::Presentation
