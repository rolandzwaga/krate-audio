#pragma once

// ==============================================================================
// Membrum - what the editor windows probe needs to know of this plugin (specs/krate-demo-phase27 FR-040)
// ==============================================================================
// The paths below are "<index>:<class>" from the frame down, as editor.uidesc and the overlays that didOpen adds give
// them. Page 0 of the selected-pad container is Simple, page 1 is Advanced.
// ==============================================================================

#include "controller/controller.h"
#include "dsp/body_model_type.h"
#include "dsp/exciter_type.h"
#include "dsp/pad_config.h"
#include "dsp/sound_slots.h"
#include "plugin_ids.h"
#include "preset/preset_info.h"
#include "processor/meters_block.h"
#include "state/default_kit_snapshot.h"
#include "state/state_codec.h"
#include "ui/adsr_expanded_overlay.h"
#include "ui/kit_meters_view.h"
#include "ui/membrum_buttons.h"
#include "ui/pad_grid_view.h"
#include "ui/polyphony_slider.h"
#include "ui/preset_inline_browser_view.h"
#include "ui/preset_overlays.h"

#include <editor_windows_probe.h>
#include <preset_browser_probe.h>

#include "pluginterfaces/vst/ivstmessage.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/ctextedit.h"
#include "vstgui/lib/controls/ctextlabel.h"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace MembrumEditorWindows {

[[nodiscard]] inline Membrum::Controller& asMembrum(Steinberg::Vst::EditController& controller) {
    return dynamic_cast<Membrum::Controller&>(controller);
}

// ------------------------------------------------------------------------------
// The controller
// ------------------------------------------------------------------------------

/// The processor's end of the connection. It takes every message: a preset load tells the processor first, and the
/// controller shows nothing of a preset that the processor refused.
class AcceptingProcessorPeer final : public Steinberg::Vst::IConnectionPoint {
public:
    Steinberg::tresult PLUGIN_API connect(IConnectionPoint* /*other*/) override { return Steinberg::kResultOk; }
    Steinberg::tresult PLUGIN_API disconnect(IConnectionPoint* /*other*/) override { return Steinberg::kResultOk; }
    Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage* /*message*/) override {
        return Steinberg::kResultOk;
    }
    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID /*iid*/, void** obj) override {
        *obj = nullptr;
        return Steinberg::kNoInterface;
    }
    Steinberg::uint32 PLUGIN_API addRef() override { return 1; }
    Steinberg::uint32 PLUGIN_API release() override { return 1; }
};

[[nodiscard]] inline Steinberg::IPtr<Steinberg::Vst::EditController> makeController(
    const Krate::TestSupport::TempPresetDirs& presets) {
    // Both hold nothing of a controller and count no references, so all controllers share them.
    static Steinberg::Vst::HostApplication host;
    static AcceptingProcessorPeer processor;

    auto controller = Steinberg::owned(new Membrum::Controller());
    REQUIRE(controller->initialize(&host) == Steinberg::kResultOk);
    REQUIRE(controller->connect(&processor) == Steinberg::kResultOk);
    controller->kitPresetManagerForTest(presets.user(), presets.factory());
    controller->padPresetManagerForTest(presets.user(), presets.factory());
    return Steinberg::IPtr<Steinberg::Vst::EditController>(controller);
}

// ------------------------------------------------------------------------------
// Two kits that differ in every control
// ------------------------------------------------------------------------------

/// The default kit with the pitch envelope of every pad on, so "Size" does not set the pitch.
[[nodiscard]] inline Membrum::State::KitSnapshot firstKit() {
    Membrum::State::KitSnapshot kit = Membrum::State::makeDefaultKitSnapshot();
    for (Membrum::State::PadSnapshot& pad : kit.pads)
        pad.sound[Membrum::kSlotTSPitchEnvTime] = 0.3;
    return kit;
}

