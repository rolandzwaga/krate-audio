// ==============================================================================
// Controller: Preset Browser & Preset Loading
// ==============================================================================
// Extracted from controller.cpp - handles preset browser open/close methods,
// createCustomView(), loadComponentStateWithNotify() (the preset browser's
// load), and the button classes used by createCustomView().
// ==============================================================================

#include "controller.h"
#include "ui/adsr_expanded_overlay.h"
#include "plugin_ids.h"
#include "version.h"
#include "preset/ruinae_preset_config.h"
#include "preset/preset_state_transport.h"
#include "ui/preset_browser_view.h"
#include "ui/save_preset_dialog_view.h"
#include "ui/mod_matrix_grid.h"
#include "ui/update_banner_view.h"
#include "ui/zoom_control_view.h"
#include "ui/outline_button.h"
#include "vstgui/uidescription/uiattributes.h"

// Parameter pack headers (for applyXxxParamsToController)
#include "parameters/global_params.h"
#include "parameters/osc_a_params.h"
#include "parameters/osc_b_params.h"
#include "parameters/mixer_params.h"
#include "parameters/filter_params.h"
#include "parameters/distortion_params.h"
#include "parameters/trance_gate_params.h"
#include "parameters/amp_env_params.h"
#include "parameters/filter_env_params.h"
#include "parameters/mod_env_params.h"
#include "parameters/lfo1_params.h"
#include "parameters/lfo2_params.h"
#include "parameters/chaos_mod_params.h"
#include "parameters/mod_matrix_params.h"
#include "parameters/global_filter_params.h"
#include "parameters/delay_params.h"
#include "parameters/fx_enable_params.h"
#include "parameters/reverb_params.h"
#include "parameters/phaser_params.h"
#include "parameters/flanger_params.h"
#include "parameters/chorus_params.h"
#include "parameters/harmonizer_params.h"
#include "parameters/mono_mode_params.h"
#include "parameters/macro_params.h"
#include "parameters/rungler_params.h"
#include "parameters/settings_params.h"
#include "parameters/env_follower_params.h"
#include "parameters/sample_hold_params.h"
#include "parameters/random_params.h"
#include "parameters/pitch_follower_params.h"
#include "parameters/transient_params.h"
#include "parameters/voice_lfo_params.h"
#include "parameters/arpeggiator_params.h"
#include "parameters/component_state.h"

#include "pluginterfaces/base/ibstream.h"
#include "vstgui/lib/controls/coptionmenu.h"
#include "vstgui/lib/controls/ioptionmenulistener.h"

#include <cstring>

