#pragma once

// ==============================================================================
// Iterum - what the controller keeps of one editor window
// ==============================================================================
// Krate::Plugins::EditorWindows holds one set per window (plugins/shared/src/ui/editor_windows.h). Iterum's set is
// empty: the update banner is in the shared part, the page is the Mode parameter, and the mode switch rebuilds the
// panels, so every other view is looked up by its tag in the frame of its window. UI thread only.
// ==============================================================================

#include "ui/editor_windows.h"

namespace Iterum {

struct EditorViews {};

using EditorWindows = Krate::Plugins::EditorWindows<EditorViews>;

} // namespace Iterum
