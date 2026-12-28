#pragma once

// ==============================================================================
// Innexus - what the editor windows probe needs to know of this plugin (specs/krate-demo-phase27 FR-040)
// ==============================================================================
// The editor has no UIViewSwitchContainer. The controller's display timer is the tick: it shows the last DisplayData in
// the display views, and it shows or hides the containers that depend on Input Source, Exciter Type and Resonance
// Type.
// The overlays of a window (preset browser, save dialog, envelope, file drop) are children of its frame, behind the
// template.
// ==============================================================================

#include "controller/controller.h"
#include "controller/display_data.h"
#include "controller/sample_drop_target.h"
#include "controller/views/confidence_indicator_view.h"
#include "controller/views/evolution_position_view.h"
#include "controller/views/harmonic_display_view.h"
#include "controller/views/memory_slot_status_view.h"
#include "controller/views/modulator_activity_view.h"
#include "state/component_state.h"
#include "update/innexus_update_config.h"

// Their ViewCreators register when the header is included. The plugin does that in entry.cpp, which innexus_tests does
// not compile.
#include "ui/action_button.h"
#include "ui/arc_knob.h"
#include "ui/bipolar_slider.h"
#include "ui/fieldset_container.h"
#include "ui/syncable_arc_knob.h"
#include "ui/toggle_button.h"

#include "ui/adsr_expanded_overlay.h"
#include "ui/outline_button.h"
#include "ui/preset_overlays.h"

#include <krate/dsp/primitives/adsr_envelope.h>

#include "pluginterfaces/base/smartpointer.h"
#include "pluginterfaces/vst/ivstdataexchange.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include "vstgui/lib/cdropsource.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/coptionmenu.h"
#include "vstgui/lib/controls/ctextedit.h"
#include "vstgui/lib/cview.h"
#include "vstgui/lib/cviewcontainer.h"
#include "vstgui/lib/dragging.h"

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// LAST on purpose: they pull <windows.h> in on Windows.
#include <editor_windows_probe.h>
#include <preset_browser_probe.h>

