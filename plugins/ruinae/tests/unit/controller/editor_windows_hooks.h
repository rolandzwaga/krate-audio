#pragma once

// ==============================================================================
// Ruinae - what the editor windows probe needs to know of this plugin (specs/krate-demo-phase27 FR-040)
// ==============================================================================
// The main tab, the filter, distortion and modulation source views and six type lists each rule a
// UIViewSwitchContainer. The controller's display poll is the tick: it reads the output parameters of the processor
// into the envelope displays, the trance gate, the arp lanes and the morph pad.
// The overlays of a window are children of its frame, behind the template: the synth and the arp preset browser, the
// save dialog and the expanded envelope.
// ==============================================================================

#include "controller/controller.h"
#include "parameters/component_state.h"
#include "plugin_ids.h"
#include "processor/processor.h"
#include "update/ruinae_update_config.h"

// Their ViewCreators register when the header is included. The plugin does that in entry.cpp, which ruinae_tests does
// not compile.
#include "ui/action_button.h"
#include "ui/adsr_display.h"
#include "ui/arc_knob.h"
#include "ui/bipolar_slider.h"
#include "ui/fieldset_container.h"
#include "ui/icon_segment_button.h"
#include "ui/lfo_shape_selector.h"
#include "ui/mod_heatmap.h"
#include "ui/mod_matrix_grid.h"
#include "ui/mod_ring_indicator.h"
#include "ui/oscillator_type_selector.h"
#include "ui/step_pattern_editor.h"
#include "ui/toggle_button.h"
#include "ui/xy_morph_pad.h"

#include "ui/adsr_expanded_overlay.h"
#include "ui/arp_chord_lane.h"
#include "ui/arp_condition_lane.h"
#include "ui/arp_inversion_lane.h"
#include "ui/arp_lane.h"
#include "ui/arp_lane_container.h"
#include "ui/arp_lane_editor.h"
#include "ui/arp_lane_header.h"
#include "ui/arp_modifier_lane.h"
#include "ui/chaos_mod_display.h"
#include "ui/lfo_waveform_display.h"
#include "ui/outline_button.h"
#include "ui/preset_browser_view.h"
#include "ui/preset_overlays.h"
#include "ui/random_mod_display.h"
#include "ui/rungler_display.h"
#include "ui/sample_hold_display.h"
#include "ui/save_preset_dialog_view.h"

#include "pluginterfaces/base/smartpointer.h"
#include "pluginterfaces/vst/vsttypes.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include "vstgui/lib/cbuttonstate.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/controls/coptionmenu.h"
#include "vstgui/lib/controls/ctextedit.h"
#include "vstgui/lib/controls/ctextlabel.h"
#include "vstgui/lib/cpoint.h"
#include "vstgui/lib/cview.h"
#include "vstgui/lib/cviewcontainer.h"
#include "vstgui/lib/events.h"
#include "vstgui/plugin-bindings/vst3editor.h"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// LAST on purpose: they pull <windows.h> in on Windows.
#include <editor_windows_probe.h>
#include <preset_browser_probe.h>

