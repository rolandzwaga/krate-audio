// ==============================================================================
// Controller: Preset Browser & Preset Loading
// ==============================================================================
// Extracted from controller.cpp - handles preset browser open/close methods,
// createCustomView(), createComponentStateStream(),
// loadComponentStateWithNotify(), editParamWithNotify(), and the button classes
// used by createCustomView().
// ==============================================================================

#include "controller.h"
#include "ui/adsr_expanded_overlay.h"
#include "plugin_ids.h"
#include "version.h"
#include "preset/ruinae_preset_config.h"
#include "ui/preset_browser_view.h"
#include "ui/save_preset_dialog_view.h"
#include "ui/mod_matrix_grid.h"
#include "ui/update_banner_view.h"
#include "ui/zoom_control_view.h"
#include "ui/outline_button.h"
#include "vstgui/uidescription/uiattributes.h"

// Parameter pack headers (for loadXxxParamsToController)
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
#include "parameters/state_prefix_validator.h"
#include "parameters/state_packs.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "vstgui/lib/controls/coptionmenu.h"
#include "vstgui/lib/controls/ioptionmenulistener.h"

#include <cstring>
#include <functional>
#include <unordered_map>
#include <utility>
#include <vector>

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

Steinberg::MemoryStream* Controller::createComponentStateStream() {
    // Delegate to host via IComponent::getState() -- does NOT re-serialize
    // parameters from controller. Caller owns the returned stream.
    Steinberg::FUnknownPtr<Steinberg::Vst::IComponent> component(getComponentHandler());
    if (!component)
        return nullptr;

    auto* stream = new Steinberg::MemoryStream();
    if (component->getState(stream) != Steinberg::kResultOk) {
        stream->release();
        return nullptr;
    }

    stream->seek(0, Steinberg::IBStream::kIBSeekSet, nullptr);
    return stream;
}

bool Controller::loadComponentStateWithNotify(Steinberg::IBStream* state, bool arpOnly) {
    if (!state)
        return false;

    // Read the whole stream first (an IBStream may not seek): the processor
    // gets these bytes, and loadStateCore below reads the same buffer.
    std::vector<char> bytes;
    {
        constexpr Steinberg::int32 kChunkSize = 4096;
        char chunk[kChunkSize];
        Steinberg::int32 bytesRead = 0;
        while (state->read(chunk, kChunkSize, &bytesRead) == Steinberg::kResultTrue &&
               bytesRead > 0) {
            bytes.insert(bytes.end(), chunk, chunk + bytesRead);
        }
    }
    if (bytes.empty())
        return false;

    Steinberg::MemoryStream memStream(bytes.data(), static_cast<Steinberg::TSize>(bytes.size()));
    Steinberg::IBStreamer streamer(&memStream, kLittleEndian);

    Steinberg::int32 version = 0;
    if (!streamer.readInt32(version) || version < 1 || version > Ruinae::kCurrentStateVersion)
        return false;

    // Cut inside the required prefix: rejected before the processor gets it
    // and before any parameter is edited (R-076)
    if (!Ruinae::isRequiredStatePrefixComplete(bytes.data(), bytes.size(), version))
        return false;

    // One preset-load path (R-196): the processor parses and applies these
    // bytes exactly as in setState (parameters, voice routes, engine and arp
    // reset, arp MIDI-out NoteOffs); arpOnly replaces only its arp pack.
    if (auto msg = Steinberg::owned(allocateMessage())) {
        msg->setMessageID("LoadPresetState");
        if (auto* attrs = msg->getAttributes()) {
            attrs->setBinary("bytes", bytes.data(), static_cast<Steinberg::uint32>(bytes.size()));
            attrs->setInt("arpOnly", arpOnly ? 1 : 0);
            sendMessage(msg);
        }
    }

    bulkParamLoad_ = true;
    FrameInvalidationGuard frameGuard(activeEditor_);

    // The edits tell the host (automation, undo, dirty flag) and the UI the new
    // values; they carry the values the processor already holds.
    SetParamFunc setParam = [this](Steinberg::Vst::ParamID id, double value) {
        editParamWithNotify(id, value);
    };

    bool ok = loadStateCore(streamer, version, setParam, arpOnly);

    bulkParamLoad_ = false;
    syncAllViews();

    return ok;
}

