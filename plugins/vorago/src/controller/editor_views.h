#pragma once

// ==============================================================================
// Vorago - what the controller keeps of one editor window
// ==============================================================================
// Krate::Plugins::EditorWindows holds one set per window (plugins/shared/src/ui/editor_windows.h). A slot is null from
// the moment VSTGUI deletes its view. UI thread only.
// ==============================================================================

#include "ui/view_slot.h"

namespace Krate::Plugins {
class ArcKnob;
}  // namespace Krate::Plugins

namespace VSTGUI {
class CTextLabel;  // NOLINT(cppcoreguidelines-virtual-class-destructor): VSTGUI's class, protected virtual dtor by design
}  // namespace VSTGUI

namespace Vorago::UI {
class EcosystemView;
}  // namespace Vorago::UI

namespace Vorago {

struct EditorViews {
    Krate::Plugins::ViewSlot<UI::EcosystemView> ecosystem;
    Krate::Plugins::ViewSlot<Krate::Plugins::ArcKnob> gravityKnob;
    Krate::Plugins::ViewSlot<VSTGUI::CTextLabel> gravityLabel;

    int page = 0;  ///< the page of the strip that this window shows
};

}  // namespace Vorago