namespace RuinaeTest::EditorWindowsHooksDetail {

using Krate::TestSupport::EditorWindowsProbeDetail::DescriptionText;
using Steinberg::Vst::EditController;
using Steinberg::Vst::ParamID;

[[nodiscard]] inline ::Ruinae::Controller& asRuinae(EditController& controller) {
    return dynamic_cast<::Ruinae::Controller&>(controller);
}

// ------------------------------------------------------------------------------
// The views of a window
// ------------------------------------------------------------------------------

/// The pages of the main tab.
enum class Tab : std::uint8_t { Sound, Mod, Fx, Seq };
inline constexpr int kLastTab = 3;

/// The normalized value of the main tab that shows this page.
[[nodiscard]] constexpr double tabValue(Tab tab) { return static_cast<double>(tab) / kLastTab; }

/// Shows a page of the main tab. The tab is a parameter, so every window of the controller follows; the caller shows it
/// in the others with settle().
inline void showTab(VSTGUI::CFrame& window, Tab tab) {
    const auto* const editor = dynamic_cast<const VSTGUI::VST3Editor*>(window.getEditor());
    REQUIRE(editor != nullptr);
    editor->getController()->setParamNormalized(::Ruinae::kMainTabTag, tabValue(tab));
    Krate::TestSupport::EditorWindowsProbeDetail::flushUpdates();
    Krate::TestSupport::EditorWindowsProbeDetail::followControls(window);
    Krate::TestSupport::EditorWindowsProbeDetail::flushUpdates();
}

/// The one view of this type below `parent`.
template <typename View>
[[nodiscard]] View& onlyIn(const VSTGUI::CViewContainer& parent) {
    std::vector<View*> found;
    parent.getChildViewsOfType<View>(found, true);
    REQUIRE(found.size() == 1);
    return *found.front();
}

/// The one control of this type with this tag below `parent`.
template <typename Control>
[[nodiscard]] Control& controlIn(const VSTGUI::CViewContainer& parent, std::int32_t tag) {
    std::vector<Control*> found;
    parent.getChildViewsOfType<Control>(found, true);
    std::erase_if(found, [tag](const Control* control) { return control->getTag() != tag; });
    INFO("the control with tag " << tag);
    REQUIRE(found.size() == 1);
    return *found.front();
}

/// The fieldset with this title. It has to be on the page that the window shows.
[[nodiscard]] inline Krate::Plugins::FieldsetContainer& fieldsetIn(const VSTGUI::CFrame& window,
                                                                   const std::string& title) {
    std::vector<Krate::Plugins::FieldsetContainer*> found;
    window.getChildViewsOfType<Krate::Plugins::FieldsetContainer>(found, true);
    std::erase_if(found, [&title](const auto* fieldset) { return fieldset->getTitle() != title; });
    INFO("the fieldset \"" << title << "\"");
    REQUIRE(found.size() == 1);
    return *found.front();
}

/// The step editor of the trance gate. The arp lanes derive from the same class.
[[nodiscard]] inline Krate::Plugins::StepPatternEditor& gatePatternIn(const VSTGUI::CFrame& window) {
    std::vector<Krate::Plugins::StepPatternEditor*> found;
    window.getChildViewsOfType<Krate::Plugins::StepPatternEditor>(found, true);
    std::erase_if(found, [](const auto* editor) {
        return dynamic_cast<const Krate::Plugins::IArpLane*>(editor) != nullptr;
    });
    REQUIRE(found.size() == 1);
    return *found.front();
}

inline constexpr std::size_t kVelocityLane = 0;
inline constexpr std::size_t kGateLane = 1;

/// The velocity or the gate lane; the other ones are of other classes.
[[nodiscard]] inline Krate::Plugins::ArpLaneEditor& barLaneIn(const VSTGUI::CFrame& window, std::size_t index) {
    auto* const lane =
        dynamic_cast<Krate::Plugins::ArpLaneEditor*>(onlyIn<Krate::Plugins::ArpLaneContainer>(window).getLane(index));
    REQUIRE(lane != nullptr);
    return *lane;
}

/// The normalized steps of a lane.
[[nodiscard]] inline std::vector<float> laneValues(const Krate::Plugins::ArpLaneEditor& lane) {
    std::vector<float> values;
    values.reserve(static_cast<std::size_t>(lane.getActiveLength()));
    for (std::int32_t step = 0; step < lane.getActiveLength(); ++step)
        values.push_back(lane.getNormalizedStepValue(step));
    return values;
}

/// The view behind the settings drawer: visible while the drawer is open.
[[nodiscard]] inline bool drawerIsOpen(const VSTGUI::CFrame& window) {
    return controlIn<VSTGUI::CControl>(window, ::Ruinae::kActionSettingsOverlayTag).isVisible();
}

[[nodiscard]] inline bool gearIsOn(const VSTGUI::CFrame& window) {
    return controlIn<Krate::Plugins::ToggleButton>(window, ::Ruinae::kActionSettingsToggleTag).getValueNormalized() >=
           0.5F;
}

/// The expanded envelope; nullptr when the window has none.
[[nodiscard]] inline Krate::Plugins::ADSRExpandedOverlayView* envelopeOverlayIn(const VSTGUI::CFrame& window) {
    return Krate::Plugins::overlayIn<Krate::Plugins::ADSRExpandedOverlayView>(&window);
}

[[nodiscard]] inline bool envelopeOverlayIsOpen(const VSTGUI::CFrame& window) {
    const auto* const overlay = envelopeOverlayIn(window);
    return overlay != nullptr && overlay->isOpen();
}

// ------------------------------------------------------------------------------
// What a user does in a window
// ------------------------------------------------------------------------------

using Krate::TestSupport::PresetBrowserProbeDetail::press;

/// A click with press and release: an ActionButton acts on the release.
inline void click(VSTGUI::CView& view) {
    const VSTGUI::CButtonState left(VSTGUI::kLButton);
    VSTGUI::CPoint where = view.getViewSize().getCenter();
    (void)view.onMouseDown(where, left);
    (void)view.onMouseUp(where, left);
}

/// The buttons of the template with this title, in the order of the tree. The header is the first in it.
[[nodiscard]] inline std::vector<VSTGUI::CView*> buttonsIn(VSTGUI::CFrame& window, const std::string& title) {
    std::vector<VSTGUI::CView*> buttons;
    Krate::TestSupport::PresetBrowserProbeDetail::collectButtons(window, title, buttons);
    INFO("the buttons \"" << title << "\"");
    REQUIRE_FALSE(buttons.empty());
    return buttons;
}

/// The envelopes, in the order of their Expand buttons.
enum class Envelope : std::uint8_t { Amp, Filter, Mod };

inline void pressExpand(VSTGUI::CFrame& window, Envelope envelope) {
    showTab(window, Tab::Sound);
    const std::vector<VSTGUI::CView*> buttons = buttonsIn(window, "Expand");
    REQUIRE(buttons.size() == 3);
    press(*buttons[static_cast<std::size_t>(envelope)]);
}

inline void pressGear(const VSTGUI::CFrame& window) {
    press(controlIn<Krate::Plugins::ToggleButton>(window, ::Ruinae::kActionSettingsToggleTag));
}

inline void openDrawer(const VSTGUI::CFrame& window) {
    if (!drawerIsOpen(window))
        pressGear(window);
}

/// Picks "Alternate" in the pattern menu of the trance gate.
inline void pickPattern(VSTGUI::CFrame& window) {
    constexpr int kPatternMenu = 3;  // its place in the fieldset; it has no tag
    constexpr float kAlternate = 2.0F;
    showTab(window, Tab::Seq);
    auto* const menu = dynamic_cast<VSTGUI::COptionMenu*>(fieldsetIn(window, "TRANCE GATE").getView(kPatternMenu));
    REQUIRE(menu != nullptr);
    menu->beginEdit();
    menu->setValue(kAlternate);
    menu->valueChanged();
    menu->endEdit();
}

inline void invertPattern(VSTGUI::CFrame& window) {
    showTab(window, Tab::Seq);
    click(controlIn<Krate::Plugins::ActionButton>(window, ::Ruinae::kActionTransformInvertTag));
}

/// The lanes from Velocity to Inversion.
inline constexpr std::size_t kLanes = 8;

/// The header of any lane.
[[nodiscard]] inline const Krate::Plugins::ArpLaneHeader& laneHeaderIn(const VSTGUI::CFrame& window,
                                                                       std::size_t index) {
    const auto* const lane = onlyIn<Krate::Plugins::ArpLaneContainer>(window).getLane(index);
    const Krate::Plugins::ArpLaneHeader* header = nullptr;
    if (const auto* bars = dynamic_cast<const Krate::Plugins::ArpLaneEditor*>(lane))
        header = &bars->headerForTest();
    else if (const auto* modifiers = dynamic_cast<const Krate::Plugins::ArpModifierLane*>(lane))
        header = &modifiers->headerForTest();
    else if (const auto* conditions = dynamic_cast<const Krate::Plugins::ArpConditionLane*>(lane))
        header = &conditions->headerForTest();
    else if (const auto* chords = dynamic_cast<const Krate::Plugins::ArpChordLane*>(lane))
        header = &chords->headerForTest();
    else if (const auto* inversions = dynamic_cast<const Krate::Plugins::ArpInversionLane*>(lane))
        header = &inversions->headerForTest();
    INFO("lane " << index);
    REQUIRE(header != nullptr);
    return *header;
}

/// Copy in the right-click menu of the velocity lane, Paste in that of the gate lane, where its entry is grey while
/// there is nothing to paste. A header without the callbacks opens no menu: then nothing happens here either, and the
/// probe reports action_no_effect.
inline void copyLane(const VSTGUI::CFrame& window) {
    const auto& copy = laneHeaderIn(window, kVelocityLane).copyCallbackForTest();
    if (copy)
        copy();
}

[[nodiscard]] inline bool pasteIsOffered(const VSTGUI::CFrame& window) {
    return laneHeaderIn(window, kGateLane).isPasteEnabled();
}

inline void pasteLane(const VSTGUI::CFrame& window) {
    const auto& paste = laneHeaderIn(window, kGateLane).pasteCallbackForTest();
    if (pasteIsOffered(window) && paste)
        paste();
}

/// One notch of the wheel over the picker of oscillator A: a pick without its popup.
inline void turnPicker(VSTGUI::CFrame& window) {
    showTab(window, Tab::Sound);
    VSTGUI::MouseWheelEvent wheel;
    wheel.deltaY = 1.0;
    controlIn<Krate::Plugins::OscillatorTypeSelector>(window, ::Ruinae::kOscATypeId).onMouseWheelEvent(wheel);
}

/// Clicks the Voice tab of the modulation grid, which is drawn over the right half of its first 24 pixels.
inline void showVoiceRoutes(VSTGUI::CFrame& window) {
    showTab(window, Tab::Mod);
    auto& grid = onlyIn<Krate::Plugins::ModMatrixGrid>(window);
    const VSTGUI::CRect size = grid.getViewSize();
    VSTGUI::CPoint where(size.left + size.getWidth() * 0.75, size.top + 12.0);
    (void)grid.onMouseDown(where, VSTGUI::CButtonState(VSTGUI::kLButton));
}

/// The places of the two browsers among the overlays.
inline constexpr std::size_t kSynthBrowser = 0;
inline constexpr std::size_t kArpBrowser = 1;

/// Shows another category in a browser that is open, then a search text and the browser's own save dialog with a name.
inline void useBrowser(const VSTGUI::CFrame& window, std::size_t index, const std::string& category,
                       const char* search, const char* name) {
    auto* const browser = Krate::Plugins::presetBrowserIn(&window, index);
    REQUIRE(browser != nullptr);
    REQUIRE(browser->isOpen());
    browser->open(category);
    controlIn<VSTGUI::CTextEdit>(*browser, Krate::Plugins::kSearchFieldTag).setText(search);
    press(controlIn<Krate::Plugins::OutlineBrowserButton>(*browser, Krate::Plugins::kSaveButtonTag));
    controlIn<VSTGUI::CTextEdit>(*browser, Krate::Plugins::kSaveDialogNameFieldTag).setText(name);
}

inline void useSynthBrowser(VSTGUI::CFrame& window) {
    press(*buttonsIn(window, "Presets").front());
    useBrowser(window, kSynthBrowser, "Leads", "glass", "Slow Glass");
}

/// The arpeggiator has a "Presets" button of its own, after the one of the header.
inline void useArpBrowser(VSTGUI::CFrame& window) {
    showTab(window, Tab::Seq);
    const std::vector<VSTGUI::CView*> buttons = buttonsIn(window, "Presets");
    REQUIRE(buttons.size() == 2);
    press(*buttons.back());
    useBrowser(window, kArpBrowser, "Arp Classic", "octave", "Slow Octaves");
}

/// Opens the save dialog, then gives a name and a category other than the ones that it opens with.
inline void useSaveDialog(VSTGUI::CFrame& window) {
    press(*buttonsIn(window, "Save").front());
    auto* const dialog = Krate::Plugins::overlayIn<Krate::Plugins::SavePresetDialogView>(&window);
    REQUIRE(dialog != nullptr);
    REQUIRE(dialog->isOpen());
    controlIn<VSTGUI::CTextEdit>(*dialog, Krate::Plugins::kSavePresetDialogNameFieldTag).setText("Glass Choir");
    controlIn<VSTGUI::COptionMenu>(*dialog, Krate::Plugins::kSavePresetDialogCategoryTag).setValue(3.0F);
}

/// Without a modulation effect the page of the last one stays, but its groups go.
inline void switchModulationEffectOff(EditController& controller, VSTGUI::CFrame& window) {
    showTab(window, Tab::Fx);
    controller.setParamNormalized(::Ruinae::kModulationTypeId, 0.0);
}

inline void collapseAndScrollLanes(VSTGUI::CFrame& window) {
    showTab(window, Tab::Seq);
    auto& lanes = onlyIn<Krate::Plugins::ArpLaneContainer>(window);
    lanes.getLane(kVelocityLane)->setCollapsed(true);
    lanes.setScrollOffset(40.0F);
}

/// Closes what the pages before have opened.
inline void closeOverlays(VSTGUI::CFrame& window) {
    for (VSTGUI::CView* const overlay : Krate::TestSupport::PresetBrowserProbeDetail::openOverlays(window))
        Krate::TestSupport::PresetBrowserProbeDetail::closeOverlay(overlay);
    if (envelopeOverlayIsOpen(window))
        envelopeOverlayIn(window)->close();
    if (drawerIsOpen(window))
        pressGear(window);
}

// ------------------------------------------------------------------------------
// What an action changes, as text
// ------------------------------------------------------------------------------

/// A window without the overlay is an answer, not a failure of the setup. The title says which envelope is shown.
[[nodiscard]] inline std::string envelopeOverlayText(const VSTGUI::CFrame& window) {
    const auto* const overlay = envelopeOverlayIn(window);
    const auto* const title =
        overlay == nullptr ? nullptr : dynamic_cast<const VSTGUI::CTextLabel*>(overlay->getView(0));
    return DescriptionText("envelope overlay")
        .add("there", overlay != nullptr)
        .add("open", overlay != nullptr && overlay->isOpen())
        .add("title", title == nullptr ? std::string() : title->getText().getString())
        .take();
}

/// The drawer slides with a timer, which does not run here, so its place says nothing.
[[nodiscard]] inline std::string drawerText(const VSTGUI::CFrame& window) {
    return DescriptionText("settings drawer")
        .add("open", drawerIsOpen(window))
        .add("gear", gearIsOn(window))
        .take();
}

/// The steps only. The menu shows its own pick whatever becomes of the pattern.
[[nodiscard]] inline std::string gatePatternText(VSTGUI::CFrame& window) {
    showTab(window, Tab::Seq);
    const auto& pattern = gatePatternIn(window);
    return DescriptionText("pattern")
        .addEach("steps", pattern.getNumSteps(), [&pattern](int i) { return pattern.getStepLevel(i); })
        .take();
}

[[nodiscard]] inline std::string gateLaneText(VSTGUI::CFrame& window) {
    showTab(window, Tab::Seq);
    const std::vector<float> values = laneValues(barLaneIn(window, kGateLane));
    return DescriptionText("gate lane")
        .addEach("steps", static_cast<int>(values.size()),
                 [&values](int i) { return values[static_cast<std::size_t>(i)]; })
        .add("paste", pasteIsOffered(window))
        .take();
}

[[nodiscard]] inline std::string pickerText(VSTGUI::CFrame& window) {
    showTab(window, Tab::Sound);
    return DescriptionText("oscillator A")
        .add("type",
             controlIn<Krate::Plugins::OscillatorTypeSelector>(window, ::Ruinae::kOscATypeId).getCurrentIndex())
        .take();
}

// ------------------------------------------------------------------------------
// Custom views, as text
// ------------------------------------------------------------------------------

/// What the shared part says of the view, then `more`.
[[nodiscard]] inline std::string withShared(VSTGUI::CView& view, DescriptionText& more) {
    return Krate::TestSupport::EditorWindowsProbeDetail::describeSharedView(view).value_or(std::string()) + more.take();
}

/// The header and the trail of a lane.
template <typename Lane>
void addLaneParts(DescriptionText& text, const Lane& lane) {
    const Krate::Plugins::ArpLaneHeader& header = lane.headerForTest();
    const Krate::Plugins::PlayheadTrailState& trail = lane.trailForTest();
    text.add("paste", header.isPasteEnabled())
        .add("speed", header.getSpeedMultiplier())
        .addEach("trail", Krate::Plugins::PlayheadTrailState::kTrailLength, [&trail](int i) { return trail.steps[i]; })
        .addEach("skipped", 32, [&trail](int i) { return trail.skipped[i]; });
}

/// True, with the text in `more`, when the view is a lane.
[[nodiscard]] inline bool describeLaneParts(VSTGUI::CView& view, DescriptionText& more) {
    if (const auto* bars = dynamic_cast<const Krate::Plugins::ArpLaneEditor*>(&view)) {
        addLaneParts(more, *bars);
        more.add("euclidean", bars->isEuclideanEnabled())
            .add("hits", bars->getEuclideanHits())
            .add("of", bars->getEuclideanSteps())
            .add("rotation", bars->getEuclideanRotation());
    } else if (const auto* modifiers = dynamic_cast<const Krate::Plugins::ArpModifierLane*>(&view)) {
        addLaneParts(more, *modifiers);
    } else if (const auto* conditions = dynamic_cast<const Krate::Plugins::ArpConditionLane*>(&view)) {
        addLaneParts(more, *conditions);
    } else if (const auto* chords = dynamic_cast<const Krate::Plugins::ArpChordLane*>(&view)) {
        addLaneParts(more, *chords);
    } else if (const auto* inversions = dynamic_cast<const Krate::Plugins::ArpInversionLane*>(&view)) {
        addLaneParts(more, *inversions);
    } else {
        return false;
    }
    return true;
}

/// True, with the text in `more`, when the view is one of the displays of the modulation sources.
[[nodiscard]] inline bool describeSourceDisplay(VSTGUI::CView& view, DescriptionText& more) {
    if (const auto* lfo = dynamic_cast<const Krate::Plugins::LfoWaveformDisplay*>(&view)) {
        more.add("shape", lfo->shapeForTest())
            .add("symmetry", lfo->symmetryForTest())
            .add("quantize", lfo->quantizeStepsForTest())
            .add("unipolar", lfo->unipolarForTest())
            .add("phase", lfo->phaseOffsetForTest())
            .add("depth", lfo->depthForTest())
            .add("fade-in", lfo->fadeInMsForTest())
            .add("frequency", lfo->frequencyHzForTest());
    } else if (const auto* rungler = dynamic_cast<const Krate::Plugins::RunglerDisplay*>(&view)) {
        more.add("osc1", rungler->osc1FreqForTest())
            .add("osc2", rungler->osc2FreqForTest())
            .add("depth", rungler->depthForTest())
            .add("filter", rungler->filterAmountForTest())
            .add("bits", rungler->bitsForTest())
            .add("loop", rungler->loopModeForTest());
    } else if (const auto* sampleHold = dynamic_cast<const Krate::Plugins::SampleHoldDisplay*>(&view)) {
        more.add("rate", sampleHold->rateForTest()).add("slew", sampleHold->slewMsForTest());
    } else if (const auto* randomMod = dynamic_cast<const Krate::Plugins::RandomModDisplay*>(&view)) {
        more.add("rate", randomMod->rateForTest()).add("smoothness", randomMod->smoothnessForTest());
    } else if (const auto* chaos = dynamic_cast<const Krate::Plugins::ChaosModDisplay*>(&view)) {
        more.add("model", chaos->modelForTest()).add("depth", chaos->depthForTest());
    } else {
        return false;
    }
    return true;
}

/// The Bezier handles have no public getter. The playback dot follows the curve that they shape, so its place at three
/// levels of each segment tells them. Without Bezier mode no handle is drawn, and there is nothing to tell.
inline void addBezierCurve(const Krate::Plugins::ADSRDisplay& envelope, DescriptionText& more) {
    if (!envelope.getBezierEnabled())
        return;
    // The dot moves on a copy, so the view of the window is only read. A copy of an attached view calls itself attached
    // but has no parent, which setDirty() would follow: removed() takes the flag off. On the stack, because
    // CView::beforeDelete frees a sub-controller that the copied attributes point to.
    Krate::Plugins::ADSRDisplay copy(envelope);
    copy.removed(nullptr);
    const auto addSegment = [&](std::string_view name, int stage, float from, float to) {
        constexpr std::array<float, 3> kLevels{0.25f, 0.5f, 0.75f};
        more.addEach(name, static_cast<int>(kLevels.size()), [&](int i) {
            copy.setPlaybackState(from + ((to - from) * kLevels[static_cast<std::size_t>(i)]), stage, true);
            return copy.getPlaybackDotPosition();
        });
    };
    // The stages as getPlaybackDotPosition() numbers them; 3 is the sustain, which has no curve.
    addSegment("attack-bezier", 1, 0.0f, envelope.getPeakLevel());
    addSegment("decay-bezier", 2, envelope.getPeakLevel(), envelope.getSustainLevel());
    addSegment("release-bezier", 4, envelope.getSustainLevel(), 0.0f);
}

/// Every class is a shared one, and the shared part knows it by its public getters only. This adds the rest.
[[nodiscard]] inline std::optional<std::string> describe(VSTGUI::CView& view) {
    DescriptionText more("");
    // The lanes before the step editor, which some of them derive from.
    if (describeLaneParts(view, more) || describeSourceDisplay(view, more))
        return withShared(view, more);
    if (const auto* pattern = dynamic_cast<const Krate::Plugins::StepPatternEditor*>(&view)) {
        more.add("playing", pattern->playingForTest())
            .add("euclidean", pattern->euclideanEnabledForTest())
            .add("hits", pattern->euclideanHitsForTest())
            .add("rotation", pattern->euclideanRotationForTest());
        return withShared(view, more);
    }
    if (const auto* envelope = dynamic_cast<const Krate::Plugins::ADSRDisplay*>(&view)) {
        addBezierCurve(*envelope, more);
        return withShared(view, more);
    }
    // The menu of the modulation sources, a class that only controller_presets.cpp can name. It changes how its popup
    // spells "&"; the rest is a COptionMenu, whose entries and value the snapshot has.
    if (Krate::TestSupport::EditorWindowsProbeDetail::SnapshotDetail::classOf(view).name == "FixedOptionMenu")
        return DescriptionText("FixedOptionMenu").take();
    return std::nullopt;
}

/// Views that show the playheads, the playback dots and the modulated morph position.
[[nodiscard]] inline bool showsProcessorData(VSTGUI::CView& view) {
    return dynamic_cast<const Krate::Plugins::StepPatternEditor*>(&view) != nullptr ||
           dynamic_cast<const Krate::Plugins::IArpLane*>(&view) != nullptr ||
           dynamic_cast<const Krate::Plugins::ADSRDisplay*>(&view) != nullptr ||
           dynamic_cast<const Krate::Plugins::XYMorphPad*>(&view) != nullptr;
}

// ------------------------------------------------------------------------------
// Component states
// ------------------------------------------------------------------------------

/// Reaches the processor's own way from a parameter to the packs. Nothing makes one.
struct PackAccess : ::Ruinae::Processor {
    using ::Ruinae::Processor::routeParamToPacks;
};

struct ParameterValue {
    ParamID id = 0;
    double value = 0.0;
};

/// The bytes that the processor writes when every parameter has a value near `base`, except those in `values`.
[[nodiscard]] inline std::vector<char> stateBytes(double base, const std::vector<ParameterValue>& values,
                                                  const ::Ruinae::ScratchVoiceRoutes::Routes& voiceRoutes) {
    constexpr ParamID kEnd = ::Ruinae::kNumParameters;
    const auto packs = std::make_unique<::Ruinae::ScratchStatePacks>();
    const auto arp = std::make_unique<::Ruinae::ArpeggiatorParams>();
    for (ParamID id = 0; id < kEnd; ++id)
        PackAccess::routeParamToPacks(*packs, *arp, id, base + 0.03 * static_cast<double>(id % 7));
    for (const ParameterValue& parameter : values)
        PackAccess::routeParamToPacks(*packs, *arp, parameter.id, parameter.value);
    packs->voiceRoutes_.storeAll(voiceRoutes);

    Steinberg::MemoryStream stream;
    ::Ruinae::writeStatePacks(*packs, *arp, &stream);
    REQUIRE(stream.getSize() > 0);
    return {stream.getData(), stream.getData() + stream.getSize()};
}

/// Low values, a flanger, four harmonizer voices and a chromatic arpeggio.
[[nodiscard]] inline std::vector<char> firstState() {
    ::Ruinae::ScratchVoiceRoutes::Routes routes{};
    routes[0] = {.source = 1, .destination = 0, .amount = 0.4F, .curve = 1, .smoothMs = 20.0F, .scale = 1, .bypass = 0,
                 .active = 1};
    routes[1] = {.source = 2, .destination = 3, .amount = -0.6F, .curve = 0, .smoothMs = 0.0F, .scale = 2, .bypass = 1,
                 .active = 1};
    return stateBytes(0.10,
                      {{.id = ::Ruinae::kModulationTypeId, .value = 2.0 / 3.0},
                       {.id = ::Ruinae::kHarmonizerNumVoicesId, .value = 1.0},
                       {.id = ::Ruinae::kArpScaleTypeId, .value = 0.0},
                       {.id = ::Ruinae::kDistortionSpectralModeId, .value = 2.0 / 3.0}},
                      routes);
}

/// High values. The numbers of steps give the actions their number of edits: 8 in the trance gate, 6 in the velocity
/// lane, 4 in the gate lane.
[[nodiscard]] inline std::vector<char> secondState() {
    ::Ruinae::ScratchVoiceRoutes::Routes routes{};
    routes[0] = {.source = 3, .destination = 2, .amount = -0.3F, .curve = 2, .smoothMs = 60.0F, .scale = 3, .bypass = 1,
                 .active = 1};
    routes[4] = {.source = 1, .destination = 1, .amount = 0.9F, .curve = 3, .smoothMs = 5.0F, .scale = 0, .bypass = 0,
                 .active = 1};
    return stateBytes(0.70,
                      {{.id = ::Ruinae::kTranceGateNumStepsId, .value = 6.0 / 30.0},
                       {.id = ::Ruinae::kTranceGateEuclideanEnabledId, .value = 0.0},
                       {.id = ::Ruinae::kArpVelocityLaneLengthId, .value = 5.0 / 31.0},
                       {.id = ::Ruinae::kArpGateLaneLengthId, .value = 3.0 / 31.0}},
                      routes);
}

/// What the actions of the second state write: one edit per step, and one more for the length of a pasted lane.
inline constexpr int kGateSteps = 8;
inline constexpr int kPastedLaneEdits = 6 + 1;

// ------------------------------------------------------------------------------
// Processor data
// ------------------------------------------------------------------------------
// Each delivery takes its values from the ones that the controller has, so a second one always brings something new.

inline constexpr std::array<ParamID, 8> kLanePlayheads = {
    ::Ruinae::kArpVelocityPlayheadId, ::Ruinae::kArpGatePlayheadId,     ::Ruinae::kArpPitchPlayheadId,
    ::Ruinae::kArpRatchetPlayheadId,  ::Ruinae::kArpModifierPlayheadId, ::Ruinae::kArpConditionPlayheadId,
    ::Ruinae::kArpChordPlayheadId,    ::Ruinae::kArpInversionPlayheadId};
inline constexpr double kPlayheadScale = 32.0;

/// The integer that a display parameter carries.
[[nodiscard]] inline int encoded(EditController& controller, ParamID id, double scale) {
    return static_cast<int>(std::lround(controller.getParamNormalized(id) * scale));
}

/// A voice sounds; its envelopes are in the next stage, and the morph position moves.
inline void sendEnvelopes(EditController& controller) {
    constexpr int kStages = 4;  // Attack to Release; 0 is Idle
    const int stage =
        encoded(controller, ::Ruinae::kAmpEnvDisplayStageId, ::Ruinae::kEnvDisplayStageScale) % kStages + 1;
    const double stageValue = stage / ::Ruinae::kEnvDisplayStageScale;
    const double output = stage / 5.0;
    controller.setParamNormalized(::Ruinae::kAmpEnvDisplayOutputId, output);
    controller.setParamNormalized(::Ruinae::kAmpEnvDisplayStageId, stageValue);
    controller.setParamNormalized(::Ruinae::kFilterEnvDisplayOutputId, output + 0.05);
    controller.setParamNormalized(::Ruinae::kFilterEnvDisplayStageId, stageValue);
    controller.setParamNormalized(::Ruinae::kModEnvDisplayOutputId, output + 0.1);
    controller.setParamNormalized(::Ruinae::kModEnvDisplayStageId, stageValue);
    controller.setParamNormalized(::Ruinae::kEnvDisplayVoiceActiveId, 1.0);
    for (const ParamID id : {::Ruinae::kMorphPadModXId, ::Ruinae::kMorphPadModYId})
        controller.setParamNormalized(id, controller.getParamNormalized(id) < 0.5 ? 0.7 : 0.3);
}

/// The transport runs; the trance gate and every lane are one step further, within the first steps, which every lane
/// length has.
inline void sendPlayheads(EditController& controller) {
    controller.setParamNormalized(::Ruinae::kTransportPlayingId, 1.0);
    const int gateStep =
        encoded(controller, ::Ruinae::kTranceGatePlaybackStepId, ::Ruinae::kTranceGateDisplayStepScale) % kGateSteps;
    controller.setParamNormalized(::Ruinae::kTranceGatePlaybackStepId,
                                  (gateStep + 1) / ::Ruinae::kTranceGateDisplayStepScale);
    for (const ParamID id : kLanePlayheads)
        controller.setParamNormalized(id, ((encoded(controller, id, kPlayheadScale) + 1) % 4) / kPlayheadScale);
}

/// Every lane skips the step that it is on, in the encoding of kArpSkipLane0Id (plugin_ids.h). A mark lasts only as
/// long as the trail holds its step.
inline void sendSkippedSteps(EditController& controller) {
    constexpr int kCodesPerCount = 33;
    constexpr double kCodes = 132.0;
    ParamID skipId = ::Ruinae::kArpSkipLane0Id;
    for (const ParamID playheadId : kLanePlayheads) {
        const int before = encoded(controller, skipId, kCodes);
        const int count = before == 0 ? 1 : ((before - 1) / kCodesPerCount + 1) % 4;
        const int step = encoded(controller, playheadId, kPlayheadScale) % 32;
        controller.setParamNormalized(skipId, (step + 1 + kCodesPerCount * count) / kCodes);
        ++skipId;
    }
}

inline void sendTransportStop(EditController& controller) {
    controller.setParamNormalized(::Ruinae::kTransportPlayingId, 0.0);
}

inline void toggleSidechain(EditController& controller) {
    const bool active = controller.getParamNormalized(::Ruinae::kSidechainActiveId) >= 0.5;
    controller.setParamNormalized(::Ruinae::kSidechainActiveId, active ? 0.0 : 1.0);
}

/// The voice routes, as the processor sends them (the layout is that of Controller::notify).
inline void sendVoiceRoutes(EditController& controller) {
    constexpr std::size_t kBytesPerRoute = 14;
    const float amount = asRuinae(controller).cachedVoiceRouteForTest(0).amount > 0.5F ? 0.25F : 0.75F;
    const float smoothMs = 35.0F;
    std::array<std::uint8_t, kBytesPerRoute * Krate::Plugins::kMaxVoiceRoutes> bytes{};
    for (std::size_t route = 0; route < 2; ++route) {
        std::uint8_t* const at = &bytes[route * kBytesPerRoute];
        const float routeAmount = route == 0 ? amount : -amount;
        at[0] = static_cast<std::uint8_t>(route + 1);  // source
        at[1] = static_cast<std::uint8_t>(route + 2);  // destination
        std::memcpy(&at[2], &routeAmount, sizeof(routeAmount));
        at[6] = 2;  // curve
        std::memcpy(&at[7], &smoothMs, sizeof(smoothMs));
        at[11] = 1;  // scale
        at[12] = 0;  // bypass
        at[13] = 1;  // active
    }
    Steinberg::Vst::HostMessage message;
    message.setMessageID("VoiceModRouteState");
    REQUIRE(message.getAttributes()->setBinary("routeData", bytes.data(),
                                               static_cast<Steinberg::uint32>(bytes.size())) == Steinberg::kResultOk);
    REQUIRE(asRuinae(controller).notify(&message) == Steinberg::kResultOk);
}

// ------------------------------------------------------------------------------
// Paths
// ------------------------------------------------------------------------------
// The index is the place among the children in editor.uidesc, and in the constructors of the overlays.

/// The path of a view on a page of the main tab.
[[nodiscard]] inline std::string onTab(Tab tab, const std::string& path) {
    return "0:CViewContainer/1:UIViewSwitchContainer[" + std::to_string(static_cast<int>(tab)) + "]/0:CViewContainer/" +
           path;
}

/// The path of a view on a page of the modulation sources.
[[nodiscard]] inline std::string onSourcePage(int page, const std::string& path) {
    return onTab(Tab::Mod, "0:FieldsetContainer/4:UIViewSwitchContainer[" + std::to_string(page) +
                               "]/0:CViewContainer/" + path);
}

[[nodiscard]] inline std::vector<Krate::TestSupport::EditorWindowsExclusion> exclusions() {
    std::vector<Krate::TestSupport::EditorWindowsExclusion> all;
    const std::vector<std::pair<Tab, std::vector<int>>> fieldsets = {{Tab::Sound, {2, 3, 4, 5, 6, 7, 8}},
                                                                     {Tab::Mod, {0, 1}},
                                                                     {Tab::Fx, {1, 2, 3, 4}},
                                                                     {Tab::Seq, {0, 2}}};
    for (const auto& [tab, indexes] : fieldsets) {
        for (const int index : indexes) {
            all.push_back({.path = onTab(tab, std::to_string(index) + ":FieldsetContainer"),
                           .showsOnly = "a frame with a fixed title"});
        }
    }

    std::vector<std::string> buttons = {
        "0:CViewContainer/0:CViewContainer/2:OutlineActionButton",  // Presets
        "0:CViewContainer/0:CViewContainer/3:OutlineActionButton",  // Save
        "0:CViewContainer/3:CViewContainer/11:CheckForUpdatesButton",
        onTab(Tab::Sound, "8:FieldsetContainer/0:CViewContainer/2:ADSRExpandButton"),
        onTab(Tab::Sound, "8:FieldsetContainer/1:CViewContainer/2:ADSRExpandButton"),
        onTab(Tab::Sound, "8:FieldsetContainer/2:CViewContainer/2:ADSRExpandButton"),
        onTab(Tab::Seq, "0:FieldsetContainer/4:ActionButton"),                   // Invert
        onTab(Tab::Seq, "0:FieldsetContainer/5:ActionButton"),                   // Shift left and right
        onTab(Tab::Seq, "0:FieldsetContainer/6:ActionButton"),
        onTab(Tab::Seq, "0:FieldsetContainer/22:CViewContainer/0:ActionButton"),  // Regenerate
        onTab(Tab::Seq, "2:FieldsetContainer/16:OutlineActionButton"),           // Presets of the arpeggiator
        onTab(Tab::Seq, "2:FieldsetContainer/17:OutlineActionButton"),           // Save of the arpeggiator
        onTab(Tab::Seq, "2:FieldsetContainer/26:CViewContainer/8:ActionButton"),  // Dice
        "3:SavePresetDialogView/0:CViewContainer/4:OutlineBrowserButton",
        "3:SavePresetDialogView/0:CViewContainer/5:OutlineBrowserButton",
        "4:ADSRExpandedOverlayView/1:OutlineActionButton"};
    // The two preset browsers; their Delete button is dimmed while no preset is selected.
    for (const char* browser : {"1:PresetBrowserView/", "2:PresetBrowserView/"}) {
        for (const char* button : {"4", "5", "7", "8:CViewContainer/2", "8:CViewContainer/3", "9:CViewContainer/2",
                                   "9:CViewContainer/3", "10:CViewContainer/2", "10:CViewContainer/3"})
            buttons.push_back(std::string(browser) + button + ":OutlineBrowserButton");
    }
    for (std::string& button : buttons)
        all.push_back({.path = std::move(button), .showsOnly = "the fixed face of a button"});

    all.push_back({.path = "0:CViewContainer/0:CViewContainer/6:VersionLabel", .showsOnly = "the version"});
    all.push_back({.path = "0:CViewContainer/4:UpdateBannerView",
                   .showsOnly = "the notice of a newer version, for which no test sends a request"});
    return all;
}

/// The untagged views that the controller shows, hides, dims or fills.
[[nodiscard]] inline std::vector<std::string> namedViews() {
    std::vector<std::string> all = {
        // Sound: the bit view of the spectral distortion, and a mixer group for each mode
        onTab(Tab::Sound, "6:FieldsetContainer/2:UIViewSwitchContainer[1]/0:CViewContainer/0:UIViewSwitchContainer[2]/"
                          "0:CViewContainer/2:CViewContainer"),
        onTab(Tab::Sound, "7:FieldsetContainer/2:CViewContainer"),
        onTab(Tab::Sound, "7:FieldsetContainer/3:CViewContainer"),
        // Mod: the notes that say whether a sidechain is there
        onSourcePage(5, "6:CTextLabel"),
        onSourcePage(8, "8:CTextLabel"),
        onSourcePage(9, "6:CTextLabel"),
        // Fx: the modulation effects with their rate and note groups
        onTab(Tab::Fx, "1:FieldsetContainer/1:CViewContainer"),
        // Fx: rate or note of the delay, and the harmonizer voices that can be off
        onTab(Tab::Fx, "2:FieldsetContainer/6:CViewContainer"),
        onTab(Tab::Fx, "2:FieldsetContainer/7:CViewContainer"),
        onTab(Tab::Fx, "3:FieldsetContainer/17:CViewContainer"),
        onTab(Tab::Fx, "3:FieldsetContainer/18:CViewContainer"),
        onTab(Tab::Fx, "3:FieldsetContainer/19:CViewContainer"),
        // Seq: the pattern menu, and the groups of the trance gate and the arpeggiator
        onTab(Tab::Seq, "0:FieldsetContainer/3:COptionMenu"),
        onTab(Tab::Seq, "0:FieldsetContainer/8:CViewContainer"),
        onTab(Tab::Seq, "0:FieldsetContainer/9:CViewContainer"),
        onTab(Tab::Seq, "0:FieldsetContainer/22:CViewContainer"),
        onTab(Tab::Seq, "2:FieldsetContainer/13:CViewContainer"),
        onTab(Tab::Seq, "2:FieldsetContainer/14:CViewContainer"),
        onTab(Tab::Seq, "2:FieldsetContainer/19:CViewContainer"),
        onTab(Tab::Seq, "2:FieldsetContainer/20:CViewContainer"),
        onTab(Tab::Seq, "2:FieldsetContainer/26:CViewContainer/1:CViewContainer"),
        "4:ADSRExpandedOverlayView/0:CTextLabel"};
    // Mod: the rate and the note group of each source that has both
    for (const int page : {0, 1, 2, 6, 7}) {
        all.push_back(onSourcePage(page, "0:CViewContainer"));
        all.push_back(onSourcePage(page, "1:CViewContainer"));
    }
    for (const char* effect : {"2", "3", "4"}) {
        const std::string group = std::string("1:FieldsetContainer/") + effect + ":CViewContainer";
        all.push_back(onTab(Tab::Fx, group));
        all.push_back(onTab(Tab::Fx, group + "/3:CViewContainer"));
        all.push_back(onTab(Tab::Fx, group + "/4:CViewContainer"));
    }
    return all;
}

// ------------------------------------------------------------------------------
// What a user does, for the hooks
// ------------------------------------------------------------------------------

/// What a window shows over the template or by itself: no parameter moves it. Each gives the same picture when it comes
/// twice, and the last one closes what the others have opened.
[[nodiscard]] inline std::vector<Krate::TestSupport::EditorWindowsAction> pages() {
    using VSTGUI::CFrame;
    return {{.name = "settings drawer", .perform = [](EditController&, CFrame& window) { openDrawer(window); }},
            {.name = "expanded amp envelope",
             .perform = [](EditController&, CFrame& window) { pressExpand(window, Envelope::Amp); }},
            {.name = "expanded filter envelope",
             .perform = [](EditController&, CFrame& window) { pressExpand(window, Envelope::Filter); }},
            {.name = "expanded mod envelope",
             .perform = [](EditController&, CFrame& window) { pressExpand(window, Envelope::Mod); }},
            {.name = "preset browser", .perform = [](EditController&, CFrame& window) { useSynthBrowser(window); }},
            {.name = "arp preset browser", .perform = [](EditController&, CFrame& window) { useArpBrowser(window); }},
            {.name = "save dialog", .perform = [](EditController&, CFrame& window) { useSaveDialog(window); }},
            {.name = "modulation effect off", .perform = switchModulationEffectOff},
            {.name = "pattern preset", .perform = [](EditController&, CFrame& window) { pickPattern(window); }},
            {.name = "lanes collapsed and scrolled",
             .perform = [](EditController&, CFrame& window) { collapseAndScrollLanes(window); }},
            {.name = "voice routes", .perform = [](EditController&, CFrame& window) { showVoiceRoutes(window); }},
            {.name = "overlays closed", .perform = [](EditController&, CFrame& window) { closeOverlays(window); }}};
}

/// The numbers of edits are those of the second component state, which every action starts from.
[[nodiscard]] inline std::vector<Krate::TestSupport::EditorWindowsAction> actions() {
    using VSTGUI::CFrame;
    const auto overlayText = [](CFrame& window) { return envelopeOverlayText(window); };
    return {{.name = "expand envelope amp",
             .perform = [](EditController&, CFrame& window) { pressExpand(window, Envelope::Amp); },
             .effect = overlayText},
            {.name = "expand envelope filter",
             .perform = [](EditController&, CFrame& window) { pressExpand(window, Envelope::Filter); },
             .effect = overlayText},
            {.name = "expand envelope mod",
             .perform = [](EditController&, CFrame& window) { pressExpand(window, Envelope::Mod); },
             .effect = overlayText},
            {.name = "settings drawer",
             .perform = [](EditController&, CFrame& window) { pressGear(window); },
             .effect = [](CFrame& window) { return drawerText(window); }},
            {.name = "pattern invert",
             .perform = [](EditController&, CFrame& window) { invertPattern(window); },
             .effect = gatePatternText,
             .changesOtherWindow = true,
             .hostEdits = kGateSteps},
            {.name = "pattern preset",
             .perform = [](EditController&, CFrame& window) { pickPattern(window); },
             .effect = gatePatternText,
             .changesOtherWindow = true,
             .hostEdits = kGateSteps},
            {.name = "lane copy and paste",
             .perform =
                 [](EditController&, CFrame& window) {
                     showTab(window, Tab::Seq);
                     copyLane(window);
                     pasteLane(window);
                 },
             .effect = gateLaneText,
             .changesOtherWindow = true,
             .hostEdits = kPastedLaneEdits},
            {.name = "picker",
             .perform = [](EditController&, CFrame& window) { turnPicker(window); },
             .effect = pickerText,
             .changesOtherWindow = true,
             .hostEdits = 1}};
}

[[nodiscard]] inline std::vector<Krate::TestSupport::EditorWindowsPopup> popups() {
    using VSTGUI::CFrame;
    return {{.name = "preset browser",
             .open = [](EditController&, CFrame& window) { press(*buttonsIn(window, "Presets").front()); },
             .isOpen =
                 [](CFrame& window) {
                     const auto* const browser = Krate::Plugins::presetBrowserIn(&window, kSynthBrowser);
                     return browser != nullptr && browser->isOpen();
                 }},
            {.name = "save dialog",
             .open = [](EditController&, CFrame& window) { press(*buttonsIn(window, "Save").front()); },
             .isOpen =
                 [](CFrame& window) {
                     const auto* const dialog =
                         Krate::Plugins::overlayIn<Krate::Plugins::SavePresetDialogView>(&window);
                     return dialog != nullptr && dialog->isOpen();
                 }},
            {.name = "oscillator picker",
             .open =
                 [](EditController&, CFrame& window) {
                     showTab(window, Tab::Sound);
                     press(controlIn<Krate::Plugins::OscillatorTypeSelector>(window, ::Ruinae::kOscATypeId));
                 },
             .isOpen =
                 [](CFrame& window) {
                     return controlIn<Krate::Plugins::OscillatorTypeSelector>(window, ::Ruinae::kOscATypeId)
                         .isPopupOpen();
                 }},
            {.name = "LFO shape picker",
             .open =
                 [](EditController&, CFrame& window) {
                     showTab(window, Tab::Mod);
                     press(controlIn<Krate::Plugins::LfoShapeSelector>(window, ::Ruinae::kLFO1ShapeId));
                 },
             .isOpen =
                 [](CFrame& window) {
                     return controlIn<Krate::Plugins::LfoShapeSelector>(window, ::Ruinae::kLFO1ShapeId).isPopupOpen();
                 }},
            {.name = "envelope overlay",
             .open = [](EditController&, CFrame& window) { pressExpand(window, Envelope::Amp); },
             .isOpen = [](CFrame& window) { return envelopeOverlayIsOpen(window); }}};
}

} // namespace RuinaeTest::EditorWindowsHooksDetail

