// ==============================================================================
// Edit Controller Implementation
// ==============================================================================
// Core controller methods: initialization, lifecycle, state management,
// editor open/close, IMessage handling, and action button handling.
//
// Additional Controller methods are split across:
//   controller_view_sync.cpp     - setParamNormalized, syncAllViews
//   controller_verify_view.cpp   - verifyView (UIDescription view wiring)
//   controller_param_display.cpp - getParamStringByValue/getParamValueByString
//   controller_presets.cpp       - preset browser, custom views, state loading
//   controller_adsr.cpp          - ADSR display wiring/sync
//   controller_mod_matrix.cpp    - mod matrix grid & ring indicator wiring
//   controller_arp.cpp           - arp skip events, copy/paste
//   controller_settings.cpp      - settings drawer animation, tab changed
// ==============================================================================

#include "controller.h"
#include "plugin_ids.h"
#include "version.h"
#include "preset/ruinae_preset_config.h"
#include "preset/preset_state_transport.h"
#include "ui/step_pattern_editor.h"
#include "ui/arp_lane_editor.h"
#include "ui/arp_lane_container.h"
#include "ui/arp_modifier_lane.h"
#include "ui/arp_condition_lane.h"
#include "ui/arp_chord_lane.h"
#include "ui/arp_inversion_lane.h"
#include "ui/xy_morph_pad.h"
#include "ui/adsr_expanded_overlay.h"
#include "ui/adsr_display.h"
#include "ui/mod_matrix_grid.h"
#include "ui/mod_ring_indicator.h"
#include "ui/mod_heatmap.h"
#include "ui/euclidean_dot_display.h"
#include "ui/lfo_waveform_display.h"
#include "ui/chaos_mod_display.h"
#include "ui/rungler_display.h"
#include "ui/sample_hold_display.h"
#include "ui/random_mod_display.h"
#include "vstgui/lib/controls/ctextlabel.h"
#include <krate/dsp/core/note_value.h>
#include "ui/category_tab_bar.h"
#include "ui/preset_overlays.h"
#include "ui/update_banner_view.h"
#include "ui/editor_zoom.h"
#include "ui/krate_vst3_editor.h"
#include "update/ruinae_update_config.h"

// Parameter pack headers (for registration and controller sync)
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
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivstmidicontrollers.h"
#include "vstgui/lib/cviewcontainer.h"
#include "vstgui/lib/controls/cbuttons.h"
#include "vstgui/lib/controls/coptionmenu.h"
#include "vstgui/lib/events.h"

#include <cmath>
#include <cstring>
#include <string>
#include <vector>

namespace {

// Custom editor that intercepts right-clicks over StepPatternEditor.
// VST3Editor::onMouseEvent consumes ALL right-clicks for context menus
// before views see them, so we must handle it at this level.
class RuinaeEditor : public Krate::Plugins::KrateVST3Editor {
public:
    RuinaeEditor(Steinberg::Vst::EditController* controller,
                 VSTGUI::UTF8StringPtr templateName,
                 VSTGUI::UTF8StringPtr xmlFile)
        : KrateVST3Editor(controller, templateName, xmlFile) {}

    void onMouseEvent(VSTGUI::MouseEvent& event, VSTGUI::CFrame* frame) override {
        if (event.type == VSTGUI::EventType::MouseDown && event.buttonState.isRight()) {
            auto nonScaledPos = event.mousePosition;
            frame->getTransform().transform(nonScaledPos);
            VSTGUI::CViewContainer::ViewList views;
            if (frame->getViewsAt(nonScaledPos, views,
                    VSTGUI::GetViewOptions().deep())) {
                for (const auto& view : views) {
                    if (auto* spe = dynamic_cast<Krate::Plugins::StepPatternEditor*>(view.get())) {
                        auto localPos = spe->translateToLocal(nonScaledPos);
                        spe->handleRightClick(localPos);
                        event.consumed = true;
                        return;
                    }
                }
            }
        }
        VST3Editor::onMouseEvent(event, frame);
    }
};

} // anonymous namespace

