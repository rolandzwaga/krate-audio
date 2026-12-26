#pragma once

// ==============================================================================
// Profundum - what the plugin declares for the Presentation API (Krate Demo Phase 17)
// ==============================================================================
// Spec: specs/krate-demo-phase17/spec.md (FR-005, FR-012, FR-014, FR-057)
// Plan: specs/krate-demo-phase17/plan.md (section 3.11)
//
// 147 rows: 5 tabs, 14 sections, 96 controls, 14 popups and 18 regions. The helper derives everything else from them.
//
// Compiled only when KRATE_PRESENTATION_API is ON (Windows presentation builds, never a product build).
// ==============================================================================

#if KRATE_PRESENTATION_API

#include "presentation/helper/presentation_element_table.h"  // plugins/shared/src

namespace Profundum {

/// Any thread.
[[nodiscard]] const Krate::Plugins::Presentation::ElementTable& presentationTable() noexcept;

// Class tests: a view passes at most one of them, whatever its base classes are. UI thread.
[[nodiscard]] bool isContainer(const VSTGUI::CView& view);
[[nodiscard]] bool isSegmentButton(const VSTGUI::CView& view);  // a zoom control too
[[nodiscard]] bool isArcKnob(const VSTGUI::CView& view);
[[nodiscard]] bool isOffsetRingKnob(const VSTGUI::CView& view);
[[nodiscard]] bool isBipolarSlider(const VSTGUI::CView& view);
[[nodiscard]] bool isMorphIndicatorSlider(const VSTGUI::CView& view);
[[nodiscard]] bool isParamDisplay(const VSTGUI::CView& view);
[[nodiscard]] bool isAdsrDisplay(const VSTGUI::CView& view);
[[nodiscard]] bool isOptionMenu(const VSTGUI::CView& view);
[[nodiscard]] bool isTextButton(const VSTGUI::CView& view);
[[nodiscard]] bool isTextEdit(const VSTGUI::CView& view);
[[nodiscard]] bool isTextLabel(const VSTGUI::CView& view);

}  // namespace Profundum

#endif  // KRATE_PRESENTATION_API
