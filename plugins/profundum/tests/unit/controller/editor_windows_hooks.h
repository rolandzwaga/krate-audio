#pragma once

// ==============================================================================
// Profundum - what the editor windows probe needs to know of this plugin (specs/krate-demo-phase27 FR-040)
// ==============================================================================
// The editor has no UIViewSwitchContainer: MAIN / ADVANCED and the three tabs of ADVANCED are session state, picked on
// two strips. Three controllers get the same events, so a delivery that alternates looks at the controller it is given,
// never at a counter of its own.
// ==============================================================================

#include "profundum_test_fixture.h"
#include "ui_tree_helpers.h"

#include "controller/controller.h"
#include "parameters/component_state.h"
#include "parameters/morph_params.h"
#include "plugin_ids.h"
#include "processor/spectrum_frame.h"
#include "ui/category_tab_bar.h"  // plugins/shared/src/ui
#include "ui/harmonic_bar_view.h"
#include "ui/morph_indicator_slider.h"
#include "ui/offset_ring_knob.h"
#include "ui/panel_sub_controller.h"
#include "ui/preset_browser_view.h"  // plugins/shared/src/ui
#include "ui/preset_overlays.h"      // plugins/shared/src/ui
#include "ui/spread_curve_view.h"
#include "update/profundum_update_config.h"

#include <krate/dsp/systems/bass_morph_engine.h>
#include <krate/dsp/systems/morph_state.h>

#include "pluginterfaces/base/smartpointer.h"
#include "pluginterfaces/vst/ivstdataexchange.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include "vstgui/lib/cbuttonstate.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/controls/csegmentbutton.h"
#include "vstgui/lib/controls/ctextedit.h"
#include "vstgui/lib/cview.h"
#include "vstgui/lib/cviewcontainer.h"

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

// LAST on purpose: it pulls <windows.h> in on Windows.
#include <editor_windows_probe.h>