/// Another selected pad, and other values for every field; the pitch envelope of every pad off.
[[nodiscard]] inline Membrum::State::KitSnapshot secondKit() {
    constexpr int kExciters = static_cast<int>(Membrum::ExciterType::kCount);
    constexpr int kBodies = static_cast<int>(Membrum::BodyModelType::kCount);
    constexpr std::size_t kOutputs = 16;  // Main, Aux 1 to Aux 15
    constexpr std::size_t kChokes = 9;    // None, CG1 to CG8

    Membrum::State::KitSnapshot kit = Membrum::State::makeDefaultKitSnapshot();
    for (std::size_t i = 0; i < kit.pads.size(); ++i) {
        Membrum::State::PadSnapshot& pad = kit.pads[i];
        pad.exciterType = static_cast<Membrum::ExciterType>((static_cast<int>(pad.exciterType) + 1) % kExciters);
        pad.bodyModel = static_cast<Membrum::BodyModelType>((static_cast<int>(pad.bodyModel) + 1) % kBodies);
        for (double& value : pad.sound)
            value = value < 0.5 ? value + 0.25 : value - 0.25;
        pad.sound[Membrum::kSlotTSPitchEnvTime] = 0.0;
        pad.sound[Membrum::kSlotTSPitchEnvKneeEnabled] = 1.0;
        pad.sound[Membrum::kSlotMorphEnabled] = 1.0;
        pad.sound[Membrum::kSlotSecondaryEnabled] = 1.0;
        pad.sound[Membrum::kSlotEnabled] = i % 4 == 0 ? 0.0 : 1.0;
        pad.chokeGroup = static_cast<std::uint8_t>(i % kChokes);
        pad.outputBus = static_cast<std::uint8_t>(i % kOutputs);
        pad.couplingAmount = 0.8;
        pad.macros.fill(0.75);
    }
    kit.maxPolyphony = 12;
    kit.voiceStealingPolicy = 2;
    kit.globalCoupling = 0.6;
    kit.snareBuzz = 0.4;
    kit.tomResonance = 0.7;
    kit.couplingDelayMs = 1.6;
    kit.selectedPadIndex = 19;  // on Aux 3
    kit.masterGainNorm = 0.75;
    return kit;
}

[[nodiscard]] inline std::vector<char> bytesOf(Steinberg::MemoryStream& stream) {
    return {stream.getData(), stream.getData() + stream.getSize()};
}

[[nodiscard]] inline std::vector<char> kitBytes(const Membrum::State::KitSnapshot& kit) {
    Steinberg::MemoryStream stream;
    REQUIRE(Membrum::State::writeKitBlob(&stream, kit) == Steinberg::kResultOk);
    return bytesOf(stream);
}

[[nodiscard]] inline std::vector<char> padBytes(const Membrum::State::PadSnapshot& pad) {
    Steinberg::MemoryStream stream;
    REQUIRE(Membrum::State::writePadPresetBlob(
                &stream, {.exciterType = pad.exciterType, .bodyModel = pad.bodyModel, .sound = pad.sound}) ==
            Steinberg::kResultOk);
    return bytesOf(stream);
}

/// The kit as version 6 wrote it, before the strike ceiling: the same layout without the sound slots from Body Trim on
/// (state_codec.h). Only for such a kit does the processor send body trims.
[[nodiscard]] inline std::vector<char> kitBytesBeforeCeiling(const Membrum::State::KitSnapshot& kit) {
    constexpr auto kHeader = static_cast<std::ptrdiff_t>(3 * sizeof(Steinberg::int32));
    constexpr auto kKept = static_cast<std::ptrdiff_t>((2 * sizeof(Steinberg::int32)) +
                                                       (Membrum::State::kBodyTrimSoundSlot * sizeof(double)));
    constexpr auto kDropped = static_cast<std::ptrdiff_t>(
        (Membrum::kSoundSlotCount - Membrum::State::kBodyTrimSoundSlot) * sizeof(double));
    constexpr std::ptrdiff_t kRouting = 2;  // choke group and output bus

    const std::vector<char> now = kitBytes(kit);
    std::vector<char> before;
    auto at = now.begin();
    const auto keep = [&before, &at](std::ptrdiff_t count) {
        before.insert(before.end(), at, at + count);
        at += count;
    };
    keep(kHeader);
    for (std::size_t pad = 0; pad < kit.pads.size(); ++pad) {
        keep(kKept);
        at += kDropped;
        keep(kRouting);
    }
    before.insert(before.end(), at, now.end());
    before.front() = 6;  // the version, little-endian
    return before;
}

