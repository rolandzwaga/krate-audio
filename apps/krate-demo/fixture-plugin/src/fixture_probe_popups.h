#pragma once
// Krate Demo fixture: the probe variant's popups and platform tooltip (specs/krate-demo-phase3 plan §3.4, PD9; FR-062
// (a), (b), FR-063, FR-103). Compiled into the probe core only (krate_demo_fixture_probe_core); include this header only
// inside #ifdef KRATE_DEMO_FIXTURE_PROBE_POPUPS blocks. The anchor rectangle is internal and never leaves the plugin.
// Frozen.

#include "vstgui/lib/crect.h"
#include "vstgui/lib/vstguifwd.h"

namespace Krate::DemoFixture {

class FixtureProbePopups {
public:
    // The native COptionMenu (FR-062 (a)); returns after popup() returns.
    static bool openNative(VSTGUI::CFrame* frame, const VSTGUI::CRect& anchor) noexcept;
    // VSTGUI's generic option menu (FR-062 (b)).
    static bool openGeneric(VSTGUI::CFrame* frame, const VSTGUI::CRect& anchor) noexcept;
    // The platform tooltip (FR-063).
    static void showPlatformTooltip(VSTGUI::CFrame* frame, const VSTGUI::CRect& rect, const char* utf8) noexcept;
    static void hidePlatformTooltip(VSTGUI::CFrame* frame) noexcept;
};

} // namespace Krate::DemoFixture