namespace ProfundumPluginTest::EditorWindowsHooksDetail {

using Krate::TestSupport::EditorWindowsProbeDetail::DescriptionText;
using Endpoint = Krate::DSP::BassMorphEngine::Endpoint;

[[nodiscard]] inline ::Profundum::Controller& asProfundum(Steinberg::Vst::EditController& controller) {
    return dynamic_cast<::Profundum::Controller&>(controller);
}

// ------------------------------------------------------------------------------
// The controls of a window
// ------------------------------------------------------------------------------

/// The one view of this type with this session tag; the preset browser is not searched.
template <class T>
[[nodiscard]] T& sessionControl(VSTGUI::CFrame& window, std::int32_t tag) {
    std::vector<T*> found = collectViewsOfType<T>(&window);
    std::erase_if(found, [tag](const T* control) { return control->getTag() != tag; });
    INFO("the control with session tag " << tag);
    REQUIRE(found.size() == 1);
    return *found.front();
}

/// setSelectedSegment() is what a click on the segment calls: it edits, and marks the segment.
inline void pick(VSTGUI::CFrame& window, std::int32_t stripTag, std::uint32_t segment) {
    sessionControl<VSTGUI::CSegmentButton>(window, stripTag).setSelectedSegment(segment);
}

inline constexpr std::uint32_t kMainSegment = 0;
inline constexpr std::uint32_t kAdvancedSegment = 1;
inline constexpr std::uint32_t kModulationSegment = 1;

inline void showMain(VSTGUI::CFrame& window) {
    Krate::Plugins::closePresetBrowserIn(&window);
    pick(window, ::Profundum::UI::kPageStripTag, kMainSegment);
}

inline void showAdvanced(VSTGUI::CFrame& window, std::uint32_t tab) {
    Krate::Plugins::closePresetBrowserIn(&window);
    pick(window, ::Profundum::UI::kPageStripTag, kAdvancedSegment);
    pick(window, ::Profundum::UI::kTabStripTag, tab);
}

// ------------------------------------------------------------------------------
// The preset browser
// ------------------------------------------------------------------------------

inline void pressPresets(VSTGUI::CFrame& window) {
    auto& button = sessionControl<VSTGUI::CControl>(window, ::Profundum::UI::kPresetBrowserTag);
    VSTGUI::CPoint where = button.getViewSize().getCenter();
    static_cast<void>(button.onMouseDown(where, VSTGUI::CButtonState(VSTGUI::kLButton)));
}

[[nodiscard]] inline bool presetBrowserIsOpen(const VSTGUI::CFrame& window) {
    const auto* browser = Krate::Plugins::presetBrowserIn(&window);
    return browser != nullptr && browser->isOpen();
}

inline void type(const Krate::Plugins::PresetBrowserView& browser, std::int32_t fieldTag, const char* text) {
    std::vector<VSTGUI::CTextEdit*> fields;
    browser.getChildViewsOfType<VSTGUI::CTextEdit>(fields, true);
    std::erase_if(fields, [fieldTag](const VSTGUI::CTextEdit* field) { return field->getTag() != fieldTag; });
    INFO("the browser's text field with tag " << fieldTag);
    REQUIRE(fields.size() == 1);
    fields.front()->setText(text);
    fields.front()->valueChanged();
}

/// Moves what the browser shows of its own state: open, the category, the search text, Delete and the name to save.
inline void useBrowser(VSTGUI::CFrame& window) {
    pressPresets(window);
    auto* browser = Krate::Plugins::presetBrowserIn(&window);
    REQUIRE(browser != nullptr);
    REQUIRE(browser->isOpen());

    std::vector<Krate::Plugins::CategoryTabBar*> tabBars;
    browser->getChildViewsOfType<Krate::Plugins::CategoryTabBar>(tabBars, true);
    REQUIRE(tabBars.size() == 1);
    tabBars.front()->setSelectedTab(2);

    type(*browser, Krate::Plugins::kSearchFieldTag, "wave");
    browser->onSaveClicked();  // puts the default name in the field, so the name comes after it
    type(*browser, Krate::Plugins::kSaveDialogNameFieldTag, "Probe");
}

// ------------------------------------------------------------------------------
// What an action changes, as text
// ------------------------------------------------------------------------------

/// Which segments the strip draws as selected: it once drew another one than its value says.
inline void addDrawnSegments(DescriptionText& text, const VSTGUI::CSegmentButton& strip) {
    const auto& segments = strip.getSegments();
    text.addEach("drawn", static_cast<int>(segments.size()),
                 [&segments](int i) { return static_cast<bool>(segments[static_cast<std::size_t>(i)].selected); });
}

/// Of the "editor" template in editor.uidesc: the places of its two pages, and of the tabs among those of ADVANCED.
inline constexpr std::uint32_t kMainPageIndex = 1;
inline constexpr std::uint32_t kAdvancedPageIndex = 2;
inline constexpr std::uint32_t kFirstTabIndex = 1;
inline constexpr std::uint32_t kNumTabs = 3;

[[nodiscard]] inline VSTGUI::CViewContainer& containerAt(const VSTGUI::CViewContainer& parent, std::uint32_t index) {
    INFO("child " << index);
    VSTGUI::CView* child = parent.getView(index);
    REQUIRE(child != nullptr);
    VSTGUI::CViewContainer* container = child->asViewContainer();
    REQUIRE(container != nullptr);
    return *container;
}

[[nodiscard]] inline std::string pageText(VSTGUI::CFrame& window) {
    const VSTGUI::CViewContainer& root = containerAt(window, 0);
    DescriptionText text("page");
    text.add("main", containerAt(root, kMainPageIndex).isVisible())
        .add("advanced", containerAt(root, kAdvancedPageIndex).isVisible());
    addDrawnSegments(text, sessionControl<VSTGUI::CSegmentButton>(window, ::Profundum::UI::kPageStripTag));
    return text.take();
}

[[nodiscard]] inline std::string tabText(VSTGUI::CFrame& window) {
    const VSTGUI::CViewContainer& advanced = containerAt(containerAt(window, 0), kAdvancedPageIndex);
    DescriptionText text("tab");
    text.addEach("visible", static_cast<int>(kNumTabs), [&advanced](int i) {
        return containerAt(advanced, kFirstTabIndex + static_cast<std::uint32_t>(i)).isVisible();
    });
    addDrawnSegments(text, sessionControl<VSTGUI::CSegmentButton>(window, ::Profundum::UI::kTabStripTag));
    return text.take();
}

// ------------------------------------------------------------------------------
// Custom views, as text
// ------------------------------------------------------------------------------

/// Ticks first: its own timer does not run here. No time passes in that tick, so the heights are those of the frame
/// that the controller holds, however often the view is described. That is why every frame delivered below sounds: a
/// silent one would let the bars fall with time.
[[nodiscard]] inline std::string describeBars(::Profundum::UI::HarmonicBarView& bars) {
    bars.onTickForTest(0.0f);
    const auto& heights = bars.barHeightsForTest();
    return DescriptionText("HarmonicBarView")
        .add("variant", bars.variant())
        .add("anchor", bars.anchorHeightForTest())
        .addEach("heights", static_cast<int>(heights.size()),
                 [&heights](int i) { return heights[static_cast<std::size_t>(i)]; })
        .take();
}

[[nodiscard]] inline std::string describeSpread(const ::Profundum::UI::SpreadCurveView& curve) {
    const auto& values = curve.sampledValuesForTest();
    const auto knees = curve.kneeMarksForTest();
    return DescriptionText("SpreadCurveView")
        .addEach("values", static_cast<int>(values.size()),
                 [&values](int i) { return values[static_cast<std::size_t>(i)]; })
        .addEach("knees", static_cast<int>(knees.size()),
                 [&knees](int i) { return knees[static_cast<std::size_t>(i)]; })
        .add("wide-label", curve.wideLabelVisibleForTest())
        .take();
}

[[nodiscard]] inline std::string describeRing(const ::Profundum::OffsetRingKnob& knob) {
    DescriptionText text = Krate::TestSupport::EditorWindowsProbeDetail::describeKnob("OffsetRingKnob", knob);
    text.add("offset", knob.getOffset());
    if (const auto span = knob.ringSpan())
        text.add("ring-low", span->low).add("ring-high", span->high);
    return text.take();
}

[[nodiscard]] inline bool isSessionStrip(std::int32_t tag) {
    return tag == ::Profundum::UI::kPageStripTag || tag == ::Profundum::UI::kTabStripTag ||
           tag == ::Profundum::UI::kCompareMainTag || tag == ::Profundum::UI::kCompareAdvancedTag;
}

[[nodiscard]] inline std::optional<std::string> describe(VSTGUI::CView& view) {
    if (auto* bars = dynamic_cast<::Profundum::UI::HarmonicBarView*>(&view))
        return describeBars(*bars);
    if (const auto* curve = dynamic_cast<const ::Profundum::UI::SpreadCurveView*>(&view))
        return describeSpread(*curve);
    if (const auto* knob = dynamic_cast<const ::Profundum::OffsetRingKnob*>(&view))
        return describeRing(*knob);
    if (const auto* slider = dynamic_cast<const ::Profundum::MorphIndicatorSlider*>(&view)) {
        return DescriptionText("MorphIndicatorSlider")
            .add("marker", slider->hasIndicator())
            .add("marker-at", slider->indicatorPosition())
            .take();
    }
    if (const auto* strip = dynamic_cast<const VSTGUI::CSegmentButton*>(&view);
        strip != nullptr && isSessionStrip(strip->getTag())) {
        DescriptionText text("CSegmentButton");
        addDrawnSegments(text, *strip);
        return text.take();
    }
    return std::nullopt;
}

// ------------------------------------------------------------------------------
// Component states
// ------------------------------------------------------------------------------

[[nodiscard]] inline std::vector<char> bytesOf(const ::Profundum::ComponentState& state) {
    Steinberg::MemoryStream stream;
    REQUIRE(::Profundum::writeComponentState(state, &stream) == Steinberg::kResultTrue);
    return {stream.getData(), stream.getData() + stream.getSize()};
}

[[nodiscard]] inline std::vector<char> firstState() {
    ::Profundum::ComponentState state;
    state.global = {.outputGain = 0.5f, .voiceMode = 1, .polyphony = 3, .outputCeilingDb = -3.0f};
    state.macro = {.values = {0.2f, 0.3f, 0.7f, 0.8f}};
    state.note = {.monoPriority = 1,
                  .legato = 1,
                  .portamentoMs = 120.0f,
                  .portamentoMode = 1,
                  .glideMode = 1,
                  .memoryMode = 1,
                  .retrigger = 1,
                  .bendRangeSt = 5.0f};
    state.morph = {.position = 0.25f, .rampMs = 100.0f, .anchorMorphMode = 2, .editTarget = 0};  // Yield, A
    state.morphMod = {.source = 1,
                      .amount = 0.5f,
                      .attackMs = 50.0f,
                      .decayMs = 800.0f,
                      .sustain = 0.4f,
                      .cycleShape = 1,
                      .cycleRateHz = 0.5f,
                      .cycleSync = 1,
                      .cycleSyncRate = 5};
    state.endpoints = {randomValidMorphState(2701), randomValidMorphState(2702)};
    state.names = {::Profundum::sanitizeEndpointName("Granite"), ::Profundum::sanitizeEndpointName("Smoke")};
    return bytesOf(state);
}

/// Another value than the first state everywhere. Hold with Edit Target B is what shows the "Held at A" label.
[[nodiscard]] inline std::vector<char> secondState() {
    ::Profundum::ComponentState state;
    state.global = {.outputGain = 0.8f, .voiceMode = 0, .polyphony = 6, .outputCeilingDb = -6.0f};
    state.macro = {.values = {0.9f, 0.8f, 0.1f, 0.4f}};
    state.note = {.monoPriority = 2,
                  .legato = 0,
                  .portamentoMs = 900.0f,
                  .portamentoMode = 0,
                  .glideMode = 2,
                  .memoryMode = 3,
                  .retrigger = 0,
                  .bendRangeSt = 12.0f};
    state.morph = {.position = 0.75f, .rampMs = 700.0f, .anchorMorphMode = 0, .editTarget = 1};  // Hold, B
    state.morphMod = {.source = 2,
                      .amount = -0.7f,
                      .attackMs = 400.0f,
                      .decayMs = 2000.0f,
                      .sustain = 0.9f,
                      .cycleShape = 3,
                      .cycleRateHz = 4.0f,
                      .cycleSync = 0,
                      .cycleSyncRate = 18};
    state.endpoints = {randomValidMorphState(2703), randomValidMorphState(2704)};
    state.names = {::Profundum::sanitizeEndpointName("Harbour"), ::Profundum::sanitizeEndpointName("Ember")};
    return bytesOf(state);
}

// ------------------------------------------------------------------------------
// Processor data
// ------------------------------------------------------------------------------

/// The queue opens, then one frame of a voice that sounds; four different spectra in turn.
inline void deliverSpectrum(Steinberg::Vst::EditController& editController) {
    ::Profundum::Controller& controller = asProfundum(editController);
    auto onBackgroundThread = static_cast<Steinberg::TBool>(false);
    controller.queueOpened(::Profundum::kProfundumFrameUserContextId,
                           static_cast<Steinberg::uint32>(sizeof(::Profundum::ProfundumSpectrumFrame)),
                           onBackgroundThread);

    ::Profundum::ProfundumSpectrumFrame frame;
    frame.sequence = static_cast<std::uint32_t>(controller.framesReceivedForTest() + 1u);  // never the last one's
    const std::uint32_t turn = frame.sequence % 4u;
    frame.sampleRate = 48000.0f;
    frame.f0Hz = 55.0f;
    frame.anchorPower = 0.1f * static_cast<float>(turn + 1u);
    frame.windowSamples = 4096;
    frame.numPartials = static_cast<std::uint8_t>(16u * (turn + 1u));
    for (std::size_t i = 0; i < frame.numPartials; ++i) {
        frame.partialPower[i] = 0.5f / static_cast<float>(i + 1 + turn);
    }
    frame.morphPosition = 0.2f * static_cast<float>(turn + 1u);

    Steinberg::Vst::DataExchangeBlock block{};
    block.data = &frame;
    block.size = static_cast<Steinberg::uint32>(sizeof(frame));
    controller.onDataExchangeBlocksReceived(::Profundum::kProfundumFrameUserContextId, 1u, &block,
                                            static_cast<Steinberg::TBool>(false));
}

/// The processor reports the mode after the present one.
inline void deliverCompareMode(Steinberg::Vst::EditController& editController) {
    constexpr int kNumModes = static_cast<int>(::Profundum::CompareMode::B) + 1;
    const int next = (static_cast<int>(asProfundum(editController).compareMode()) + 1) % kNumModes;
    auto message = Steinberg::owned(new Steinberg::Vst::HostMessage());
    message->setMessageID(::Profundum::kMsgCompareMode);
    REQUIRE(message->getAttributes() != nullptr);
    REQUIRE(message->getAttributes()->setInt("mode", next) == Steinberg::kResultOk);
    REQUIRE(editController.notify(message) == Steinberg::kResultOk);
}

/// The processor's endpoints A and B, as after a copy: one of two sounds each, whichever is not there now.
inline void deliverEndpoints(Steinberg::Vst::EditController& editController) {
    for (const Endpoint endpoint : {Endpoint::A, Endpoint::B}) {
        const std::uint32_t seed = endpoint == Endpoint::A ? 2711u : 2721u;
        const Krate::DSP::MorphState one = randomValidMorphState(seed);
        const bool showsOne = serializedMorphState(asProfundum(editController).mirrorForTest(endpoint)) ==
                              serializedMorphState(one);
        const auto message = makeEndpointMessage(endpoint, showsOne ? randomValidMorphState(seed + 1u) : one);
        REQUIRE(editController.notify(message) == Steinberg::kResultOk);
    }
}

// ------------------------------------------------------------------------------
// Pages, actions and exclusions
// ------------------------------------------------------------------------------

using Actions = std::vector<Krate::TestSupport::EditorWindowsAction>;

/// MAIN, ADVANCED with each of its tabs, and last the preset browser, whose tab, texts and Delete button nothing else
/// moves. It lies over the page; the next page closes it.
[[nodiscard]] inline Actions pageEvents() {
    const auto advanced = [](std::uint32_t tab) {
        return [tab](Steinberg::Vst::EditController&, VSTGUI::CFrame& window) { showAdvanced(window, tab); };
    };
    return {{.name = "MAIN",
             .perform = [](Steinberg::Vst::EditController&, VSTGUI::CFrame& window) { showMain(window); }},
            {.name = "ADVANCED SECTIONS", .perform = advanced(0)},
            {.name = "ADVANCED MODULATION", .perform = advanced(1)},
            {.name = "ADVANCED SETTINGS", .perform = advanced(2)},
            {.name = "preset browser",
             .perform = [](Steinberg::Vst::EditController&, VSTGUI::CFrame& window) { useBrowser(window); }}};
}

/// Session state of one window: the other window does not change, and the host hears of no edit.
[[nodiscard]] inline Actions windowActions() {
    return {{.name = "page",
             .perform =
                 [](Steinberg::Vst::EditController&, VSTGUI::CFrame& window) {
                     pick(window, ::Profundum::UI::kPageStripTag, kAdvancedSegment);
                 },
             .effect = pageText},
            {.name = "tab",
             .perform =
                 [](Steinberg::Vst::EditController&, VSTGUI::CFrame& window) {
                     showAdvanced(window, kModulationSegment);
                 },
             .effect = tabText}};
}

/// Each number in a path is a place among the children in editor.uidesc, or in the shared preset browser.
[[nodiscard]] inline std::vector<Krate::TestSupport::EditorWindowsExclusion> fixedFaces() {
    const std::string header = "0:CViewContainer/0:CViewContainer/";
    const std::string mainMorph = "0:CViewContainer/1:CViewContainer/1:CViewContainer/1:CViewContainer/";
    const std::string advancedMorph = "0:CViewContainer/2:CViewContainer/1:CViewContainer/7:CViewContainer/";
    const std::string browser = "1:PresetBrowserView/";
    const std::string face = "the fixed face of a button";
    return {{.path = header + "9:VersionLabel", .showsOnly = "the version"},
            {.path = header + "10:OutlineBrowserButton#9400", .showsOnly = face},  // PRESETS
            {.path = mainMorph + "11:CTextButton#9201", .showsOnly = face},        // copy A to B
            {.path = mainMorph + "12:CTextButton#9202", .showsOnly = face},        // copy B to A
            {.path = advancedMorph + "7:CTextButton#9204", .showsOnly = face},
            {.path = advancedMorph + "8:CTextButton#9205", .showsOnly = face},
            {.path = "0:CViewContainer/2:CViewContainer/3:CViewContainer/5:CheckForUpdatesButton", .showsOnly = face},
            {.path = "0:CViewContainer/3:UpdateBannerView",
             .showsOnly = "the notice of a newer version, for which no test sends a request"},
            {.path = browser + "4:OutlineBrowserButton#1", .showsOnly = face},  // Save
            {.path = browser + "5:OutlineBrowserButton#3", .showsOnly = face},  // Import
            {.path = browser + "7:OutlineBrowserButton#5", .showsOnly = face},  // Close
            {.path = browser + "8:CViewContainer/2:OutlineBrowserButton#10", .showsOnly = face},  // to save
            {.path = browser + "8:CViewContainer/3:OutlineBrowserButton#11", .showsOnly = face},
            {.path = browser + "9:CViewContainer/2:OutlineBrowserButton#20", .showsOnly = face},  // to delete
            {.path = browser + "9:CViewContainer/3:OutlineBrowserButton#21", .showsOnly = face},
            {.path = browser + "10:CViewContainer/2:OutlineBrowserButton#30", .showsOnly = face},  // to overwrite
            {.path = browser + "10:CViewContainer/3:OutlineBrowserButton#31", .showsOnly = face}};
}

}  // namespace ProfundumPluginTest::EditorWindowsHooksDetail

