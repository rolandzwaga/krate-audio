#pragma once

// ==============================================================================
// Seraphis - what the plugin declares for the Presentation API (Krate Demo Phase 17)
// ==============================================================================
// Spec: specs/krate-demo-phase17/spec.md (FR-005, FR-012, FR-014, FR-057)
// Plan: specs/krate-demo-phase17/plan.md (section 3.11)
//
// 128 rows: 1 panel, 7 tabs, 96 controls, 15 popups and 9 regions. The helper derives everything else from them.
//
// Compiled only when KRATE_PRESENTATION_API is ON (Windows presentation builds, never a product build).
// ==============================================================================

#if KRATE_PRESENTATION_API

#include "presentation/helper/presentation_element_table.h"  // plugins/shared/src

namespace Seraphis {

/// Any thread.
[[nodiscard]] const Krate::Plugins::Presentation::ElementTable& presentationTable() noexcept;

// Class tests for the views without a tag. UI thread.
[[nodiscard]] bool isCloudView(const VSTGUI::CView& view);
[[nodiscard]] bool isDrawer(const VSTGUI::CView& view);
[[nodiscard]] bool isZoomMenu(const VSTGUI::CView& view);
[[nodiscard]] bool isUpdateCheckButton(const VSTGUI::CView& view);

}  // namespace Seraphis

#endif  // KRATE_PRESENTATION_API
