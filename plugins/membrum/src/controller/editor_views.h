#pragma once

// ==============================================================================
// Membrum - what the controller keeps of one editor window
// ==============================================================================
// Krate::Plugins::EditorWindows holds one set per window (plugins/shared/src/ui/editor_windows.h). A slot is null from
// the moment VSTGUI deletes its view. UI thread only.
//
// The selected-pad panel has two pages, Simple and Advanced, and VSTGUI builds a page each time it is shown. A slot of
// a view that is on a page has the view of the page that was built last.
// ==============================================================================

#include "ui/editor_windows.h"
#include "ui/view_slot.h"

#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/controls/ctextlabel.h"

namespace Krate::Plugins {
class ADSRDisplay;
class ADSRExpandedOverlayView;
class PitchEnvelopeDisplay;
class XYMorphPad;
} // namespace Krate::Plugins

namespace Membrum {

namespace UI {
class InlinePresetBrowserView;
class KitMetersView;
class PadGridView;
} // namespace UI

struct EditorViews {
    using ControlSlot = Krate::Plugins::ViewSlot<VSTGUI::CControl>;
    using LabelSlot = Krate::Plugins::ViewSlot<VSTGUI::CTextLabel>;

    Krate::Plugins::ViewSlot<UI::PadGridView> padGrid;

    // The kit column. verifyView() knows the labels by how their titles begin: "CPU", "ActiveVoices", "PresetStatus".
    Krate::Plugins::ViewSlot<UI::KitMetersView> kitMeters;
    LabelSlot cpuLabel;
    LabelSlot activeVoicesLabel;
    LabelSlot presetStatusLabel; ///< a preset that did not load
    Krate::Plugins::ViewSlot<UI::InlinePresetBrowserView> kitInlineBrowser;
    Krate::Plugins::ViewSlot<UI::InlinePresetBrowserView> padInlineBrowser;

    // On both pages
    ControlSlot outputBusSelector; ///< its tooltip warns of a bus that the host has not activated (FR-066)
    Krate::Plugins::ViewSlot<Krate::Plugins::PitchEnvelopeDisplay> pitchEnvelopeDisplay;
    ControlSlot sizeKnob; ///< MB-083
    LabelSlot sizeLabel; ///< "Size", never the "Body Size" macro label

    // On the Advanced page: Material Morph, dimmed as a whole while it is off
    Krate::Plugins::ViewSlot<Krate::Plugins::XYMorphPad> xyMorphPad;
    ControlSlot morphDuration;
    ControlSlot morphCurve;
    LabelSlot morphDurLabel;

    // The filter envelope: on the Advanced page, and large in an overlay of the window
    Krate::Plugins::ViewSlot<Krate::Plugins::ADSRDisplay> filterEnvDisplay;
    Krate::Plugins::ViewSlot<Krate::Plugins::ADSRExpandedOverlayView> filterEnvOverlay;
    Krate::Plugins::ViewSlot<Krate::Plugins::ADSRDisplay> filterEnvOverlayDisplay;
};

using EditorWindows = Krate::Plugins::EditorWindows<EditorViews>;

} // namespace Membrum
