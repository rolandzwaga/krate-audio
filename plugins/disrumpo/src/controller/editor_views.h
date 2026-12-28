#pragma once

// ==============================================================================
// Disrumpo - what the controller keeps of one editor window
// ==============================================================================
// Krate::Plugins::EditorWindows holds one set per window (plugins/shared/src/ui/editor_windows.h). A slot is null from
// the moment VSTGUI deletes its view. UI thread only.
//
// Level meters, modulation sliders and the containers that a parameter shows are not here: they are looked up in the
// frame of their window.
// ==============================================================================

#include "controller/keyboard_shortcut_handler.h"
#include "ui/editor_windows.h"
#include "ui/view_slot.h"

#include <array>
#include <memory>

namespace Disrumpo {

class DynamicNodeSelector;
class MorphPad;
class SpectrumDisplay;
class SweepIndicator;

struct EditorViews {
    static constexpr int kMaxBands = 4;

    Krate::Plugins::ViewSlot<SpectrumDisplay> spectrum;
    Krate::Plugins::ViewSlot<SweepIndicator> sweep;
    std::array<Krate::Plugins::ViewSlot<MorphPad>, kMaxBands> morphPads;

    /// The selectors of the expanded strips. The compact (auto-hide) ones on the Shape pages are not here: a
    /// UIViewSwitchContainer frees them on every Main/Shape switch (D-061).
    std::array<Krate::Plugins::ViewSlot<DynamicNodeSelector>, kMaxBands> nodeSelectors;

    /// The keyboard hook of the frame, from didOpen to willClose.
    std::unique_ptr<KeyboardShortcutHandler> keyboard;

    /// The state of the modulation panel that the window has the size for: only a change asks the host again.
    bool modPanelShown = false;
};

using EditorWindows = Krate::Plugins::EditorWindows<EditorViews>;

} // namespace Disrumpo
