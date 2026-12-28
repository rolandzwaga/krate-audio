#pragma once

// ==============================================================================
// Vorago - what the editor windows probe needs to know of this plugin (specs/krate-demo-phase27 FR-040)
// ==============================================================================
// The editor has no UIViewSwitchContainer: the page strip shows one of seven containers by itself. The controller has
// no tick. The processor sends one kind of data, the EcosystemFrame, and only the EcosystemView shows it.
//
// Plugin types are written ::Vorago::..., because Krate::DSP::TestUtils has a namespace Vorago too.
// ==============================================================================

#include "controller/controller.h"
#include "parameters/component_state.h"
#include "plugin_ids.h"
#include "processor/ecosystem_frame.h"
#include "ui/ecosystem_view.h"
#include "ui/panel_sub_controller.h"
#include "update/vorago_update_config.h"

#include "ui/category_tab_bar.h"  // plugins/shared/src, like the two below
#include "ui/preset_browser_view.h"
#include "ui/preset_overlays.h"

#include "pluginterfaces/base/smartpointer.h"
#include "pluginterfaces/vst/ivstdataexchange.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include "vstgui/lib/cbuttonstate.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/controls/csegmentbutton.h"
#include "vstgui/lib/controls/ctextedit.h"
#include "vstgui/lib/cview.h"
#include "vstgui/lib/cviewcontainer.h"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <string>
#include <vector>

// LAST on purpose: it pulls <windows.h> in on Windows.
#include <editor_windows_probe.h>

