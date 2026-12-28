#pragma once

// ==============================================================================
// Seraphis - what the controller keeps of one editor window
// ==============================================================================
// Krate::Plugins::EditorWindows holds one set per window (plugins/shared/src/ui/editor_windows.h). A slot is null from
// the moment VSTGUI deletes its view. UI thread only.
// ==============================================================================

#include "ui/view_slot.h"

#include <array>

namespace VSTGUI {
class CControl;  // NOLINT(cppcoreguidelines-virtual-class-destructor): VSTGUI's class, protected virtual dtor by design
}  // namespace VSTGUI

namespace Seraphis::UI {
class CloudView;
class DrawerContainer;
class MacroRingKnob;
}  // namespace Seraphis::UI

namespace Seraphis {

struct EditorViews {
    Krate::Plugins::ViewSlot<UI::CloudView> cloudView;
    Krate::Plugins::ViewSlot<UI::DrawerContainer> drawer;
    Krate::Plugins::ViewSlot<VSTGUI::CControl> drawerHandle;
    Krate::Plugins::ViewSlot<VSTGUI::CControl> slotBar;
    std::array<Krate::Plugins::ViewSlot<UI::MacroRingKnob>, 5> macroRings;

    int slot = 0;                    ///< the morph slot that this window shows and edits
    int subControllerInstances = 0;  ///< counted up in createSubController
};

}  // namespace Seraphis
