// ==============================================================================
// Vorago - Edit Controller implementation   Plan section 2.6
// ==============================================================================
// T017: registration, formatting and setComponentState (Phase 11: 14 parameters).
// Phase 12 T033: registration, description and formatting of all 108 parameters
// (FR-041, SC-018) - global, macros, then the 14 packs in band order.
// T018: createView on the stock-view placeholder editor.uidesc (FR-054, FR-055).
// Phase 12 T034: IMidiMapping - CC64 and channel aftertouch (FR-031, SC-013 (5)).
// Phase 12 T042: setComponentState mirrors the v2 state (FR-040, plan 4.9); a v1
// stream returns every Phase 12 field to its registered default (C-7).
// Phase 13 T014: DataExchange consumer, custom views, sub-controller, preset
// browser overlay and providers, Gravity anchor-mode display (plan 5.1 - 5.6).
// ==============================================================================

#include "controller/controller.h"

#include "parameters/bloom_params.h"
#include "parameters/body_params.h"
#include "parameters/cloud_params.h"
#include "parameters/ecology_params.h"
#include "parameters/ecosystem_params.h"
#include "parameters/envelope_params.h"
#include "parameters/events_params.h"
#include "parameters/ghost_params.h"
#include "parameters/global_params.h"
#include "parameters/life_params.h"
#include "parameters/macro_params.h"
#include "parameters/noise_params.h"
#include "parameters/resonance_params.h"
#include "parameters/smear_params.h"
#include "parameters/space_params.h"
#include "parameters/component_state.h"
#include "parameters/sub_params.h"
#include "plugin_ids.h"
#include "preset/vorago_preset_config.h"
#include "ui/ecosystem_view.h"
#include "ui/panel_sub_controller.h"

#include "ui/arc_knob.h"
#include "ui/outline_button.h"
#include "ui/preset_overlays.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include "preset/preset_state_transport.h"

#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/ctextlabel.h"
#include "vstgui/lib/cpoint.h"
#include "vstgui/lib/crect.h"
#include "vstgui/uidescription/uiattributes.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <memory>
#include <string>
#include <utility>
#include <vector>

// The live update check (2026-10-11): the FR-052 "compiled but unused" ruling
// is superseded; the controller now owns an UpdateChecker like Iterum.
#include "ui/update_banner_view.h"
#include "ui/krate_vst3_editor.h"
#include "ui/editor_zoom.h"
#include "ui/zoom_control_view.h"
#include "update/vorago_update_config.h"

