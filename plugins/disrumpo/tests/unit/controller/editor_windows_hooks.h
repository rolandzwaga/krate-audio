#pragma once

// ==============================================================================
// Disrumpo - what the editor windows probe needs to know of this plugin (specs/krate-demo-phase27 FR-040)
// ==============================================================================
// Parameters rule every UIViewSwitchContainer, so the probe finds the pages by itself. The processor sends one kind of
// block, the SpectrumBlock, with the levels, the modulation offsets and the audio in it, and one output parameter, the
// modulated sweep frequency.
// ==============================================================================

#include "../../test_support/disrumpo_rig.h"

#include "controller/controller.h"
#include "controller/spectrum_block.h"
#include "controller/views/dynamic_node_selector.h"
#include "controller/views/level_meter_view.h"
#include "controller/views/mod_slider.h"
#include "controller/views/morph_pad.h"
#include "controller/views/node_editor_border.h"
#include "controller/views/spectrum_display.h"
#include "controller/views/sweep_indicator.h"
#include "dsp/distortion_types.h"
#include "plugin_ids.h"
#include "update/disrumpo_update_config.h"

#include "ui/category_tab_bar.h"  // plugins/shared/src, like the three below
#include "ui/preset_browser_view.h"
#include "ui/preset_overlays.h"
#include "ui/save_preset_dialog_view.h"

#include "pluginterfaces/base/smartpointer.h"
#include "pluginterfaces/vst/ivstdataexchange.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/controls/ctextedit.h"
#include "vstgui/lib/cview.h"
#include "vstgui/lib/cviewcontainer.h"
#include "vstgui/lib/events.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <vector>

// LAST on purpose: they pull <windows.h> in on Windows.
#include <editor_windows_probe.h>
#include <preset_browser_probe.h>
#include <scoped_settings_dir.h>