[[nodiscard]] inline Krate::TestSupport::EditorWindowsHooks editorWindowsHooks() {
    namespace Detail = RuinaeTest::EditorWindowsHooksDetail;
    using Steinberg::Vst::EditController;

    Krate::TestSupport::EditorWindowsHooks hooks;
    hooks.pluginName = Ruinae::makeRuinaeUpdateConfig().pluginName;
    hooks.uidescPath = std::string(RUINAE_RESOURCES_DIR) + "/editor.uidesc";
    hooks.make = [](const Krate::TestSupport::TempPresetDirs& presets) {
        auto controller = Steinberg::owned(new Ruinae::Controller());
        REQUIRE(controller->initialize(nullptr) == Steinberg::kResultOk);
        controller->replacePresetManagerForTest(presets.user(), presets.factory());
        return Steinberg::IPtr<EditController>(controller);
    };
    hooks.componentStates = {Detail::firstState(), Detail::secondState()};
    // The envelopes first: the short case delivers only that one.
    hooks.deliveries = {{.name = "envelopes and morph pad", .send = Detail::sendEnvelopes},
                        {.name = "playheads", .send = Detail::sendPlayheads},
                        {.name = "skipped steps", .send = Detail::sendSkippedSteps},
                        {.name = "transport stop", .send = Detail::sendTransportStop},
                        {.name = "sidechain", .send = Detail::toggleSidechain},
                        {.name = "voice routes", .send = Detail::sendVoiceRoutes}};
    hooks.tick = [](EditController& controller) { Detail::asRuinae(controller).pollProcessorDisplays(); };
    hooks.describe = Detail::describe;
    hooks.showsProcessorData = Detail::showsProcessorData;
    hooks.pages = Detail::pages();
    hooks.actions = Detail::actions();
    hooks.popups = Detail::popups();
    hooks.namedViews = Detail::namedViews();
    hooks.exclusions = Detail::exclusions();
    return hooks;
}