namespace InnexusTest::EditorWindowsHooksDetail {

using Krate::TestSupport::EditorWindowsProbeDetail::DescriptionText;
using Krate::TestSupport::EditorWindowsProbeDetail::SnapshotDetail::classOf;

[[nodiscard]] inline Innexus::Controller& asInnexus(Steinberg::Vst::EditController& controller) {
    return dynamic_cast<Innexus::Controller&>(controller);
}

// ------------------------------------------------------------------------------
// The views of a window
// ------------------------------------------------------------------------------

/// The one view of the window whose class has this name. For the two buttons that are local to controller.cpp.
[[nodiscard]] inline VSTGUI::CView& viewOfClass(const VSTGUI::CFrame& window, const std::string& className) {
    std::vector<VSTGUI::CView*> found;
    window.getChildViewsOfType<VSTGUI::CView>(found, true);
    std::erase_if(found, [&className](const VSTGUI::CView* view) { return classOf(*view).name != className; });
    INFO("the view of class " << className);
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

/// The envelope overlay; nullptr when the window has none.
[[nodiscard]] inline Krate::Plugins::ADSRExpandedOverlayView* envelopeOverlayIn(const VSTGUI::CFrame& window) {
    return Krate::Plugins::overlayIn<Krate::Plugins::ADSRExpandedOverlayView>(&window);
}

/// The overlay that takes dropped files; nullptr when the window has none.
[[nodiscard]] inline Innexus::SampleDropOverlayView* dropOverlayIn(const VSTGUI::CFrame& window) {
    return Krate::Plugins::overlayIn<Innexus::SampleDropOverlayView>(&window);
}

// ------------------------------------------------------------------------------
// What a user does in a window
// ------------------------------------------------------------------------------

inline void pressExpand(const VSTGUI::CFrame& window) {
    Krate::TestSupport::PresetBrowserProbeDetail::press(viewOfClass(window, "ADSRExpandButton"));
}

/// Presses the "Presets" or the "Save" button of the template.
inline void pressButton(VSTGUI::CFrame& window, const std::string& title) {
    std::vector<VSTGUI::CView*> buttons;
    Krate::TestSupport::PresetBrowserProbeDetail::collectButtons(window, title, buttons);
    INFO("the button \"" << title << "\"");
    REQUIRE(buttons.size() == 1);
    Krate::TestSupport::PresetBrowserProbeDetail::press(*buttons.front());
}

/// Drags an audio file over the window, as the platform does: it asks the view below the mouse for its drop target.
inline void dragFileOver(const VSTGUI::CFrame& window) {
    auto* const overlay = dropOverlayIn(window);
    REQUIRE(overlay != nullptr);
    const auto target = overlay->getDropTarget();
    REQUIRE(target.get() != nullptr);
    const std::string path = "/samples/viola.wav";
    const auto file = VSTGUI::CDropSource::create(path.data(), static_cast<std::uint32_t>(path.size()),
                                                  VSTGUI::IDataPackage::kFilePath);
    (void)target->onDragEnter(
        {.drag = file.get(), .pos = VSTGUI::CPoint(10, 10), .modifiers = VSTGUI::Modifiers()});
}

/// Opens the browser, then shows another category, a search text and the browser's own save dialog with a name.
inline void usePresetBrowser(VSTGUI::CFrame& window) {
    pressButton(window, "Presets");
    auto* const browser = Krate::Plugins::presetBrowserIn(&window);
    REQUIRE(browser != nullptr);
    REQUIRE(browser->isOpen());
    browser->open("Strings");
    controlIn<VSTGUI::CTextEdit>(*browser, Krate::Plugins::kSearchFieldTag).setText("cello");
    Krate::TestSupport::PresetBrowserProbeDetail::press(
        controlIn<Krate::Plugins::OutlineBrowserButton>(*browser, Krate::Plugins::kSaveButtonTag));
    controlIn<VSTGUI::CTextEdit>(*browser, Krate::Plugins::kSaveDialogNameFieldTag).setText("Slow Cello");
}

/// Opens the save dialog, then gives a name and a category other than the ones that it opens with.
inline void useSaveDialog(VSTGUI::CFrame& window) {
    pressButton(window, "Save");
    auto* const dialog = Krate::Plugins::overlayIn<Krate::Plugins::SavePresetDialogView>(&window);
    REQUIRE(dialog != nullptr);
    REQUIRE(dialog->isOpen());
    controlIn<VSTGUI::CTextEdit>(*dialog, Krate::Plugins::kSavePresetDialogNameFieldTag).setText("Glass Choir");
    controlIn<VSTGUI::COptionMenu>(*dialog, Krate::Plugins::kSavePresetDialogCategoryTag).setValue(3.0F);
}

[[nodiscard]] inline bool envelopeOverlayIsOpen(const VSTGUI::CFrame& window) {
    const auto* const overlay = envelopeOverlayIn(window);
    return overlay != nullptr && overlay->isOpen();
}

/// A window without the overlay is an answer, not a failure of the setup: a second window had none.
[[nodiscard]] inline std::string envelopeOverlayText(const VSTGUI::CFrame& window) {
    return DescriptionText("envelope overlay")
        .add("there", envelopeOverlayIn(window) != nullptr)
        .add("open", envelopeOverlayIsOpen(window))
        .take();
}

// ------------------------------------------------------------------------------
// Custom views, as text
// ------------------------------------------------------------------------------

[[nodiscard]] inline std::string describeConfidence(const Innexus::ConfidenceIndicatorView& view) {
    constexpr int kVoices = 8;  // DisplayData::voices
    return DescriptionText("ConfidenceIndicatorView")
        .add("confidence", view.getConfidence())
        .add("f0", view.getF0())
        .add("voices", view.getNumVoices())
        .add("polyphonic", view.getIsPolyphonic())
        .add("mode", view.getAnalysisMode())
        .addEach("voice-f0", kVoices, [&view](int i) { return view.getVoice(i).f0; })
        .addEach("voice-confidence", kVoices, [&view](int i) { return view.getVoice(i).confidence; })
        .addEach("voice-amplitude", kVoices, [&view](int i) { return view.getVoice(i).amplitude; })
        .take();
}

/// The classes that the shared part does not know. The two envelope displays are shared ones.
[[nodiscard]] inline std::optional<std::string> describe(VSTGUI::CView& view) {
    if (const auto* harmonics = dynamic_cast<const Innexus::HarmonicDisplayView*>(&view)) {
        constexpr int kPartials = 96;  // DisplayData::partialAmplitudes
        return DescriptionText("HarmonicDisplayView")
            .add("data", harmonics->hasData())
            .add("bars", harmonics->activeCountForTest())
            .addEach("amplitude", kPartials, [harmonics](int i) { return harmonics->getAmplitude(i); })
            .addEach("active", kPartials, [harmonics](int i) { return harmonics->isActive(i); })
            .take();
    }
    if (const auto* confidence = dynamic_cast<const Innexus::ConfidenceIndicatorView*>(&view))
        return describeConfidence(*confidence);
    if (const auto* memory = dynamic_cast<const Innexus::MemorySlotStatusView*>(&view)) {
        constexpr int kSlots = 8;  // DisplayData::slotOccupied
        return DescriptionText("MemorySlotStatusView")
            .addEach("occupied", kSlots, [memory](int i) { return memory->isSlotOccupied(i); })
            .take();
    }
    if (const auto* evolution = dynamic_cast<const Innexus::EvolutionPositionView*>(&view)) {
        return DescriptionText("EvolutionPositionView")
            .add("position", evolution->getPosition())
            .add("manual", evolution->getManualPosition())
            .add("ghost", evolution->getShowGhost())
            .take();
    }
    if (const auto* activity = dynamic_cast<const Innexus::ModulatorActivityView*>(&view)) {
        return DescriptionText("ModulatorActivityView")
            .add("modulator", activity->getModIndex())
            .add("phase", activity->getPhase())
            .add("active", activity->isActive())
            .take();
    }
    if (const auto* drop = dynamic_cast<const Innexus::SampleDropOverlayView*>(&view))
        return DescriptionText("SampleDropOverlayView").add("drag", drop->getDragState()).take();
    // Local to controller.cpp, and nothing but a fixed face.
    if (const std::string& name = classOf(view).name; name == "SampleLoadButton" || name == "ADSRExpandButton")
        return name;
    return std::nullopt;
}

/// Views that show DisplayData and nothing else. The small envelope display is not one of them: its curve is
/// parameters, so a new window has to show it at once.
[[nodiscard]] inline bool showsProcessorData(VSTGUI::CView& view) {
    return dynamic_cast<Innexus::HarmonicDisplayView*>(&view) != nullptr ||
           dynamic_cast<Innexus::ConfidenceIndicatorView*>(&view) != nullptr ||
           dynamic_cast<Innexus::MemorySlotStatusView*>(&view) != nullptr ||
           dynamic_cast<Innexus::EvolutionPositionView*>(&view) != nullptr ||
           dynamic_cast<Innexus::ModulatorActivityView*>(&view) != nullptr;
}

// ------------------------------------------------------------------------------
// Component states
// ------------------------------------------------------------------------------

/// The instance ID at the end is one that no processor has, so the controller finds no shared display to read from.
[[nodiscard]] inline std::vector<char> bytesOf(const Innexus::ComponentState& state) {
    Steinberg::MemoryStream stream;
    REQUIRE(Innexus::writeComponentState(state, 0, &stream) == Steinberg::kResultOk);
    return {stream.getData(), stream.getData() + stream.getSize()};
}

/// Sidechain, Bow, Waveguide, both modulators free-running.
[[nodiscard]] inline std::vector<char> firstState() {
    Innexus::ComponentState state;
    state.releaseTimeMs = 400.0F;
    state.masterGain = 0.4F;
    state.filePath = "/samples/cello.wav";
    state.harmonicLevel = 0.8F;
    state.residualLevel = 0.6F;
    state.inputSource = 1;
    state.latencyMode = 1;
    state.freeze = 1;
    state.morphPosition = 0.3F;
    state.harmonicFilterType = 2;
    state.responsiveness = 0.2F;
    state.selectedSlot = 3;
    state.stereoSpread = 0.7F;
    state.evolutionEnable = 1.0F;
    state.evolutionSpeed = 0.6F;
    state.evolutionMode = 0.5F;
    state.mod1Enable = 1.0F;
    state.mod1Waveform = 0.25F;
    state.mod1Rate = 0.7F;
    state.mod1Depth = 0.4F;
    state.mod1RateSync = 0.0F;
    state.mod1NoteValue = 0.25F;
    state.mod2Enable = 1.0F;
    state.mod2Waveform = 0.75F;
    state.mod2Rate = 0.35F;
    state.mod2Depth = 0.9F;
    state.mod2RateSync = 0.0F;
    state.mod2NoteValue = 0.75F;
    state.detuneSpread = 0.3F;
    state.blendEnable = 1.0F;
    state.blendSlotWeights = {0.1F, 0.2F, 0.3F, 0.4F, 0.5F, 0.6F, 0.7F, 0.8F};
    state.blendLiveWeight = 0.9F;
    state.warmth = 0.2F;
    state.coupling = 0.3F;
    state.stability = 0.4F;
    state.entropy = 0.6F;
    state.feedbackAmount = 0.5F;
    state.feedbackDecay = 0.7F;
    state.adsrAttackMs = 50.0F;
    state.adsrDecayMs = 300.0F;
    state.adsrSustainLevel = 0.4F;
    state.adsrReleaseMs = 900.0F;
    state.adsrAmount = 0.8F;
    state.adsrTimeScale = 2.0F;
    state.adsrAttackCurve = 0.5F;
    state.adsrDecayCurve = -0.5F;
    state.adsrReleaseCurve = 0.25F;
    state.physModelMix = 0.6F;
    state.resonanceDecay = 2.0F;
    state.exciterType = 1.0F;
    state.resonanceType = 1.0F;
    state.waveguideStiffness = 0.4F;
    state.bowPressure = 0.7F;
    state.bodySize = 0.8F;
    state.bodyMix = 0.5F;
    state.sympatheticAmount = 0.4F;
    return bytesOf(state);
}

/// Sample, Impact, Modal, both modulators in sync. Another value than the first state in each field that this one sets.
[[nodiscard]] inline std::vector<char> secondState() {
    Innexus::ComponentState state;
    state.releaseTimeMs = 1500.0F;
    state.masterGain = 0.7F;
    state.filePath = "/samples/kits/steel drum.aiff";
    state.harmonicLevel = 0.3F;
    state.residualLevel = 0.9F;
    state.inputSource = 0;
    state.latencyMode = 0;
    state.freeze = 0;
    state.morphPosition = 0.9F;
    state.harmonicFilterType = 4;
    state.responsiveness = 0.8F;
    state.selectedSlot = 6;
    state.stereoSpread = 0.2F;
    state.evolutionEnable = 0.0F;
    state.evolutionSpeed = 0.9F;
    state.evolutionMode = 1.0F;
    state.mod1Enable = 0.0F;
    state.mod1Waveform = 1.0F;
    state.mod1Rate = 0.2F;
    state.mod1Depth = 0.8F;
    state.mod1RateSync = 1.0F;
    state.mod1NoteValue = 0.9F;
    state.mod2Enable = 0.0F;
    state.mod2Waveform = 0.5F;
    state.mod2Rate = 0.8F;
    state.mod2Depth = 0.3F;
    state.mod2RateSync = 1.0F;
    state.mod2NoteValue = 0.1F;
    state.detuneSpread = 0.8F;
    state.blendEnable = 0.0F;
    state.blendSlotWeights = {0.8F, 0.7F, 0.6F, 0.5F, 0.4F, 0.3F, 0.2F, 0.1F};
    state.blendLiveWeight = 0.2F;
    state.warmth = 0.9F;
    state.coupling = 0.8F;
    state.stability = 0.7F;
    state.entropy = 0.1F;
    state.feedbackAmount = 0.1F;
    state.feedbackDecay = 0.4F;
    state.adsrAttackMs = 5.0F;
    state.adsrDecayMs = 1200.0F;
    state.adsrSustainLevel = 0.7F;
    state.adsrReleaseMs = 250.0F;
    state.adsrAmount = 0.3F;
    state.adsrTimeScale = 0.5F;
    state.adsrAttackCurve = -0.75F;
    state.adsrDecayCurve = 0.75F;
    state.adsrReleaseCurve = -0.25F;
    state.physModelMix = 0.9F;
    state.resonanceDecay = 0.1F;
    state.exciterType = 0.5F;
    state.resonanceType = 0.0F;
    state.waveguideStiffness = 0.9F;
    state.bowPressure = 0.1F;
    state.bodySize = 0.2F;
    state.bodyMix = 0.9F;
    state.sympatheticAmount = 0.8F;
    return bytesOf(state);
}

// ------------------------------------------------------------------------------
// Processor data
// ------------------------------------------------------------------------------

/// Gives the controller one block, as the host's data exchange does. The controller takes a frame for new when its
/// counter is another one than last time, so each delivery has its own.
inline void deliver(Steinberg::Vst::EditController& controller, Innexus::DisplayData frame) {
    static std::uint32_t lastCounter = 0;
    frame.frameCounter = ++lastCounter;
    Steinberg::Vst::DataExchangeBlock block{};
    block.data = &frame;
    block.size = static_cast<Steinberg::uint32>(sizeof(frame));
    asInnexus(controller).onDataExchangeBlocksReceived(0, 1, &block, static_cast<Steinberg::TBool>(false));
}

/// One voice, both modulators, slots 1 and 3, and an envelope in its decay.
[[nodiscard]] inline Innexus::DisplayData soundingFrame() {
    Innexus::DisplayData frame;
    frame.activePartialCount = 32;
    for (int i = 0; i < frame.activePartialCount; ++i) {
        frame.partialAmplitudes[i] = 1.0F / static_cast<float>(i + 1);
        frame.partialActive[i] = i % 5 == 4 ? std::uint8_t{0} : std::uint8_t{1};
    }
    frame.f0 = 220.0F;
    frame.f0Confidence = 0.9F;
    frame.slotOccupied[0] = 1;
    frame.slotOccupied[2] = 1;
    frame.evolutionPosition = 0.4F;
    frame.manualMorphPosition = 0.7F;
    frame.mod1Phase = 0.25F;
    frame.mod2Phase = 0.6F;
    frame.mod1Active = true;
    frame.mod2Active = true;
    frame.voices[0] = {.f0 = 220.0F, .confidence = 0.9F, .amplitude = 0.8F};
    frame.numVoices = 1;
    frame.analysisMode = 0;
    frame.adsrEnvelopeOutput = 0.8F;
    frame.adsrStage = static_cast<std::int32_t>(Krate::DSP::ADSRStage::Decay);
    frame.adsrActive = 1;
    return frame;
}

/// Two voices, one modulator, other slots, and no envelope.
[[nodiscard]] inline Innexus::DisplayData polyphonicFrame() {
    Innexus::DisplayData frame;
    frame.activePartialCount = 64;
    for (int i = 0; i < frame.activePartialCount; ++i) {
        frame.partialAmplitudes[i] = 0.5F / static_cast<float>(i + 1);
        frame.partialActive[i] = 1;
    }
    frame.f0 = 330.0F;
    frame.f0Confidence = 0.5F;
    frame.slotOccupied[5] = 1;
    frame.evolutionPosition = 0.8F;
    frame.manualMorphPosition = 0.1F;
    frame.mod1Phase = 0.75F;
    frame.mod2Phase = 0.1F;
    frame.mod2Active = true;
    frame.voices[0] = {.f0 = 330.0F, .confidence = 0.6F, .amplitude = 0.7F};
    frame.voices[1] = {.f0 = 495.0F, .confidence = 0.4F, .amplitude = 0.3F};
    frame.numVoices = 2;
    frame.isPolyphonic = 1;
    frame.analysisMode = 1;
    return frame;
}

/// One attribute of an envelope message.
using EnvelopeValue = std::pair<const char*, double>;

inline void sendEnvelope(Steinberg::Vst::EditController& controller, const char* messageId,
                         const std::vector<EnvelopeValue>& values) {
    Steinberg::Vst::HostMessage message;
    message.setMessageID(messageId);
    for (const auto& [name, value] : values)
        REQUIRE(message.getAttributes()->setFloat(name, value) == Steinberg::kResultOk);
    REQUIRE(asInnexus(controller).notify(&message) == Steinberg::kResultOk);
}

inline void sendDetectedEnvelope(Steinberg::Vst::EditController& controller) {
    sendEnvelope(controller, "DetectedADSR",
                 {{"attackMs", 30.0},
                  {"decayMs", 450.0},
                  {"sustainLevel", 0.55},
                  {"releaseMs", 700.0},
                  {"amount", 1.0}});
}

inline void sendRecalledEnvelope(Steinberg::Vst::EditController& controller) {
    sendEnvelope(controller, "RecalledADSR",
                 {{"attackMs", 120.0},
                  {"decayMs", 80.0},
                  {"sustainLevel", 0.25},
                  {"releaseMs", 2000.0},
                  {"amount", 0.6},
                  {"timeScale", 3.0},
                  {"attackCurve", -0.4},
                  {"decayCurve", 0.6},
                  {"releaseCurve", 0.9}});
}

inline void sendLoadedFile(Steinberg::Vst::EditController& controller) {
    const std::string path = "/samples/winds/oboe.wav";
    Steinberg::Vst::HostMessage message;
    message.setMessageID("SampleFileLoaded");
    REQUIRE(message.getAttributes()->setBinary("path", path.data(), static_cast<Steinberg::uint32>(path.size())) ==
            Steinberg::kResultOk);
    REQUIRE(asInnexus(controller).notify(&message) == Steinberg::kResultOk);
}

// ------------------------------------------------------------------------------
// Exclusions
// ------------------------------------------------------------------------------

/// The index is the place among the children in editor.uidesc, and in the constructors of the overlays. The Feedback
/// fieldset is not here: Input Source shows and hides it.
[[nodiscard]] inline std::vector<Krate::TestSupport::EditorWindowsExclusion> exclusions() {
    std::vector<Krate::TestSupport::EditorWindowsExclusion> all;
    for (const char* fieldset : {"1", "3", "5", "6", "7", "8", "9", "10", "13", "14", "15", "16", "17", "18", "19"}) {
        all.push_back({.path = std::string("0:CViewContainer/") + fieldset + ":FieldsetContainer",
                       .showsOnly = "a frame with a fixed title"});
    }
    for (const char* modulator : {"11", "12"}) {
        all.push_back({.path = std::string("0:CViewContainer/") + modulator + ":CViewContainer/0:FieldsetContainer",
                       .showsOnly = "a frame with a fixed title"});
    }
    for (const char* button : {"0:CViewContainer/0:CViewContainer/9:CViewContainer/0:SampleLoadButton",
                               "0:CViewContainer/10:FieldsetContainer/0:OutlineActionButton",
                               "0:CViewContainer/10:FieldsetContainer/1:OutlineActionButton",
                               "0:CViewContainer/10:FieldsetContainer/2:CheckForUpdatesButton",
                               "0:CViewContainer/19:FieldsetContainer/3:ADSRExpandButton",
                               // The preset browser; its Delete button is dimmed while no preset is selected.
                               "1:PresetBrowserView/4:OutlineBrowserButton#1",
                               "1:PresetBrowserView/5:OutlineBrowserButton#3",
                               "1:PresetBrowserView/7:OutlineBrowserButton#5",
                               "1:PresetBrowserView/8:CViewContainer/2:OutlineBrowserButton#10",
                               "1:PresetBrowserView/8:CViewContainer/3:OutlineBrowserButton#11",
                               "1:PresetBrowserView/9:CViewContainer/2:OutlineBrowserButton#20",
                               "1:PresetBrowserView/9:CViewContainer/3:OutlineBrowserButton#21",
                               "1:PresetBrowserView/10:CViewContainer/2:OutlineBrowserButton#30",
                               "1:PresetBrowserView/10:CViewContainer/3:OutlineBrowserButton#31",
                               "2:SavePresetDialogView/0:CViewContainer/4:OutlineBrowserButton#100",
                               "2:SavePresetDialogView/0:CViewContainer/5:OutlineBrowserButton#101",
                               "3:ADSRExpandedOverlayView/1:OutlineActionButton"}) {
        all.push_back({.path = button, .showsOnly = "the fixed face of a button"});
    }
    all.push_back({.path = "0:CViewContainer/21:VersionLabel", .showsOnly = "the version"});
    all.push_back({.path = "0:CViewContainer/22:UpdateBannerView",
                   .showsOnly = "the notice of a newer version, for which no test sends a request"});
    return all;
}

} // namespace InnexusTest::EditorWindowsHooksDetail

[[nodiscard]] inline Krate::TestSupport::EditorWindowsHooks editorWindowsHooks() {
    namespace Detail = InnexusTest::EditorWindowsHooksDetail;
    using Steinberg::Vst::EditController;
    using VSTGUI::CFrame;

    Krate::TestSupport::EditorWindowsHooks hooks;
    hooks.pluginName = Innexus::makeInnexusUpdateConfig().pluginName;
    hooks.templateName = "Editor";
    hooks.uidescPath = std::string(INNEXUS_RESOURCES_DIR) + "/editor.uidesc";
    hooks.make = [](const Krate::TestSupport::TempPresetDirs& presets) {
        auto controller = Steinberg::owned(new Innexus::Controller());
        REQUIRE(controller->initialize(nullptr) == Steinberg::kResultOk);
        controller->replacePresetManagerForTest(presets.user(), presets.factory());
        return Steinberg::IPtr<EditController>(controller);
    };
    hooks.componentStates = {Detail::firstState(), Detail::secondState()};
    // The sounding frame first: the short case delivers only that one, and it moves every display.
    hooks.deliveries = {
        {.name = "display frame",
         .send = [](EditController& controller) { Detail::deliver(controller, Detail::soundingFrame()); }},
        {.name = "polyphonic display frame",
         .send = [](EditController& controller) { Detail::deliver(controller, Detail::polyphonicFrame()); }},
        {.name = "detected envelope", .send = Detail::sendDetectedEnvelope},
        {.name = "recalled envelope", .send = Detail::sendRecalledEnvelope},
        {.name = "sample file", .send = Detail::sendLoadedFile}};
    hooks.tick = [](EditController& controller) { Detail::asInnexus(controller).testTickDisplayTimer(); };
    hooks.describe = Detail::describe;
    hooks.showsProcessorData = Detail::showsProcessorData;
    // What a window shows over the template: no parameter moves it. Each gives the same picture when it comes twice.
    hooks.pages = {
        {.name = "envelope overlay", .perform = [](EditController&, CFrame& window) { Detail::pressExpand(window); }},
        {.name = "preset browser",
         .perform = [](EditController&, CFrame& window) { Detail::usePresetBrowser(window); }},
        {.name = "save dialog", .perform = [](EditController&, CFrame& window) { Detail::useSaveDialog(window); }},
        {.name = "file drag", .perform = [](EditController&, CFrame& window) { Detail::dragFileOver(window); }}};
    hooks.actions = {{.name = "expand envelope",
                      .perform = [](EditController&, CFrame& window) { Detail::pressExpand(window); },
                      .effect = [](CFrame& window) { return Detail::envelopeOverlayText(window); }}};
    hooks.popups = {
        {.name = "preset browser",
         .open = [](EditController&, CFrame& window) { Detail::pressButton(window, "Presets"); },
         .isOpen =
             [](CFrame& window) {
                 const auto* const browser = Krate::Plugins::presetBrowserIn(&window);
                 return browser != nullptr && browser->isOpen();
             }},
        {.name = "save dialog",
         .open = [](EditController&, CFrame& window) { Detail::pressButton(window, "Save"); },
         .isOpen =
             [](CFrame& window) {
                 const auto* const dialog =
                     Krate::Plugins::overlayIn<Krate::Plugins::SavePresetDialogView>(&window);
                 return dialog != nullptr && dialog->isOpen();
             }},
        {.name = "envelope overlay",
         .open = [](EditController&, CFrame& window) { Detail::pressExpand(window); },
         .isOpen = [](CFrame& window) { return Detail::envelopeOverlayIsOpen(window); }}};
    hooks.namedViews = {
        "0:CViewContainer/0:CViewContainer/9:CViewContainer",               // file name and Load button
        "0:CViewContainer/0:CViewContainer/9:CViewContainer/1:CTextLabel",  // the file name
        "0:CViewContainer/0:CViewContainer/10:CViewContainer",              // Latency Mode
        "0:CViewContainer/14:FieldsetContainer/2:CViewContainer",           // the Impact knobs
        "0:CViewContainer/14:FieldsetContainer/3:CViewContainer",           // the Bow knobs
        "0:CViewContainer/15:FieldsetContainer/2:CViewContainer",           // the Modal knobs
        "0:CViewContainer/15:FieldsetContainer/3:CViewContainer"};          // the Waveguide knobs
    hooks.exclusions = Detail::exclusions();
    return hooks;
}
