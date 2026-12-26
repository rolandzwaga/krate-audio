#pragma once

// ==============================================================================
// Seraphis - the highlight and tooltip views of the Presentation API (Krate Demo Phase 13)
// ==============================================================================
// Spec: specs/krate-demo-phase13/spec.md (FR-034, FR-036, FR-042, FR-057)
// Plan: specs/krate-demo-phase13/plan.md (section 3.9)
//
// The phase's only two view classes. Both are children of the frame, in design coordinates, so zoom and content scale
// move them without code. UI thread only.
//
// Compiled only when KRATE_PRESENTATION_API is ON (Windows presentation builds, never a product build).
// ==============================================================================

#if KRATE_PRESENTATION_API

#include "vstgui/lib/ccolor.h"
#include "vstgui/lib/cfont.h"
#include "vstgui/lib/crect.h"
#include "vstgui/lib/cview.h"
#include "vstgui/lib/vstguibase.h"

#include <string>
#include <vector>

namespace Seraphis::UI {

class PresentationHighlightView final : public VSTGUI::CView {  // outline only
public:
    explicit PresentationHighlightView(const VSTGUI::CRect& designRect);

private:
    void draw(VSTGUI::CDrawContext* context) override;
};

struct TooltipLook {
    VSTGUI::CColor panel, text, accent;
    VSTGUI::SharedPointer<VSTGUI::CFontDesc> font;
};

struct TooltipLayout {
    VSTGUI::CRect rect;
    std::vector<std::string> lines;
};

/// The wrapped lines and the box: below `element`, above when it does not fit below in `area`, moved left only as far as
/// the right edge of `area` requires. Pure.
[[nodiscard]] TooltipLayout layoutTooltip(const std::string& text, const VSTGUI::CRect& element,
                                          const VSTGUI::CRect& area, const TooltipLook& look);

class PresentationTooltipView final : public VSTGUI::CView {
public:
    PresentationTooltipView(TooltipLook look, TooltipLayout layout);

    void setLayout(TooltipLayout layout);
    [[nodiscard]] const std::vector<std::string>& lines() const noexcept;
    [[nodiscard]] const TooltipLook& look() const noexcept;

private:
    void draw(VSTGUI::CDrawContext* context) override;

    TooltipLook look_;
    std::vector<std::string> lines_;
};

}  // namespace Seraphis::UI

#endif  // KRATE_PRESENTATION_API