[[nodiscard]] inline Krate::TestSupport::EditorWindowsHooks editorWindowsHooks() {
    namespace Detail = ProfundumPluginTest::EditorWindowsHooksDetail;

    Krate::TestSupport::EditorWindowsHooks hooks;
    hooks.pluginName = ::Profundum::makeProfundumUpdateConfig().pluginName;
    hooks.uidescPath = std::string(PROFUNDUM_RESOURCES_DIR) + "/editor.uidesc";
    hooks.make = [](const Krate::TestSupport::TempPresetDirs& presets) {
        auto controller = Steinberg::owned(new ::Profundum::Controller());
        REQUIRE(controller->initialize(nullptr) == Steinberg::kResultOk);
        controller->replacePresetManagerForTest(presets.user(), presets.factory());
        return Steinberg::IPtr<Steinberg::Vst::EditController>(controller);
    };
    hooks.componentStates = {Detail::firstState(), Detail::secondState()};
    // The spectrum first: the short case delivers only that one.
    hooks.deliveries = {{.name = "spectrum", .send = Detail::deliverSpectrum},
                        {.name = "compare mode", .send = Detail::deliverCompareMode},
                        {.name = "endpoints", .send = Detail::deliverEndpoints}};
    hooks.tick = [](Steinberg::Vst::EditController& controller) {
        Detail::asProfundum(controller).editorSyncTickForTest();
    };
    hooks.describe = Detail::describe;
    // The bars alone. The morph marker, the compare strips and the captions also show processor data, but the
    // controller gives a new window its present data at once, so they are compared at the open too.
    hooks.showsProcessorData = [](VSTGUI::CView& view) {
        return dynamic_cast<::Profundum::UI::HarmonicBarView*>(&view) != nullptr;
    };
    hooks.pages = Detail::pageEvents();
    hooks.actions = Detail::windowActions();
    hooks.popups = {{.name = "preset browser",
                     .open = [](Steinberg::Vst::EditController&,
                                VSTGUI::CFrame& window) { Detail::pressPresets(window); },
                     .isOpen = Detail::presetBrowserIsOpen}};
    // "Held at A" on the ADVANCED page: it has no tag, and shows only with Hold and Edit Target B.
    hooks.namedViews = {"0:CViewContainer/2:CViewContainer/1:CViewContainer/4:CViewContainer/1:CTextLabel"};
    hooks.exclusions = Detail::fixedFaces();
    return hooks;
}