// ------------------------------------------------------------------------------
// The processor data
// ------------------------------------------------------------------------------

inline void sendMeters(Steinberg::Vst::EditController& controller, Membrum::MetersBlock meters) {
    Steinberg::Vst::DataExchangeBlock block{};
    block.data = &meters;
    block.size = static_cast<Steinberg::uint32>(sizeof(meters));
    asMembrum(controller).onDataExchangeBlocksReceived(Membrum::kMetersDataExchangeUserContextId, 1, &block, 0);
}

/// Every bus is active, so the Output Bus selector has no warning.
[[nodiscard]] inline Membrum::MetersBlock loudMeters() {
    Membrum::MetersBlock meters;
    meters.peakL = 0.8F;
    meters.peakR = 0.6F;
    meters.activeVoices = 7;
    meters.cpuPermille = 370;
    for (std::size_t pad = 0; pad < std::size(meters.padGlowBuckets); ++pad)
        meters.padGlowBuckets[pad] = static_cast<std::uint8_t>(pad);
    meters.busActiveMask = 0xFFFF;
    return meters;
}

/// Without it the labels would keep one text for the whole run, and a frozen label would look right. Only Main is
/// active.
[[nodiscard]] inline Membrum::MetersBlock quietMeters() {
    Membrum::MetersBlock meters;
    meters.activeVoices = 1;
    meters.cpuPermille = 40;
    return meters;
}

[[nodiscard]] inline Krate::Plugins::PresetInfo presetNamed(const std::string& name) {
    Krate::Plugins::PresetInfo info;
    info.name = name;
    info.path = name + ".vstpreset";
    return info;
}

inline void loadKitPreset(Steinberg::Vst::EditController& controller, std::vector<char> bytes) {
    Steinberg::MemoryStream stream(bytes.data(), static_cast<Steinberg::TSize>(bytes.size()));
    REQUIRE(asMembrum(controller).kitPresetLoadProvider(&stream, presetNamed("Probe Kit")));
}

inline void loadPadPreset(Steinberg::Vst::EditController& controller, std::vector<char> bytes) {
    Steinberg::MemoryStream stream(bytes.data(), static_cast<Steinberg::TSize>(bytes.size()));
    REQUIRE(asMembrum(controller).padPresetLoadProvider(&stream, presetNamed("Probe Pad")));
}

/// A preset without bytes is refused; the next tick says so in the status label.
inline void refusePreset(Steinberg::Vst::EditController& controller) {
    Steinberg::MemoryStream empty;
    REQUIRE_FALSE(asMembrum(controller).kitPresetLoadProvider(&empty, presetNamed("Refused")));
}

/// A kit from before the ceiling, then the trims that the processor measured for it.
inline void sendBodyTrims(Steinberg::Vst::EditController& controller, std::vector<char> kitBeforeCeiling) {
    Steinberg::MemoryStream stream(kitBeforeCeiling.data(), static_cast<Steinberg::TSize>(kitBeforeCeiling.size()));
    Membrum::State::KitSnapshot kit;
    REQUIRE(Membrum::State::readComponentState(&stream, kit) == Steinberg::kResultOk);
    REQUIRE(kit.savedBeforeCeiling);
    REQUIRE(stream.seek(0, Steinberg::IBStream::kIBSeekSet, nullptr) == Steinberg::kResultOk);
    REQUIRE(asMembrum(controller).kitPresetLoadProvider(&stream));

    std::array<double, Membrum::kNumPads> trims{};
    trims.fill(0.7);
    auto message = Steinberg::owned(new Steinberg::Vst::HostMessage());
    message->setMessageID("BodyTrimMigrated");
    Steinberg::Vst::IAttributeList* attributes = message->getAttributes();
    REQUIRE(attributes != nullptr);
    const auto key = static_cast<Steinberg::int64>(Membrum::State::bodyTrimMigrationKey(kit));
    REQUIRE(attributes->setInt("key", key) == Steinberg::kResultOk);
    REQUIRE(attributes->setInt("mask", 0xFFFFFFFF) == Steinberg::kResultOk);
    REQUIRE(attributes->setBinary("trims", trims.data(), static_cast<Steinberg::uint32>(sizeof(trims))) ==
            Steinberg::kResultOk);
    REQUIRE(asMembrum(controller).notify(message) == Steinberg::kResultOk);
}

