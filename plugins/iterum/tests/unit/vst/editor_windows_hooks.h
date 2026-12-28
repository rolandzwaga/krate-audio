#pragma once

// ==============================================================================
// Iterum - what the editor windows probe needs to know of this plugin (specs/krate-demo-phase27 FR-040)
// ==============================================================================
// One UIViewSwitchContainer shows the panels of the ten delay modes; the Mode parameter rules it. The controller has no
// tick and gets no data from the processor.
//
// Plugin types are written ::Iterum::..., as in the hooks of the other plugins.
// ==============================================================================

#include "controller/controller.h"
#include "controller/custom_views.h"
#include "delay_mode.h"
#include "parameters/component_state.h"
#include "plugin_ids.h"
#include "ui/tap_pattern_editor.h"
#include "update/iterum_update_config.h"

#include "ui/outline_button.h"  // plugins/shared/src, like the three below
#include "ui/preset_browser_view.h"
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

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// LAST on purpose: it pulls <windows.h> in on Windows.
#include <editor_windows_probe.h>

namespace IterumTest::EditorWindowsHooksDetail {

using Krate::TestSupport::EditorWindowsProbeDetail::DescriptionText;

/// The normalized value of entry `index` in Timing Pattern: 0 to 13 are rhythms, 14 to 18 mathematical, 19 is Custom.
[[nodiscard]] constexpr double timingPattern(int index) { return static_cast<double>(index) / 19.0; }
/// Of Freeze Pattern: Euclidean, Granular Scatter, Harmonic Drones, Noise Bursts.
[[nodiscard]] constexpr double freezePattern(int index) { return static_cast<double>(index) / 3.0; }
[[nodiscard]] constexpr double modeValue(::Iterum::DelayMode mode) { return static_cast<double>(mode) / 9.0; }

// ------------------------------------------------------------------------------
// The views of a window
// ------------------------------------------------------------------------------

/// The one view of this type in the window, on the page that it shows now.
template <typename View>
[[nodiscard]] View& only(const VSTGUI::CFrame& window) {
    std::vector<View*> found;
    window.getChildViewsOfType<View>(found, true);
    REQUIRE(found.size() == 1);
    return *found.front();
}

inline void press(VSTGUI::CView& button) {
    VSTGUI::CPoint where = button.getViewSize().getCenter();
    (void)button.onMouseDown(where, VSTGUI::CButtonState(VSTGUI::kLButton));
}

/// A click on the button in the footer with this text.
inline void pressFooterButton(const VSTGUI::CFrame& window, std::string_view title) {
    std::vector<Krate::Plugins::OutlineActionButton*> found;
    window.getChildViewsOfType<Krate::Plugins::OutlineActionButton>(found, true);
    std::erase_if(found,
                  [title](const Krate::Plugins::OutlineActionButton* button) { return button->title() != title; });
    INFO("the button " << title);
    REQUIRE(found.size() == 1);
    press(*found.front());
}

// ------------------------------------------------------------------------------
// Custom views, as text
// ------------------------------------------------------------------------------

/// The taps that the user edits; hidden ones too, because Taps reveals them.
inline void addCustomTaps(DescriptionText& text, const ::Iterum::TapPatternEditor& editor) {
    constexpr int kTaps = static_cast<int>(::Iterum::kMaxPatternTaps);
    text.add("taps", editor.getActiveTapCount())
        .addEach("time", kTaps, [&editor](int i) { return editor.getTapTimeRatio(static_cast<std::size_t>(i)); })
        .addEach("level", kTaps, [&editor](int i) { return editor.getTapLevel(static_cast<std::size_t>(i)); });
}

[[nodiscard]] inline std::string describeTapEditor(const ::Iterum::TapPatternEditor& editor) {
    DescriptionText text("TapPatternEditor");
    text.add("editable", editor.isEditable())
        .add("snap", editor.getSnapDivision())
        .add("length", editor.getCustomLength())
        .add("tempo", editor.getTempo());
    addCustomTaps(text, editor);
    if (editor.isEditable())
        return text.take();
    // The preset pattern is drawn only while the view is read-only. For Custom the controller leaves the last one in.
    const auto count = static_cast<int>(editor.getPresetTapCount());
    return text.add("preset-length", editor.getPresetLength())
        .addEach("preset-time", count,
                 [&editor](int i) { return editor.getPresetTapTimeRatio(static_cast<std::size_t>(i)); })
        .addEach("preset-level", count,
                 [&editor](int i) { return editor.getPresetTapLevel(static_cast<std::size_t>(i)); })
        .take();
}

/// The three view classes of the plugin; describeSharedView() knows the others.
[[nodiscard]] inline std::optional<std::string> describe(VSTGUI::CView& view) {
    if (const auto* const editor = dynamic_cast<const ::Iterum::TapPatternEditor*>(&view))
        return describeTapEditor(*editor);
    if (const auto* const copy = dynamic_cast<const ::CopyPatternButton*>(&view))
        return DescriptionText("CopyPatternButton").add("title", copy->getTitle().getString()).take();
    if (const auto* const reset = dynamic_cast<const ::ResetPatternButton*>(&view))
        return DescriptionText("ResetPatternButton").add("title", reset->getTitle().getString()).take();
    return std::nullopt;
}

// ------------------------------------------------------------------------------
// Component states
// ------------------------------------------------------------------------------

/// What every delay mode has, so that each page has something to show.
struct CommonValues {
    int timeMode = 0;  ///< 0: Free, 1: Sync
    int noteValue = 0;
    float feedback = 0.0F;
    float mix = 0.0F;
};

[[nodiscard]] inline ::Iterum::ComponentState stateWith(const CommonValues& values) {
    ::Iterum::ComponentState state;
    const auto setTimeAndFeedback = [&values](auto& pack) {
        pack.timeMode = values.timeMode;
        pack.noteValue = values.noteValue;
        pack.feedback = values.feedback;
    };
    setTimeAndFeedback(state.granular);
    setTimeAndFeedback(state.spectral);
    setTimeAndFeedback(state.shimmer);
    setTimeAndFeedback(state.tape);
    setTimeAndFeedback(state.bbd);
    setTimeAndFeedback(state.digital);
    setTimeAndFeedback(state.pingPong);
    setTimeAndFeedback(state.reverse);
    state.multiTap.noteValue = values.noteValue;
    state.multiTap.feedback = values.feedback;

    state.granular.dryWet = values.mix;
    state.spectral.dryWet = values.mix;
    state.shimmer.dryWet = values.mix;
    state.tape.mix = values.mix;
    state.bbd.mix = values.mix;
    state.digital.mix = values.mix;
    state.pingPong.mix = values.mix;
    state.reverse.dryWet = values.mix;
    state.multiTap.dryWet = values.mix;
    state.freeze.dryWet = values.mix;
    return state;
}

[[nodiscard]] inline std::vector<char> bytesOf(const ::Iterum::ComponentState& state) {
    Steinberg::MemoryStream stream;
    REQUIRE(::Iterum::writeComponentState(state, &stream) == Steinberg::kResultTrue);
    return {stream.getData(), stream.getData() + stream.getSize()};
}

/// Freeze, everything unsynced: Age is hidden, Note Value and Copy show, Freeze shows the Euclidean group.
[[nodiscard]] inline std::vector<char> firstState() {
    ::Iterum::ComponentState state = stateWith({.timeMode = 0, .noteValue = 2, .feedback = 0.2F, .mix = 0.3F});
    state.gain = 0.5F;
    state.mode = static_cast<int>(::Iterum::DelayMode::Freeze);
    state.digital.era = 0;
    state.multiTap.timingPattern = 18;
    state.multiTap.spatialPattern = 4;
    state.multiTap.tapCount = 7;
    state.multiTap.snapDivision = 3;
    state.multiTap.customLength = 2;
    state.freeze.patternType = 0;
    return bytesOf(state);
}

/// MultiTap with a Custom pattern of four taps, none of them where Reset puts it. The actions start with this state.
[[nodiscard]] inline std::vector<char> secondState() {
    ::Iterum::ComponentState state = stateWith({.timeMode = 1, .noteValue = 7, .feedback = 0.7F, .mix = 0.8F});
    state.gain = 1.5F;
    state.mode = static_cast<int>(::Iterum::DelayMode::MultiTap);
    state.digital.era = 2;
    state.multiTap.timingPattern = 19;
    state.multiTap.spatialPattern = 1;
    state.multiTap.tapCount = 4;
    state.multiTap.snapDivision = 6;
    state.multiTap.customLength = 0;
    constexpr std::array<float, 4> kTimes = {0.1F, 0.3F, 0.55F, 0.85F};
    std::copy(kTimes.begin(), kTimes.end(), state.multiTap.customTimeRatios.begin());
    std::fill_n(state.multiTap.customLevels.begin(), kTimes.size(), 0.5F);
    state.freeze.patternType = 3;
    return bytesOf(state);
}

// ------------------------------------------------------------------------------
// The preset browser and the save dialog
// ------------------------------------------------------------------------------

[[nodiscard]] inline bool presetBrowserIsOpen(const VSTGUI::CFrame& window) {
    const auto* const browser = Krate::Plugins::presetBrowserIn(&window);
    return browser != nullptr && browser->isOpen();
}

[[nodiscard]] inline bool saveDialogIsOpen(const VSTGUI::CFrame& window) {
    const auto* const dialog = Krate::Plugins::overlayIn<Krate::Plugins::SavePresetDialogView>(&window);
    return dialog != nullptr && dialog->isOpen();
}

inline void typeInto(const VSTGUI::CViewContainer& overlay, std::int32_t tag, const char* text) {
    std::vector<VSTGUI::CTextEdit*> found;
    overlay.getChildViewsOfType<VSTGUI::CTextEdit>(found, true);
    std::erase_if(found, [tag](const VSTGUI::CTextEdit* field) { return field->getTag() != tag; });
    INFO("the text field with tag " << tag);
    REQUIRE(found.size() == 1);
    found.front()->setText(text);
}

/// Opens the browser and writes into both of its text fields. It ends the same when the browser is open already.
inline void showPresetBrowser(const VSTGUI::CFrame& window) {
    pressFooterButton(window, "Presets");
    const auto* const browser = Krate::Plugins::presetBrowserIn(&window);
    REQUIRE(browser != nullptr);
    typeInto(*browser, Krate::Plugins::kSearchFieldTag, "Probe");
    typeInto(*browser, Krate::Plugins::kSaveDialogNameFieldTag, "Probe");
}

/// Closes the browser, which covers the button, and opens the save dialog with a name in it.
inline void showSaveDialog(const VSTGUI::CFrame& window) {
    Krate::Plugins::closePresetBrowserIn(&window);
    pressFooterButton(window, "Save Preset");
    const auto* const dialog = Krate::Plugins::overlayIn<Krate::Plugins::SavePresetDialogView>(&window);
    REQUIRE(dialog != nullptr);
    typeInto(*dialog, Krate::Plugins::kSavePresetDialogNameFieldTag, "Probe");
}

// ------------------------------------------------------------------------------
// Pages and actions
// ------------------------------------------------------------------------------

using Actions = std::vector<Krate::TestSupport::EditorWindowsAction>;

/// Events for the live views that no parameter and no state of the probe reaches. The parameter events move Freeze
/// Pattern from Euclidean to Granular Scatter only; from Harmonic Drones they move it to Noise Bursts.
[[nodiscard]] inline Actions pages() {
    return {{.name = "freeze harmonic drones",
             .perform =
                 [](Steinberg::Vst::EditController& controller, VSTGUI::CFrame&) {
                     controller.setParamNormalized(::Iterum::kModeId, modeValue(::Iterum::DelayMode::Freeze));
                     controller.setParamNormalized(::Iterum::kFreezePatternTypeId, freezePattern(2));
                 }},
            {.name = "preset browser",
             .perform = [](Steinberg::Vst::EditController&, VSTGUI::CFrame& window) { showPresetBrowser(window); }},
            {.name = "save dialog",
             .perform = [](Steinberg::Vst::EditController&, VSTGUI::CFrame& window) { showSaveDialog(window); }}};
}

[[nodiscard]] inline std::string customTapsText(const VSTGUI::CFrame& window) {
    DescriptionText text("taps");
    addCustomTaps(text, only<::Iterum::TapPatternEditor>(window));
    return text.take();
}

inline constexpr int kResetEdits = 8;  ///< the time and the level of each of the four taps of the second state
inline constexpr int kCopyEdits = 10;  ///< the same, then Pattern Length and Timing Pattern

inline void pressReset(const VSTGUI::CFrame& window) { press(only<::ResetPatternButton>(window)); }

/// Both write parameters, so the other window follows. Copy does nothing for a Custom pattern, so it starts from a
/// preset one.
[[nodiscard]] inline Actions patternActions() {
    return {{.name = "reset pattern",
             .perform = [](Steinberg::Vst::EditController&, VSTGUI::CFrame& window) { pressReset(window); },
             .effect = customTapsText,
             .changesOtherWindow = true,
             .hostEdits = kResetEdits},
            {.name = "copy pattern",
             .perform =
                 [](Steinberg::Vst::EditController& controller, VSTGUI::CFrame& window) {
                     controller.setParamNormalized(::Iterum::kMultiTapTimingPatternId, timingPattern(2));
                     press(only<::CopyPatternButton>(window));
                 },
             .effect = customTapsText,
             .changesOtherWindow = true,
             .hostEdits = kCopyEdits}};
}

// ------------------------------------------------------------------------------
// Paths. An index is the place among the children: of a template in editor.uidesc, or of a preset overlay.
// ------------------------------------------------------------------------------

[[nodiscard]] inline std::string groupPath(::Iterum::DelayMode mode, int child) {
    return "0:CViewContainer/1:UIViewSwitchContainer[" + std::to_string(static_cast<int>(mode)) +
           "]/0:CViewContainer/" + std::to_string(child) + ":FieldsetContainer";
}

/// The groups that a visibility rule shows and hides.
[[nodiscard]] inline std::vector<std::string> conditionalGroups() {
    using ::Iterum::DelayMode;
    return {groupPath(DelayMode::MultiTap, 4),  // Note Value
            groupPath(DelayMode::Freeze, 5), groupPath(DelayMode::Freeze, 6), groupPath(DelayMode::Freeze, 7),
            groupPath(DelayMode::Freeze, 8)};
}

[[nodiscard]] inline std::vector<Krate::TestSupport::EditorWindowsExclusion> exclusions() {
    using ::Iterum::DelayMode;
    std::vector<Krate::TestSupport::EditorWindowsExclusion> all;

    // The groups that are always there. What is in them is watched.
    struct FixedGroups {
        DelayMode mode;
        std::vector<int> children;
    };
    const std::array<FixedGroups, 10> panels = {{{.mode = DelayMode::Granular, .children = {3, 4, 5, 6, 7}},
                                                 {.mode = DelayMode::Spectral, .children = {3, 4, 5}},
                                                 {.mode = DelayMode::Shimmer, .children = {3, 4, 5}},
                                                 {.mode = DelayMode::Tape, .children = {3, 4, 5, 6}},
                                                 {.mode = DelayMode::BBD, .children = {3, 4}},
                                                 {.mode = DelayMode::Digital, .children = {3, 4, 5, 6}},
                                                 {.mode = DelayMode::PingPong, .children = {3, 4, 5}},
                                                 {.mode = DelayMode::Reverse, .children = {3, 4}},
                                                 {.mode = DelayMode::MultiTap, .children = {3, 5, 6}},
                                                 {.mode = DelayMode::Freeze, .children = {3, 4}}}};
    for (const FixedGroups& panel : panels) {
        for (const int child : panel.children)
            all.push_back({.path = groupPath(panel.mode, child), .showsOnly = "a fixed title and frame"});
    }

    const std::string footer = "0:CViewContainer/2:CViewContainer/";
    all.push_back({.path = footer + "3:VersionLabel", .showsOnly = "the version"});
    all.push_back({.path = footer + "4:CheckForUpdatesButton", .showsOnly = "the fixed face of a button"});
    all.push_back({.path = footer + "5:OutlineActionButton", .showsOnly = "the fixed face of the Save Preset button"});
    all.push_back({.path = footer + "6:OutlineActionButton", .showsOnly = "the fixed face of the Presets button"});
    all.push_back({.path = "0:CViewContainer/3:UpdateBannerView",
                   .showsOnly = "the notice of a newer version, for which no test sends a request"});

    // Delete, 6, is a live view: it is enabled for a preset of the user.
    const std::string browser = "1:PresetBrowserView/";
    all.push_back({.path = browser + "4:OutlineBrowserButton", .showsOnly = "the fixed face of the Save button"});
    all.push_back({.path = browser + "5:OutlineBrowserButton", .showsOnly = "the fixed face of the Import button"});
    all.push_back({.path = browser + "7:OutlineBrowserButton", .showsOnly = "the fixed face of the Close button"});
    for (const char* const dialog :
         {"1:PresetBrowserView/8:CViewContainer/", "1:PresetBrowserView/9:CViewContainer/",
          "1:PresetBrowserView/10:CViewContainer/", "2:SavePresetDialogView/0:CViewContainer/"}) {
        for (const char* const button : {"2:OutlineBrowserButton", "3:OutlineBrowserButton"})
            all.push_back({.path = std::string(dialog) + button, .showsOnly = "the fixed face of a dialog button"});
    }
    return all;
}

} // namespace IterumTest::EditorWindowsHooksDetail