bool Controller::loadStateCore(Steinberg::IBStreamer& streamer,
                               Steinberg::int32 version,
                               const SetParamFunc& setParam,
                               bool arpOnly) {
    // Collect the parse of the default state, then of the stream, and set each
    // parameter once with its last value, in stream order (R-212): a stream
    // that ends at a pack boundary shows defaults for the packs it lacks, as
    // Processor::readStatePacks loads them, never the previous preset.
    std::vector<std::pair<Steinberg::Vst::ParamID, double>> edits;
    std::unordered_map<Steinberg::Vst::ParamID, size_t> editIndex;
    const SetParamFunc collect = [&edits, &editIndex](Steinberg::Vst::ParamID id, double value) {
        const auto [it, inserted] = editIndex.try_emplace(id, edits.size());
        if (inserted)
            edits.emplace_back(id, value);
        else
            edits[it->second].second = value;
    };

    std::vector<char> defaults = defaultStateBytes();
    Steinberg::MemoryStream defaultStream(defaults.data(),
                                          static_cast<Steinberg::TSize>(defaults.size()));
    Steinberg::IBStreamer defaultStreamer(&defaultStream, kLittleEndian);
    Steinberg::int32 defaultVersion = 0;
    defaultStreamer.readInt32(defaultVersion);
    loadStateFields(defaultStreamer, defaultVersion, collect, arpOnly);

    const bool ok = loadStateFields(streamer, version, collect, arpOnly);
    for (const auto& [id, value] : edits) setParam(id, value);
    return ok;
}