namespace Ruinae {

// ==============================================================================
// Destructor
// ==============================================================================

Controller::~Controller() = default;

// ==============================================================================
// IPluginBase
// ==============================================================================

Steinberg::tresult PLUGIN_API Controller::initialize(FUnknown* context) {
    Steinberg::tresult result = EditControllerEx1::initialize(context);
    if (result != Steinberg::kResultTrue) {
        return result;
    }

    // ==========================================================================
    // Register All Parameters (19 sections)
    // ==========================================================================

    registerGlobalParams(parameters);
    registerOscAParams(parameters);
    registerOscBParams(parameters);
    registerMixerParams(parameters);
    registerFilterParams(parameters);
    registerDistortionParams(parameters);
    registerTranceGateParams(parameters);
    registerAmpEnvParams(parameters);
    registerFilterEnvParams(parameters);
    registerModEnvParams(parameters);
    registerLFO1Params(parameters);
    registerLFO2Params(parameters);
    registerChaosModParams(parameters);

    // UI-only: Mod source view mode dropdown (10 entries), ephemeral, not persisted.
    // Hidden and not automatable: host automation would switch templates from outside the control.
    {
        auto* modViewParam = new Steinberg::Vst::StringListParameter(
            STR16("Mod Source View"), kModSourceViewModeTag, nullptr,
            Steinberg::Vst::ParameterInfo::kIsList | Steinberg::Vst::ParameterInfo::kIsHidden);
        modViewParam->appendString(STR16("LFO 1"));
        modViewParam->appendString(STR16("LFO 2"));
        modViewParam->appendString(STR16("Chaos"));
        modViewParam->appendString(STR16("Macros"));
        modViewParam->appendString(STR16("Rungler"));
        modViewParam->appendString(STR16("Env Follower"));
        modViewParam->appendString(STR16("Sample & Hold"));
        modViewParam->appendString(STR16("Random"));
        modViewParam->appendString(STR16("Pitch Follower"));
        modViewParam->appendString(STR16("Transient"));
        parameters.addParameter(modViewParam);
    }

    // UI-only: Main tab selector (4 entries), ephemeral, not persisted; hidden, not automatable
    {
        auto* tabParam = new Steinberg::Vst::StringListParameter(
            STR16("Main Tab"), kMainTabTag, nullptr,
            Steinberg::Vst::ParameterInfo::kIsList | Steinberg::Vst::ParameterInfo::kIsHidden);
        tabParam->appendString(STR16("SOUND"));
        tabParam->appendString(STR16("MOD"));
        tabParam->appendString(STR16("FX"));
        tabParam->appendString(STR16("SEQ"));
        parameters.addParameter(tabParam);
    }

    registerModMatrixParams(parameters);
    registerGlobalFilterParams(parameters);
    registerFxEnableParams(parameters);
    registerDelayParams(parameters);
    registerReverbParams(parameters);
    registerPhaserParams(parameters);
    registerFlangerParams(parameters);
    registerChorusParams(parameters);
    registerHarmonizerParams(parameters);
    registerMonoModeParams(parameters);
    registerMacroParams(parameters);
    registerRunglerParams(parameters);
    registerSettingsParams(parameters);
    registerEnvFollowerParams(parameters);
    registerSampleHoldParams(parameters);
    registerRandomParams(parameters);
    registerPitchFollowerParams(parameters);
    registerTransientParams(parameters);
    registerVoiceLfoParams(parameters);
    registerArpParams(parameters);

    // Sidechain active status (hidden, read-only output parameter)
    parameters.addParameter(STR16("Sidechain Active"), STR16(""), 0, 0.0,
        Steinberg::Vst::ParameterInfo::kIsHidden | Steinberg::Vst::ParameterInfo::kIsReadOnly,
        kSidechainActiveId);

    // Arp skip highlights (hidden, read-only output parameters; R-069)
    {
        static const Steinberg::Vst::TChar* const kSkipTitles[kArpLaneCount] = {
            STR16("Arp Skip Velocity"), STR16("Arp Skip Gate"), STR16("Arp Skip Pitch"),
            STR16("Arp Skip Ratchet"), STR16("Arp Skip Modifier"), STR16("Arp Skip Condition"),
            STR16("Arp Skip Chord"), STR16("Arp Skip Inversion")};
        for (int lane = 0; lane < kArpLaneCount; ++lane) {
            parameters.addParameter(kSkipTitles[lane], STR16(""), 0, 0.0,
                Steinberg::Vst::ParameterInfo::kIsHidden | Steinberg::Vst::ParameterInfo::kIsReadOnly,
                kArpSkipLane0Id + static_cast<Steinberg::Vst::ParamID>(lane));
        }
    }

    // Processor display data (hidden, read-only output parameters; R-005)
    {
        const auto addDisplayParam = [this](const Steinberg::Vst::TChar* title,
                                            Steinberg::Vst::ParamID id, double defaultValue) {
            parameters.addParameter(title, STR16(""), 0, defaultValue,
                Steinberg::Vst::ParameterInfo::kIsHidden | Steinberg::Vst::ParameterInfo::kIsReadOnly,
                id);
        };
        addDisplayParam(STR16("Trance Gate Step"), kTranceGatePlaybackStepId, 0.0);
        addDisplayParam(STR16("Transport Playing"), kTransportPlayingId, 0.0);
        addDisplayParam(STR16("Amp Env Output"), kAmpEnvDisplayOutputId, 0.0);
        addDisplayParam(STR16("Amp Env Stage"), kAmpEnvDisplayStageId, 0.0);
        addDisplayParam(STR16("Filter Env Output"), kFilterEnvDisplayOutputId, 0.0);
        addDisplayParam(STR16("Filter Env Stage"), kFilterEnvDisplayStageId, 0.0);
        addDisplayParam(STR16("Mod Env Output"), kModEnvDisplayOutputId, 0.0);
        addDisplayParam(STR16("Mod Env Stage"), kModEnvDisplayStageId, 0.0);
        addDisplayParam(STR16("Env Voice Active"), kEnvDisplayVoiceActiveId, 0.0);
        addDisplayParam(STR16("Morph Pad Mod X"), kMorphPadModXId, 0.5);
        addDisplayParam(STR16("Morph Pad Mod Y"), kMorphPadModYId, 0.5);
    }

    // MIDI performance controllers, reached through IMidiMapping (R-030, R-042).
    // Hidden and not part of the state: the host owns the wheel positions.
    parameters.addParameter(STR16("Pitch Bend"), STR16(""), 0, 0.5,
        Steinberg::Vst::ParameterInfo::kCanAutomate | Steinberg::Vst::ParameterInfo::kIsHidden,
        kMidiPitchBendId);
    parameters.addParameter(STR16("Aftertouch"), STR16(""), 0, 0.0,
        Steinberg::Vst::ParameterInfo::kCanAutomate | Steinberg::Vst::ParameterInfo::kIsHidden,
        kMidiAftertouchId);
    parameters.addParameter(STR16("Mod Wheel"), STR16(""), 0, 0.0,
        Steinberg::Vst::ParameterInfo::kCanAutomate | Steinberg::Vst::ParameterInfo::kIsHidden,
        kMidiModWheelId);

    // ==========================================================================
    // Initialize Preset Manager
    // ==========================================================================
    createPresetManager({}, {});

    // Update checker
    updateChecker_ = std::make_unique<Krate::Plugins::UpdateChecker>(makeRuinaeUpdateConfig());

    configureWindows();

    return Steinberg::kResultTrue;
}

void Controller::createPresetManager(std::filesystem::path userDirOverride,
                                     std::filesystem::path factoryDirOverride) {
    presetManager_ = std::make_unique<Krate::Plugins::PresetManager>(
        makeRuinaePresetConfig(), std::move(userDirOverride),
        std::move(factoryDirOverride));

    // Preset saving (Spec 083, FR-003; state-path-audit T1): the processor's own getState bytes, asked for by
    // message (hosts do not answer IComponent on their component handler)
    presetManager_->setStateRequester(
        [this](std::uint32_t requestId) { return Krate::Plugins::requestProcessorState(*this, requestId); });

    // Wire load provider callback for preset loading (Spec 083, FR-003)
    // Arp-only presets (subcategory starting with "Arp") load only arpeggiator params
    presetManager_->setLoadProvider(
        [this](Steinberg::IBStream* state,
               const Krate::Plugins::PresetInfo& info) -> bool {
            bool arpOnly = info.subcategory.starts_with("Arp");
            return this->loadComponentStateWithNotify(state, arpOnly);
        });
}

Steinberg::tresult PLUGIN_API Controller::terminate() {
    // An editor the host has not closed yet keeps its views; stop caching them.
    windows_.terminate();
    // updateChecker_ and presetManager_ stay until the destructor: an editor a host has not
    // closed yet still polls the checker (update banner, Check for Updates button) and its
    // preset browsers and save dialog hold the manager, and that editor holds a reference
    // to this controller, so the destructor runs only after its views are gone
    return EditControllerEx1::terminate();
}

// ==============================================================================
// IEditController
// ==============================================================================

Steinberg::tresult PLUGIN_API Controller::setComponentState(
    Steinberg::IBStream* state) {
    return applyComponentState(state, /*arpOnly=*/false, /*refuseUnreadable=*/false);
}

Steinberg::tresult Controller::applyComponentState(Steinberg::IBStream* state, bool arpOnly,
                                                   bool refuseUnreadable) {
    if (!state)
        return Steinberg::kResultFalse;

    // Read the whole stream first (an IBStream may not seek)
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
    // The one reader (readComponentState), as Processor::setState reads it
    const auto packs = std::make_unique<ScratchStatePacks>();
    const auto arp = std::make_unique<ArpeggiatorParams>();
    switch (readComponentState(bytes.data(), bytes.size(), *packs, *arp)) {
        case ComponentStateRead::Ignored:
            // An empty or unknown-version stream keeps the current values on a
            // host load; a preset that is one is refused
            return refuseUnreadable ? Steinberg::kResultFalse : Steinberg::kResultTrue;
        case ComponentStateRead::Refused:
            // Cut inside the required prefix: rejected before any parameter is
            // set, as Processor::setState rejects it (R-076)
            return Steinberg::kResultFalse;
        case ComponentStateRead::Loaded:
            break;
    }

    bulkParamLoad_ = true;
    const auto hidden = windows_.hideFrames();
    applyStateToParams(*packs, *arp, arpOnly);
    bulkParamLoad_ = false;
    syncAllViews();

    return Steinberg::kResultTrue;
}

Steinberg::tresult PLUGIN_API Controller::getState(Steinberg::IBStream* /*state*/) {
    // Controller-specific state (UI settings, etc.)
    // Currently no controller-only state to save
    return Steinberg::kResultTrue;
}

Steinberg::tresult PLUGIN_API Controller::setState(Steinberg::IBStream* /*state*/) {
    // Controller-specific state restore
    return Steinberg::kResultTrue;
}

Steinberg::IPlugView* PLUGIN_API Controller::createView(Steinberg::FIDString name) {
    if (Steinberg::FIDStringsEqual(name, Steinberg::Vst::ViewType::kEditor)) {
        auto* editor = new RuinaeEditor(this, "editor", "editor.uidesc");
        editor->enableZoom(makeRuinaeUpdateConfig().pluginName);
        return editor;
    }
    return nullptr;
}

// ==============================================================================
// IMidiMapping (R-030, R-042)
// ==============================================================================
// VST3 hosts and the AU wrapper deliver pitch bend, channel pressure and CCs only
// as parameter changes on the IDs named here (model: Profundum's controller).

Steinberg::tresult PLUGIN_API Controller::getMidiControllerAssignment(
    Steinberg::int32 busIndex, Steinberg::int16 /*channel*/,
    Steinberg::Vst::CtrlNumber midiControllerNumber, Steinberg::Vst::ParamID& id) {
    if (busIndex != 0) {
        return Steinberg::kResultFalse;
    }
    switch (midiControllerNumber) {
        case Steinberg::Vst::kPitchBend:
            id = kMidiPitchBendId;
            return Steinberg::kResultOk;
        case Steinberg::Vst::kAfterTouch:
            id = kMidiAftertouchId;
            return Steinberg::kResultOk;
        case Steinberg::Vst::kCtrlModWheel:
            id = kMidiModWheelId;
            return Steinberg::kResultOk;
        default:
            return Steinberg::kResultFalse;
    }
}

// ==============================================================================
// IMessage: Receive processor messages
// ==============================================================================

Steinberg::tresult PLUGIN_API Controller::notify(Steinberg::Vst::IMessage* message) {
    if (!message)
        return Steinberg::kInvalidArgument;

    if (presetManager_ && Krate::Plugins::forwardStateBytes(message, *presetManager_))
        return Steinberg::kResultOk;

    if (strcmp(message->getMessageID(), "VoiceModRouteState") == 0) {
        auto* attrs = message->getAttributes();
        if (!attrs)
            return Steinberg::kResultFalse;

        // Decode binary route data (T087)
        const void* data = nullptr;
        Steinberg::uint32 dataSize = 0;
        if (attrs->getBinary("routeData", data, dataSize) == Steinberg::kResultOk &&
            data && dataSize >= 224) {

            static constexpr size_t kBytesPerRoute = 14;
            const auto* bytes = static_cast<const uint8_t*>(data);

            for (int i = 0; i < Krate::Plugins::kMaxVoiceRoutes; ++i) {
                const auto* ptr = &bytes[static_cast<size_t>(i) * kBytesPerRoute];

                Krate::Plugins::ModRoute route;
                route.source = ptr[0];
                route.destination = static_cast<Krate::Plugins::ModDestination>(ptr[1]);
                std::memcpy(&route.amount, &ptr[2], sizeof(float));
                route.curve = ptr[6];
                std::memcpy(&route.smoothMs, &ptr[7], sizeof(float));
                route.scale = ptr[11];
                route.bypass = (ptr[12] != 0);
                route.active = (ptr[13] != 0);

                cachedVoiceRoutes_[static_cast<size_t>(i)] = route;
            }
            windows_.forEach([this](EditorWindows::Window& window) { showVoiceRoutes(window); });
        }

        return Steinberg::kResultOk;
    }

    return EditControllerEx1::notify(message);
}

// ==============================================================================
// VST3EditorDelegate
// ==============================================================================

void Controller::didOpen(VSTGUI::VST3Editor* editor) { windows_.didOpen(editor); }

void Controller::willClose(VSTGUI::VST3Editor* editor) { windows_.willClose(editor); }

void Controller::configureWindows() {
    // Field by field: GCC may report the hooks that a braced list leaves out.
    EditorWindows::Hooks hooks;
    // A skip published before the window was made is not a new one (R-069)
    hooks.created = [this](EditorWindows::Window& window) { window->arp.lastSkipCodes = readArpSkipCodes(); };
    hooks.firstOpen = [this] { sendEditorState(true); };
    hooks.opened = [this](EditorWindows::Window& window) { windowOpened(window); };
    // VSTGUI sends the grid no mouse up and no cancel when its window closes in the middle of a drag
    hooks.closing = [this](EditorWindows::Window& window) { endGridGesture(window); };
    hooks.lastClose = [this] {
        wasTransportPlaying_ = false;
        clipboard_.clear();
        sendEditorState(false);
    };
    hooks.tickIntervalMs = 33;  // ~30fps
    hooks.tick = [this] { pollProcessorDisplays(); };
    windows_.configure(std::move(hooks));
}

void Controller::sendEditorState(bool open) {
    auto msg = Steinberg::owned(allocateMessage());
    if (!msg) return;
    msg->setMessageID("EditorState");
    auto* attrs = msg->getAttributes();
    if (!attrs) return;
    attrs->setInt("open", open ? 1 : 0);
    sendMessage(msg);
}

void Controller::windowOpened(EditorWindows::Window& window) {
    if (auto* frame = window.frame()) {
        // Create preset browser and save dialog overlay views
        if (presetManager_) {
            // In the order of kSynthBrowser and kArpBrowser (controller_presets.cpp).
            Krate::Plugins::addPresetBrowser(*frame, *presetManager_, getRuinaeTabLabels());
            Krate::Plugins::addPresetBrowser(*frame, *presetManager_, getRuinaeArpTabLabels());
            Krate::Plugins::addSavePresetDialog(
                *frame, *presetManager_, {"Pads", "Leads", "Bass", "Textures", "Rhythmic", "Experimental"});
        }

        // Create ADSR expanded overlay (one per window, shared by its 3 envelopes)
        auto* overlay = new Krate::Plugins::ADSRExpandedOverlayView(Krate::Plugins::frameDesignRect(*frame));
        if (auto* expandedDisplay = overlay->getDisplay()) {
            expandedDisplay->setParameterCallback(
                [this](uint32_t paramId, float normalizedValue) {
                    setParamNormalized(paramId, static_cast<double>(normalizedValue));
                    performEdit(paramId, static_cast<double>(normalizedValue));
                });
            expandedDisplay->setBeginEditCallback(
                [this](uint32_t paramId) { beginEdit(paramId); });
            expandedDisplay->setEndEditCallback(
                [this](uint32_t paramId) { endEdit(paramId); });
        }
        window->overlay.adsrExpandedOverlay = overlay;
        frame->addView(overlay);
    }

    // Start update check
    if (updateChecker_) {
        updateChecker_->checkForUpdate(false);
    }
}

void Controller::pollProcessorDisplays() {
    // Everything here comes from the processor's display-data output parameters
    // (R-005): values the host delivered to this controller, never the processor's memory.
    // 081-interaction-polish US1: Detect transport stop and clear trails
    const bool playing = getParamNormalized(kTransportPlayingId) >= 0.5;
    const bool stopped = wasTransportPlaying_ && !playing;
    wasTransportPlaying_ = playing;

    windows_.forEach([this, stopped](EditorWindows::Window& window) {
        showProcessorDisplays(window);
        if (stopped) clearLaneTrails(window->arp);
    });

    pollArpLanePlayheads();
}

void Controller::showProcessorDisplays(EditorWindows::Window& window) {
    const EditorViews& views = window.views;
    const auto norm = [this](Steinberg::Vst::ParamID id) { return getParamNormalized(id); };
    const bool playing = norm(kTransportPlayingId) >= 0.5;

    // Trance gate step indicator
    if (views.arp.stepPatternEditor) {
        const long encodedStep = std::lround(norm(kTranceGatePlaybackStepId) * kTranceGateDisplayStepScale);
        views.arp.stepPatternEditor->setPlaybackStep(static_cast<int>(encodedStep) - 1);
        views.arp.stepPatternEditor->setPlaying(playing);
    }

    // Morph pad modulation animation
    if (views.synth.xyMorphPad && morphPadFollowsProcessor_ && !views.synth.xyMorphPad->isDragging()) {
        views.synth.xyMorphPad->setMorphPosition(static_cast<float>(norm(kMorphPadModXId)),
                                      static_cast<float>(norm(kMorphPadModYId)));
    }

    // ADSR playback dots (the three strip displays and the expanded overlay's)
    const bool voiceActive = norm(kEnvDisplayVoiceActiveId) >= 0.5;
    const auto pushEnv = [&](Krate::Plugins::ADSRDisplay* display, Steinberg::Vst::ParamID outputId,
                             Steinberg::Vst::ParamID stageId) {
        if (!display) return;
        display->setPlaybackState(static_cast<float>(norm(outputId)),
                                  static_cast<int>(std::lround(norm(stageId) * kEnvDisplayStageScale)),
                                  voiceActive);
    };
    const auto pushEnvType = [&](Krate::Plugins::ADSRDisplay* display, EnvelopeType env) {
        switch (env) {
        case EnvelopeType::kAmp:
            pushEnv(display, kAmpEnvDisplayOutputId, kAmpEnvDisplayStageId);
            break;
        case EnvelopeType::kFilter:
            pushEnv(display, kFilterEnvDisplayOutputId, kFilterEnvDisplayStageId);
            break;
        case EnvelopeType::kMod:
            pushEnv(display, kModEnvDisplayOutputId, kModEnvDisplayStageId);
            break;
        }
    };
    pushEnvType(views.synth.ampEnvDisplay, EnvelopeType::kAmp);
    pushEnvType(views.synth.filterEnvDisplay, EnvelopeType::kFilter);
    pushEnvType(views.synth.modEnvDisplay, EnvelopeType::kMod);
    if (views.overlay.adsrExpandedOverlay && views.overlay.adsrExpandedOverlay->isOpen())
        pushEnvType(views.overlay.adsrExpandedOverlay->getDisplay(), views.overlay.envelope);
}

void Controller::clearLaneTrails(ArpViews& arp) {
    for (auto& ts : arp.laneTrailStates) ts.clear();
    arp.lastPolledSteps.fill(-1);
    if (arp.velocityLane) arp.velocityLane->clearOverlays();
    if (arp.gateLane) arp.gateLane->clearOverlays();
    if (arp.pitchLane) arp.pitchLane->clearOverlays();
    if (arp.ratchetLane) arp.ratchetLane->clearOverlays();
    if (arp.modifierLane) arp.modifierLane->clearOverlays();
    if (arp.conditionLane) arp.conditionLane->clearOverlays();
    if (arp.chordLane) arp.chordLane->clearOverlays();
    if (arp.inversionLane) arp.inversionLane->clearOverlays();
}

void Controller::pollArpLanePlayheads() {
    // Read once, for every window
    const ArpViews::SkipCodes skipCodes = readArpSkipCodes();
    windows_.forEach([this, &skipCodes](EditorWindows::Window& window) { showArpPlayheads(window, skipCodes); });
}

ArpViews::SkipCodes Controller::readArpSkipCodes() {
    ArpViews::SkipCodes codes{};
    for (int lane = 0; lane < kArpLaneCount; ++lane)
        codes[static_cast<size_t>(lane)] = readArpSkipCode(lane);
    return codes;
}

void Controller::showArpPlayheads(EditorWindows::Window& window, const ArpViews::SkipCodes& skipCodes) {
    ArpViews& arp = window->arp;
    // The processor writes the playhead parameters (a step index, or the 1.0 sentinel when the
    // arp is off), so the lanes follow the parameters, not the host's transport flag: a host
    // without transport still runs the arp, and a stopped transport leaves the sentinel or the
    // last step as published (R-085, R-144).
    auto pollLanePlayhead = [&](Krate::Plugins::IArpLane* lane,
                                Steinberg::Vst::ParamID playheadParamId,
                                int laneIdx) {
        if (!lane) return;
        auto* param = getParameterObject(playheadParamId);
        if (!param) return;

        constexpr long kMaxArpStepsL = static_cast<long>(kMaxArpSteps);
        double normalized = param->getNormalized();
        long rawStep = std::lround(normalized * kMaxArpStepsL);
        int32_t step = rawStep >= kMaxArpStepsL ? -1 : static_cast<int32_t>(rawStep);

        if (step != arp.lastPolledSteps[static_cast<size_t>(laneIdx)]) {
            arp.lastPolledSteps[static_cast<size_t>(laneIdx)] = step;
            if (step >= 0) {
                arp.laneTrailStates[static_cast<size_t>(laneIdx)].advance(step);
            }
        }

        arp.laneTrailStates[static_cast<size_t>(laneIdx)].clearPassedSkips();

        auto& ts = arp.laneTrailStates[static_cast<size_t>(laneIdx)];
        lane->setTrailSteps(ts.steps, Krate::Plugins::PlayheadTrailState::kTrailAlphas);
        lane->setPlayheadStep(step);
    };

    pollLanePlayhead(arp.velocityLane, kArpVelocityPlayheadId, 0);
    pollLanePlayhead(arp.gateLane, kArpGatePlayheadId, 1);
    pollLanePlayhead(arp.pitchLane, kArpPitchPlayheadId, 2);
    pollLanePlayhead(arp.ratchetLane, kArpRatchetPlayheadId, 3);
    pollLanePlayhead(arp.modifierLane, kArpModifierPlayheadId, 4);
    pollLanePlayhead(arp.conditionLane, kArpConditionPlayheadId, 5);
    pollLanePlayhead(arp.chordLane, kArpChordPlayheadId, 6);
    pollLanePlayhead(arp.inversionLane, kArpInversionPlayheadId, 7);

    // Skip highlights (R-069): each lane's own skipped step, published as an output
    // parameter; a changed code is a new skip.
    for (int lane = 0; lane < kArpLaneCount; ++lane) {
        const long code = skipCodes[static_cast<size_t>(lane)];
        auto& last = arp.lastSkipCodes[static_cast<size_t>(lane)];
        if (code == last) continue;
        last = code;
        if (code > 0) handleArpSkipEvent(window, lane, static_cast<int>((code - 1) % 33));
    }
}

std::vector<std::pair<const char*, VSTGUI::CView*>> Controller::cachedViewPointerInventoryForTest() const {
    std::vector<std::pair<const char*, VSTGUI::CView*>> out;
    auto add = [&out](const char* name, VSTGUI::CView* view) { out.emplace_back(name, view); };
    // Every name stays when no window is open; the pointers are null then.
    const EditorViews none;
    const EditorViews* const newest = windows_.newest();
    const EditorViews& views = newest != nullptr ? *newest : none;
    add("stepPatternEditor_", views.arp.stepPatternEditor);
    add("presetDropdown_", views.arp.presetDropdown);
    add("xyMorphPad_", views.synth.xyMorphPad);
    add("modMatrixGrid_", views.mod.modMatrixGrid);
    static constexpr std::array<const char*, 7> kRingNames{
        "ringIndicators_[0]", "ringIndicators_[1]", "ringIndicators_[2]", "ringIndicators_[3]",
        "ringIndicators_[4]", "ringIndicators_[5]", "ringIndicators_[6]"};
    for (size_t i = 0; i < views.synth.ringIndicators.size(); ++i) add(kRingNames[i], views.synth.ringIndicators[i]);
    add("ampEnvDisplay_", views.synth.ampEnvDisplay);
    add("filterEnvDisplay_", views.synth.filterEnvDisplay);
    add("modEnvDisplay_", views.synth.modEnvDisplay);
    add("euclideanControlsGroup_", views.arp.euclideanControlsGroup);
    add("euclideanDotDisplay_", views.arp.euclideanDotDisplay);
    add("lfo1RateGroup_", views.mod.lfo1RateGroup);
    add("lfo2RateGroup_", views.mod.lfo2RateGroup);
    add("lfo1NoteValueGroup_", views.mod.lfo1NoteValueGroup);
    add("lfo2NoteValueGroup_", views.mod.lfo2NoteValueGroup);
    add("lfo1WaveformDisplay_", views.mod.lfo1WaveformDisplay);
    add("lfo2WaveformDisplay_", views.mod.lfo2WaveformDisplay);
    add("chaosModDisplay_", views.mod.chaosModDisplay);
    add("runglerDisplay_", views.mod.runglerDisplay);
    add("sampleHoldDisplay_", views.mod.sampleHoldDisplay);
    add("randomModDisplay_", views.mod.randomModDisplay);
    add("sidechainIndicatorEnvFollower_", views.mod.sidechainIndicatorEnvFollower);
    add("sidechainIndicatorPitchFollower_", views.mod.sidechainIndicatorPitchFollower);
    add("sidechainIndicatorTransient_", views.mod.sidechainIndicatorTransient);
    add("chaosRateGroup_", views.mod.chaosRateGroup);
    add("chaosNoteValueGroup_", views.mod.chaosNoteValueGroup);
    add("shRateGroup_", views.mod.shRateGroup);
    add("shNoteValueGroup_", views.mod.shNoteValueGroup);
    add("randomRateGroup_", views.mod.randomRateGroup);
    add("randomNoteValueGroup_", views.mod.randomNoteValueGroup);
    add("delayTimeGroup_", views.fx.delayTimeGroup);
    add("delayNoteValueGroup_", views.fx.delayNoteValueGroup);
    add("phaserRateGroup_", views.fx.phaserRateGroup);
    add("phaserNoteValueGroup_", views.fx.phaserNoteValueGroup);
    add("noModulationGroup_", views.fx.noModulationGroup);
    add("phaserControlsGroup_", views.fx.phaserControlsGroup);
    add("flangerControlsGroup_", views.fx.flangerControlsGroup);
    add("chorusControlsGroup_", views.fx.chorusControlsGroup);
    add("flangerRateGroup_", views.fx.flangerRateGroup);
    add("flangerNoteValueGroup_", views.fx.flangerNoteValueGroup);
    add("chorusRateGroup_", views.fx.chorusRateGroup);
    add("chorusNoteValueGroup_", views.fx.chorusNoteValueGroup);
    add("tranceGateRateGroup_", views.arp.tranceGateRateGroup);
    add("tranceGateNoteValueGroup_", views.arp.tranceGateNoteValueGroup);
    add("arpRateGroup_", views.arp.arpRateGroup);
    add("arpNoteValueGroup_", views.arp.arpNoteValueGroup);
    add("arpLaneContainer_", views.arp.arpLaneContainer);
    add("velocityLane_", views.arp.velocityLane);
    add("gateLane_", views.arp.gateLane);
    add("pitchLane_", views.arp.pitchLane);
    add("ratchetLane_", views.arp.ratchetLane);
    add("modifierLane_", views.arp.modifierLane);
    add("conditionLane_", views.arp.conditionLane);
    add("chordLane_", views.arp.chordLane);
    add("inversionLane_", views.arp.inversionLane);
    add("polyGroup_", views.synth.polyGroup);
    add("monoGroup_", views.synth.monoGroup);
    static constexpr std::array<const char*, 4> kHarmonizerRowNames{
        "harmonizerVoiceRows_[0]", "harmonizerVoiceRows_[1]", "harmonizerVoiceRows_[2]",
        "harmonizerVoiceRows_[3]"};
    for (size_t i = 0; i < views.fx.harmonizerVoiceRows.size(); ++i)
        add(kHarmonizerRowNames[i], views.fx.harmonizerVoiceRows[i]);
    add("oscAPWKnob_", views.synth.oscAPWKnob);
    add("oscBPWKnob_", views.synth.oscBPWKnob);
    add("spectralCurveDropdown_", views.synth.spectralCurveDropdown);
    add("spectralBitsGroup_", views.synth.spectralBitsGroup);
    add("settingsDrawer_", views.overlay.settingsDrawer);
    add("settingsOverlay_", views.overlay.settingsOverlay);
    add("gearButton_", views.overlay.gearButton);
    add("arpEuclideanGroup_", views.arp.arpEuclideanGroup);
    add("diceButton_", views.arp.diceButton);
    add("arpRootNoteGroup_", views.arp.arpRootNoteGroup);
    add("arpQuantizeInputGroup_", views.arp.arpQuantizeInputGroup);
    add("adsrExpandedOverlay_", views.overlay.adsrExpandedOverlay);
    // The banner is in a slot of EditorWindows, so it is looked up in the frame.
    std::vector<Krate::Plugins::UpdateBannerView*> banners;
    const auto* const editor = windows_.newestEditor();
    if (editor != nullptr && editor->getFrame() != nullptr)
        editor->getFrame()->getChildViewsOfType<Krate::Plugins::UpdateBannerView>(banners, true);
    add("updateBannerView_", banners.empty() ? nullptr : banners.front());
    return out;
}

// ==============================================================================
// Action Button Handling
// ==============================================================================

void Controller::valueChanged(VSTGUI::CControl* control) {
    if (!control) return;
    if (auto* const window = windows_.windowOf(control))
        actionControlChanged(*window, *control);
    else
        resetPressedDice(*control);
}

bool Controller::resetPressedDice(const VSTGUI::CControl& control) {
    if (control.getTag() != static_cast<int32_t>(kArpDiceTriggerId) || control.getValue() < 0.5f) return false;
    // VST3Editor already sent the host performEdit(1.0). Reset only the controller's
    // own parameter; a performEdit(0.0) here would land in the same block and cancel
    // the trigger (R-142).
    setParamNormalized(kArpDiceTriggerId, 0.0);
    return true;
}

void Controller::actionControlChanged(EditorWindows::Window& window, VSTGUI::CControl& control) {
    const auto tag = control.getTag();

    // Toggle buttons: respond to both on/off clicks (no value guard)
    switch (tag) {
        case kActionSettingsToggleTag:
            toggleSettingsDrawer(window);
            return;
        case kActionSettingsOverlayTag:
            if (window->overlay.drawer.open) toggleSettingsDrawer(window);
            return;
        default: break;
    }

    if (resetPressedDice(control)) return;

    // The rest acts on the step editor beside the control
    const EditorViews& views = window.views;

    // Pattern preset dropdown
    if (&control == views.arp.presetDropdown.get()) {
        if (!views.arp.stepPatternEditor) return;
        int index = static_cast<int>(control.getValue());
        switch (index) {
            case 0: views.arp.stepPatternEditor->applyPresetAll(); break;
            case 1: views.arp.stepPatternEditor->applyPresetOff(); break;
            case 2: views.arp.stepPatternEditor->applyPresetAlternate(); break;
            case 3: views.arp.stepPatternEditor->applyPresetRampUp(); break;
            case 4: views.arp.stepPatternEditor->applyPresetRampDown(); break;
            case 5: views.arp.stepPatternEditor->applyPresetRandom(); break;
            default: break;
        }
        return;
    }

    // Momentary buttons: only respond to press (value > 0.5), not release
    if (control.getValue() < 0.5f) return;

    switch (tag) {
        case kActionTransformInvertTag:
            if (views.arp.stepPatternEditor) views.arp.stepPatternEditor->applyTransformInvert();
            break;
        case kActionTransformShiftRightTag:
            if (views.arp.stepPatternEditor) views.arp.stepPatternEditor->applyTransformShiftRight();
            break;
        case kActionTransformShiftLeftTag:
            if (views.arp.stepPatternEditor) views.arp.stepPatternEditor->applyTransformShiftLeft();
            break;
        case kActionEuclideanRegenTag:
            if (views.arp.stepPatternEditor) views.arp.stepPatternEditor->regenerateEuclidean();
            break;

        default:
            break;
    }
}

// ==============================================================================
// Sidechain Indicator Update
// ==============================================================================

void Controller::updateSidechainIndicator(VSTGUI::CView* indicator) const {
    auto* label = dynamic_cast<VSTGUI::CTextLabel*>(indicator);
    if (!label) return;

    if (sidechainActive_) {
        label->setText("SIDECHAIN ACTIVE");
        label->setFontColor(VSTGUI::CColor(90, 200, 130, 255));  // green
    } else {
        label->setText("NO SIDECHAIN \xe2\x80\x94 analyzing synth output");
        label->setFontColor(VSTGUI::CColor(200, 160, 60, 255));  // amber
    }
    label->invalid();
}

// ==============================================================================
// ADSR Expanded Overlay
// ==============================================================================

void Controller::openAdsrExpandedOverlay(EditorWindows::Window& window, EnvelopeType env) {
    auto* const overlay = window->overlay.adsrExpandedOverlay.get();
    if (!overlay)
        return;

    // From now on parameter changes and the tick show this envelope in the expanded display
    window->overlay.envelope = env;

    auto* display = overlay->getDisplay();
    if (!display)
        return;

    // Configure title and colors based on envelope type
    uint32_t adsrBaseId = 0;
    uint32_t curveBaseId = 0;
    uint32_t bezierEnabledId = 0;
    uint32_t bezierBaseId = 0;

    switch (env) {
    case EnvelopeType::kAmp:
        overlay->setTitle("AMP Envelope");
        overlay->setColors(
            VSTGUI::CColor(0x50, 0x8C, 0xC8),       // amp-env stroke
            VSTGUI::CColor(0x50, 0x8C, 0xC8, 0x40),  // amp-env fill
            VSTGUI::CColor(0x50, 0x8C, 0xC8));        // amp-env control-point
        adsrBaseId = kAmpEnvAttackId;
        curveBaseId = kAmpEnvAttackCurveId;
        bezierEnabledId = kAmpEnvBezierEnabledId;
        bezierBaseId = kAmpEnvBezierAttackCp1XId;
        break;
    case EnvelopeType::kFilter:
        overlay->setTitle("FILTER Envelope");
        overlay->setColors(
            VSTGUI::CColor(0xDC, 0xAA, 0x3C),       // filter-env stroke
            VSTGUI::CColor(0xDC, 0xAA, 0x3C, 0x40),  // filter-env fill
            VSTGUI::CColor(0xDC, 0xAA, 0x3C));        // filter-env control-point
        adsrBaseId = kFilterEnvAttackId;
        curveBaseId = kFilterEnvAttackCurveId;
        bezierEnabledId = kFilterEnvBezierEnabledId;
        bezierBaseId = kFilterEnvBezierAttackCp1XId;
        break;
    case EnvelopeType::kMod:
        overlay->setTitle("MOD Envelope");
        overlay->setColors(
            VSTGUI::CColor(0xA0, 0x5A, 0xC8),       // mod-env stroke
            VSTGUI::CColor(0xA0, 0x5A, 0xC8, 0x40),  // mod-env fill
            VSTGUI::CColor(0xA0, 0x5A, 0xC8));        // mod-env control-point
        adsrBaseId = kModEnvAttackId;
        curveBaseId = kModEnvAttackCurveId;
        bezierEnabledId = kModEnvBezierEnabledId;
        bezierBaseId = kModEnvBezierAttackCp1XId;
        break;
    }

    // Configure param IDs on the expanded display
    display->setAdsrBaseParamId(adsrBaseId);
    display->setCurveBaseParamId(curveBaseId);
    display->setBezierEnabledParamId(bezierEnabledId);
    display->setBezierBaseParamId(bezierBaseId);

    // Sync current parameter values
    syncAdsrDisplay(display, adsrBaseId, curveBaseId, bezierEnabledId, bezierBaseId);

    overlay->open();
}

} // namespace Ruinae
