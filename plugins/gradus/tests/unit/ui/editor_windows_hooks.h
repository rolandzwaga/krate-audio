#pragma once

// ==============================================================================
// Gradus - what the editor windows probe needs to know of this plugin (specs/krate-demo-phase27 FR-040)
// ==============================================================================
// One UIViewSwitchContainer, ruled by Source, shows the piano roll or nothing. The strip shows one of nine lanes by
// itself. The processor sends ten playheads, as read-only parameters; the controller shows nine of them, and the rest
// of what a parameter changes, in its tick, and the piano roll follows its own.
//
// The lanes have two orders. The strip, the ring and the curves go Velocity, Gate, Pitch, Modifier, Condition, Ratchet,
// Chord, Inversion, Delay; the type of a lane (ClipboardLaneType) goes ..., Ratchet, Modifier, Condition, ...
//
// Plugin types are written ::Gradus::..., as in the hooks of the other plugins.
// ==============================================================================

#include "controller/controller.h"
#include "parameters/component_state.h"
#include "plugin_ids.h"
#include "ui/detail_strip.h"
#include "ui/lane_tab_bar.h"
#include "ui/markov_matrix_editor.h"
#include "ui/midi_delay_lane_editor.h"
#include "ui/piano_roll_view.h"
#include "ui/pin_flag_strip.h"
#include "ui/ring_display.h"
#include "ui/ring_geometry.h"
#include "ui/ring_renderer.h"
#include "ui/speed_curve_data.h"
#include "ui/speed_curve_editor.h"
#include "update/gradus_update_config.h"

#include "ui/arp_chord_lane.h"  // plugins/shared/src, like the eight below
#include "ui/arp_condition_lane.h"
#include "ui/arp_inversion_lane.h"
#include "ui/arp_lane.h"
#include "ui/arp_lane_editor.h"
#include "ui/arp_lane_header.h"
#include "ui/arp_modifier_lane.h"
#include "ui/preset_overlays.h"
#include "ui/save_preset_dialog_view.h"

#include "pluginterfaces/base/smartpointer.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include "vstgui/lib/cbuttonstate.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/ctextedit.h"
#include "vstgui/lib/cview.h"
#include "vstgui/lib/cviewcontainer.h"
#include "vstgui/lib/iviewlistener.h"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

// LAST on purpose: they pull <windows.h> in on Windows.
#include <editor_windows_probe.h>
#include <preset_browser_probe.h>