bool Controller::loadStateFields(Steinberg::IBStreamer& streamer,
                                 Steinberg::int32 version,
                                 const SetParamFunc& setParam,
                                 bool arpOnly) {
    // When loading an arp-only preset, synth parameters are read but not applied.
    // The no-op lambda discards values while the stream position still advances.
    SetParamFunc synthSetter = arpOnly
        ? SetParamFunc([](Steinberg::Vst::ParamID, double) {})
        : setParam;

    // Parameter packs in deterministic order (matching Processor::getState)
    loadGlobalParamsToController(streamer, synthSetter);
    loadOscAParamsToController(streamer, synthSetter, version);
    loadOscBParamsToController(streamer, synthSetter, version);
    loadMixerParamsToController(streamer, synthSetter, version);
    loadFilterParamsToController(streamer, synthSetter);
    loadDistortionParamsToController(streamer, synthSetter);
    loadTranceGateParamsToController(streamer, synthSetter);
    loadAmpEnvParamsToController(streamer, synthSetter);
    loadFilterEnvParamsToController(streamer, synthSetter);
    loadModEnvParamsToController(streamer, synthSetter);
    loadLFO1ParamsToController(streamer, synthSetter);
    loadLFO2ParamsToController(streamer, synthSetter);
    loadChaosModParamsToController(streamer, synthSetter);
    // Before v9 the LFO and Chaos depths never reached the audio (R-041, R-183):
    // these states load full depth, as Processor::setState does.
    if (version < 9) {
        synthSetter(kLFO1DepthId, 1.0);
        synthSetter(kLFO2DepthId, 1.0);
        synthSetter(kChaosModDepthId, 1.0);
    }
    loadModMatrixParamsToController(streamer, synthSetter, version);
    loadGlobalFilterParamsToController(streamer, synthSetter);
    loadDelayParamsToController(streamer, synthSetter);
    float reverbSize = ReverbLoad::kSize.def;
    float reverbDamping = ReverbLoad::kDamping.def;
    loadReverbParamsToController(streamer, [&](Steinberg::Vst::ParamID id, double value) {
        if (id == kReverbSizeId) reverbSize = static_cast<float>(value);
        if (id == kReverbDampingId) reverbDamping = static_cast<float>(value);
        synthSetter(id, value);
    });
    // Reverb type (125-dual-reverb, state version 5)
    if (version >= 5) {
        Steinberg::int32 reverbType = 0;
        if (streamer.readInt32(reverbType)) {
            // StringListParameter: normalized value = index / stepCount = index / 1
            synthSetter(kReverbTypeId, static_cast<double>(ReverbLoad::kType(reverbType)));
            // Before v9 the Hall ignored its T60 map (R-220): the decay it had,
            // as Processor::setState loads it
            if (version < 9 && ReverbLoad::kType(reverbType) == 1) {
                migratePreV9HallDecay(reverbSize, reverbDamping);
                synthSetter(kReverbSizeId, static_cast<double>(reverbSize));
                synthSetter(kReverbDampingId, static_cast<double>(reverbDamping));
            }
        }
    } else {
        // Backward compat: default to Plate
        synthSetter(kReverbTypeId, 0.0);
    }
    loadMonoModeParamsToController(streamer, synthSetter);

    // Voice routes — cache and apply to grid. The processor's reader:
    // sanitised and migrated the same way (R-211).
    for (int i = 0; i < 16; ++i) {
        LoadedVoiceRoute loaded;
        if (!readVoiceRoute(streamer, version, loaded))
            return false;

        if (!arpOnly) {
            Krate::Plugins::ModRoute route;
            route.source = static_cast<uint8_t>(loaded.source);
            route.destination = static_cast<Krate::Plugins::ModDestination>(loaded.destination);
            route.amount = loaded.amount;
            route.curve = static_cast<uint8_t>(loaded.curve);
            route.smoothMs = loaded.smoothMs;
            route.scale = static_cast<uint8_t>(loaded.scale);
            route.bypass = loaded.bypass;
            route.active = loaded.active;
            cachedVoiceRoutes_[static_cast<size_t>(i)] = route;

            if (modMatrixGrid_) {
                modMatrixGrid_->setVoiceRoute(i, route);
            }
        }
    }

    // FX enable flags (int8 -> 0.0/1.0)
    Steinberg::int8 flag = 0;
    if (!streamer.readInt8(flag)) return false;
    synthSetter(kDelayEnabledId, flag ? 1.0 : 0.0);
    if (!streamer.readInt8(flag)) return false;
    synthSetter(kReverbEnabledId, flag ? 1.0 : 0.0);

    // Phaser params + modulation type (int8: 0=None, 1=Phaser, 2=Flanger, 3=Chorus)
    loadPhaserParamsToController(streamer, synthSetter);
    // A state without the byte loads Phaser, as Processor::setState does.
    if (!streamer.readInt8(flag)) flag = 1;
    // Map int8 to StringListParameter normalized: index / stepCount = index / 3
    synthSetter(kModulationTypeId, static_cast<double>(kModulationTypeLoad(flag)) / 3.0);

    // A state written before an effect existed loads that effect's registered
    // defaults: the values Processor::setState resets it to (kModEffectDefaults).
    // The browser path reaches the processor only through these edits, so
    // skipping them would keep the previous preset's values there.
    const auto loadModEffectDefaults = [&](const ModEffectConfig& cfg) {
        for (auto id = cfg.rateId(); id <= cfg.noteValueId(); ++id) {
            if (const auto* param = getParameterObject(id))
                synthSetter(id, param->getInfo().defaultNormalizedValue);
        }
    };

    // Flanger params (version 6+)
    if (version >= 6) {
        loadFlangerParamsToController(streamer, synthSetter);
    } else {
        loadModEffectDefaults(kFlangerConfig);
    }

    // Chorus params (version 7+)
    if (version >= 7) {
        loadChorusParamsToController(streamer, synthSetter);
    } else {
        loadModEffectDefaults(kChorusConfig);
    }

    // Extended LFO, Macro, Rungler, Settings, Mod sources
    loadLFO1ExtendedParamsToController(streamer, synthSetter);
    loadLFO2ExtendedParamsToController(streamer, synthSetter);
    loadMacroParamsToController(streamer, synthSetter);
    loadRunglerParamsToController(streamer, synthSetter);
    loadSettingsParamsToController(streamer, synthSetter);
    loadEnvFollowerParamsToController(streamer, synthSetter);
    loadSampleHoldParamsToController(streamer, synthSetter);
    loadRandomParamsToController(streamer, synthSetter);
    loadPitchFollowerParamsToController(streamer, synthSetter);
    loadTransientParamsToController(streamer, synthSetter);
    loadHarmonizerParamsToController(streamer, synthSetter);

    // Harmonizer enable flag
    if (!streamer.readInt8(flag)) return false;
    synthSetter(kHarmonizerEnabledId, flag ? 1.0 : 0.0);

    // Arp params (includes all lane step data) - ALWAYS applied
    loadArpParamsToController(streamer, setParam, version);

    // Voice LFO (version 9+); older states load 1 Hz Sine, as Processor::setState does
    loadVoiceLfoParamsToController(streamer, synthSetter, version);

    // Velocity > Amp (version 9+); older states load 0, as Processor::setState does
    loadAmpVelocityAmountToController(streamer, synthSetter, version);

    return true;
}

void Controller::editParamWithNotify(Steinberg::Vst::ParamID id,
                                     Steinberg::Vst::ParamValue value) {
    value = std::max(0.0, std::min(1.0, value));
    beginEdit(id);
    setParamNormalized(id, value);
    performEdit(id, value);
    endEdit(id);
}

} // namespace Ruinae