/// "meters" comes first: the short case sends only the first one.
[[nodiscard]] inline std::vector<Krate::TestSupport::EditorWindowsDelivery> deliveries() {
    using Steinberg::Vst::EditController;
    return {{.name = "meters", .send = [](EditController& controller) { sendMeters(controller, loudMeters()); }},
            {.name = "quiet meters", .send = [](EditController& controller) { sendMeters(controller, quietMeters()); }},
            {.name = "kit preset",
             .send = [bytes = kitBytes(firstKit())](EditController& controller) { loadKitPreset(controller, bytes); }},
            {.name = "pad preset",
             .send = [bytes = padBytes(secondKit().pads.front())](
                         EditController& controller) { loadPadPreset(controller, bytes); }},
            {.name = "refused preset", .send = refusePreset},
            {.name = "body trims", .send = [bytes = kitBytesBeforeCeiling(secondKit())](EditController& controller) {
                 sendBodyTrims(controller, bytes);
             }}};
}

// ------------------------------------------------------------------------------
// What the views show
// ------------------------------------------------------------------------------

[[nodiscard]] inline std::string describeGrid(Membrum::UI::PadGridView& grid) {
    // Its own timer, which only an attached grid has, takes the glow from the controller.
    grid.pollGlow();
    const auto ofPad = [&grid](auto text) {
        return [&grid, text](int pad) {
            const Membrum::PadConfig* const config = grid.padConfigFor(pad);
            return config != nullptr ? text(*config) : std::string();
        };
    };
    return Krate::TestSupport::EditorWindowsProbeDetail::DescriptionText("PadGridView")
        .add("selected", grid.selectedPadIndex())
        .addEach("enabled", Membrum::kNumPads, [&grid](int pad) { return grid.padEnabled(pad); })
        .addEach("category", Membrum::kNumPads,
                 ofPad([](const Membrum::PadConfig& pad) { return Membrum::UI::categoryGlyphForConfig(pad); }))
        .addEach("choke", Membrum::kNumPads, ofPad([](const Membrum::PadConfig& pad) {
                     return Membrum::UI::chokeGroupIndicatorText(pad.chokeGroup);
                 }))
        .addEach("bus", Membrum::kNumPads, ofPad([](const Membrum::PadConfig& pad) {
                     return Membrum::UI::outputBusIndicatorText(pad.outputBus);
                 }))
        .addEach("glow", Membrum::kNumPads, [&grid](int pad) { return grid.glowBucketForPad(pad); })
        .take();
}

[[nodiscard]] inline std::optional<std::string> describeView(VSTGUI::CView& view) {
    using Krate::TestSupport::EditorWindowsProbeDetail::DescriptionText;
    if (auto* grid = dynamic_cast<Membrum::UI::PadGridView*>(&view))
        return describeGrid(*grid);
    if (const auto* meters = dynamic_cast<const Membrum::UI::KitMetersView*>(&view)) {
        return DescriptionText("KitMetersView")
            .add("left", meters->peakLForTest())
            .add("right", meters->peakRForTest())
            .take();
    }
    if (const auto* browser = dynamic_cast<const Membrum::UI::InlinePresetBrowserView*>(&view)) {
        return DescriptionText("InlinePresetBrowserView")
            .add("name", browser->currentPresetName())
            .add("path", browser->currentPresetPath().generic_string())
            .take();
    }
    // It draws its value alone, and the value is a record of its own.
    if (dynamic_cast<const Membrum::UI::PolyphonySliderView*>(&view) != nullptr)
        return DescriptionText("PolyphonySliderView").take();
    if (dynamic_cast<const Membrum::UI::IconExpandActionButton*>(&view) != nullptr)
        return DescriptionText("IconExpandActionButton").take();
    return std::nullopt;
}