namespace VoragoTest::EditorWindowsHooksDetail {

using Krate::TestSupport::EditorWindowsProbeDetail::DescriptionText;

[[nodiscard]] inline ::Vorago::Controller& asVorago(Steinberg::Vst::EditController& controller) {
    return dynamic_cast<::Vorago::Controller&>(controller);
}

// ------------------------------------------------------------------------------
// The page strip
// ------------------------------------------------------------------------------

[[nodiscard]] inline VSTGUI::CSegmentButton& pageStrip(const VSTGUI::CFrame& window) {
    std::vector<VSTGUI::CSegmentButton*> found;
    window.getChildViewsOfType<VSTGUI::CSegmentButton>(found, true);
    std::erase_if(found, [](const VSTGUI::CSegmentButton* strip) {
        return strip->getTag() != ::Vorago::UI::kPageStripTag;
    });
    REQUIRE(found.size() == 1);
    return *found.front();
}

/// As a click on the segment does.
inline void pickPage(const VSTGUI::CFrame& window, int page) {
    pageStrip(window).setSelectedSegment(static_cast<std::uint32_t>(page));
}

/// The pages that are visible, by their index: one, when all is well.
[[nodiscard]] inline std::vector<int> visiblePages(const VSTGUI::CFrame& window) {
    // The fourth child of the "editor" template in editor.uidesc holds the seven pages.
    const VSTGUI::CView* const root = window.getView(0);
    REQUIRE(root != nullptr);
    REQUIRE(root->asViewContainer() != nullptr);
    const VSTGUI::CView* const area = root->asViewContainer()->getView(3);
    REQUIRE(area != nullptr);
    const VSTGUI::CViewContainer* const pages = area->asViewContainer();
    REQUIRE(pages != nullptr);
    REQUIRE(pages->getNbViews() == static_cast<std::uint32_t>(::Vorago::UI::kVoragoPageCount));
    std::vector<int> visible;
    for (int page = 0; page < ::Vorago::UI::kVoragoPageCount; ++page) {
        if (pages->getView(static_cast<std::uint32_t>(page))->isVisible())
            visible.push_back(page);
    }
    return visible;
}

[[nodiscard]] inline std::string pageText(const VSTGUI::CFrame& window) {
    const std::vector<int> visible = visiblePages(window);
    return DescriptionText("page")
        .addEach("visible", static_cast<int>(visible.size()),
                 [&visible](int i) { return visible[static_cast<std::size_t>(i)]; })
        .add("strip", pageStrip(window).getSelectedSegment())
        .take();
}

// ------------------------------------------------------------------------------
// The preset browser
// ------------------------------------------------------------------------------

[[nodiscard]] inline bool presetBrowserIsOpen(const VSTGUI::CFrame& window) {
    const auto* const browser = Krate::Plugins::presetBrowserIn(&window);
    return browser != nullptr && browser->isOpen();
}

/// A click on the Presets button of the window.
inline void pressPresets(const VSTGUI::CFrame& window) {
    std::vector<VSTGUI::CControl*> found;
    window.getChildViewsOfType<VSTGUI::CControl>(found, true);
    std::erase_if(found, [](const VSTGUI::CControl* control) {
        return control->getTag() != ::Vorago::UI::kPresetButtonTag;
    });
    REQUIRE(found.size() == 1);
    VSTGUI::CPoint where = found.front()->getViewSize().getCenter();
    (void)found.front()->onMouseDown(where, VSTGUI::CButtonState(VSTGUI::kLButton));
}

/// The one preset of the user folder, for which the browser enables its Delete button. No event loads it, so it is
/// empty. The folder gives it its category.
inline void writeUserPreset(const Krate::TestSupport::TempPresetDirs& presets) {
    const std::filesystem::path folder = presets.user() / "Drones";
    std::filesystem::create_directories(folder);
    const std::ofstream file(folder / "Probe.vstpreset", std::ios::binary);
    REQUIRE(file.good());
}

inline void typeInto(const VSTGUI::CViewContainer& browser, std::int32_t tag, const char* text) {
    std::vector<VSTGUI::CTextEdit*> found;
    browser.getChildViewsOfType<VSTGUI::CTextEdit>(found, true);
    std::erase_if(found, [tag](const VSTGUI::CTextEdit* field) { return field->getTag() != tag; });
    INFO("the text field of the preset browser with tag " << tag);
    REQUIRE(found.size() == 1);
    found.front()->setText(text);
}

/// Opens the browser with no preset selected and a text in both of its fields: no other event moves these views. It
/// ends the same when the browser is open already.
inline void showBrowser(const VSTGUI::CFrame& window) {
    if (!presetBrowserIsOpen(window))
        pressPresets(window);
    auto* const browser = Krate::Plugins::presetBrowserIn(&window);
    REQUIRE(browser != nullptr);
    std::vector<Krate::Plugins::CategoryTabBar*> tabs;
    browser->getChildViewsOfType<Krate::Plugins::CategoryTabBar>(tabs, true);
    REQUIRE(tabs.size() == 1);
    tabs.front()->setSelectedTab(2);  // All, Init, Drones
    browser->onPresetSelected(-1);    // the tab clears the selection only when it changes
    typeInto(*browser, Krate::Plugins::kSearchFieldTag, "Probe");
    typeInto(*browser, Krate::Plugins::kSaveDialogNameFieldTag, "Probe");
}

/// Selects the user's preset in the browser. An event of its own: the browser is made with its Delete button enabled,
/// and dims it when it opens, so in one step with the opening the button would end as it began.
inline void selectPreset(const VSTGUI::CFrame& window) {
    showBrowser(window);
    Krate::Plugins::presetBrowserIn(&window)->onPresetSelected(0);
}

// ------------------------------------------------------------------------------
// Component states
// ------------------------------------------------------------------------------

/// Every parameter at `normalized`, as the processor maps and writes it.
[[nodiscard]] inline std::vector<char> stateWithAllAt(double normalized) {
    const auto packs = std::make_unique<::Vorago::OwnedStatePacks>();
    for (Steinberg::Vst::ParamID id = 0; id < ::Vorago::kLifeParamRangeEnd; ++id)
        ::Vorago::handleParamChange(packs->refs(), id, normalized);  // ignores an id that is no parameter
    Steinberg::MemoryStream stream;
    REQUIRE(::Vorago::writeComponentState(packs->refs(), &stream) == Steinberg::kResultOk);
    return {stream.getData(), stream.getData() + stream.getSize()};
}

// ------------------------------------------------------------------------------
// Processor data
// ------------------------------------------------------------------------------

/// Gives the controller its next frame, as the host's data exchange does. Each frame has contents of its own, and they
/// follow from the frame before on this controller: instances that got the same events hold the same frame.
inline void deliverEcosystemFrame(Steinberg::Vst::EditController& controller) {
    ::Vorago::Controller& vorago = asVorago(controller);
    const std::uint32_t sequence = vorago.cachedEcosystemFrame().sequence + 1;
    const float step = static_cast<float>(sequence % 8) / 16.0F;

    ::Vorago::EcosystemFrame frame;
    frame.sequence = sequence;
    frame.activeVoices = static_cast<std::uint8_t>(1 + (sequence % 6));
    frame.focusVoice = static_cast<std::uint8_t>(sequence % frame.activeVoices);
    frame.agentCount = 12;
    frame.linkCount = 6;
    frame.voiceLevel = 0.25F + step;
    frame.linkFlowScale = 0.5F + step;
    for (std::size_t i = 0; i < frame.agentCount; ++i) {
        const float place = static_cast<float>(i) / 24.0F;
        frame.agentX[i] = place + step;
        frame.agentY[i] = 1.0F - place - step;
        frame.agentGlow[i] = 0.5F + place;
        frame.agentKind[i] = static_cast<std::uint8_t>(i % 3);
        frame.agentDormant[i] = static_cast<std::uint8_t>((i + sequence) % 2);
    }
    for (std::size_t i = 0; i < frame.linkCount; ++i) {
        frame.linkA[i] = static_cast<std::uint8_t>(i);
        frame.linkB[i] = static_cast<std::uint8_t>(i + 6);
        frame.linkStrength[i] = 0.25F + step;
    }

    Steinberg::Vst::DataExchangeBlock block{};
    block.data = &frame;
    block.size = static_cast<Steinberg::uint32>(sizeof(frame));
    vorago.onDataExchangeBlocksReceived(
        static_cast<Steinberg::Vst::DataExchangeUserContextID>(::Vorago::kEcosystemFrameUserContextId), 1, &block,
        static_cast<Steinberg::TBool>(false));
}

/// What the view draws from. The fading of the links has no getter: only the view's own timer moves it.
[[nodiscard]] inline std::optional<std::string> describe(VSTGUI::CView& view) {
    const auto* const ecosystem = dynamic_cast<const ::Vorago::UI::EcosystemView*>(&view);
    if (ecosystem == nullptr)
        return std::nullopt;
    const ::Vorago::EcosystemFrame* const frame = ecosystem->frameForTest();
    if (frame == nullptr)
        return "EcosystemView without a frame";
    const auto agents = static_cast<int>(frame->agentCount);
    const auto links = static_cast<int>(frame->linkCount);
    const auto each = [](const auto& values) {
        return [&values](int i) { return values[static_cast<std::size_t>(i)]; };
    };
    return DescriptionText("EcosystemView")
        .add("sequence", frame->sequence)
        .add("voices", frame->activeVoices)
        .add("focus", frame->focusVoice)
        .add("level", frame->voiceLevel)
        .add("flow", frame->linkFlowScale)
        .addEach("x", agents, each(frame->agentX))
        .addEach("y", agents, each(frame->agentY))
        .addEach("glow", agents, each(frame->agentGlow))
        .addEach("kind", agents, each(frame->agentKind))
        .addEach("dormant", agents, each(frame->agentDormant))
        .addEach("from", links, each(frame->linkA))
        .addEach("to", links, each(frame->linkB))
        .addEach("strength", links, each(frame->linkStrength))
        .take();
}

// ------------------------------------------------------------------------------
// Pages
// ------------------------------------------------------------------------------

/// The seven pages of the strip, then the preset browser without and with a preset selected: it is shown last, because
/// it stays open.
[[nodiscard]] inline std::vector<Krate::TestSupport::EditorWindowsAction> pages() {
    constexpr std::array<const char*, ::Vorago::UI::kVoragoPageCount> kNames = {
        "Cloud", "Noise", "Resonance", "Body", "Sub / Smear", "Space", "Life"};
    std::vector<Krate::TestSupport::EditorWindowsAction> pages;
    for (int page = 0; page < ::Vorago::UI::kVoragoPageCount; ++page) {
        pages.push_back({.name = kNames[static_cast<std::size_t>(page)],
                         .perform = [page](Steinberg::Vst::EditController&, VSTGUI::CFrame& window) {
                             pickPage(window, page);
                         }});
    }
    pages.push_back({.name = "preset browser", .perform = [](Steinberg::Vst::EditController&, VSTGUI::CFrame& window) {
                         showBrowser(window);
                     }});
    pages.push_back({.name = "preset selected", .perform = [](Steinberg::Vst::EditController&, VSTGUI::CFrame& window) {
                         selectPreset(window);
                     }});
    return pages;
}

} // namespace VoragoTest::EditorWindowsHooksDetail