namespace GradusTest::EditorWindowsHooksDetail {

using Krate::Plugins::ArpLaneHeader;
using Krate::Plugins::ClipboardLaneType;
using Krate::Plugins::IArpLane;
using Krate::TestSupport::EditorWindowsProbeDetail::DescriptionText;

[[nodiscard]] inline ::Gradus::Controller& asGradus(Steinberg::Vst::EditController& controller) {
    return dynamic_cast<::Gradus::Controller&>(controller);
}

// ------------------------------------------------------------------------------
// The views of a window
// ------------------------------------------------------------------------------

/// The one view of this type in the window.
template <typename View>
[[nodiscard]] View& only(VSTGUI::CFrame& window) {
    std::vector<View*> found;
    Krate::TestSupport::collectViews<View>(&window, found);
    REQUIRE(found.size() == 1);
    return *found.front();
}

[[nodiscard]] inline VSTGUI::CViewContainer& containerAt(const VSTGUI::CViewContainer& parent, std::uint32_t index) {
    VSTGUI::CView* const view = parent.getView(index);
    REQUIRE(view != nullptr);
    REQUIRE(view->asViewContainer() != nullptr);
    return *view->asViewContainer();
}

[[nodiscard]] inline IArpLane& laneIn(VSTGUI::CFrame& window, ClipboardLaneType type) {
    std::vector<IArpLane*> lanes;
    Krate::TestSupport::collectViews<IArpLane>(&window, lanes);
    std::erase_if(lanes, [type](const IArpLane* lane) {
        return lane->getLaneTypeId() != static_cast<std::int32_t>(type);
    });
    INFO("the lane of type " << static_cast<int>(type));
    REQUIRE(lanes.size() == 1);
    return *lanes.front();
}

/// The header of each lane that has a clipboard type, so not of Delay; nullptr for any other view.
[[nodiscard]] inline const ArpLaneHeader* headerOf(const VSTGUI::CView& view) {
    if (const auto* const lane = dynamic_cast<const Krate::Plugins::ArpLaneEditor*>(&view))
        return &lane->headerForTest();
    if (const auto* const lane = dynamic_cast<const Krate::Plugins::ArpModifierLane*>(&view))
        return &lane->headerForTest();
    if (const auto* const lane = dynamic_cast<const Krate::Plugins::ArpConditionLane*>(&view))
        return &lane->headerForTest();
    if (const auto* const lane = dynamic_cast<const Krate::Plugins::ArpChordLane*>(&view))
        return &lane->headerForTest();
    if (const auto* const lane = dynamic_cast<const Krate::Plugins::ArpInversionLane*>(&view))
        return &lane->headerForTest();
    return nullptr;
}

[[nodiscard]] inline const ArpLaneHeader& headerIn(VSTGUI::CFrame& window, ClipboardLaneType type) {
    const ArpLaneHeader* const header = headerOf(*laneIn(window, type).getView());
    REQUIRE(header != nullptr);
    return *header;
}

/// What the active steps of a lane show.
[[nodiscard]] inline std::vector<float> stepsOf(const IArpLane& lane) {
    std::vector<float> steps;
    for (std::int32_t step = 0; step < lane.getActiveLength(); ++step)
        steps.push_back(lane.getNormalizedStepValue(step));
    return steps;
}

// ------------------------------------------------------------------------------
// Custom views, as text; describeSharedView() knows the others
// ------------------------------------------------------------------------------

/// The ring draws the lanes of its data source, not values of its own.
[[nodiscard]] inline std::string describeRing(::Gradus::RingRenderer& ring) {
    constexpr int kLanes = 8;  // Delay has no ring
    DescriptionText text("RingRenderer");
    text.add("selected", ring.selectedLaneForTest()).addEach("hit-steps", kLanes, [&ring](int lane) {
        return ring.geometry().laneStepCount(lane);
    });
    const ::Gradus::IRingDataSource* const data = ring.dataSourceForTest();
    if (data == nullptr)
        return text.add("data", false).take();
    for (int lane = 0; lane < kLanes; ++lane) {
        text.add("playhead", data->getPlayheadStep(lane))
            .addEach("steps", data->getStepCount(lane),
                     [data, lane](int step) { return data->getNormalizedValue(lane, step); });
    }
    return text.add("euclidean", data->isEuclideanEnabled())
        .add("hits", data->getEuclideanHits())
        .add("steps", data->getEuclideanSteps())
        .add("rotation", data->getEuclideanRotation())
        .take();
}

[[nodiscard]] inline std::string describeMarkov(const ::Gradus::MarkovMatrixEditor& matrix) {
    constexpr int kSize = ::Gradus::MarkovMatrixEditor::kDim;
    return DescriptionText("MarkovMatrixEditor")
        .add("expanded", matrix.isExpanded())
        .addEach("cells", kSize * kSize, [&matrix](int i) { return matrix.getCellValue(i / kSize, i % kSize); })
        .take();
}

[[nodiscard]] inline std::string describeCurve(const ::Gradus::SpeedCurveEditor& editor) {
    const ::Gradus::SpeedCurveData& curve = editor.curveData();
    DescriptionText text("SpeedCurveEditor");
    text.add("enabled", curve.enabled).add("preset", curve.presetIndex);
    for (const ::Gradus::SpeedCurvePoint& point : curve.points) {
        const std::array<float, 6> numbers = {point.x,       point.y,        point.cpLeftX,
                                              point.cpLeftY, point.cpRightX, point.cpRightY};
        text.addEach("point", static_cast<int>(numbers.size()),
                     [&numbers](int i) { return numbers[static_cast<std::size_t>(i)]; });
    }
    return text.take();
}

[[nodiscard]] inline std::string describeDelayLane(const ::Gradus::MidiDelayLaneEditor& lane) {
    using ::Gradus::MidiDelayLaneEditor;
    DescriptionText text("MidiDelayLaneEditor");
    text.add("collapsed", lane.isCollapsed())
        .add("speed", lane.headerForTest().getSpeedMultiplier())
        .add("playhead", lane.playheadStepForTest());
    for (int row = 0; row < MidiDelayLaneEditor::kRowCount; ++row) {
        text.addEach("row", lane.getActiveLength(), [&lane, row](int step) {
            return lane.getStepValue(step, static_cast<MidiDelayLaneEditor::KnobRow>(row));
        });
    }
    return text.take();
}

[[nodiscard]] inline std::string describePianoRoll(const ::Gradus::PianoRollView& roll) {
    const auto& steps = roll.stepsForTest();
    const auto count = static_cast<int>(steps.size());
    return DescriptionText("PianoRollView")
        .add("length", roll.activeLengthForTest())
        .add("playhead", roll.playheadStepForTest())
        .addEach("pitches", count, [&steps](int i) { return steps[static_cast<std::size_t>(i)].pitch; })
        .addEach("rests", count, [&steps](int i) { return steps[static_cast<std::size_t>(i)].isRest; })
        .take();
}

/// Takes a view that was attached by hand off its parent before it is deleted. VSTGUI does that only for the views of
/// an attached container.
class AttachedByHand final : public VSTGUI::ViewListenerAdapter {
public:
    void viewWillDelete(VSTGUI::CView* view) override {
        view->unregisterViewListener(this);
        view->removed(view->getParentView());
    }
};

/// The piano roll follows its parameters only while it is attached, and a headless frame attaches no view.
inline void attachPianoRollIn(VSTGUI::CViewContainer& container) {
    static AttachedByHand listener;
    std::vector<::Gradus::PianoRollView*> rolls;
    container.forEachChild([&rolls](VSTGUI::CView* child) {
        if (auto* const roll = dynamic_cast<::Gradus::PianoRollView*>(child))
            rolls.push_back(roll);
    });
    for (::Gradus::PianoRollView* const roll : rolls) {
        if (roll->isAttached())
            continue;
        roll->registerViewListener(&listener);
        REQUIRE(roll->attached(&container));
    }
}

/// `delayLane` is the Delay lane that was described last: the overlay with its playhead lies in it, comes after it, and
/// has no getter of its own.
[[nodiscard]] inline std::optional<std::string> describe(VSTGUI::CView& view,
                                                         const ::Gradus::MidiDelayLaneEditor*& delayLane) {
    if (VSTGUI::CViewContainer* const container = view.asViewContainer())
        attachPianoRollIn(*container);  // a container is described before the views in it

    if (const auto* const display = dynamic_cast<const ::Gradus::RingDisplay*>(&view))
        return DescriptionText("RingDisplay").add("selected", display->getRenderer()->selectedLaneForTest()).take();
    if (auto* const ring = dynamic_cast<::Gradus::RingRenderer*>(&view))
        return describeRing(*ring);
    if (const auto* const strip = dynamic_cast<const ::Gradus::DetailStrip*>(&view))
        return DescriptionText("DetailStrip").add("selected", strip->selectedLane()).take();
    if (const auto* const tabs = dynamic_cast<const ::Gradus::LaneTabBar*>(&view))
        return DescriptionText("LaneTabBar").add("selected", tabs->selectedTab()).take();
    if (const auto* const pins = dynamic_cast<const ::Gradus::PinFlagStrip*>(&view)) {
        return DescriptionText("PinFlagStrip")
            .addEach("pins", pins->getNumSteps(), [pins](int step) { return pins->getStepValue(step); })
            .take();
    }
    if (const auto* const matrix = dynamic_cast<const ::Gradus::MarkovMatrixEditor*>(&view))
        return describeMarkov(*matrix);
    if (const auto* const curve = dynamic_cast<const ::Gradus::SpeedCurveEditor*>(&view))
        return describeCurve(*curve);
    if (const auto* const lane = dynamic_cast<const ::Gradus::MidiDelayLaneEditor*>(&view)) {
        delayLane = lane;
        return describeDelayLane(*lane);
    }
    if (dynamic_cast<const ::Gradus::PlayheadOverlayView*>(&view) != nullptr) {
        REQUIRE(delayLane != nullptr);
        return DescriptionText("PlayheadOverlayView").add("playhead", delayLane->playheadStepForTest()).take();
    }
    if (const auto* const roll = dynamic_cast<const ::Gradus::PianoRollView*>(&view))
        return describePianoRoll(*roll);

    const ArpLaneHeader* const header = headerOf(view);
    if (header == nullptr)
        return std::nullopt;
    const std::optional<std::string> lane = Krate::TestSupport::EditorWindowsProbeDetail::describeSharedView(view);
    REQUIRE(lane.has_value());
    return DescriptionText(*lane)
        .add("speed", header->getSpeedMultiplier())
        .add("paste", header->isPasteEnabled())
        .take();
}

/// The views with a playhead.
[[nodiscard]] inline bool showsProcessorData(VSTGUI::CView& view) {
    return dynamic_cast<const IArpLane*>(&view) != nullptr ||
           dynamic_cast<const ::Gradus::PlayheadOverlayView*>(&view) != nullptr ||
           dynamic_cast<const ::Gradus::RingRenderer*>(&view) != nullptr ||
           dynamic_cast<const ::Gradus::PianoRollView*>(&view) != nullptr;
}

// ------------------------------------------------------------------------------
// Component states
// ------------------------------------------------------------------------------

/// The active steps of Velocity in the second state, in which the actions copy it to Gate; Gate has more.
inline constexpr int kCopiedSteps = 9;

/// First: Source is Live, the mode is Markov and every speed curve is on. Second: Source is Sequencer, another mode, no
/// curve is on. The rest differs too. The Delay lane has 16 steps in both, because the path of its overlay counts the
/// knobs before it.
[[nodiscard]] inline std::vector<char> stateBytes(bool isFirst) {
    const auto pick = [isFirst]<typename T>(T first, T second) { return isFirst ? first : second; };
    const auto state = std::make_unique<::Gradus::ArpeggiatorParams>();
    ::Gradus::ArpeggiatorParams& p = *state;
    ::Gradus::makeFreshArpState(p);

    p.sourceMode.store(pick(0, 1));
    p.mode.store(pick(11, 3));
    p.octaveRange.store(pick(2, 4));
    p.octaveMode.store(pick(1, 0));
    p.tempoSync.store(pick(false, true));
    p.noteValue.store(pick(4, 13));
    p.freeRate.store(pick(8.0F, 2.0F));
    p.gateLength.store(pick(50.0F, 120.0F));
    p.swing.store(pick(10.0F, 40.0F));
    p.latchMode.store(pick(1, 2));
    p.retrigger.store(pick(1, 2));
    p.accentVelocity.store(pick(50, 100));
    p.slideTime.store(pick(120.0F, 300.0F));
    p.euclideanEnabled.store(pick(true, false));
    p.euclideanHits.store(pick(5, 3));
    p.euclideanSteps.store(pick(16, 12));
    p.euclideanRotation.store(pick(2, 5));
    p.fillToggle.store(pick(true, false));
    p.spice.store(pick(0.3F, 0.7F));
    p.humanize.store(pick(0.6F, 0.2F));
    p.ratchetSwing.store(::Gradus::kRatchetShuffleValues[pick(1, 2)]);
    p.ratchetDecay.store(pick(40.0F, 80.0F));
    p.scaleType.store(pick(2, 5));
    p.rootNote.store(pick(3, 8));
    p.scaleQuantizeInput.store(pick(true, false));
    p.voicingMode.store(pick(1, 3));
    p.strumTime.store(pick(20.0F, 70.0F));
    p.strumDirection.store(pick(1, 3));
    p.velocityCurveType.store(pick(1, 3));
    p.velocityCurveAmount.store(pick(30.0F, 80.0F));
    p.transpose.store(pick(5, -7));
    p.rangeLow.store(pick(24, 36));
    p.rangeHigh.store(pick(96, 84));
    p.rangeMode.store(pick(0, 2));
    p.pinNote.store(pick(48, 72));
    p.markovPreset.store(pick(1, 5));
    for (std::size_t cell = 0; cell < p.markovMatrix.size(); ++cell) {
        const auto column = static_cast<float>(cell % 7);
        p.markovMatrix[cell].store(pick(column + 1.0F, 7.0F - column) / 10.0F);
    }

    const float speed = pick(0.5F, 2.0F);
    const float swing = pick(25.0F, 50.0F);
    const int jitter = pick(1, 3);
    const float depth = pick(0.2F, 0.8F);
    const std::array lengths = {&p.velocityLaneLength,  &p.gateLaneLength,    &p.pitchLaneLength,
                                &p.modifierLaneLength,  &p.ratchetLaneLength, &p.conditionLaneLength,
                                &p.chordLaneLength,     &p.inversionLaneLength};
    for (std::size_t lane = 0; lane < lengths.size(); ++lane) {
        const auto place = static_cast<int>(lane);
        lengths[lane]->store(pick(20 - place, kCopiedSteps + (3 * place)));
    }
    for (std::atomic<float>* const lane :
         {&p.velocityLaneSpeed, &p.gateLaneSpeed, &p.pitchLaneSpeed, &p.modifierLaneSpeed, &p.ratchetLaneSpeed,
          &p.conditionLaneSpeed, &p.chordLaneSpeed, &p.inversionLaneSpeed, &p.midiDelayLaneSpeed, &p.seqNoteLaneSpeed})
        lane->store(speed);
    for (std::atomic<float>* const lane :
         {&p.velocityLaneSwing, &p.gateLaneSwing, &p.pitchLaneSwing, &p.modifierLaneSwing, &p.ratchetLaneSwing,
          &p.conditionLaneSwing, &p.chordLaneSwing, &p.inversionLaneSwing, &p.midiDelayLaneSwing, &p.seqNoteLaneSwing})
        lane->store(swing);
    for (std::atomic<int>* const lane :
         {&p.velocityLaneJitter, &p.gateLaneJitter, &p.pitchLaneJitter, &p.modifierLaneJitter, &p.ratchetLaneJitter,
          &p.conditionLaneJitter, &p.chordLaneJitter, &p.inversionLaneJitter, &p.midiDelayLaneJitter,
          &p.seqNoteLaneJitter})
        lane->store(jitter);
    for (std::atomic<float>* const lane :
         {&p.velocityLaneSpeedCurveDepth, &p.gateLaneSpeedCurveDepth, &p.pitchLaneSpeedCurveDepth,
          &p.modifierLaneSpeedCurveDepth, &p.ratchetLaneSpeedCurveDepth, &p.conditionLaneSpeedCurveDepth,
          &p.chordLaneSpeedCurveDepth, &p.inversionLaneSpeedCurveDepth, &p.midiDelayLaneSpeedCurveDepth,
          &p.seqNoteLaneSpeedCurveDepth})
        lane->store(depth);
    p.midiDelayLaneLength.store(16);
    p.seqNoteLaneLength.store(pick(24, 12));

    for (std::size_t step = 0; step < 32; ++step) {
        const auto i = static_cast<int>(step);
        const float part = static_cast<float>(i % 8) / 8.0F;
        p.velocityLaneSteps[step].store(pick(0.25F + (part / 2.0F), 0.9F - (part / 2.0F)));
        p.gateLaneSteps[step].store(pick(0.3F + part, 0.2F + part));
        p.pitchLaneSteps[step].store(pick((i % 12) + 1, -(i % 7) - 1));
        p.modifierLaneSteps[step].store(pick(1 + (4 * (i % 2)), 1 + (8 * (i % 2))));  // Slide, Accent
        p.ratchetLaneSteps[step].store(pick(1 + (i % 4), 4 - (i % 4)));
        p.conditionLaneSteps[step].store(pick(i % 18, 17 - (i % 18)));
        p.chordLaneSteps[step].store(pick(i % 5, 4 - (i % 5)));
        p.inversionLaneSteps[step].store(pick(i % 4, 3 - (i % 4)));
        p.pinFlags[step].store(pick(i % 2, (i + 1) % 2));
        p.midiDelayActiveSteps[step].store(pick(1, i % 2));
        p.midiDelayTimeModeSteps[step].store(pick(0, 1));
        p.midiDelayTimeSteps[step].store(pick(0.7F, 0.2F));
        p.midiDelayFeedbackSteps[step].store(pick(9, 2));
        p.midiDelayVelDecaySteps[step].store(pick(0.3F, 0.8F));
        p.midiDelayPitchShiftSteps[step].store(pick(-12, 7));
        p.midiDelayGateScaleSteps[step].store(pick(1.5F, 0.5F));
        p.seqNoteLanePitches[step].store(pick(48 + (i % 12), 72 - (i % 12)));
        p.seqNoteLaneRestFlags[step].store(pick(i % 2, (i + 1) % 2));
    }
    for (std::size_t lane = 0; lane < p.speedCurves.size(); ++lane) {
        const int preset = static_cast<int>(lane % 6);
        ::Gradus::SpeedCurveData& curve = p.speedCurves[lane];
        curve.enabled = isFirst;
        curve.presetIndex = pick(1 + preset, 6 - preset);
        curve.points.front().y = pick(0.8F, 0.3F);
        curve.points.back().y = pick(0.2F, 0.9F);
    }

    Steinberg::MemoryStream stream;
    REQUIRE(::Gradus::writeComponentState(p, &stream) == Steinberg::kResultOk);
    return {stream.getData(), stream.getData() + stream.getSize()};
}

// ------------------------------------------------------------------------------
// Processor data
// ------------------------------------------------------------------------------

/// Moves each playhead on, lanes apart by different distances, to one of the first eight steps, which are active in
/// both states. It follows from the value now on this controller: instances that got the same events show the same.
inline void deliverPlayheads(Steinberg::Vst::EditController& controller) {
    constexpr std::array<Steinberg::Vst::ParamID, 10> kPlayheads = {
        ::Gradus::kArpVelocityPlayheadId,  ::Gradus::kArpGatePlayheadId,
        ::Gradus::kArpPitchPlayheadId,     ::Gradus::kArpRatchetPlayheadId,
        ::Gradus::kArpModifierPlayheadId,  ::Gradus::kArpConditionPlayheadId,
        ::Gradus::kArpChordPlayheadId,     ::Gradus::kArpInversionPlayheadId,
        ::Gradus::kArpMidiDelayPlayheadId, ::Gradus::kArpSequencerNoteLanePlayheadId};
    int distance = 0;
    for (const Steinberg::Vst::ParamID id : kPlayheads) {
        distance = (distance % 7) + 1;  // never 8, which would lead back to the same step
        const int now = static_cast<int>(std::lround(controller.getParamNormalized(id) * 32.0));
        controller.setParamNormalized(id, static_cast<double>((now + distance) % 8) / 32.0);
    }
}

// ------------------------------------------------------------------------------
// Pages and actions
// ------------------------------------------------------------------------------

using Actions = std::vector<Krate::TestSupport::EditorWindowsAction>;

/// A click on the tab of a lane, by its place in the strip.
inline void pressLaneTab(VSTGUI::CFrame& window, int lane) {
    auto& tabs = only<::Gradus::LaneTabBar>(window);
    const VSTGUI::CRect area = tabs.getViewSize();
    VSTGUI::CPoint where(area.left + (area.getWidth() * (lane + 0.5) / ::Gradus::kLaneCount), area.getCenter().y);
    (void)tabs.onMouseDown(where, VSTGUI::CButtonState(VSTGUI::kLButton));
}

/// The mouse goes down on the first step of Gate in the ring, half way up. Gives the place.
inline VSTGUI::CPoint pressGateInRing(VSTGUI::CFrame& window) {
    constexpr int kOuterRing = 0;
    constexpr int kGate = 1;
    auto& ring = only<::Gradus::RingRenderer>(window);
    const ::Gradus::RingGeometry& geometry = ring.geometry();
    const float radius = geometry.normalizedValueToRadius(kOuterRing, ::Gradus::SubZone::kGate, 0.5F);
    const float angle = ::Gradus::RingGeometry::stepArc(0, geometry.laneStepCount(kGate)).centerAngle;
    float x = 0.0F;
    float y = 0.0F;
    geometry.polarToCartesian(angle, radius, x, y);
    VSTGUI::CPoint where(ring.getViewSize().left + x, ring.getViewSize().top + y);
    (void)ring.onMouseDown(where, VSTGUI::CButtonState(VSTGUI::kLButton));
    return where;
}

inline void clickGateInRing(VSTGUI::CFrame& window) {
    VSTGUI::CPoint where = pressGateInRing(window);
    (void)only<::Gradus::RingRenderer>(window).onMouseUp(where, VSTGUI::CButtonState(VSTGUI::kLButton));
}

inline void addVisibleChildren(DescriptionText& text, const char* name, const VSTGUI::CViewContainer& container) {
    std::vector<std::uint32_t> visible;
    for (std::uint32_t i = 0; i < container.getNbViews(); ++i) {
        if (container.getView(i)->isVisible())
            visible.push_back(i);
    }
    text.addEach(name, static_cast<int>(visible.size()),
                 [&visible](int i) { return visible[static_cast<std::size_t>(i)]; });
}

/// The lane that a window shows, by everything that follows the choice: the strip, its tabs and the ring; the controls
/// of the lane, which are children of the template; its curve, which is one of the frame; and the bar of the curve.
[[nodiscard]] inline std::string laneChoiceText(VSTGUI::CFrame& window) {
    constexpr std::uint32_t kCurveBar = 10;  // behind the template, the Markov matrix and the eight curves
    const auto& strip = only<::Gradus::DetailStrip>(window);
    DescriptionText text("lane");
    text.add("strip", strip.selectedLane())
        .add("tab", only<::Gradus::LaneTabBar>(window).selectedTab())
        .add("ring", only<::Gradus::RingRenderer>(window).selectedLaneForTest());
    addVisibleChildren(text, "in-strip", strip);
    addVisibleChildren(text, "in-template", containerAt(window, 0));
    addVisibleChildren(text, "in-frame", window);
    addVisibleChildren(text, "in-curve-bar", containerAt(window, kCurveBar));
    return text.take();
}

/// Copy in the menu of Velocity, Paste in that of Gate, which a user can choose only while it is enabled. A header
/// without the callbacks opens no menu: then nothing happens here either, and the probe reports action_no_effect.
inline void copyVelocityToGate(VSTGUI::CFrame& window) {
    const ArpLaneHeader& velocity = headerIn(window, ClipboardLaneType::kVelocity);
    if (velocity.copyCallbackForTest())
        velocity.copyCallbackForTest()();
    const ArpLaneHeader& gate = headerIn(window, ClipboardLaneType::kGate);
    if (gate.isPasteEnabled() && gate.pasteCallbackForTest())
        gate.pasteCallbackForTest()();
}

[[nodiscard]] inline std::string clipboardText(VSTGUI::CFrame& window) {
    constexpr int kLanesWithPaste = 8;
    const std::vector<float> gate = stepsOf(laneIn(window, ClipboardLaneType::kGate));
    return DescriptionText("lanes")
        .addEach("paste", kLanesWithPaste,
                 [&window](int type) { return headerIn(window, static_cast<ClipboardLaneType>(type)).isPasteEnabled(); })
        .addEach("gate", static_cast<int>(gate.size()),
                 [&gate](int i) { return gate[static_cast<std::size_t>(i)]; })
        .take();
}

/// The choice of a lane is session state of one window. A click in the ring also sets the step, in one gesture. A paste
/// writes parameters, one gesture for each step and one for the length, so the other window follows.
[[nodiscard]] inline Actions laneActions() {
    constexpr int kPitch = 2;
    return {{.name = "lane",
             .perform = [](Steinberg::Vst::EditController&, VSTGUI::CFrame& window) { pressLaneTab(window, kPitch); },
             .effect = laneChoiceText},
            {.name = "lane by ring",
             .perform = [](Steinberg::Vst::EditController&, VSTGUI::CFrame& window) { clickGateInRing(window); },
             .effect = laneChoiceText,
             .hostEdits = 1},
            {.name = "lane copy and paste",
             .perform = [](Steinberg::Vst::EditController&, VSTGUI::CFrame& window) { copyVelocityToGate(window); },
             .effect = clipboardText,
             .changesOtherWindow = true,
             .hostEdits = kCopiedSteps + 1}};
}

/// A click on the button in the header with this text.
inline void pressButton(VSTGUI::CFrame& window, const char* title) {
    namespace Presets = Krate::TestSupport::PresetBrowserProbeDetail;
    std::vector<VSTGUI::CView*> found;
    Presets::collectButtons(window, title, found);
    INFO("the button " << title);
    REQUIRE(found.size() == 1);
    Presets::press(*found.front());
}

[[nodiscard]] inline bool presetBrowserIsOpen(const VSTGUI::CFrame& window) {
    const auto* const browser = Krate::Plugins::presetBrowserIn(&window);
    return browser != nullptr && browser->isOpen();
}

[[nodiscard]] inline bool saveDialogIsOpen(const VSTGUI::CFrame& window) {
    const auto* const dialog = Krate::Plugins::overlayIn<Krate::Plugins::SavePresetDialogView>(&window);
    return dialog != nullptr && dialog->isOpen();
}

inline void typeIntoFieldsOf(VSTGUI::CViewContainer& overlay) {
    std::vector<VSTGUI::CTextEdit*> fields;
    Krate::TestSupport::collectViews<VSTGUI::CTextEdit>(&overlay, fields);
    REQUIRE_FALSE(fields.empty());
    for (VSTGUI::CTextEdit* const field : fields)
        field->setText("Probe");
}

/// Opens both preset overlays on another tab and category than a new one shows, with a text in every field: no other
/// event moves these views. It ends the same when they are open already.
inline void showPresetOverlays(VSTGUI::CFrame& window) {
    Krate::Plugins::openPresetBrowserAt(&window, "Arp Acid");
    Krate::Plugins::openSavePresetDialogIn(&window, "Arp Acid");
    auto* const browser = Krate::Plugins::presetBrowserIn(&window);
    auto* const dialog = Krate::Plugins::overlayIn<Krate::Plugins::SavePresetDialogView>(&window);
    REQUIRE(browser != nullptr);
    REQUIRE(dialog != nullptr);
    typeIntoFieldsOf(*browser);
    typeIntoFieldsOf(*dialog);
}

/// The nine lanes of the strip, then the preset overlays: they are shown last, because they stay open.
[[nodiscard]] inline Actions pages() {
    constexpr std::array<const char*, ::Gradus::kLaneCount> kNames = {
        "Velocity", "Gate", "Pitch", "Modifier", "Condition", "Ratchet", "Chord", "Inversion", "Delay"};
    Actions pages;
    for (int lane = 0; lane < ::Gradus::kLaneCount; ++lane) {
        pages.push_back({.name = kNames[static_cast<std::size_t>(lane)],
                         .perform = [lane](Steinberg::Vst::EditController&, VSTGUI::CFrame& window) {
                             pressLaneTab(window, lane);
                         }});
    }
    pages.push_back({.name = "preset overlays",
                     .perform = [](Steinberg::Vst::EditController&, VSTGUI::CFrame& window) {
                         showPresetOverlays(window);
                     }});
    return pages;
}

// ------------------------------------------------------------------------------
// Paths. An index is the place among the children: of the "editor" template in editor.uidesc, of the frame, in the
// order in which didOpen adds to it, or of a preset overlay.
// ------------------------------------------------------------------------------

/// The labels that come and go with their lane, and the bar of the speed curves with its label and its menu.
[[nodiscard]] inline std::vector<std::string> namedViews() {
    std::vector<std::string> paths = {"10:CViewContainer", "10:CViewContainer/2:CTextLabel",
                                      "10:CViewContainer/11:COptionMenu"};
    for (const int label : {23, 25, 27, 29, 31, 33, 35, 37, 40, 42})
        paths.push_back("0:CViewContainer/" + std::to_string(label) + ":CTextLabel");
    return paths;
}

[[nodiscard]] inline std::vector<Krate::TestSupport::EditorWindowsExclusion> exclusions() {
    std::vector<Krate::TestSupport::EditorWindowsExclusion> all = {
        {.path = "0:CViewContainer/2:CViewContainer/25:CViewContainer/0:OutlineActionButton",
         .showsOnly = "the fixed face of the Presets button"},
        {.path = "0:CViewContainer/2:CViewContainer/26:CViewContainer/0:OutlineActionButton",
         .showsOnly = "the fixed face of the Save button"},
        {.path = "0:CViewContainer/44:CViewContainer/7:CheckForUpdatesButton",
         .showsOnly = "the fixed face of a button"},
        {.path = "0:CViewContainer/44:CViewContainer/9:VersionLabel", .showsOnly = "the version"},
        {.path = "0:CViewContainer/46:UpdateBannerView",
         .showsOnly = "the notice of a newer version, for which no test sends a request"}};

    // Delete, 6, is a live view: it is dim while no preset is selected.
    const std::string browser = "11:PresetBrowserView/";
    all.push_back({.path = browser + "4:OutlineBrowserButton", .showsOnly = "the fixed face of the Save button"});
    all.push_back({.path = browser + "5:OutlineBrowserButton", .showsOnly = "the fixed face of the Import button"});
    all.push_back({.path = browser + "7:OutlineBrowserButton", .showsOnly = "the fixed face of the Close button"});
    std::vector<std::string> dialogButtons = {"12:SavePresetDialogView/0:CViewContainer/4:OutlineBrowserButton",
                                              "12:SavePresetDialogView/0:CViewContainer/5:OutlineBrowserButton"};
    for (const char* const dialog : {"8:CViewContainer/", "9:CViewContainer/", "10:CViewContainer/"}) {
        for (const char* const button : {"2:OutlineBrowserButton", "3:OutlineBrowserButton"})
            dialogButtons.push_back(browser + dialog + button);
    }
    for (const std::string& path : dialogButtons)
        all.push_back({.path = path, .showsOnly = "the fixed face of a dialog button"});
    return all;
}

} // namespace GradusTest::EditorWindowsHooksDetail

