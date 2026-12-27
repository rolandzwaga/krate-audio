#pragma once
// Krate Demo fixture tests: the fixture's frame, drawn off screen (specs/krate-demo-phase23 plan section 3.3).

#include "presentation_highlight_look_probe.h"

#include "vstgui/lib/cframe.h"

namespace Krate::DemoFixture::Test {

// The open editor with its overlays, drawn into memory at this many pixels per design unit. UI thread. A headless frame
// will do.
[[nodiscard]] Krate::TestSupport::LookPicture renderFixtureFrame(VSTGUI::CFrame& frame, double scale);

} // namespace Krate::DemoFixture::Test
