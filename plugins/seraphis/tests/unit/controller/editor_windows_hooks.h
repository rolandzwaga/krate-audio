#pragma once

// ==============================================================================
// Seraphis - what the editor windows probe needs to know of this plugin (specs/krate-demo-phase27 FR-040)
// ==============================================================================
// The editor has no UIViewSwitchContainer and the controller has no tick. The processor sends one kind of data, the
// CloudFrame, and only the constellation shows it. The macro rings add nothing to the shared ArcKnob that they are.
// ==============================================================================

#include "controller/controller.h"
#include "parameters/component_state.h"
#include "processor/cloud_frame.h"
#include "ui/cloud_view.h"
#include "ui/drawer_container.h"
#include "ui/edit_sub_controller.h"
#include "ui/preset_overlays.h"  // plugins/shared/src
#include "update/seraphis_update_config.h"

#include <krate/dsp/processors/spectral_state.h>

#include "pluginterfaces/base/smartpointer.h"
#include "pluginterfaces/vst/ivstdataexchange.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include "vstgui/lib/cbuttonstate.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/cview.h"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

// LAST on purpose, as in editor_windows_test.cpp: it pulls <windows.h> in on Windows.
#include <editor_windows_probe.h>

namespace SeraphisTest::EditorWindowsHooksDetail {

using Krate::TestSupport::EditorWindowsProbeDetail::DescriptionText;
using Seraphis::UI::CloudView;
using Seraphis::UI::DrawerContainer;

[[nodiscard]] inline Seraphis::Controller& asSeraphis(Steinberg::Vst::EditController& controller) {
    return dynamic_cast<Seraphis::Controller&>(controller);
}

// ------------------------------------------------------------------------------
// The controls of a window
// ------------------------------------------------------------------------------

/// The one view of this type in the window.
template <typename View>
[[nodiscard]] View& only(const VSTGUI::CFrame& window) {
    std::vector<View*> found;
    window.getChildViewsOfType<View>(found, true);
    REQUIRE(found.size() == 1);
    return *found.front();
}

/// The one control with this session tag.
[[nodiscard]] inline VSTGUI::CControl& sessionControl(const VSTGUI::CFrame& window, std::int32_t tag) {
    std::vector<VSTGUI::CControl*> found;
    window.getChildViewsOfType<VSTGUI::CControl>(found, true);
    std::erase_if(found, [tag](const VSTGUI::CControl* control) { return control->getTag() != tag; });
    INFO("the control with session tag " << tag);
    REQUIRE(found.size() == 1);
    return *found.front();
}

/// A user's edit of the control, in the order a mouse edit reports it.
inline void edit(const VSTGUI::CFrame& window, std::int32_t tag, float normalized) {
    VSTGUI::CControl& control = sessionControl(window, tag);
    control.beginEdit();
    control.setValueNormalized(normalized);
    control.valueChanged();
    control.endEdit();
}

/// The toggle flips its own value.
inline void pressHandle(const VSTGUI::CFrame& window) {
    const bool showsOpen = sessionControl(window, Seraphis::UI::kDrawerHandleTag).getValueNormalized() >= 0.5F;
    edit(window, Seraphis::UI::kDrawerHandleTag, showsOpen ? 0.0F : 1.0F);
}

inline void setDrawerOpen(const VSTGUI::CFrame& window, bool open) {
    if (only<DrawerContainer>(window).isOpen() != open)
        pressHandle(window);
}

inline void pickTab(const VSTGUI::CFrame& window, int tab) {
    edit(window, Seraphis::UI::kTabBarTag,
         static_cast<float>(tab) / static_cast<float>(Seraphis::UI::kSessionTabCount - 1));
}

inline void pickSlot(const VSTGUI::CFrame& window, int slot) {
    edit(window, Seraphis::UI::kSlotBarTag,
         static_cast<float>(slot) / static_cast<float>(Seraphis::UI::kSessionSlotCount - 1));
}

inline void setEditMode(const VSTGUI::CFrame& window, bool editMode) {
    edit(window, Seraphis::UI::kModeToggleTag, editMode ? 1.0F : 0.0F);
}

// ------------------------------------------------------------------------------
// What an action changes, as text
// ------------------------------------------------------------------------------

[[nodiscard]] inline std::string drawerText(const VSTGUI::CFrame& window) {
    const auto& drawer = only<DrawerContainer>(window);
    return DescriptionText("drawer")
        .add("open", drawer.isOpen())
        .add("tab", drawer.activeTab())
        .add("handle", sessionControl(window, Seraphis::UI::kDrawerHandleTag).getValueNormalized())
        .add("tab-bar", sessionControl(window, Seraphis::UI::kTabBarTag).getValueNormalized())
        .take();
}

[[nodiscard]] inline std::string slotText(const VSTGUI::CFrame& window) {
    return DescriptionText("slot")
        .add("cloud", only<CloudView>(window).selectedSlot())
        .add("slot-bar", sessionControl(window, Seraphis::UI::kSlotBarTag).getValueNormalized())
        .take();
}

[[nodiscard]] inline std::string modeText(const VSTGUI::CFrame& window) {
    return DescriptionText("mode")
        .add("cloud", only<CloudView>(window).mode())
        .add("toggle", sessionControl(window, Seraphis::UI::kModeToggleTag).getValueNormalized())
        .take();
}

// ------------------------------------------------------------------------------
// Custom views, as text
// ------------------------------------------------------------------------------

/// Draws first: the points are made in draw(), and its timer does not run here. The colours have no getter.
[[nodiscard]] inline std::string describeCloud(CloudView& cloud) {
    cloud.renderForTest();
    const std::vector<CloudView::DrawnPoint>& points = cloud.drawnPointsForTest();
    const auto count = static_cast<int>(points.size());
    const auto at = [&points](int i) -> const CloudView::DrawnPoint& { return points[static_cast<std::size_t>(i)]; };
    return DescriptionText("CloudView")
        .add("mode", cloud.mode())
        .add("slot", cloud.selectedSlot())
        .add("slot-sounds", cloud.selectedSlotContributes())
        .add("reference-hz", cloud.referenceHz())
        .addEach("points", count, [&at](int i) { return VSTGUI::CPoint(at(i).x, at(i).y); })
        .addEach("radius", count, [&at](int i) { return at(i).radius; })
        .addEach("hollow", count, [&at](int i) { return at(i).hollow; })
        .take();
}

[[nodiscard]] inline std::optional<std::string> describe(VSTGUI::CView& view) {
    if (auto* cloud = dynamic_cast<CloudView*>(&view))
        return describeCloud(*cloud);
    if (const auto* drawer = dynamic_cast<const DrawerContainer*>(&view)) {
        return DescriptionText("DrawerContainer")
            .add("open", drawer->isOpen())
            .add("tab", drawer->activeTab())
            .add("pages", drawer->tabPageCount())
            .take();
    }
    return std::nullopt;
}

// ------------------------------------------------------------------------------
// Component states
// ------------------------------------------------------------------------------

/// The four slots get the factory states of their dropdowns, tilted: an authored state, which no dropdown gives.
inline void authorSlots(Seraphis::ComponentState& state, const std::array<int, 4>& factoryStates, float tiltDbPerOct) {
    state.morph.slot = factoryStates;
    for (std::size_t slot = 0; slot < factoryStates.size(); ++slot) {
        state.payloads[slot] =
            Krate::DSP::makeFactoryState(static_cast<Krate::DSP::SpectralStateId>(factoryStates[slot]));
        Krate::DSP::tiltState(state.payloads[slot], tiltDbPerOct);
    }
}

[[nodiscard]] inline std::vector<char> bytesOf(const Seraphis::ComponentState& state) {
    Steinberg::MemoryStream stream;
    REQUIRE(Seraphis::writeComponentState(state, &stream) == Steinberg::kResultTrue);
    return {stream.getData(), stream.getData() + stream.getSize()};
}

[[nodiscard]] inline std::vector<char> firstState() {
    Seraphis::ComponentState state;
    // Header and macro rings
    state.global = {.masterGain = 0.5F, .polyphony = 4, .softLimit = false, .seedIndex = 3};
    state.macro = {.dream = 0.2F, .bloom = 0.3F, .dissolve = 0.4F, .gravity = 0.6F, .entropy = 0.7F};
    // Cloud
    state.cloud.richness = 0.2F;
    state.cloud.mutation = 0.8F;
    state.cloud.stereoSpread = 0.9F;
    // Morph
    state.morph.entropy = 0.6F;
    state.morph.position = 1.0F;
    state.morph.sync = true;
    state.morph.syncNote = 2;
    state.morph.stateCount = 4;
    authorSlots(state, {1, 2, 3, 4}, 3.0F);
    // Body
    state.body.resonance = 0.3F;
    state.body.mix = 0.4F;
    state.body.material = 1;
    // Atmos
    state.atmosphere.level = 0.2F;
    state.atmosphere.blur = 0.6F;
    state.atmosphere.freeze = true;
    state.atmosphere.grainEnvelope = 2;
    // Aether
    state.aether.mix = 0.8F;
    state.aether.size = 0.2F;
    state.aether.freeze = true;
    // FX
    state.effects.saturation = 0.6F;
    state.effects.delayMix = 0.5F;
    state.effects.delaySync = true;
    state.effects.delaySyncNote = 3;
    // Life / Env
    state.life.spatialDepth = 0.7F;
    state.life.spatialCoupling = 0.5F;
    state.life.envMode = 1;
    // Partial edits
    state.partials.pan[3] = -0.5F;
    state.partials.panOverrideBits = std::uint64_t{1} << 3U;
    state.partials.maskBits = std::uint64_t{1} << 5U;
    return bytesOf(state);
}

/// Another value than the first state in each field that this one sets.
[[nodiscard]] inline std::vector<char> secondState() {
    Seraphis::ComponentState state;
    // Header and macro rings
    state.global = {.masterGain = 1.5F, .polyphony = 12, .softLimit = true, .seedIndex = 9};
    state.macro = {.dream = 0.9F, .bloom = 0.8F, .dissolve = 0.7F, .gravity = 0.1F, .entropy = 0.3F};
    // Cloud
    state.cloud.richness = 0.9F;
    state.cloud.mutation = 0.1F;
    state.cloud.stereoSpread = 0.1F;
    // Morph
    state.morph.entropy = 0.9F;
    state.morph.position = 2.0F;
    state.morph.sync = false;
    state.morph.syncNote = 6;
    state.morph.stateCount = 3;
    authorSlots(state, {5, 6, 7, 8}, -3.0F);
    // Body
    state.body.resonance = 0.9F;
    state.body.mix = 0.8F;
    state.body.material = 2;
    // Atmos
    state.atmosphere.level = 0.9F;
    state.atmosphere.blur = 0.3F;
    state.atmosphere.freeze = false;
    state.atmosphere.grainEnvelope = 4;
    // Aether
    state.aether.mix = 0.1F;
    state.aether.size = 0.9F;
    state.aether.freeze = false;
    // FX
    state.effects.saturation = 0.3F;
    state.effects.delayMix = 0.9F;
    state.effects.delaySync = false;
    state.effects.delaySyncNote = 8;
    // Life / Env
    state.life.spatialDepth = 0.1F;
    state.life.spatialCoupling = 0.9F;
    state.life.envMode = 0;
    // Partial edits
    state.partials.pan[3] = 0.75F;
    state.partials.panOverrideBits = std::uint64_t{1} << 3U;
    state.partials.maskBits = std::uint64_t{1} << 6U;
    return bytesOf(state);
}

// ------------------------------------------------------------------------------
// Processor data
// ------------------------------------------------------------------------------

/// Gives the controller one block, as the host's data exchange does.
inline void deliver(Steinberg::Vst::EditController& controller, Seraphis::CloudFrame frame) {
    Steinberg::Vst::DataExchangeBlock block{};
    block.data = &frame;
    block.size = static_cast<Steinberg::uint32>(sizeof(frame));
    asSeraphis(controller).onDataExchangeBlocksReceived(Seraphis::kCloudFrameUserContextId, 1, &block,
                                                        static_cast<Steinberg::TBool>(false));
}

/// 32 partials of a voice, one of them masked. The morph stands between slots B and C.
[[nodiscard]] inline Seraphis::CloudFrame soundingFrame() {
    Seraphis::CloudFrame frame;
    frame.sequence = 1;
    frame.activeVoices = 1;
    frame.partialCount = 32;
    frame.fundamentalHz = 110.0F;
    frame.voiceLevel = 0.5F;
    frame.morphTravelPosition = 1.5F;
    for (std::size_t i = 0; i < frame.partialCount; ++i) {
        const auto number = static_cast<float>(i + 1);
        frame.frequencyHz[i] = 110.0F * number;
        frame.amplitude[i] = 1.0F / number;
        frame.position[i] = i % 2 == 0 ? -0.5F : 0.5F;
    }
    frame.maskBits = std::uint64_t{1} << 2U;
    frame.overriddenBits = frame.maskBits;
    return frame;
}

/// No voice: in Edit mode the constellation now draws the selected slot.
[[nodiscard]] inline Seraphis::CloudFrame silentFrame() {
    Seraphis::CloudFrame frame;
    frame.sequence = 2;
    return frame;
}

// ------------------------------------------------------------------------------
// Pages, actions and popups
// ------------------------------------------------------------------------------

using Actions = std::vector<Krate::TestSupport::EditorWindowsAction>;

/// The drawer open on each of its tabs, then two events for the session controls that nothing else moves: mode, slot
/// bar, Blend and Tilt.
///
/// The probe performs a page in every window of an instance, and Blend and Tilt write to the slots that the windows
/// share. So each value here gives the same slot when it comes twice: Blend at an end gives A or B itself, and Tilt is
/// absolute.
[[nodiscard]] inline Actions pageEvents() {
    constexpr std::array<const char*, Seraphis::UI::kSessionTabCount> kTabNames = {
        "Cloud", "Morph", "Body", "Atmos", "Aether", "FX", "Life/Env"};
    Actions pages;
    for (int tab = 0; tab < Seraphis::UI::kSessionTabCount; ++tab) {
        pages.push_back({.name = std::string("drawer ") + kTabNames[static_cast<std::size_t>(tab)],
                         .perform = [tab](Steinberg::Vst::EditController&, VSTGUI::CFrame& window) {
                             setDrawerOpen(window, true);
                             pickTab(window, tab);
                         }});
    }
    pages.push_back({.name = "edit slot C", .perform = [](Steinberg::Vst::EditController&, VSTGUI::CFrame& window) {
                         setEditMode(window, true);
                         pickSlot(window, 2);
                         edit(window, Seraphis::UI::kBlendTag, 1.0F);
                         edit(window, Seraphis::UI::kTiltTag, 0.75F);
                     }});
    pages.push_back({.name = "observe slot A", .perform = [](Steinberg::Vst::EditController&, VSTGUI::CFrame& window) {
                         setDrawerOpen(window, false);
                         setEditMode(window, false);
                         pickSlot(window, 0);
                         edit(window, Seraphis::UI::kBlendTag, 0.0F);
                         edit(window, Seraphis::UI::kTiltTag, 0.25F);
                     }});
    return pages;
}

/// Session state of one window: the other window does not change, and the host hears of no edit.
[[nodiscard]] inline Actions windowActions() {
    return {{.name = "drawer handle",
             .perform = [](Steinberg::Vst::EditController&, VSTGUI::CFrame& window) { pressHandle(window); },
             .effect = drawerText},
            {.name = "drawer tab",
             .perform = [](Steinberg::Vst::EditController&, VSTGUI::CFrame& window) { pickTab(window, 3); },
             .effect = drawerText},
            {.name = "slot",
             .perform = [](Steinberg::Vst::EditController&, VSTGUI::CFrame& window) { pickSlot(window, 2); },
             .effect = slotText},
            {.name = "observe / edit",
             .perform = [](Steinberg::Vst::EditController&, VSTGUI::CFrame& window) { setEditMode(window, true); },
             .effect = modeText}};
}

inline void pressPresets(const VSTGUI::CFrame& window) {
    VSTGUI::CControl& button = sessionControl(window, Seraphis::UI::kPresetButtonTag);
    VSTGUI::CPoint where = button.getViewSize().getCenter();
    (void)button.onMouseDown(where, VSTGUI::CButtonState(VSTGUI::kLButton));
}

[[nodiscard]] inline bool presetBrowserIsOpen(const VSTGUI::CFrame& window) {
    const auto* browser = Krate::Plugins::presetBrowserIn(&window);
    return browser != nullptr && browser->isOpen();
}

} // namespace SeraphisTest::EditorWindowsHooksDetail