namespace {

// COptionMenu subclass that escapes "&" -> "&&" only for the Win32 popup menu,
// which interprets "&" as an accelerator prefix. The label and macOS/Linux popups
// use the raw string directly, so we store single "&" and only escape around popup.
class FixedOptionMenu : public VSTGUI::COptionMenu,
                        public VSTGUI::OptionMenuListenerAdapter {
public:
    using COptionMenu::COptionMenu;

    bool attached(VSTGUI::CView* parent) override {
        if (COptionMenu::attached(parent)) {
            registerOptionMenuListener(this);
            return true;
        }
        return false;
    }

    bool removed(VSTGUI::CView* parent) override {
        unregisterOptionMenuListener(this);
        return COptionMenu::removed(parent);
    }

#ifdef _WIN32
    void onOptionMenuPrePopup(VSTGUI::COptionMenu* menu) override {
        // Escape "&" -> "&&" so Win32 HMENU shows literal ampersand
        for (auto& item : *menu->getItems()) {
            auto title = item->getTitle().getString();
            std::string::size_type pos = 0;
            bool modified = false;
            while ((pos = title.find('&', pos)) != std::string::npos) {
                title.insert(pos, 1, '&');
                pos += 2;
                modified = true;
            }
            if (modified)
                item->setTitle(VSTGUI::UTF8String(title));
        }
    }

    void onOptionMenuPostPopup(VSTGUI::COptionMenu* menu) override {
        // Restore "&&" -> "&" after popup closes
        for (auto& item : *menu->getItems()) {
            auto title = item->getTitle().getString();
            std::string::size_type pos = 0;
            bool modified = false;
            while ((pos = title.find("&&", pos)) != std::string::npos) {
                title.erase(pos, 1);
                pos += 1;
                modified = true;
            }
            if (modified)
                item->setTitle(VSTGUI::UTF8String(title));
        }
    }
#endif
};

// Shared dark-theme outline button base (CView + virtual onClick()).
using Krate::Plugins::OutlineButton;

class PresetBrowserButton : public OutlineButton {
public:
    PresetBrowserButton(const VSTGUI::CRect& size, Ruinae::Controller* controller)
        : OutlineButton(size, "Presets", VSTGUI::CColor(64, 64, 72))
        , controller_(controller) {}
protected:
    void onClick() override {
        if (controller_) controller_->openPresetBrowser();
    }
private:
    Ruinae::Controller* controller_ = nullptr;
};

class SavePresetButton : public OutlineButton {
public:
    SavePresetButton(const VSTGUI::CRect& size, Ruinae::Controller* controller)
        : OutlineButton(size, "Save", VSTGUI::CColor(64, 64, 72))
        , controller_(controller) {}
protected:
    void onClick() override {
        if (controller_) controller_->openSavePresetDialog();
    }
private:
    Ruinae::Controller* controller_ = nullptr;
};

class ArpPresetBrowserButton : public OutlineButton {
public:
    ArpPresetBrowserButton(const VSTGUI::CRect& size, Ruinae::Controller* controller)
        : OutlineButton(size, "Presets", VSTGUI::CColor(200, 120, 80))
        , controller_(controller) {}
protected:
    void onClick() override {
        if (controller_) controller_->openArpPresetBrowser();
    }
private:
    Ruinae::Controller* controller_ = nullptr;
};

class ArpSavePresetButton : public OutlineButton {
public:
    ArpSavePresetButton(const VSTGUI::CRect& size, Ruinae::Controller* controller)
        : OutlineButton(size, "Save", VSTGUI::CColor(200, 120, 80))
        , controller_(controller) {}
protected:
    void onClick() override {
        if (controller_) controller_->openArpSavePresetDialog();
    }
private:
    Ruinae::Controller* controller_ = nullptr;
};

class ADSRExpandButton : public OutlineButton {
public:
    ADSRExpandButton(const VSTGUI::CRect& size, Ruinae::Controller* controller,
                     Ruinae::Controller::EnvelopeType envType,
                     const VSTGUI::CColor& frameColor)
        : OutlineButton(size, "Expand", frameColor)
        , controller_(controller)
        , envType_(envType) {}
protected:
    void onClick() override {
        if (controller_) controller_->openAdsrExpandedOverlay(envType_);
    }
private:
    Ruinae::Controller* controller_ = nullptr;
    Ruinae::Controller::EnvelopeType envType_;
};

} // anonymous namespace