/// The meters, the two readouts below them and the line about a refused preset. The pad grid is not one of them: it
/// shows parameters too.
[[nodiscard]] inline bool showsProcessorData(VSTGUI::CView& view) {
    if (dynamic_cast<const Membrum::UI::KitMetersView*>(&view) != nullptr)
        return true;
    const auto* label = dynamic_cast<const VSTGUI::CTextLabel*>(&view);
    if (label == nullptr)
        return false;
    const std::string& text = label->getText().getString();
    // The status label is empty most of the time, so its place tells it (editor.uidesc, "PresetStatus").
    return text.starts_with("CPU") || text.starts_with("ActiveVoices") ||
           label->getViewSize() == VSTGUI::CRect(8, 610, 232, 624);
}

// ------------------------------------------------------------------------------
// The overlays
// ------------------------------------------------------------------------------

inline constexpr std::size_t kKit = 0;  ///< which preset browser or save dialog of a window, in the order of didOpen
inline constexpr std::size_t kPad = 1;

/// Presses "Expand" of the filter envelope, which only the Advanced page has.
inline void expandFilterEnvelope(Steinberg::Vst::EditController& controller, VSTGUI::CFrame& window) {
    controller.setParamNormalized(Membrum::kUiModeId, 1.0);
    Krate::TestSupport::EditorWindowsProbeDetail::flushUpdates();
    Krate::TestSupport::EditorWindowsProbeDetail::followControls(window);
    std::vector<Membrum::UI::IconExpandActionButton*> buttons;
    window.getChildViewsOfType<Membrum::UI::IconExpandActionButton>(buttons, true);
    REQUIRE(buttons.size() == 1);
    Krate::TestSupport::PresetBrowserProbeDetail::press(*buttons.front());
}

[[nodiscard]] inline std::string filterEnvelopeOverlay(VSTGUI::CFrame& window) {
    const auto* overlay = Krate::Plugins::overlayIn<Krate::Plugins::ADSRExpandedOverlayView>(&window);
    if (overlay == nullptr)
        return "no overlay";
    return overlay->isOpen() ? "overlay open" : "overlay closed";
}

inline void pressBrowse(VSTGUI::CFrame& window, std::size_t which) {
    std::vector<VSTGUI::CView*> buttons;
    Krate::TestSupport::PresetBrowserProbeDetail::collectButtons(window, "Browse", buttons);
    REQUIRE(buttons.size() == 2);
    Krate::TestSupport::PresetBrowserProbeDetail::press(*buttons[which]);
}

[[nodiscard]] inline bool isBrowserOpen(VSTGUI::CFrame& window, std::size_t which) {
    const auto* browser = Krate::Plugins::presetBrowserIn(&window, which);
    return browser != nullptr && browser->isOpen();
}

/// No button of the editor opens them, so the test calls the dialog itself.
inline void openSaveDialog(VSTGUI::CFrame& window, std::size_t which, const std::string& category) {
    auto* dialog = Krate::Plugins::overlayIn<Krate::Plugins::SavePresetDialogView>(&window, which);
    REQUIRE(dialog != nullptr);
    dialog->open(category);
}

[[nodiscard]] inline bool isSaveDialogOpen(VSTGUI::CFrame& window, std::size_t which) {
    const auto* dialog = Krate::Plugins::overlayIn<Krate::Plugins::SavePresetDialogView>(&window, which);
    return dialog != nullptr && dialog->isOpen();
}

/// Every overlay open, each on something else than what it starts with. One page and not five, because each page gets
/// all parameters again.
inline void openEveryOverlay(Steinberg::Vst::EditController& /*controller*/, VSTGUI::CFrame& window) {
    const std::array<const char*, 2> categories{"Percussive", "Snare"};  // of the kits, of the pads
    for (const std::size_t which : {kKit, kPad}) {
        auto* browser = Krate::Plugins::presetBrowserIn(&window, which);
        REQUIRE(browser != nullptr);
        browser->open(categories.at(which));
        openSaveDialog(window, which, categories.at(which));
    }
    std::vector<VSTGUI::CTextEdit*> fields;  // the search and the name fields; the editor itself has none
    window.getChildViewsOfType<VSTGUI::CTextEdit>(fields, true);
    for (VSTGUI::CTextEdit* field : fields)
        field->setText("Probe");
    // A window that has none is what the comparison is to find, so it is no error here.
    if (auto* overlay = Krate::Plugins::overlayIn<Krate::Plugins::ADSRExpandedOverlayView>(&window))
        overlay->open();
}

