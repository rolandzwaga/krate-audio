#pragma once

// ==============================================================================
// Innexus - what the controller keeps of one editor window
// ==============================================================================
// Krate::Plugins::EditorWindows holds one set per window (plugins/shared/src/ui/editor_windows.h). A slot is null from
// the moment VSTGUI deletes its view. UI thread only.
// ==============================================================================

#include "ui/editor_windows.h"
#include "ui/view_slot.h"

#include "vstgui/lib/controls/ctextlabel.h"
#include "vstgui/lib/cviewcontainer.h"

#include <array>
#include <cstdint>

namespace Krate::Plugins {
class ADSRDisplay;
class ADSRExpandedOverlayView;
} // namespace Krate::Plugins

namespace Innexus {

class HarmonicDisplayView;
class ConfidenceIndicatorView;
class MemorySlotStatusView;
class EvolutionPositionView;
class ModulatorActivityView;

struct EditorViews {
    using ContainerSlot = Krate::Plugins::ViewSlot<VSTGUI::CViewContainer>;

    // They show the processor's DisplayData
    Krate::Plugins::ViewSlot<HarmonicDisplayView> harmonicDisplay;
    Krate::Plugins::ViewSlot<ConfidenceIndicatorView> confidenceIndicator;
    Krate::Plugins::ViewSlot<MemorySlotStatusView> memorySlotStatus;
    Krate::Plugins::ViewSlot<EvolutionPositionView> evolutionPosition;
    std::array<Krate::Plugins::ViewSlot<ModulatorActivityView>, 2> modulatorActivity;
    std::uint32_t displayRevision = 0; ///< the Controller::displayRevision_ that they show

    Krate::Plugins::ViewSlot<Krate::Plugins::ADSRDisplay> adsrDisplay;
    Krate::Plugins::ViewSlot<Krate::Plugins::ADSRExpandedOverlayView> adsrExpandedOverlay;

    Krate::Plugins::ViewSlot<VSTGUI::CTextLabel> sampleFilenameLabel;

    // Shown for some values of Input Source, Exciter Type and Resonance Type
    ContainerSlot sampleLoadContainer;
    ContainerSlot latencyModeContainer;
    ContainerSlot feedbackContainer;
    ContainerSlot impactKnobContainer;
    ContainerSlot bowKnobContainer;
    ContainerSlot modalKnobContainer;
    ContainerSlot waveguideKnobContainer;

    int modInstanceCounter = 0; ///< the modulator panels built so far: the first one is modulator 1
};

using EditorWindows = Krate::Plugins::EditorWindows<EditorViews>;

} // namespace Innexus