namespace Ruinae {

// ==============================================================================
// Preset Browser Methods (Spec 083)
// ==============================================================================

void Controller::openPresetBrowser() {
    if (presetBrowserView_ && !presetBrowserView_->isOpen()) {
        // Close ARP browser if open (mutual exclusion)
        closeArpPresetBrowser();
        presetBrowserView_->open();
    }
}

void Controller::closePresetBrowser() {
    if (presetBrowserView_ && presetBrowserView_->isOpen()) {
        presetBrowserView_->close();
    }
}

void Controller::openArpPresetBrowser() {
    if (arpPresetBrowserView_ && !arpPresetBrowserView_->isOpen()) {
        // Close synth browser if open (mutual exclusion)
        closePresetBrowser();
        arpPresetBrowserView_->open();
    }
}

void Controller::closeArpPresetBrowser() {
    if (arpPresetBrowserView_ && arpPresetBrowserView_->isOpen()) {
        arpPresetBrowserView_->close();
    }
}

void Controller::openArpSavePresetDialog() {
    if (arpPresetBrowserView_ && !arpPresetBrowserView_->isOpen()) {
        closePresetBrowser();
        arpPresetBrowserView_->openWithSaveDialog("Arp User");
    }
}

void Controller::openSavePresetDialog() {
    if (savePresetDialogView_ && !savePresetDialogView_->isOpen()) {
        savePresetDialogView_->open("Pads");
    }
}

// ==============================================================================
// Custom View Factory (preset buttons + FixedOptionMenu)
// ==============================================================================

VSTGUI::CView* Controller::createCustomView(
    VSTGUI::UTF8StringPtr name,
    const VSTGUI::UIAttributes& attributes,
    const VSTGUI::IUIDescription* /*description*/,
    VSTGUI::VST3Editor* editor) {

    // Preset Browser Button (Spec 083)
    if (std::strcmp(name, "PresetBrowserButton") == 0) {
        VSTGUI::CPoint origin(0, 0);
        VSTGUI::CPoint size(80, 25);
        attributes.getPointAttribute("origin", origin);
        attributes.getPointAttribute("size", size);
        VSTGUI::CRect rect(origin.x, origin.y, origin.x + size.x, origin.y + size.y);
        return new PresetBrowserButton(rect, this);
    }

    // ARP Preset Browser Button
    if (std::strcmp(name, "ArpPresetBrowserButton") == 0) {
        VSTGUI::CPoint origin(0, 0);
        VSTGUI::CPoint size(80, 18);
        attributes.getPointAttribute("origin", origin);
        attributes.getPointAttribute("size", size);
        VSTGUI::CRect rect(origin.x, origin.y, origin.x + size.x, origin.y + size.y);
        return new ArpPresetBrowserButton(rect, this);
    }

    // ARP Save Preset Button
    if (std::strcmp(name, "ArpSavePresetButton") == 0) {
        VSTGUI::CPoint origin(0, 0);
        VSTGUI::CPoint size(50, 18);
        attributes.getPointAttribute("origin", origin);
        attributes.getPointAttribute("size", size);
        VSTGUI::CRect rect(origin.x, origin.y, origin.x + size.x, origin.y + size.y);
        return new ArpSavePresetButton(rect, this);
    }

    // Save Preset Button (Spec 083)
    if (std::strcmp(name, "SavePresetButton") == 0) {
        VSTGUI::CPoint origin(0, 0);
        VSTGUI::CPoint size(60, 25);
        attributes.getPointAttribute("origin", origin);
        attributes.getPointAttribute("size", size);
        VSTGUI::CRect rect(origin.x, origin.y, origin.x + size.x, origin.y + size.y);
        return new SavePresetButton(rect, this);
    }

    // Mod source dropdown: COptionMenu subclass that unescapes && in closed label
    if (std::strcmp(name, "ModSourceDropdown") == 0) {
        VSTGUI::CPoint origin(0, 0);
        VSTGUI::CPoint size(160, 22);
        attributes.getPointAttribute("origin", origin);
        attributes.getPointAttribute("size", size);
        VSTGUI::CRect rect(origin.x, origin.y, origin.x + size.x, origin.y + size.y);
        return new FixedOptionMenu(rect, nullptr, -1);
    }

    // The update banner, the manual check button and the version label: the shared
    // views every Krate editor carries.
    if (auto* shared = Krate::Plugins::createSharedEditorView(
            name, attributes, updateChecker_.get(), VERSION_STR, updateBannerView_)) {
        return shared;
    }

    // The editor zoom segment button (specs/ui-zoom), in the top bar right of Save.
    if (auto* zoom = Krate::Plugins::createZoomControlView(name, attributes, editor)) {
        return zoom;
    }

    // ADSR Expand Buttons
    if (std::strcmp(name, "ADSRExpandButton.Amp") == 0) {
        VSTGUI::CPoint origin(0, 0);
        VSTGUI::CPoint size(42, 14);
        attributes.getPointAttribute("origin", origin);
        attributes.getPointAttribute("size", size);
        VSTGUI::CRect rect(origin.x, origin.y, origin.x + size.x, origin.y + size.y);
        return new ADSRExpandButton(rect, this, EnvelopeType::kAmp,
            VSTGUI::CColor(0x50, 0x8C, 0xC8)); // amp-env color
    }
    if (std::strcmp(name, "ADSRExpandButton.Filter") == 0) {
        VSTGUI::CPoint origin(0, 0);
        VSTGUI::CPoint size(42, 14);
        attributes.getPointAttribute("origin", origin);
        attributes.getPointAttribute("size", size);
        VSTGUI::CRect rect(origin.x, origin.y, origin.x + size.x, origin.y + size.y);
        return new ADSRExpandButton(rect, this, EnvelopeType::kFilter,
            VSTGUI::CColor(0xDC, 0xAA, 0x3C)); // filter-env color
    }
    if (std::strcmp(name, "ADSRExpandButton.Mod") == 0) {
        VSTGUI::CPoint origin(0, 0);
        VSTGUI::CPoint size(42, 14);
        attributes.getPointAttribute("origin", origin);
        attributes.getPointAttribute("size", size);
        VSTGUI::CRect rect(origin.x, origin.y, origin.x + size.x, origin.y + size.y);
        return new ADSRExpandButton(rect, this, EnvelopeType::kMod,
            VSTGUI::CColor(0xA0, 0x5A, 0xC8)); // mod-env color
    }

    return nullptr;
}

// ==============================================================================
// Preset Loading Helpers
// ==============================================================================

bool Controller::loadComponentStateWithNotify(Steinberg::IBStream* state, bool arpOnly) {
    // One preset-load path (R-196, state-path-audit T5): the processor parses
    // and applies these bytes exactly as in setState (parameters, voice routes,
    // engine and arp reset, arp MIDI-out NoteOffs; arpOnly replaces only its arp
    // pack). The controller mirrors the same bytes through applyComponentState
    // and the host hears one restartComponent + setDirty, with no performEdit
    // replay that would apply the preset a second time.
    return Krate::Plugins::loadPresetStateSinglePath(
        *this, state,
        [this, arpOnly](Steinberg::IBStream* mirror) {
            return applyComponentState(mirror, arpOnly, /*refuseUnreadable=*/true);
        },
        Krate::Plugins::PresetLoadKind{
            .kind = arpOnly ? kPresetLoadArpOnlyKind : Krate::Plugins::PresetLoadKind::kFullState});
}

void Controller::applyStateToParams(const ScratchStatePacks& packs, const ArpeggiatorParams& arp,
                                    bool arpOnly) {
    const auto setParam = [this](Steinberg::Vst::ParamID id, double value) { setParamNormalized(id, value); };

    // Arp params (includes all lane step data) - ALWAYS applied
    applyArpParamsToController(arp, setParam);
    // An arp-only preset leaves the synth, the voice routes and the voice LFO alone
    if (arpOnly) return;

    applyGlobalParamsToController(packs.globalParams_, setParam);
    applyOscAParamsToController(packs.oscAParams_, setParam);
    applyOscBParamsToController(packs.oscBParams_, setParam);
    applyMixerParamsToController(packs.mixerParams_, setParam);
    applyFilterParamsToController(packs.filterParams_, setParam);
    applyDistortionParamsToController(packs.distortionParams_, setParam);
    applyTranceGateParamsToController(packs.tranceGateParams_, setParam);
    applyAmpEnvParamsToController(packs.ampEnvParams_, setParam);
    applyFilterEnvParamsToController(packs.filterEnvParams_, setParam);
    applyModEnvParamsToController(packs.modEnvParams_, setParam);
    applyLFO1ParamsToController(packs.lfo1Params_, setParam);
    applyLFO2ParamsToController(packs.lfo2Params_, setParam);
    applyChaosModParamsToController(packs.chaosModParams_, setParam);
    applyModMatrixParamsToController(packs.modMatrixParams_, setParam);
    applyGlobalFilterParamsToController(packs.globalFilterParams_, setParam);
    applyDelayParamsToController(packs.delayParams_, setParam);
    applyReverbParamsToController(packs.reverbParams_, setParam);
    applyMonoModeParamsToController(packs.monoModeParams_, setParam);

    // Voice routes: cached and shown in the grid
    const auto routes = packs.voiceRoutes_.loadAll();
    for (size_t i = 0; i < routes.size(); ++i) {
        const auto& loaded = routes[i];
        Krate::Plugins::ModRoute route;
        route.source = loaded.source;
        route.destination = static_cast<Krate::Plugins::ModDestination>(loaded.destination);
        route.amount = loaded.amount;
        route.curve = loaded.curve;
        route.smoothMs = loaded.smoothMs;
        route.scale = loaded.scale;
        route.bypass = loaded.bypass != 0;
        route.active = loaded.active != 0;
        cachedVoiceRoutes_[i] = route;
        if (modMatrixGrid_) modMatrixGrid_->setVoiceRoute(static_cast<int>(i), route);
    }

    // FX enable flags, the modulation effect type (StringListParameter: index / 3)
    constexpr auto relaxed = std::memory_order_relaxed;
    setParam(kDelayEnabledId, packs.delayEnabled_.load(relaxed) ? 1.0 : 0.0);
    setParam(kReverbEnabledId, packs.reverbEnabled_.load(relaxed) ? 1.0 : 0.0);
    applyPhaserParamsToController(packs.phaserParams_, setParam);
    setParam(kModulationTypeId, static_cast<double>(packs.modulationType_.load(relaxed)) / 3.0);
    applyFlangerParamsToController(packs.flangerParams_, setParam);
    applyChorusParamsToController(packs.chorusParams_, setParam);
    applyMacroParamsToController(packs.macroParams_, setParam);
    applyRunglerParamsToController(packs.runglerParams_, setParam);
    applySettingsParamsToController(packs.settingsParams_, setParam);
    applyEnvFollowerParamsToController(packs.envFollowerParams_, setParam);
    applySampleHoldParamsToController(packs.sampleHoldParams_, setParam);
    applyRandomParamsToController(packs.randomParams_, setParam);
    applyPitchFollowerParamsToController(packs.pitchFollowerParams_, setParam);
    applyTransientParamsToController(packs.transientParams_, setParam);
    applyHarmonizerParamsToController(packs.harmonizerParams_, setParam);
    setParam(kHarmonizerEnabledId, packs.harmonizerEnabled_.load(relaxed) ? 1.0 : 0.0);
    applyVoiceLfoParamsToController(packs.voiceLfoParams_, setParam);
}

} // namespace Ruinae
