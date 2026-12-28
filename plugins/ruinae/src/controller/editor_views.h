#pragma once

// ==============================================================================
// Ruinae - what the controller keeps of one editor window
// ==============================================================================
// Krate::Plugins::EditorWindows holds one set per window (plugins/shared/src/ui/editor_windows.h). A slot is null from
// the moment VSTGUI deletes its view: a page of the main tab, or a template inside one, goes at every switch, and its
// successor is built before the old one is deleted. UI thread only.
//
// A "rate group" shows while its Sync is off and the "note value group" beside it while Sync is on.
// ==============================================================================

#include "ui/arp_lane.h"
#include "ui/editor_windows.h"
#include "ui/view_slot.h"

#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/cview.h"
#include "vstgui/lib/cvstguitimer.h"

#include <array>
#include <cstdint>

namespace VSTGUI {
class COptionMenu;
} // namespace VSTGUI

namespace Krate::Plugins {
class ADSRDisplay;
class ADSRExpandedOverlayView;
class ArpChordLane;
class ArpConditionLane;
class ArpInversionLane;
class ArpLaneContainer;
class ArpLaneEditor;
class ArpModifierLane;
class ChaosModDisplay;
class EuclideanDotDisplay;
class LfoWaveformDisplay;
class ModMatrixGrid;
class ModRingIndicator;
class RandomModDisplay;
class RunglerDisplay;
class SampleHoldDisplay;
class StepPatternEditor;
class XYMorphPad;
} // namespace Krate::Plugins

namespace Ruinae {

enum class EnvelopeType : std::uint8_t { kAmp, kFilter, kMod };

/// The Sound page.
struct SynthViews {
    using Slot = Krate::Plugins::ViewSlot<VSTGUI::CView>;

    Krate::Plugins::ViewSlot<Krate::Plugins::XYMorphPad> xyMorphPad;
    /// By voice destination index
    std::array<Krate::Plugins::ViewSlot<Krate::Plugins::ModRingIndicator>, 7> ringIndicators;

    Krate::Plugins::ViewSlot<Krate::Plugins::ADSRDisplay> ampEnvDisplay;
    Krate::Plugins::ViewSlot<Krate::Plugins::ADSRDisplay> filterEnvDisplay;
    Krate::Plugins::ViewSlot<Krate::Plugins::ADSRDisplay> modEnvDisplay;

    // One of the two shows, by voice mode
    Slot polyGroup;
    Slot monoGroup;

    // Only while the PolyBLEP template of the oscillator shows; dimmed unless the waveform is Pulse (068 FR-016)
    Slot oscAPWKnob;
    Slot oscBPWKnob;

    // Only while the spectral distortion shows; dimmed by its mode
    Slot spectralCurveDropdown;
    Slot spectralBitsGroup;
};

/// The Mod page.
struct ModViews {
    using Slot = Krate::Plugins::ViewSlot<VSTGUI::CView>;

    Krate::Plugins::ViewSlot<Krate::Plugins::ModMatrixGrid> modMatrixGrid;

    Krate::Plugins::ViewSlot<Krate::Plugins::LfoWaveformDisplay> lfo1WaveformDisplay;
    Krate::Plugins::ViewSlot<Krate::Plugins::LfoWaveformDisplay> lfo2WaveformDisplay;
    Krate::Plugins::ViewSlot<Krate::Plugins::ChaosModDisplay> chaosModDisplay;
    Krate::Plugins::ViewSlot<Krate::Plugins::RunglerDisplay> runglerDisplay;
    Krate::Plugins::ViewSlot<Krate::Plugins::SampleHoldDisplay> sampleHoldDisplay;
    Krate::Plugins::ViewSlot<Krate::Plugins::RandomModDisplay> randomModDisplay;

    Slot lfo1RateGroup;
    Slot lfo1NoteValueGroup;
    Slot lfo2RateGroup;
    Slot lfo2NoteValueGroup;
    Slot chaosRateGroup;
    Slot chaosNoteValueGroup;
    Slot shRateGroup;
    Slot shNoteValueGroup;
    Slot randomRateGroup;
    Slot randomNoteValueGroup;

    Slot sidechainIndicatorEnvFollower;
    Slot sidechainIndicatorPitchFollower;
    Slot sidechainIndicatorTransient;
};

/// The Seq page: the trance gate and the arpeggiator.
struct ArpViews {
    using Slot = Krate::Plugins::ViewSlot<VSTGUI::CView>;