namespace DisrumpoTest::EditorWindowsHooksDetail {

using Krate::TestSupport::EditorWindowsProbeDetail::DescriptionText;

[[nodiscard]] inline ::Disrumpo::Controller& asDisrumpo(Steinberg::Vst::EditController& controller) {
    return dynamic_cast<::Disrumpo::Controller&>(controller);
}

/// The views of this type with this tag, in document order.
template <typename View>
[[nodiscard]] std::vector<View*> viewsWithTag(const VSTGUI::CViewContainer& container, std::int32_t tag) {
    std::vector<View*> found;
    container.getChildViewsOfType<View>(found, true);
    std::erase_if(found, [tag](const View* view) { return view->getTag() != tag; });
    return found;
}

// ------------------------------------------------------------------------------
// Component states
// ------------------------------------------------------------------------------

/// Every parameter that the host can write. The controller that lists them reads no settings of the user.
[[nodiscard]] inline std::vector<Steinberg::Vst::ParamID> writableParameters() {
    const Krate::TestSupport::ScopedSettingsDirRedirect settings;
    auto controller = Steinberg::owned(new ::Disrumpo::Controller());
    REQUIRE(controller->initialize(nullptr) == Steinberg::kResultOk);
    std::vector<Steinberg::Vst::ParamID> ids;
    for (Steinberg::int32 i = 0; i < controller->getParameterCount(); ++i) {
        Steinberg::Vst::ParameterInfo info{};
        REQUIRE(controller->getParameterInfo(i, info) == Steinberg::kResultOk);
        if ((info.flags & Steinberg::Vst::ParameterInfo::kIsReadOnly) == 0)
            ids.push_back(info.id);
    }
    controller->terminate();
    return ids;
}

/// `base`, and a little more for each band and node: a view of the wrong band or node shows another value.
[[nodiscard]] inline double stateValue(Steinberg::Vst::ParamID id, double base) {
    if (::Disrumpo::isBandParamId(id))
        return base + (0.02 * ::Disrumpo::extractBandIndex(id));
    if (::Disrumpo::isNodeParamId(id))
        return base + (0.02 * (::Disrumpo::extractBandFromNodeParam(id) + (4 * ::Disrumpo::extractNode(id))));
    return base;
}

/// The state of a real processor with every parameter near `base` and then `last`. The processor is gone when this
/// returns: a controller finds a living one through the state, and would show its data too.
[[nodiscard]] inline std::vector<char> componentState(const std::vector<Steinberg::Vst::ParamID>& ids, double base,
                                                      const ::Disrumpo::TestSupport::PList& last) {
    constexpr std::size_t kAtOnce = 64;
    ::Disrumpo::TestSupport::Rig rig;
    for (std::size_t start = 0; start < ids.size(); start += kAtOnce) {
        ::Disrumpo::TestSupport::PList changes;
        for (std::size_t i = start; i < std::min(start + kAtOnce, ids.size()); ++i)
            changes.emplace_back(ids[i], stateValue(ids[i], base));
        rig.applyNow(changes);
    }
    rig.applyNow(last);
    const std::vector<std::uint8_t> bytes = ::Disrumpo::TestSupport::getStateBytes(*rig.p);
    const auto* data = reinterpret_cast<const char*>(bytes.data());
    return {data, data + bytes.size()};
}

/// Four bands, and two.
[[nodiscard]] inline std::array<std::vector<char>, 2> componentStates() {
    using ::Disrumpo::kBandCountId;
    using ::Disrumpo::makeCrossoverParamId;
    const std::vector<Steinberg::Vst::ParamID> ids = writableParameters();
    std::array<std::vector<char>, 2> states = {
        componentState(ids, 0.1,
                       {{kBandCountId, 1.0},
                        {makeCrossoverParamId(0), 0.2},
                        {makeCrossoverParamId(1), 0.45},
                        {makeCrossoverParamId(2), 0.7}}),
        componentState(ids, 0.6,
                       {{kBandCountId, 1.0 / 3.0},
                        {makeCrossoverParamId(0), 0.4},
                        {makeCrossoverParamId(1), 0.65},
                        {makeCrossoverParamId(2), 0.9}})};
    REQUIRE(states[0] != states[1]);
    return states;
}

// ------------------------------------------------------------------------------
// Processor data
// ------------------------------------------------------------------------------

struct BlockContents {
    float peak = 0.0F;        ///< of each left channel and of band 1; the others are lower
    float meanSquare = 0.0F;  ///< of each left channel
    std::uint32_t clipFlags = 0;
    float modulation = 0.0F;  ///< of the last destination; the others are lower
};

/// Gives the controller one block, as the host's data exchange does. Its meter window is as long as the meters look
/// back, so they show its level and nothing of the blocks before.
inline void deliverBlock(Steinberg::Vst::EditController& controller, const BlockContents& contents) {
    auto block = std::make_unique<::Disrumpo::SpectrumBlock>();  // 16 KB
    block->numSamples = 512;
    block->sampleRate = 48000.0F;
    for (std::uint32_t i = 0; i < block->numSamples; ++i) {
        block->inputSamples[i] = (i / 16) % 2 == 0 ? contents.peak : -contents.peak;
        block->outputSamples[i] = 0.5F * block->inputSamples[i];
    }
    for (std::uint32_t i = 0; i < ::Disrumpo::kSpectrumBlockModOffsets; ++i) {
        block->modOffsets[i] = contents.modulation * static_cast<float>(i + 1) /
                               static_cast<float>(::Disrumpo::kSpectrumBlockModOffsets);
    }
    ::Disrumpo::MeterWindow& meters = block->meters;
    for (int channel = 0; channel < 2; ++channel) {
        const float part = channel == 0 ? 1.0F : 0.5F;
        meters.inPeak[channel] = part * contents.peak;
        meters.inMeanSq[channel] = part * contents.meanSquare;
        meters.outPeak[channel] = part * contents.peak;
        meters.outMeanSq[channel] = part * contents.meanSquare;
    }
    for (int band = 0; band < ::Disrumpo::kMeterBands; ++band)
        meters.bandPeak[band] = contents.peak / static_cast<float>(band + 1);
    meters.clipFlags = contents.clipFlags;
    meters.numSamples = 14400;  // 300 ms

    Steinberg::Vst::DataExchangeBlock exchanged{
        .data = block.get(),
        .size = static_cast<Steinberg::uint32>(sizeof(::Disrumpo::SpectrumBlock)),
        .blockID = 0};
    asDisrumpo(controller).onDataExchangeBlocksReceived(0, 1, &exchanged, static_cast<Steinberg::TBool>(false));
}

/// Every meter clips.
inline void deliverMeters(Steinberg::Vst::EditController& controller) {
    deliverBlock(controller, {.peak = 1.2F,
                              .meanSquare = 0.5F,
                              .clipFlags = ::Disrumpo::kMeterClipInL | ::Disrumpo::kMeterClipOutL |
                                           (::Disrumpo::kMeterClipBand0 * 0xFU),
                              .modulation = 0.2F});
}

inline void deliverSpectrum(Steinberg::Vst::EditController& controller) {
    deliverBlock(controller, {.peak = 0.4F, .meanSquare = 0.05F, .clipFlags = 0, .modulation = 0.6F});
}

/// The processor's next sweep frequency. It follows from the one before, so instances that got the same events agree.
inline void deliverSweep(Steinberg::Vst::EditController& controller) {
    constexpr auto kId = ::Disrumpo::kSweepModulatedFrequencyOutputId;
    controller.setParamNormalized(kId, controller.getParamNormalized(kId) < 0.5 ? 0.8 : 0.3);
}

// ------------------------------------------------------------------------------
// Custom views, as text
// ------------------------------------------------------------------------------

[[nodiscard]] inline std::string describeMorphPad(const ::Disrumpo::MorphPad& pad) {
    constexpr int kNodes = 4;
    const auto position = [&pad](int node) {
        float x = 0.0F;
        float y = 0.0F;
        pad.getNodePosition(node, x, y);
        return VSTGUI::CPoint(x, y);
    };
    return DescriptionText("MorphPad")
        .add("nodes", pad.getActiveNodeCount())
        .add("mode", pad.getMorphMode())
        .add("x", pad.getMorphX())
        .add("y", pad.getMorphY())
        .add("selected", pad.getSelectedNode())
        .addEach("at", kNodes, position)
        .addEach("on-line", kNodes, [&pad](int node) { return pad.getNodeLinePos(node); })
        .addEach("type", kNodes, [&pad](int node) { return pad.getNodeType(node); })
        .addEach("weight", kNodes, [&pad](int node) { return pad.getNodeWeight(node); })
        .take();
}

[[nodiscard]] inline std::string describeSpectrum(const ::Disrumpo::SpectrumDisplay& spectrum) {
    const int bands = spectrum.getNumBands();
    return DescriptionText("SpectrumDisplay")
        .add("bands", bands)
        .addEach("crossover", bands - 1, [&spectrum](int i) { return spectrum.getCrossoverFrequency(i); })
        .add("mode", spectrum.viewModeForTest())
        .add("analysis", spectrum.isAnalysisActive())
        .add("has-samples", spectrum.outputFIFOForTest() != nullptr)
        .add("sweep", spectrum.sweepEnabledForTest())
        .addEach("intensity", static_cast<int>(spectrum.sweepIntensitiesForTest().size()),
                 [&spectrum](int band) { return spectrum.sweepIntensitiesForTest()[static_cast<std::size_t>(band)]; })
        .take();
}

/// Without the peak: it falls by the wall clock, so two windows that were ticked one after the other may differ in it.
/// The number of windows that arrived shows a meter that got nothing, also a band meter, which has no RMS value.
[[nodiscard]] inline std::string describeMeter(const ::Disrumpo::LevelMeterView& meter) {
    return DescriptionText("LevelMeterView")
        .add("source", meter.source())
        .addEach("rms", 2, [&meter](int channel) { return meter.channel(channel).rmsDb(); })
        .add("clip", meter.clipLatched())
        .add("received", static_cast<int>(meter.windowsReceivedForTest()))
        .take();
}

[[nodiscard]] inline std::optional<std::string> describe(VSTGUI::CView& view) {
    if (const auto* meter = dynamic_cast<const ::Disrumpo::LevelMeterView*>(&view))
        return describeMeter(*meter);
    if (const auto* slider = dynamic_cast<const ::Disrumpo::ModSlider*>(&view)) {
        return DescriptionText("ModSlider")
            .add("destination", slider->getModDestId())
            .add("modulation", slider->getModulationOffset())
            .take();
    }
    if (const auto* pad = dynamic_cast<const ::Disrumpo::MorphPad*>(&view))
        return describeMorphPad(*pad);
    if (const auto* nodes = dynamic_cast<const ::Disrumpo::DynamicNodeSelector*>(&view)) {
        // One segment has no place in the range of the value, which is 0 / 0 then.
        const std::size_t count = nodes->getSegments().size();
        return DescriptionText("DynamicNodeSelector")
            .add("nodes", static_cast<int>(count))
            .add("selected", count > 1 ? nodes->getSelectedSegment() : 0U)
            .take();
    }
    if (const auto* border = dynamic_cast<const ::Disrumpo::NodeEditorBorder*>(&view))
        return DescriptionText("NodeEditorBorder").add("node", border->selectedNodeForTest()).take();
    if (const auto* spectrum = dynamic_cast<const ::Disrumpo::SpectrumDisplay*>(&view))
        return describeSpectrum(*spectrum);
    if (const auto* sweep = dynamic_cast<const ::Disrumpo::SweepIndicator*>(&view)) {
        return DescriptionText("SweepIndicator")
            .add("enabled", sweep->isEnabled())
            .add("falloff", sweep->falloffModeForTest())
            .add("center", sweep->centerFrequencyForTest())
            .add("width", sweep->widthForTest())
            .add("intensity", sweep->intensityForTest())
            .take();
    }
    return std::nullopt;
}

/// The sweep indicator is not one of them: its frequency is a parameter, which a window that opens reads.
[[nodiscard]] inline bool showsProcessorData(VSTGUI::CView& view) {
    return dynamic_cast<const ::Disrumpo::LevelMeterView*>(&view) != nullptr ||
           dynamic_cast<const ::Disrumpo::ModSlider*>(&view) != nullptr ||
           dynamic_cast<const ::Disrumpo::SpectrumDisplay*>(&view) != nullptr;
}

// ------------------------------------------------------------------------------
// The pages of the distortion types
// ------------------------------------------------------------------------------

/// Shows this type on the Shape page and in the expanded strip of every band, with other shape values than it has when
/// the probe shows its page. Without it most controls of a type are seen with one value only: when the probe moves every
/// parameter on such a page, the selected node and its type move too, and they bring the page of another type.
inline void showTypeWithOtherShapes(Steinberg::Vst::EditController& controller, int type) {
    using ::Disrumpo::BandParamType;
    using ::Disrumpo::makeBandParamId;
    constexpr double kLow = 0.05;
    constexpr double kHigh = 0.95;
    constexpr std::size_t kFirstShape = 4;  // after Drive, Mix, Tone and Bias
    const double value = static_cast<double>(type) / (::Disrumpo::kDistortionTypeCount - 1);
    for (std::uint8_t band = 0; band < 4; ++band) {
        controller.setParamNormalized(makeBandParamId(band, BandParamType::kBandTabView), 1.0);
        controller.setParamNormalized(makeBandParamId(band, BandParamType::kBandDisplayedType), value);
    }
    // A type that is chosen brings its own shape values, so the others come after it.
    Krate::TestSupport::EditorWindowsProbeDetail::flushUpdates();
    for (std::uint8_t band = 0; band < 4; ++band) {
        for (std::size_t i = kFirstShape; i < std::size(::Disrumpo::kProxyIndexToBandParam); ++i) {
            const Steinberg::Vst::ParamID id = makeBandParamId(band, ::Disrumpo::kProxyIndexToBandParam[i]);
            const double now = controller.getParamNormalized(id);
            // The probe calls this once for each open window: the first call has moved them all.
            if (std::abs(now - kLow) > 1e-6 && std::abs(now - kHigh) > 1e-6)
                controller.setParamNormalized(id, now < 0.5 ? kHigh : kLow);
        }
    }
}

// ------------------------------------------------------------------------------
// The preset browser and the save dialog
// ------------------------------------------------------------------------------

/// A click on the button of the header that shows `title`: "Presets" or "Save".
inline void pressHeaderButton(VSTGUI::CFrame& window, const std::string& title) {
    std::vector<VSTGUI::CView*> buttons;
    Krate::TestSupport::PresetBrowserProbeDetail::collectButtons(window, title, buttons);
    INFO("the header button \"" << title << "\"");
    REQUIRE(buttons.size() == 1);
    Krate::TestSupport::PresetBrowserProbeDetail::press(*buttons.front());
}

[[nodiscard]] inline bool browserIsOpen(const VSTGUI::CFrame& window) {
    const auto* const browser = Krate::Plugins::presetBrowserIn(&window);
    return browser != nullptr && browser->isOpen();
}

[[nodiscard]] inline bool saveDialogIsOpen(const VSTGUI::CFrame& window) {
    const auto* const dialog = Krate::Plugins::overlayIn<Krate::Plugins::SavePresetDialogView>(&window);
    return dialog != nullptr && dialog->isOpen();
}

[[nodiscard]] inline std::string overlayText(const VSTGUI::CFrame& window) {
    return DescriptionText("overlays")
        .add("browser", browserIsOpen(window))
        .add("save-dialog", saveDialogIsOpen(window))
        .take();
}

inline void closeOverlays(VSTGUI::CFrame& window) {
    for (VSTGUI::CView* overlay : Krate::TestSupport::PresetBrowserProbeDetail::openOverlays(window))
        Krate::TestSupport::PresetBrowserProbeDetail::closeOverlay(overlay);
}

inline void typeInto(const VSTGUI::CViewContainer& overlay, std::int32_t tag, const char* text) {
    const auto fields = viewsWithTag<VSTGUI::CTextEdit>(overlay, tag);
    INFO("the text field with tag " << tag);
    REQUIRE(fields.size() == 1);
    fields.front()->setText(text);
}

/// Moves what the browser shows of its own: open, the category, Delete (which has no preset now) and both fields.
inline void useBrowser(VSTGUI::CFrame& window) {
    closeOverlays(window);
    pressHeaderButton(window, "Presets");
    auto* const browser = Krate::Plugins::presetBrowserIn(&window);
    REQUIRE(browser != nullptr);
    std::vector<Krate::Plugins::CategoryTabBar*> tabs;
    browser->getChildViewsOfType<Krate::Plugins::CategoryTabBar>(tabs, true);
    REQUIRE(tabs.size() == 1);
    tabs.front()->setSelectedTab(2);
    typeInto(*browser, Krate::Plugins::kSearchFieldTag, "Probe");
    browser->onSaveClicked();  // puts the default name in the field, so the name comes after it
    typeInto(*browser, Krate::Plugins::kSaveDialogNameFieldTag, "Probe");
}

/// The dialog of the Save button, with a name in it.
inline void useSaveDialog(VSTGUI::CFrame& window) {
    closeOverlays(window);
    pressHeaderButton(window, "Save");
    const auto* const dialog = Krate::Plugins::overlayIn<Krate::Plugins::SavePresetDialogView>(&window);
    REQUIRE(dialog != nullptr);
    typeInto(*dialog, Krate::Plugins::kSavePresetDialogNameFieldTag, "Probe");
}

// ------------------------------------------------------------------------------
// The keys
// ------------------------------------------------------------------------------

inline void pressKey(VSTGUI::CFrame& window, VSTGUI::VirtualKey key) {
    VSTGUI::KeyboardEvent event;
    event.virt = key;
    window.dispatchEvent(event);
}

/// The first Tab of a window gives band 1 the focus; Space then toggles its bypass.
inline void toggleBandByKeys(VSTGUI::CFrame& window) {
    pressKey(window, VSTGUI::VirtualKey::Tab);
    pressKey(window, VSTGUI::VirtualKey::Space);
}

[[nodiscard]] inline std::string bypassText(const VSTGUI::CFrame& window) {
    const auto tag = static_cast<std::int32_t>(
        ::Disrumpo::makeBandParamId(0, ::Disrumpo::BandParamType::kBandBypass));
    const auto controls = viewsWithTag<VSTGUI::CControl>(window, tag);
    return DescriptionText("bypass")
        .addEach("controls", static_cast<int>(controls.size()),
                 [&controls](int i) { return controls[static_cast<std::size_t>(i)]->getValueNormalized(); })
        .take();
}

// ------------------------------------------------------------------------------
// Exclusions
// ------------------------------------------------------------------------------

/// The index is the place among the children: of the "editor" template in editor.uidesc, and of the two overlays.
[[nodiscard]] inline std::vector<Krate::TestSupport::EditorWindowsExclusion> exclusions() {
    const std::string header = "0:CViewContainer/0:CViewContainer/";
    const std::string bandArea = "0:CViewContainer/4:CViewContainer/";
    const std::string browser = "1:PresetBrowserView/";
    const std::string dialog = "2:SavePresetDialogView/0:CViewContainer/";
    const std::string face = "the fixed face of a button";
    const std::string mark = "nothing: it has no size, and the controller finds its container by it";

    std::vector<Krate::TestSupport::EditorWindowsExclusion> all = {
        {.path = header + "3:OutlineActionButton", .showsOnly = face},  // Presets
        {.path = header + "4:OutlineActionButton", .showsOnly = face},  // Save
        {.path = header + "5:CheckForUpdatesButton", .showsOnly = face},
        {.path = header + "6:VersionLabel", .showsOnly = "the version"},
        {.path = "0:CViewContainer/6:CViewContainer/0:CParamDisplay#9300", .showsOnly = mark},
        {.path = "0:CViewContainer/7:UpdateBannerView",
         .showsOnly = "the notice of a newer version, for which no test sends a request"},
        {.path = browser + "4:OutlineBrowserButton#1", .showsOnly = face},                    // Save
        {.path = browser + "5:OutlineBrowserButton#3", .showsOnly = face},                    // Import
        {.path = browser + "7:OutlineBrowserButton#5", .showsOnly = face},                    // Close
        {.path = browser + "8:CViewContainer/2:OutlineBrowserButton#10", .showsOnly = face},  // to save
        {.path = browser + "8:CViewContainer/3:OutlineBrowserButton#11", .showsOnly = face},
        {.path = browser + "9:CViewContainer/2:OutlineBrowserButton#20", .showsOnly = face},  // to delete
        {.path = browser + "9:CViewContainer/3:OutlineBrowserButton#21", .showsOnly = face},
        {.path = browser + "10:CViewContainer/2:OutlineBrowserButton#30", .showsOnly = face},  // to overwrite
        {.path = browser + "10:CViewContainer/3:OutlineBrowserButton#31", .showsOnly = face},
        {.path = dialog + "2:OutlineBrowserButton#100", .showsOnly = face},  // Save
        {.path = dialog + "3:OutlineBrowserButton#101", .showsOnly = face}};  // Cancel
    for (int band = 0; band < 4; ++band) {
        // The panels of the bands come first, then their expanded strips.
        all.push_back({.path = bandArea + std::to_string(band) + ":CViewContainer/0:CParamDisplay#" +
                               std::to_string(9000 + band),
                       .showsOnly = mark});
        all.push_back({.path = bandArea + std::to_string(4 + band) + ":CViewContainer/0:CParamDisplay#" +
                               std::to_string(9100 + band),
                       .showsOnly = mark});
    }
    return all;
}

} // namespace DisrumpoTest::EditorWindowsHooksDetail

