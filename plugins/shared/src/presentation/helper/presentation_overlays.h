#pragma once

// ==============================================================================
// Presentation helper - the highlight and tooltip views (Krate Demo Phase 17)
// ==============================================================================
// Spec: specs/krate-demo-phase17/spec.md (FR-003, FR-010, FR-017)
// Plan: specs/krate-demo-phase17/plan.md (section 3.8)
//
// The helper's only two view classes. Both are children of the frame, in design coordinates, so zoom and content scale
// move them without code.
//
// Thread: UI thread only.
// ==============================================================================

#include "vstgui/lib/ccolor.h"
#include "vstgui/lib/cfont.h"
#include "vstgui/lib/crect.h"
#include "vstgui/lib/cview.h"
#include "vstgui/lib/vstguibase.h"

#include <string>
#include <vector>

namespace Krate::Plugins::Presentation {

/// An outline. UI thread.
class PresentationHighlightView final : public VSTGUI::CView {
public:
    explicit PresentationHighlightView(const VSTGUI::CRect& designRect);

private:
    void draw(VSTGUI::CDrawContext* context) override;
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