    // Trance gate
    Krate::Plugins::ViewSlot<Krate::Plugins::StepPatternEditor> stepPatternEditor;
    Krate::Plugins::ViewSlot<VSTGUI::COptionMenu> presetDropdown;
    Slot euclideanControlsGroup; ///< shows while Euclidean is on
    Slot tranceGateRateGroup;
    Slot tranceGateNoteValueGroup;

    // Arpeggiator (079-layout-framework + 080-specialized-lane-types)
    Krate::Plugins::ViewSlot<Krate::Plugins::ArpLaneContainer> arpLaneContainer;
    Krate::Plugins::ViewSlot<Krate::Plugins::ArpLaneEditor> velocityLane;
    Krate::Plugins::ViewSlot<Krate::Plugins::ArpLaneEditor> gateLane;
    Krate::Plugins::ViewSlot<Krate::Plugins::ArpLaneEditor> pitchLane;
    Krate::Plugins::ViewSlot<Krate::Plugins::ArpLaneEditor> ratchetLane;
    Krate::Plugins::ViewSlot<Krate::Plugins::ArpModifierLane> modifierLane;
    Krate::Plugins::ViewSlot<Krate::Plugins::ArpConditionLane> conditionLane;
    Krate::Plugins::ViewSlot<Krate::Plugins::ArpChordLane> chordLane;
    Krate::Plugins::ViewSlot<Krate::Plugins::ArpInversionLane> inversionLane;
    Slot arpRateGroup;
    Slot arpNoteValueGroup;
    Slot arpEuclideanGroup; ///< knobs and dot display; shows while Euclidean is on
    Krate::Plugins::ViewSlot<Krate::Plugins::EuclideanDotDisplay> euclideanDotDisplay;
    Krate::Plugins::ViewSlot<VSTGUI::CControl> diceButton;
    // Dimmed while Scale Type is Chromatic (084-arp-scale-mode)
    Slot arpRootNoteGroup;
    Slot arpQuantizeInputGroup;

    // What the ticks have shown in the lanes, in the order of Controller::getArpLane
    static constexpr int kLaneCount = 8;
    using SkipCodes = std::array<long, kLaneCount>;
    std::array<Krate::Plugins::PlayheadTrailState, kLaneCount> laneTrailStates{};
    std::array<std::int32_t, kLaneCount> lastPolledSteps{-1, -1, -1, -1, -1, -1, -1, -1};
    SkipCodes lastSkipCodes{}; ///< a code that differs from it is a new skip
};

/// The FX page.
struct FxViews {
    using Slot = Krate::Plugins::ViewSlot<VSTGUI::CView>;

    Slot delayTimeGroup;
    Slot delayNoteValueGroup;

    // One of the four shows, by modulation type
    Slot noModulationGroup;
    Slot phaserControlsGroup;
    Slot flangerControlsGroup;
    Slot chorusControlsGroup;

    Slot phaserRateGroup;
    Slot phaserNoteValueGroup;
    Slot flangerRateGroup;
    Slot flangerNoteValueGroup;
    Slot chorusRateGroup;
    Slot chorusNoteValueGroup;

    std::array<Slot, 4> harmonizerVoiceRows; ///< dimmed above the number of voices
};

/// The settings drawer. A new window starts with it closed.
struct DrawerState {
    bool targetOpen = false; ///< where it goes; turned by each click, also in the middle of the way
    bool open = false;       ///< where it was when it last stood still
    float progress = 0.0F;   ///< 0 = closed, 1 = open
    VSTGUI::SharedPointer<VSTGUI::CVSTGUITimer> animation; ///< only while it moves
};

/// What lies over the pages.
struct OverlayViews {
    Krate::Plugins::ViewSlot<Krate::Plugins::ADSRExpandedOverlayView> adsrExpandedOverlay;
    EnvelopeType envelope = EnvelopeType::kAmp; ///< the one that the expanded overlay shows

    Krate::Plugins::ViewSlot<VSTGUI::CView> settingsDrawer;
    Krate::Plugins::ViewSlot<VSTGUI::CView> settingsOverlay; ///< behind the drawer; a click on it closes the drawer
    Krate::Plugins::ViewSlot<VSTGUI::CControl> gearButton;
    DrawerState drawer;
};

struct EditorViews {
    SynthViews synth;
    ModViews mod;
    ArpViews arp;
    FxViews fx;
    OverlayViews overlay;
};

using EditorWindows = Krate::Plugins::EditorWindows<EditorViews>;

} // namespace Ruinae