namespace Vorago {

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace {

// FR-080. kGravityTip is the SAME literal the uidesc gives the MacroGravity knob
// (T015): the uidesc attribute is the initial value, the controller sets it back.
constexpr const char* kGravityTip = "Gravity: pulls the resonances toward the harmonic grid";
constexpr const char* kGravityInertTip =
    "Gravity (inert): acts only when Resonance Anchor is Hybrid";
constexpr const char* kGravityLabel = "Gravity";
constexpr const char* kGravityInertLabel = "Gravity (inert)";

}  // namespace

tresult PLUGIN_API Controller::initialize(FUnknown* context) {
    const tresult result = EditControllerEx1::initialize(context);
    if (result != kResultOk) {
        return result;
    }

    // Band order == ascending ID (plan section 3.2): 6 + 12 + 90 = 108 (FR-041:
    // no soft-limit, nothing else).
    registerGlobalParams(parameters);     // 0-5
    registerMacroParams(parameters);      // 100-111
    registerCloudParams(parameters);      // 200-206
    registerNoiseParams(parameters);      // 300-353
    registerResonanceParams(parameters);  // 400-403
    registerEcologyParams(parameters);    // 500-515
    registerSubParams(parameters);        // 600-612
    registerSmearParams(parameters);      // 700-702
    registerEventsParams(parameters);     // 800
    registerEcosystemParams(parameters);  // 900
    registerBodyParams(parameters);       // 1000-1005
    registerSpaceParams(parameters);      // 1100-1115
    registerEnvelopeParams(parameters);   // 1200-1206
    registerBloomParams(parameters);      // 1300-1301
    registerGhostParams(parameters);      // 1400-1403
    registerLifeParams(parameters);       // 1500-1502

    // FR-050.
    createPresetManager({}, {});

    updateChecker_ = std::make_unique<Krate::Plugins::UpdateChecker>(makeVoragoUpdateConfig());
    configureWindows();
    return kResultOk;
}

void Controller::createPresetManager(std::filesystem::path userDirOverride,
                                     std::filesystem::path factoryDirOverride) {
    // Phase 13 (FR-072), state-path-audit T1/T5: the browser saves the
    // processor's own getState bytes (asked for by message, the reply arrives in
    // notify) and loads through the processor's setState.
    presetManager_ = std::make_unique<Krate::Plugins::PresetManager>(
        makeVoragoPresetConfig(), std::move(userDirOverride),
        std::move(factoryDirOverride));
    presetManager_->setStateRequester([this](std::uint32_t requestId) {
        return Krate::Plugins::requestProcessorState(*this, requestId);
    });
    presetManager_->setLoadProvider(
        [this](IBStream* stream, const Krate::Plugins::PresetInfo& /*info*/) {
            return loadPresetState(stream);
        });
}

tresult PLUGIN_API Controller::terminate() {
    // A host that tears down without willClose must not leave this controller
    // registered as a dependent of a parameter it is about to destroy: this runs
    // lastClose.
    windows_.terminate();
    // updateChecker_ and presetManager_ stay until the destructor: an editor a host has not
    // closed yet still polls the checker (update banner, Check for Updates button) and its
    // preset browser holds the manager, and that editor holds a reference to this
    // controller, so the destructor runs only after its views are gone
    return EditControllerEx1::terminate();
}

tresult PLUGIN_API Controller::setComponentState(IBStream* state) {
    // FR-073: this path talks to no host. FR-047 / FR-040, state-path Phase 5: the
    // stream is read by readComponentState, the one reader Processor::setState uses
    // (component_state.h), into a fresh pack set at the registered defaults, and
    // every persisted parameter is set from it: a field the stream does not carry
    // (a short read, a non-finite float) shows its default, as the processor loads
    // it (FR-045, user ruling 2026-12-01).
    auto loaded = std::make_unique<OwnedStatePacks>();
    const StatePacks packs = loaded->refs();
    const tresult result = readComponentState(state, packs);
    if (result != kResultOk) {
        return result;  // a refused stream (FR-046) changes nothing
    }
    componentStateToController(packs, [this](ParamID id, double v) { setParamNormalized(id, v); });
    return kResultOk;
}

bool Controller::loadPresetState(IBStream* state) {
    // R-205, state-path-audit T5: one load path. The bytes go to the processor,
    // whose setState is the host-load path (latch release, sustain / pressure
    // reset, re-push); this controller mirrors them through setComponentState (the
    // same readComponentState version check and migration). A stream the processor
    // refuses (a future version) reaches neither side. The host hears one
    // restartComponent + setDirty, never a performEdit replay.
    return Krate::Plugins::loadPresetStateSinglePath(
        *this, state, [this](IBStream* mirror) { return setComponentState(mirror); });
}

tresult PLUGIN_API Controller::getParamStringByValue(ParamID tag, ParamValue valueNormalized,
                                                     String128 string) {
    // Each pack formats only its own continuous IDs (kResultFalse otherwise).
    using Formatter = tresult (*)(ParamID, ParamValue, String128);
    static constexpr std::array<Formatter, 16> kFormatters = {
        formatGlobalParam,    formatMacroParam,     formatCloudParam,    formatNoiseParam,
        formatResonanceParam, formatEcologyParam,   formatSubParam,      formatSmearParam,
        formatEventsParam,    formatEcosystemParam, formatBodyParam,     formatSpaceParam,
        formatEnvelopeParam,  formatBloomParam,     formatGhostParam,    formatLifeParam};
    for (const Formatter format : kFormatters) {
        if (format(tag, valueNormalized, string) == kResultOk) {
            return kResultOk;
        }
    }
    // The StringListParameters (polyphony, seed, noise model/type, anchor, loop
    // filters, materials, freeze, envelope mode, ghost triggers) format themselves.
    return EditControllerEx1::getParamStringByValue(tag, valueNormalized, string);
}

IPlugView* PLUGIN_API Controller::createView(FIDString name) {
    // Model plugins/seraphis/src/controller/controller.cpp:434-436. The custom
    // views and the sub-controller come from the VST3EditorDelegate hooks below.
    if (FIDStringsEqual(name, Vst::ViewType::kEditor)) {
        auto* editor = new Krate::Plugins::KrateVST3Editor(this, "editor", "editor.uidesc");
        // Editor zoom, remembered per computer beside the update checker's state (specs/ui-zoom/plan.md 7.3).
        editor->enableZoom(makeVoragoUpdateConfig().pluginName);
        return editor;
    }
    return nullptr;
}

tresult PLUGIN_API Controller::getMidiControllerAssignment(int32 busIndex, int16 /*channel*/,
                                                           CtrlNumber midiControllerNumber,
                                                           ParamID& id) {
    // Model plugins/disrumpo/src/controller/controller.cpp:711-726. Bus 0 only;
    // every channel maps to the same two performance parameters (FR-031).
    if (busIndex != 0) {
        return kResultFalse;
    }
    if (midiControllerNumber == kCtrlSustainOnOff) {
        id = kSustainPedalId;
        return kResultOk;
    }
    if (midiControllerNumber == kAfterTouch) {
        id = kChannelPressureId;
        return kResultOk;
    }
    return kResultFalse;
}

// ==============================================================================
// Phase 13 - DataExchange consumer (FR-040, plan 5.2)
// ==============================================================================

void PLUGIN_API Controller::queueOpened(DataExchangeUserContextID /*userContextID*/,
                                        uint32 /*blockSize*/, TBool& dispatchOnBackgroundThread) {
    // UI-thread dispatch: cachedFrame_ is written and read on the UI thread only,
    // so it needs no lock (Membrum controller.cpp:1697-1706).
    dispatchOnBackgroundThread = static_cast<TBool>(false);
}

void PLUGIN_API Controller::queueClosed(DataExchangeUserContextID /*userContextID*/) {
    // Nothing to release: cachedFrame_ is a POD value.
}

void PLUGIN_API Controller::onDataExchangeBlocksReceived(DataExchangeUserContextID userContextID,
                                                         uint32 numBlocks,
                                                         DataExchangeBlock* blocks,
                                                         TBool /*onBackgroundThread*/) {
    if (userContextID != static_cast<DataExchangeUserContextID>(kEcosystemFrameUserContextId) ||
        blocks == nullptr) {
        return;
    }
    // The newest valid block wins; older ones are stale (Membrum controller.cpp:1712-1726).
    for (uint32 i = 0; i < numBlocks; ++i) {
        if (blocks[i].data != nullptr && blocks[i].size >= sizeof(EcosystemFrame)) {
            std::memcpy(&cachedFrame_, blocks[i].data, sizeof(EcosystemFrame));
        }
    }
}

tresult PLUGIN_API Controller::notify(IMessage* message) {
    // The IMessage fallback for hosts without the DataExchange API: the SDK
    // helper decodes it into onDataExchangeBlocksReceived. Then the preset-save
    // reply; everything else goes to the base class unchanged.
    if (message != nullptr && dataExchangeReceiver_.onMessage(message)) {
        return kResultOk;
    }
    // The processor's reply to a preset save (state-path-audit T1).
    if (presetManager_ && Krate::Plugins::forwardStateBytes(message, *presetManager_)) {
        return kResultOk;
    }
    return EditControllerEx1::notify(message);
}

// ==============================================================================
// Phase 13 - VST3EditorDelegate: custom views, sub-controller, lifecycle (plan 5.4)
// ==============================================================================

VSTGUI::CView* Controller::createCustomView(VSTGUI::UTF8StringPtr name,
                                            const VSTGUI::UIAttributes& attributes,
                                            const VSTGUI::IUIDescription* /*description*/,
                                            VSTGUI::VST3Editor* editor) {
    if (name == nullptr) {
        return nullptr;
    }

    // The view factory does not decorate a createCustomView view with the node's
    // geometry, so the rect is built from the attributes (Seraphis controller.cpp:453-460).
    VSTGUI::CPoint origin(0.0, 0.0);
    VSTGUI::CPoint size(100.0, 100.0);
    attributes.getPointAttribute("origin", origin);
    attributes.getPointAttribute("size", size);
    const VSTGUI::CRect viewRect(origin.x, origin.y, origin.x + size.x, origin.y + size.y);

    if (std::strcmp(name, "EcosystemView") == 0) {
        auto* ecosystem = new UI::EcosystemView(viewRect, &cachedFrame_);
        windows_.of(editor)->ecosystem = ecosystem;
        return ecosystem;
    }
    // The update banner, the manual check button and the version label: the shared
    // views every Krate editor carries.
    if (auto* shared = Krate::Plugins::createSharedEditorView(name, attributes, updateChecker_.get(),
                                                              VERSION_STR, windows_.banner(editor))) {
        return shared;
    }
    // The "ZoomMenu" editor zoom dropdown (plugins/shared/src/ui/zoom_control_view.h).
    if (auto* zoom = Krate::Plugins::createZoomControlView(name, attributes, editor)) {
        return zoom;
    }
    if (std::strcmp(name, "PresetBrowserButton") == 0) {
        // Plan D-1: the shared outline button; VoragoPanelSubController gives it
        // its session tag and listener in verifyView.
        return new Krate::Plugins::OutlineBrowserButton(viewRect, nullptr, -1, "PRESETS");
    }
    return nullptr;
}

VSTGUI::IController* Controller::createSubController(VSTGUI::UTF8StringPtr name,
                                                     const VSTGUI::IUIDescription* /*description*/,
                                                     VSTGUI::VST3Editor* editor) {
    if (name == nullptr || std::strcmp(name, "VoragoPanel") != 0) {
        return nullptr;
    }
    // Owned by the template root view (uidescription.cpp:741-755).
    return new UI::VoragoPanelSubController(this, editor, editor);
}

void Controller::configureWindows() {
    // Field by field: GCC may report the hooks that a braced list leaves out.
    EditorWindows::Hooks hooks;
    hooks.created = [this](EditorWindows::Window& window) { window->page = activePage_; };
    // FR-081: the anchor mode is observed while any window is open.
    hooks.firstOpen = [this] {
        anchorParamObserved_ = parameters.getParameter(kResonanceAnchorModeId);
        if (anchorParamObserved_ != nullptr) {
            anchorParamObserved_->addDependent(this);
        }
        updateGravityInert();
    };
    hooks.opened = [this](EditorWindows::Window& window) {
        // FR-070 / FR-071: the browser overlay lives in the frame, closed until the
        // header button opens it. R-2: its own save dialog is the save path.
        if (window.frame() != nullptr && presetManager_ != nullptr) {
            Krate::Plugins::addPresetBrowser(*window.frame(), *presetManager_, makeVoragoPresetTabLabels());
        }
        refreshGravityDisplay(window);
        // The update check has a cooldown of 24 h.
        if (updateChecker_) {
            updateChecker_->checkForUpdate(false);
        }
    };
    hooks.lastClose = [this] {
        if (anchorParamObserved_ != nullptr) {
            anchorParamObserved_->removeDependent(this);
            anchorParamObserved_ = nullptr;
        }
    };
    windows_.configure(std::move(hooks));
}

void Controller::didOpen(VSTGUI::VST3Editor* editor) { windows_.didOpen(editor); }

void Controller::willClose(VSTGUI::VST3Editor* editor) {
    // Unhooks the frame's keyboard hook while the frame is still alive; the frame
    // owns and destroys the view. Not in `closing`: the browser of a window that
    // outlives terminate() stays usable until the window closes.
    Krate::Plugins::closePresetBrowserIn(Krate::Plugins::frameOf(editor));
    windows_.willClose(editor);
}

// ==============================================================================
// Phase 13 - session surface the sub-controller drives (C-5)
// ==============================================================================

int Controller::pageOf(VSTGUI::VST3Editor* editor) { return windows_.of(editor)->page; }

void Controller::setActivePage(VSTGUI::VST3Editor* editor, int page) {
    activePage_ = std::clamp(page, 0, UI::kVoragoPageCount - 1);
    windows_.of(editor)->page = activePage_;
}

void Controller::openPresetBrowser(VSTGUI::VST3Editor* editor) {
    Krate::Plugins::openPresetBrowserIn(Krate::Plugins::frameOf(editor));
}

const Krate::Plugins::PresetBrowserView* Controller::presetBrowserViewForTest() const {
    return Krate::Plugins::presetBrowserIn(Krate::Plugins::frameOf(windows_.newestEditor()));
}

void Controller::registerGravityViews(VSTGUI::VST3Editor* editor, Krate::Plugins::ArcKnob* knob,
                                      VSTGUI::CTextLabel* label) {
    EditorWindows::Window& window = windows_.of(editor);
    if (knob != nullptr) {
        window->gravityKnob = knob;
    }
    if (label != nullptr) {
        window->gravityLabel = label;
    }
}

// ==============================================================================
// Phase 13 - Gravity anchor-mode display (FR-080, FR-081, plan 5.6)
// ==============================================================================

void PLUGIN_API Controller::update(FUnknown* changedUnknown, int32 message) {
    EditControllerEx1::update(changedUnknown, message);
    if (anchorParamObserved_ != nullptr && message == IDependent::kChanged &&
        FCast<Parameter>(changedUnknown) == anchorParamObserved_) {
        updateGravityInert();
        windows_.forEach([this](EditorWindows::Window& window) { refreshGravityDisplay(window); });
    }
}

void Controller::updateGravityInert() {
    const int mode =
        indexFromNormalized(getParamNormalized(kResonanceAnchorModeId), kNumResonanceAnchorModes);
    gravityInert_ = (mode != kResonanceAnchorModeDefault);  // the default IS Hybrid
}

void Controller::refreshGravityDisplay(EditorWindows::Window& window) const {
    // Display only: no alpha, no mouse-enable change, no parameter write (FR-080).
    if (auto* knob = window->gravityKnob.get()) {
        knob->setTooltipText(gravityInert_ ? kGravityInertTip : kGravityTip);
    }
    if (auto* label = window->gravityLabel.get()) {
        label->setText(gravityInert_ ? kGravityInertLabel : kGravityLabel);
        label->invalid();
    }
}

}  // namespace Vorago
