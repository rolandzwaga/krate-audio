#pragma once

// ==============================================================================
// Gradus - what the controller keeps of one editor window
// ==============================================================================
// Krate::Plugins::EditorWindows holds one set per window (plugins/shared/src/ui/editor_windows.h). A slot is null from
// the moment VSTGUI deletes its view. UI thread only.
//
// The strip, the ring and the speed curves count the lanes in another order than Controller::getArpLane does
// (controller_arp.cpp has both). The arrays below are in the order of the strip.
// ==============================================================================

#include "ui/arp_lane.h"
#include "ui/editor_windows.h"
#include "ui/lane_constants.h"
#include "ui/ring_data_bridge.h"
#include "ui/speed_curve_data.h"
#include "ui/view_slot.h"

#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/cview.h"
#include "vstgui/lib/cviewcontainer.h"

#include <array>
#include <cstddef>

namespace VSTGUI {
class COptionMenu;
} // namespace VSTGUI

namespace Gradus {

class DetailStrip;
class MarkovMatrixEditor;
class PinFlagStrip;
class RingDisplay;
class SpeedCurveEditor;

/// The Speed Curve bar and the curve editors. Those of the strip's lanes lie over the lane editor and are children of the
/// frame, as the bar is. The last one, of the Sequencer Note lane, is on the piano-roll page with its own switch and
/// menu, which exist while Source is Sequencer.
struct SpeedCurveViews {
    static constexpr std::size_t kSequencerNoteLane = kLaneCount;  ///< behind the lanes of the strip

    std::array<Krate::Plugins::ViewSlot<SpeedCurveEditor>, kSpeedCurveLaneCount> editors;
    std::array<Krate::Plugins::ViewSlot<VSTGUI::CView>, kLaneCount> depthKnobs;
    Krate::Plugins::ViewSlot<VSTGUI::CViewContainer> container; ///< with a background; holds the knobs and the three below
    Krate::Plugins::ViewSlot<VSTGUI::CControl> toggle;
    Krate::Plugins::ViewSlot<VSTGUI::CView> depthLabel;
    Krate::Plugins::ViewSlot<VSTGUI::COptionMenu> presetMenu;

    Krate::Plugins::ViewSlot<VSTGUI::CControl> sequencerToggle;
    Krate::Plugins::ViewSlot<VSTGUI::COptionMenu> sequencerPresetMenu;
    Krate::Plugins::ViewSlot<VSTGUI::CView> sequencerScroll; ///< the piano roll; makes room for the curve

    int selectedLane = 0;
};

struct EditorViews {
    using LaneSlot = Krate::Plugins::ViewSlot<Krate::Plugins::IArpLane>;
    using Slot = Krate::Plugins::ViewSlot<VSTGUI::CView>;

    // The nine lanes, made in constructArpLanes
    LaneSlot velocityLane;
    LaneSlot gateLane;
    LaneSlot pitchLane;
    LaneSlot ratchetLane;
    LaneSlot modifierLane;
    LaneSlot conditionLane;
    LaneSlot chordLane;
    LaneSlot inversionLane;
    LaneSlot midiDelayLane;

    Krate::Plugins::ViewSlot<RingDisplay> ringDisplay;
    Krate::Plugins::ViewSlot<DetailStrip> detailStrip;
    /// What the ring draws. The ring outlives this set, so the controller takes it off the ring when the window closes.
    RingDataBridge ringDataBridge;

    // The controls that show with their lane only
    std::array<Slot, 8> laneSwingKnobs;
    std::array<Slot, 8> laneJitterKnobs;
    // Ratchet: decay and sub-step shuffle
    Slot ratchetDecayKnob;
    Slot ratchetDecayLabel;
    Slot ratchetSubSwingKnob;
    Slot ratchetSubSwingLabel;
    // Chord and Inversion: strum
    Slot strumTimeKnob;
    Slot strumTimeLabel;
    Slot strumDirectionMenu;
    Slot strumDirectionLabel;
    // Velocity: velocity curve
    Slot velCurveKnob;
    Slot velCurveLabel;
    Slot velCurveTypeMenu;
    Slot velCurveTypeLabel;
    // Pitch: transpose, pin note, note range and the row of 32 pin toggles
    Slot transposeKnob;
    Slot transposeLabel;
    Slot pinNoteKnob;
    Slot pinNoteLabel;
    Slot rangeLowKnob;
    Slot rangeLowLabel;
    Slot rangeHighKnob;
    Slot rangeHighLabel;
    Slot rangeModeMenu;
    Krate::Plugins::ViewSlot<PinFlagStrip> pinFlagStrip;
    // Modifier: accent velocity
    Slot accentVelocityKnob;
    Slot accentVelocityLabel;

    Krate::Plugins::ViewSlot<MarkovMatrixEditor> markovEditor; ///< visible with Mode Markov and Source Live only

    SpeedCurveViews speedCurves;
};

using EditorWindows = Krate::Plugins::EditorWindows<EditorViews>;

} // namespace Gradus