[[nodiscard]] inline Krate::TestSupport::EditorWindowsHooks editorWindowsHooks() {
    namespace Detail = SeraphisTest::EditorWindowsHooksDetail;

    Krate::TestSupport::EditorWindowsHooks hooks;
    hooks.pluginName = Seraphis::makeSeraphisUpdateConfig().pluginName;
    hooks.uidescPath = std::string(SERAPHIS_RESOURCES_DIR) + "/editor.uidesc";
    hooks.make = [](const Krate::TestSupport::TempPresetDirs& presets) {
        auto controller = Steinberg::owned(new Seraphis::Controller());
        REQUIRE(controller->initialize(nullptr) == Steinberg::kResultOk);
        controller->replacePresetManagerForTest(presets.user(), presets.factory());
        return Steinberg::IPtr<Steinberg::Vst::EditController>(controller);
    };
    hooks.componentStates = {Detail::firstState(), Detail::secondState()};
    // The sounding frame first: the short case delivers only that one.
    hooks.deliveries = {{.name = "cloud frame",
                         .send = [](Steinberg::Vst::EditController& controller) {
                             Detail::deliver(controller, Detail::soundingFrame());
                         }},
                        {.name = "silent cloud frame", .send = [](Steinberg::Vst::EditController& controller) {
                             Detail::deliver(controller, Detail::silentFrame());
                         }}};
    hooks.describe = Detail::describe;
    hooks.showsProcessorData = [](VSTGUI::CView& view) { return dynamic_cast<Detail::CloudView*>(&view) != nullptr; };
    hooks.pages = Detail::pageEvents();
    hooks.actions = Detail::windowActions();
    hooks.popups = {{.name = "preset browser",
                     .open = [](Steinberg::Vst::EditController&,
                                VSTGUI::CFrame& window) { Detail::pressPresets(window); },
                     .isOpen = Detail::presetBrowserIsOpen}};
    // The index is the place among the children of the "editor" template in editor.uidesc.
    hooks.exclusions = {
        {.path = "0:CViewContainer/14:VersionLabel", .showsOnly = "the version"},
        {.path = "0:CViewContainer/15:OutlineBrowserButton#9000", .showsOnly = "the fixed face of the Presets button"},
        {.path = "0:CViewContainer/32:CheckForUpdatesButton", .showsOnly = "the fixed face of a button"},
        {.path = "0:CViewContainer/33:UpdateBannerView",
         .showsOnly = "the notice of a newer version, for which no test sends a request"}};
    return hooks;
}