[[nodiscard]] inline Krate::TestSupport::EditorWindowsHooks editorWindowsHooks() {
    namespace Detail = DisrumpoTest::EditorWindowsHooksDetail;
    using Steinberg::Vst::EditController;

    Krate::TestSupport::EditorWindowsHooks hooks;
    hooks.pluginName = ::Disrumpo::makeDisrumpoUpdateConfig().pluginName;
    hooks.uidescPath = std::string(DISRUMPO_RESOURCES_DIR) + "/editor.uidesc";
    hooks.make = [](const Krate::TestSupport::TempPresetDirs& presets) {
        auto controller = Steinberg::owned(new ::Disrumpo::Controller());
        REQUIRE(controller->initialize(nullptr) == Steinberg::kResultOk);
        controller->presetManagerForTest(presets.user(), presets.factory());
        return Steinberg::IPtr<EditController>(controller);
    };
    hooks.componentStates = Detail::componentStates();
    hooks.deliveries = {{.name = "meters", .send = Detail::deliverMeters},
                        {.name = "spectrum", .send = Detail::deliverSpectrum},
                        {.name = "sweep", .send = Detail::deliverSweep}};
    hooks.tick = [](EditController& controller) { Detail::asDisrumpo(controller).tickEditorTimerForTest(); };
    hooks.describe = Detail::describe;
    hooks.showsProcessorData = Detail::showsProcessorData;

    // No other event moves the views of the two overlays.
    hooks.pages = {{.name = "preset browser",
                    .perform = [](EditController&, VSTGUI::CFrame& window) { Detail::useBrowser(window); }},
                   {.name = "save dialog",
                    .perform = [](EditController&, VSTGUI::CFrame& window) { Detail::useSaveDialog(window); }}};

    for (int type = 0; type < ::Disrumpo::kDistortionTypeCount; ++type) {
        hooks.pages.push_back({.name = "type " + std::to_string(type) + " with other shapes",
                               .perform = [type](EditController& controller, VSTGUI::CFrame& /*window*/) {
                                   Detail::showTypeWithOtherShapes(controller, type);
                               }});
    }

    const auto pressPresets = [](EditController&, VSTGUI::CFrame& window) {
        Detail::pressHeaderButton(window, "Presets");
    };
    const auto pressSave = [](EditController&, VSTGUI::CFrame& window) { Detail::pressHeaderButton(window, "Save"); };
    hooks.actions = {{.name = "preset browser", .perform = pressPresets, .effect = Detail::overlayText},
                     {.name = "save dialog", .perform = pressSave, .effect = Detail::overlayText},
                     // The focus belongs to the window, the bypass is a parameter.
                     {.name = "keys",
                      .perform = [](EditController&, VSTGUI::CFrame& window) { Detail::toggleBandByKeys(window); },
                      .effect = Detail::bypassText,
                      .changesOtherWindow = true,
                      .hostEdits = 1}};
    hooks.popups = {{.name = "preset browser", .open = pressPresets, .isOpen = Detail::browserIsOpen},
                    {.name = "save dialog", .open = pressSave, .isOpen = Detail::saveDialogIsOpen}};
    hooks.exclusions = Detail::exclusions();
    return hooks;
}