[[nodiscard]] inline Krate::TestSupport::EditorWindowsHooks editorWindowsHooks() {
    namespace Detail = VoragoTest::EditorWindowsHooksDetail;

    Krate::TestSupport::EditorWindowsHooks hooks;
    hooks.pluginName = ::Vorago::makeVoragoUpdateConfig().pluginName;
    hooks.uidescPath = std::string(VORAGO_RESOURCES_DIR) + "/editor.uidesc";
    hooks.make = [](const Krate::TestSupport::TempPresetDirs& presets) {
        Detail::writeUserPreset(presets);
        auto controller = Steinberg::owned(new ::Vorago::Controller());
        REQUIRE(controller->initialize(nullptr) == Steinberg::kResultOk);
        controller->replacePresetManagerForTest(presets.user(), presets.factory());
        return Steinberg::IPtr<Steinberg::Vst::EditController>(controller);
    };
    // A list goes to its first and to its last entry. So the resonance anchor is Free, then Hybrid, and the Gravity
    // knob and label are inert in the first state only.
    hooks.componentStates = {Detail::stateWithAllAt(0.2), Detail::stateWithAllAt(0.9)};
    hooks.deliveries = {{.name = "ecosystem frame", .send = Detail::deliverEcosystemFrame}};
    hooks.describe = Detail::describe;
    hooks.showsProcessorData = [](VSTGUI::CView& view) {
        return dynamic_cast<const ::Vorago::UI::EcosystemView*>(&view) != nullptr;
    };
    hooks.pages = Detail::pages();
    // Session state of one window: the other window does not change, and the host hears of no edit.
    hooks.actions = {{.name = "page",
                      .perform = [](Steinberg::Vst::EditController&, VSTGUI::CFrame& window) {
                          Detail::pickPage(window, 3);
                      },
                      .effect = Detail::pageText}};
    hooks.popups = {{.name = "preset browser",
                     .open = [](Steinberg::Vst::EditController&, VSTGUI::CFrame& window) {
                         Detail::pressPresets(window);
                     },
                     .isOpen = Detail::presetBrowserIsOpen}};
    hooks.namedViews = {"0:CViewContainer/1:CViewContainer/0:CViewContainer/9:CTextLabel"};  // the label under Gravity
    // The index is the place among the children: of the "editor" template in editor.uidesc, and of the preset browser.
    hooks.exclusions = {
        {.path = "0:CViewContainer/0:CViewContainer/1:OutlineBrowserButton#9000",
         .showsOnly = "the fixed face of the Presets button"},
        {.path = "0:CViewContainer/0:CViewContainer/12:CheckForUpdatesButton",
         .showsOnly = "the fixed face of a button"},
        {.path = "0:CViewContainer/0:CViewContainer/13:VersionLabel", .showsOnly = "the version"},
        {.path = "0:CViewContainer/4:UpdateBannerView",
         .showsOnly = "the notice of a newer version, for which no test sends a request"},
        {.path = "1:PresetBrowserView/4:OutlineBrowserButton#1", .showsOnly = "the fixed face of the Save button"},
        {.path = "1:PresetBrowserView/5:OutlineBrowserButton#3", .showsOnly = "the fixed face of the Import button"},
        {.path = "1:PresetBrowserView/7:OutlineBrowserButton#5", .showsOnly = "the fixed face of the Close button"},
        {.path = "1:PresetBrowserView/8:CViewContainer/2:OutlineBrowserButton#10",
         .showsOnly = "the fixed face of Save in the save dialog"},
        {.path = "1:PresetBrowserView/8:CViewContainer/3:OutlineBrowserButton#11",
         .showsOnly = "the fixed face of Cancel in the save dialog"},
        {.path = "1:PresetBrowserView/9:CViewContainer/2:OutlineBrowserButton#20",
         .showsOnly = "the fixed face of Delete in the delete dialog"},
        {.path = "1:PresetBrowserView/9:CViewContainer/3:OutlineBrowserButton#21",
         .showsOnly = "the fixed face of Cancel in the delete dialog"},
        {.path = "1:PresetBrowserView/10:CViewContainer/2:OutlineBrowserButton#30",
         .showsOnly = "the fixed face of Overwrite in the overwrite dialog"},
        {.path = "1:PresetBrowserView/10:CViewContainer/3:OutlineBrowserButton#31",
         .showsOnly = "the fixed face of Cancel in the overwrite dialog"}};
    return hooks;
}