[[nodiscard]] inline Krate::TestSupport::EditorWindowsHooks editorWindowsHooks() {
    namespace Detail = GradusTest::EditorWindowsHooksDetail;

    Krate::TestSupport::EditorWindowsHooks hooks;
    hooks.pluginName = ::Gradus::makeGradusUpdateConfig().pluginName;
    hooks.uidescPath = std::string(GRADUS_RESOURCES_DIR) + "/editor.uidesc";
    hooks.make = [](const Krate::TestSupport::TempPresetDirs& presets) {
        auto controller = Steinberg::owned(new ::Gradus::Controller());
        REQUIRE(controller->initialize(nullptr) == Steinberg::kResultOk);
        controller->replacePresetManagerForTest(presets.user(), presets.factory());
        return Steinberg::IPtr<Steinberg::Vst::EditController>(controller);
    };
    hooks.componentStates = {Detail::stateBytes(true), Detail::stateBytes(false)};
    hooks.deliveries = {{.name = "playhead", .send = Detail::deliverPlayheads}};
    hooks.tick = [](Steinberg::Vst::EditController& controller) { Detail::asGradus(controller).syncViewsForTest(); };
    hooks.describe = [delayLane = static_cast<const ::Gradus::MidiDelayLaneEditor*>(nullptr)](
                         VSTGUI::CView& view) mutable { return Detail::describe(view, delayLane); };
    hooks.showsProcessorData = Detail::showsProcessorData;
    hooks.pages = Detail::pages();
    hooks.actions = Detail::laneActions();
    hooks.popups = {{.name = "preset browser",
                     .open = [](Steinberg::Vst::EditController&,
                                VSTGUI::CFrame& window) { Detail::pressButton(window, "Presets"); },
                     .isOpen = Detail::presetBrowserIsOpen},
                    {.name = "save dialog",
                     .open = [](Steinberg::Vst::EditController&,
                                VSTGUI::CFrame& window) { Detail::pressButton(window, "Save"); },
                     .isOpen = Detail::saveDialogIsOpen}};
    hooks.namedViews = Detail::namedViews();
    hooks.exclusions = Detail::exclusions();
    return hooks;
}