[[nodiscard]] inline std::vector<Krate::TestSupport::EditorWindowsPopup> popups() {
    using Steinberg::Vst::EditController;
    using VSTGUI::CFrame;
    return {{.name = "kit preset browser",
             .open = [](EditController&, CFrame& window) { pressBrowse(window, kKit); },
             .isOpen = [](CFrame& window) { return isBrowserOpen(window, kKit); }},
            {.name = "pad preset browser",
             .open = [](EditController&, CFrame& window) { pressBrowse(window, kPad); },
             .isOpen = [](CFrame& window) { return isBrowserOpen(window, kPad); }},
            {.name = "kit save dialog",
             .open = [](EditController&, CFrame& window) { openSaveDialog(window, kKit, "Acoustic"); },
             .isOpen = [](CFrame& window) { return isSaveDialogOpen(window, kKit); }},
            {.name = "pad save dialog",
             .open = [](EditController&, CFrame& window) { openSaveDialog(window, kPad, "Kick"); },
             .isOpen = [](CFrame& window) { return isSaveDialogOpen(window, kPad); }},
            {.name = "filter envelope overlay",
             .open = expandFilterEnvelope,
             .isOpen = [](CFrame& window) { return filterEnvelopeOverlay(window) == "overlay open"; }}};
}

// ------------------------------------------------------------------------------
// Paths
// ------------------------------------------------------------------------------

inline constexpr const char* kSimplePage =
    "0:CViewContainer/1:CViewContainer/0:UIViewSwitchContainer[0]/0:CViewContainer/";
inline constexpr const char* kAdvancedPage =
    "0:CViewContainer/1:CViewContainer/0:UIViewSwitchContainer[1]/0:CViewContainer/";
inline constexpr const char* kKitColumn = "0:CViewContainer/2:CViewContainer/";

/// The untagged VSTGUI labels that the controller writes or dims.
[[nodiscard]] inline std::vector<std::string> namedViews() {
    const std::string simple = kSimplePage;
    const std::string advanced = kAdvancedPage;
    const std::string kits = kKitColumn;
    return {simple + "15:CTextLabel",                             // "Size"
            advanced + "13:CTextLabel",                           // "Dur"
            advanced + "37:CTextLabel",                           // "Size"
            kits + "5:InlinePresetBrowserView/0:CTextLabel",      // the name of the kit preset
            kits + "7:InlinePresetBrowserView/0:CTextLabel",      // the name of the pad preset
            kits + "12:CTextLabel",                               // "ActiveVoices: ..."
            kits + "28:CTextLabel",                               // "CPU: ..."
            kits + "29:CTextLabel"};                              // the line about a refused preset
}

