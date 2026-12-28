#pragma once

// ==============================================================================
// Seraphis - what the editor windows probe needs to know of this plugin (specs/krate-demo-phase27 FR-040)
// ==============================================================================

#include <editor_windows_probe.h>

/// PLACEHOLDER(T127)
[[nodiscard]] inline Krate::TestSupport::EditorWindowsHooks editorWindowsHooks() {
    return {};
}