[[nodiscard]] inline Krate::TestSupport::EditorWindowsHooks editorWindowsHooks() {
    namespace Detail = IterumTest::EditorWindowsHooksDetail;

    Krate::TestSupport::EditorWindowsHooks hooks;
    hooks.pluginName = ::Iterum::makeIterumUpdateConfig().pluginName;
    hooks.templateName = "Editor";
    hooks.uidescPath = std::string(ITERUM_RESOURCES_DIR) + "/editor.uidesc";
    hooks.make = [](const Krate::TestSupport::TempPresetDirs& presets) {
        auto controller = Steinberg::owned(new ::Iterum::Controller());
        REQUIRE(controller->initialize(nullptr) == Steinberg::kResultOk);
        controller->presetManagerForTest(presets.user(), presets.factory());
        return Steinberg::IPtr<Steinberg::Vst::EditController>(controller);
    };
    hooks.componentStates = {Detail::firstState(), Detail::secondState()};
    hooks.describe = Detail::describe;
    hooks.pages = Detail::pages();
    hooks.actions = Detail::patternActions();
    hooks.popups = {{.name = "preset browser",
                     .open = [](Steinberg::Vst::EditController&,
                                VSTGUI::CFrame& window) { Detail::pressFooterButton(window, "Presets"); },
                     .isOpen = Detail::presetBrowserIsOpen},
                    {.name = "save dialog",
                     .open = [](Steinberg::Vst::EditController&,
                                VSTGUI::CFrame& window) { Detail::pressFooterButton(window, "Save Preset"); },
                     .isOpen = Detail::saveDialogIsOpen}};
    hooks.namedViews = Detail::conditionalGroups();
    hooks.exclusions = Detail::exclusions();
    return hooks;
}