[[nodiscard]] inline std::vector<Krate::TestSupport::EditorWindowsExclusion> exclusions() {
    std::vector<Krate::TestSupport::EditorWindowsExclusion> all;
    const auto exclude = [&all](const std::string& path, const std::string& showsOnly) {
        all.push_back({.path = path, .showsOnly = showsOnly});
    };
    const auto excludeFieldsets = [&exclude](const char* parent, const std::vector<int>& indices) {
        for (const int index : indices)
            exclude(parent + std::to_string(index) + ":FieldsetContainer", "a frame with a fixed title");
    };
    const auto excludeButton = [&exclude](const std::string& path, const std::string& face) {
        exclude(path, "the fixed face \"" + face + '"');
    };

    excludeFieldsets(kSimplePage, {1, 12, 23, 25, 32});
    excludeFieldsets(kAdvancedPage, {1, 10, 16, 33, 68, 91, 112, 116});
    excludeFieldsets(kKitColumn, {1, 4, 6, 8, 13, 26});

    // Each page has a mode button of its own, which names the other page.
    excludeButton(std::string(kSimplePage) + "0:OutlineActionButton", "Advanced");
    excludeButton(std::string(kAdvancedPage) + "0:OutlineActionButton", "Simple");
    exclude(std::string(kAdvancedPage) + "82:IconExpandActionButton",
            "the fixed icon that expands the filter envelope");

    const std::string kits = kKitColumn;
    for (const char* browser : {"5:InlinePresetBrowserView/", "7:InlinePresetBrowserView/"}) {
        excludeButton(kits + browser + "1:OutlineActionButton", "<");
        excludeButton(kits + browser + "2:OutlineActionButton", ">");
        excludeButton(kits + browser + "3:OutlineActionButton", "Browse");
    }
    excludeButton(kits + "30:CheckForUpdatesButton", "Check for Updates");
    exclude(kits + "31:VersionLabel", "the version of the plugin");
    // Hidden until a request finds a newer version, and no request may leave a test. Shared_UpdateBannersInEveryWindow
    // (plugins/shared/tests/test_editor_windows.cpp) shows a found version in every window.
    exclude("0:CViewContainer/3:UpdateBannerView", "the notice of a newer version, hidden as long as none was found");

    // The overlays, in the order in which didOpen adds them. "Delete" is not here: it dims when no preset is selected.
    for (const char* browser : {"1:PresetBrowserView/", "3:PresetBrowserView/"}) {
        const std::string path = browser;
        excludeButton(path + "4:OutlineBrowserButton", "Save");
        excludeButton(path + "5:OutlineBrowserButton", "Import...");
        excludeButton(path + "7:OutlineBrowserButton", "Close");
        excludeButton(path + "8:CViewContainer/2:OutlineBrowserButton", "Save");
        excludeButton(path + "8:CViewContainer/3:OutlineBrowserButton", "Cancel");
        excludeButton(path + "9:CViewContainer/2:OutlineBrowserButton", "Delete");
        excludeButton(path + "9:CViewContainer/3:OutlineBrowserButton", "Cancel");
        excludeButton(path + "10:CViewContainer/2:OutlineBrowserButton", "Overwrite");
        excludeButton(path + "10:CViewContainer/3:OutlineBrowserButton", "Cancel");
    }
    for (const char* dialog : {"2:SavePresetDialogView/", "4:SavePresetDialogView/"}) {
        const std::string path = dialog;
        excludeButton(path + "0:CViewContainer/4:OutlineBrowserButton", "Save");
        excludeButton(path + "0:CViewContainer/5:OutlineBrowserButton", "Cancel");
    }
    excludeButton("5:ADSRExpandedOverlayView/1:OutlineActionButton", "Close");
    return all;
}

} // namespace MembrumEditorWindows

[[nodiscard]] inline Krate::TestSupport::EditorWindowsHooks editorWindowsHooks() {
    namespace Windows = MembrumEditorWindows;
    Krate::TestSupport::EditorWindowsHooks hooks;
    hooks.pluginName = "Membrum";
    hooks.templateName = "EditorDefault";
    hooks.uidescPath = std::string(MEMBRUM_RESOURCES_DIR) + "/editor.uidesc";
    hooks.make = Windows::makeController;
    hooks.componentStates = {Windows::kitBytes(Windows::firstKit()), Windows::kitBytes(Windows::secondKit())};
    hooks.deliveries = Windows::deliveries();
    hooks.tick = [](Steinberg::Vst::EditController& controller) { Windows::asMembrum(controller).uiTickForTest(); };
    hooks.describe = Windows::describeView;
    hooks.showsProcessorData = Windows::showsProcessorData;
    hooks.pages = {{.name = "overlays", .perform = Windows::openEveryOverlay}};
    hooks.actions = {{.name = "expand filter envelope",
                      .perform = Windows::expandFilterEnvelope,
                      .effect = Windows::filterEnvelopeOverlay}};
    hooks.popups = Windows::popups();
    hooks.namedViews = Windows::namedViews();
    hooks.exclusions = Windows::exclusions();
    return hooks;
}
