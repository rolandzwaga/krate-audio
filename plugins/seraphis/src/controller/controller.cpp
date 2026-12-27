// ==============================================================================
// Seraphis - Edit Controller implementation
// ==============================================================================

#include "controller/controller.h"
#if KRATE_PRESENTATION_API
// Krate Demo, Windows presentation builds only
#include "controller/presentation_schema.h"
#include "presentation/helper/presentation_service.h"  // plugins/shared/src
#include "ui/presentation_adapter.h"
#endif
#include "parameters/component_state.h"

#include "parameters/aether_params.h"
#include "parameters/atmosphere_params.h"
#include "parameters/body_params.h"
#include "parameters/cloud_params.h"
#include "parameters/effects_params.h"
#include "parameters/global_params.h"
#include "parameters/life_mod_params.h"
#include "parameters/macro_params.h"
#include "parameters/morph_params.h"
#include "plugin_ids.h"
#include "preset/seraphis_preset_config.h"

// Phase 11 T017. The custom views createCustomView owns, the sub-controller,
// and the shared preset browser the header button opens. outline_button.h is
// the shared flat-outline family every plugin's Presets button uses
// (2026-08-04 consistency pass).
#include "ui/cloud_view.h"
#include "ui/drawer_container.h"
#include "ui/edit_sub_controller.h"
#include "ui/outline_button.h"
#include "ui/preset_overlays.h"

#include "preset/preset_state_transport.h"

#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/cpoint.h"
#include "vstgui/lib/crect.h"
#include "vstgui/uidescription/uiattributes.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

// The live update check (2026-10-11): the Phase 8 FR-052 "compiled but unused"
// ruling is superseded; the controller now owns an UpdateChecker like Iterum.
#include "ui/update_banner_view.h"
#include "ui/krate_vst3_editor.h"
#include "ui/editor_zoom.h"
#include "ui/zoom_control_view.h"
#include "update/seraphis_update_config.h"

namespace Seraphis {

using namespace Steinberg;

namespace {

// ==============================================================================
// Phase 11 FR-034a (plan 6.4, 7.3) - the [partials] block, CONTROLLER side
// ==============================================================================
// The block is read by readComponentState (parameters/component_state.h), the
// one reader the processor uses too; this seeds the cloud view's cached frame
// from it.
//
// WHY THE CONTROLLER USES IT AT ALL. Once audio is running the cloud view's
// override table arrives on the CloudFrame queue, which is authoritative. But
// setComponentState() runs at project load, potentially long before the first
// frame is published (C-2 clause 6 keeps the producer gated until an editor
// opens), and the view would otherwise draw a reloaded patch with no overrides
// until the user opened the editor. Seeding the cached frame here closes that
// window, and the next published frame simply overwrites it.
//
// A version-1, version-2 or Phase-10 version-3 stream runs out before the block
// and reads as no overrides, so the frame's are cleared.
void applyPartialOverridesToFrame(const PartialOverridesState& partials, CloudFrame& frame) {
    // Only the AUTHORED pans are seeded. An un-authored slot keeps whatever the
    // frame already held, because a stored 0.0f there means "no override", not
    // "centred" - the processor's own re-push reads panOverrideBits the same way.
    for (std::size_t i = 0; i < partials.pan.size(); ++i) {
        if (((partials.panOverrideBits >> i) & 1u) != 0u) {
            frame.position[i] = partials.pan[i];
        }
    }
    frame.maskBits = partials.maskBits;
    // CloudFrame::overriddenBits is "pan AND/OR mask" (cloud_frame.h:36).
    frame.overriddenBits = partials.panOverrideBits | frame.maskBits;
}

/// Shows `value` (0 to 1) on a session control. That calls no listener, so
/// nothing else follows.
void showValue(VSTGUI::CControl* control, float value) {
    if (control != nullptr && control->getValueNormalized() != value) {
        control->setValueNormalized(value);
        control->invalid();
    }
}

}  // namespace

#if KRATE_PRESENTATION_API
Controller::Controller()
    : presentation_(std::make_unique<Presentation::PresentationService>(
          presentationTable(), [this](VSTGUI::VST3Editor& editor) {
              return std::make_unique<UI::PresentationAdapter>(*this, *editor.getFrame());
          })) {}

Controller::~Controller() = default;

tresult PLUGIN_API Controller::invokePresentationOperation(const char8* operationName, const char8* request,
                                                           int32 requestBytes, IBStream* response) {
    return presentation_->invokeTransport(operationName, request, requestBytes, response);
}

tresult PLUGIN_API Controller::setPresentationEventReceiver(FUnknown* receiver) {
    return presentation_->setReceiver(receiver);
}

#endif  // KRATE_PRESENTATION_API

tresult Controller::performEdit(Vst::ParamID tag, Vst::ParamValue valueNormalized) {
    if (tag == paramBeingSet_) {
        return kResultOk;  // the echo of the edit that is setting this tag (controller.h)
    }
    return EditControllerEx1::performEdit(tag, valueNormalized);
}

tresult PLUGIN_API Controller::initialize(FUnknown* context) {
    const tresult result = EditControllerEx1::initialize(context);
    if (result != kResultOk) {
        return result;
    }

    // FR-060 / SC-001. The whole Phase 9 surface, in BAND ORDER - the same order
    // processParameterChanges' range ladder walks and getState writes, so the
    // three parallel lists (register / format / setComponentState) never drift.
    // 4 + 5 + 11 + 13 + 10 + 13 + 17 + 18 = 91 (FR-048 freezes their types),
    // + Phase 10's 16 effects rows = 107 (spec C-6, SC-001).
    registerGlobalParams(parameters);      // 0, 1, 2, 3
    registerMacroParams(parameters);       // 100-104
    registerCloudParams(parameters);       // 200-210
    registerMorphParams(parameters);       // 400-412
    registerLifeModParams(parameters);     // 600-604, 700-704
    registerBodyParams(parameters);        // 800-812
    registerAtmosphereParams(parameters);  // 1000-1016
    registerAetherParams(parameters);      // 1200-1217
    registerEffectsParams(parameters);     // 1400-1443

    // Phase 11 T018 (C-11, FR-046). The display mirror starts on the SAME four
    // factory states the four dropdowns were just registered with - the
    // processor seeds its own authoring mirror identically at construction
    // (processor.cpp:517-521), from the same makeFactoryState(). Without this
    // the cloud view would author against value-initialised states until the
    // user happened to move a dropdown.
    for (std::size_t s = 0; s < slotMirror_.size(); ++s) {
        const int index = kMorphSlotDefaultIndices[s];
        lastSlotStateIndex_[s] = index;
        slotMirror_[s] =
            Krate::DSP::makeFactoryState(static_cast<Krate::DSP::SpectralStateId>(index));
    }

    // FR-050.
    createPresetManager({}, {});

    updateChecker_ = std::make_unique<Krate::Plugins::UpdateChecker>(makeSeraphisUpdateConfig());

#if KRATE_PRESENTATION_API
    presentation_->startService();
#endif
    return kResultOk;
}

void Controller::createPresetManager(std::filesystem::path userDirOverride,
                                     std::filesystem::path factoryDirOverride) {
    presetManager_ = std::make_unique<Krate::Plugins::PresetManager>(
        makeSeraphisPresetConfig(), std::move(userDirOverride),
        std::move(factoryDirOverride));
    // Phase 12 hotfix (2026-08-05): without the save and load callbacks
    // loadPreset()/savePreset() fail their first guard, the browser stays open
    // on the failed load, and no control moves. Save asks the processor for its
    // getState bytes (state-path-audit T1); the reply arrives in notify().
    presetManager_->setStateRequester([this](std::uint32_t requestId) {
        return Krate::Plugins::requestProcessorState(*this, requestId);
    });
    presetManager_->setLoadProvider(
        [this](Steinberg::IBStream* stream, const Krate::Plugins::PresetInfo& /*info*/) {
            return loadComponentStateWithNotify(stream);
        });
}

tresult PLUGIN_API Controller::terminate() {
#if KRATE_PRESENTATION_API
    // First, while the base class still holds the component handler: a menu pick that is still fading reaches the host.
    presentation_->stopService();
#endif
    // FR-047. The refcount is reset HERE and never in willClose(): willClose
    // fires once per closing view and the count has to survive it to do its
    // job, while terminate() fires once per plugin instance. A count left
    // non-zero here would make the next didOpen() a 1 -> 2 transition and the
    // producer's gate would never be re-opened.
    editorOpenCount_ = 0;

    // updateChecker_ and presetManager_ stay until the destructor: an editor a host has not
    // closed yet still polls the checker (update banner, Check for Updates button) and an
    // open preset browser holds the manager, and that editor holds a reference to this
    // controller, so the destructor runs only after its views are gone
    return EditControllerEx1::terminate();
}

// ==============================================================================
// Phase 11 T018 - FR-046 re-seed source 1: the 409-412 slot dropdowns
// ==============================================================================
tresult PLUGIN_API Controller::setParamNormalized(Vst::ParamID tag, Vst::ParamValue value) {
    // The echo guard of performEdit. Restored on every return: a set of another ID can be nested.
    struct ParamBeingSet {
        Vst::ParamID* slot;
        Vst::ParamID previous;
        ~ParamBeingSet() { *slot = previous; }
    };
    const ParamBeingSet guard{.slot = &paramBeingSet_, .previous = std::exchange(paramBeingSet_, tag)};
    const tresult result = EditControllerEx1::setParamNormalized(tag, value);

    if (tag >= kMorphState0Id && tag <= kMorphState3Id) {
        reseedSlotMirrorFromDropdown(static_cast<int>(tag - kMorphState0Id), value);
    }

    return result;
}

void Controller::reseedSlotMirrorFromDropdown(int slot, Vst::ParamValue value) noexcept {
    if (slot < 0 || std::cmp_greater_equal(slot, slotMirror_.size())) {
        return;
    }
    const auto s = static_cast<std::size_t>(slot);

    // The SAME denormalization the pack's own handler applies to these four IDs
    // (morph_params.h's kMorphState0Id..kMorphState3Id case), out of the SAME
    // label table they were registered from - so the index the controller
    // derives cannot drift from the one the processor derives.
    const int index = std::clamp(
        detail::morphDropdownIndex(value, static_cast<int>(kSpectralStateLabels.size())), 0,
        static_cast<int>(Krate::DSP::kSpectralStateCount) - 1);

    if (index == lastSlotStateIndex_[s]) {
        // FR-035 is about MOVING the dropdown. An unchanged value leaves any
        // authored mirror alone - the same rule the processor's
        // syncAuthoringMirrorFromDropdowns() states (processor.cpp:3627).
        return;
    }
    lastSlotStateIndex_[s] = index;
    slotMirror_[s] = Krate::DSP::makeFactoryState(static_cast<Krate::DSP::SpectralStateId>(index));
}

tresult PLUGIN_API Controller::setComponentState(IBStream* state) {
    if (state == nullptr) {
        return kResultFalse;
    }

    // The one reader of the Seraphis state layout (parameters/component_state.h):
    // the same version gate and layout the processor loads with.
    ComponentState loaded;
    if (readComponentState(state, loaded) != kResultTrue) {
        return kResultFalse;
    }

    // The parameters first: the four dropdown values go through
    // setParamNormalized's factory re-seed of slotMirror_ (FR-046), and each
    // payload the stream carries then overwrites its entry, so a stream's own
    // authored state always wins over the factory state its dropdown names
    // (Phase 11 T018). A rejected payload shows whatever the mirror already held.
    componentStateToController(loaded, [this](Vst::ParamID id, double value) {
        setParamNormalized(id, value);
    });
    for (std::size_t s = 0; s < slotMirror_.size(); ++s) {
        if (loaded.payloadLoaded[s]) {
            slotMirror_[s] = loaded.payloads[s];
        }
    }
    // Phase 11 FR-034a. The [partials] block carries NO parameter -
    // drawer/mode/selection and the per-partial override table are session
    // state, never a ParamID - so it seeds the cached frame. A stream without
    // the block reads as no overrides and clears the frame's (ruling 2026-12-01).
    applyPartialOverridesToFrame(loaded.partials, cachedCloudFrame_);

    return kResultOk;
}

// ==============================================================================
// Phase 12 hotfix (2026-08-05) - the preset browser's load provider
// ==============================================================================
// One apply path (state-path-audit T5): the bytes go to the processor, whose
// setState() is the host-load path (spectral payloads, [partials] override bits,
// authoring-mirror trackers, force-push), and this controller mirrors them with
// setComponentState() (the same version gate and decode chain). The host hears
// one restartComponent + setDirty; no performEdit replay, which re-seeded the
// edited morph slots from the factory states one block later (F6).
bool Controller::loadComponentStateWithNotify(IBStream* state) {
    return Krate::Plugins::loadPresetStateSinglePath(
        *this, state, [this](IBStream* mirror) { return setComponentState(mirror); });
}

tresult PLUGIN_API Controller::getParamStringByValue(
    Vst::ParamID id, Vst::ParamValue valueNormalized, Vst::String128 string) {

    // FR-061. Band order again, and NO formatter claims a dropdown ID: every
    // `L` parameter is a StringListParameter and formats itself through the
    // fall-through below, out of the SINGLE dropdown_mappings.h label table it
    // was registered from.
    if (formatGlobalParam(id, valueNormalized, string) == kResultOk) {
        return kResultOk;
    }
    if (formatMacroParam(id, valueNormalized, string) == kResultOk) {
        return kResultOk;
    }
    if (formatCloudParam(id, valueNormalized, string) == kResultOk) {
        return kResultOk;
    }
    if (formatMorphParam(id, valueNormalized, string) == kResultOk) {
        return kResultOk;
    }
    if (formatLifeModParam(id, valueNormalized, string) == kResultOk) {
        return kResultOk;
    }
    if (formatBodyParam(id, valueNormalized, string) == kResultOk) {
        return kResultOk;
    }
    if (formatAtmosphereParam(id, valueNormalized, string) == kResultOk) {
        return kResultOk;
    }
    if (formatAetherParam(id, valueNormalized, string) == kResultOk) {
        return kResultOk;
    }
    // The ONE pack that DOES claim its dropdowns (1413, 1419): it writes the
    // label straight out of the single table they were registered from
    // (effects_params.h:322-329), so the shown string cannot drift from the list.
    if (formatEffectsParam(id, valueNormalized, string) == kResultOk) {
        return kResultOk;
    }
    // Falls through so every StringListParameter formats itself.
    return EditControllerEx1::getParamStringByValue(id, valueNormalized, string);
}

IPlugView* PLUGIN_API Controller::createView(FIDString name) {
    if (FIDStringsEqual(name, Vst::ViewType::kEditor)) {
        auto* editor = new Krate::Plugins::KrateVST3Editor(this, "editor", "editor.uidesc");
        // Editor zoom, remembered per computer beside the update checker's state (specs/ui-zoom/plan.md 7.4).
        editor->enableZoom(makeSeraphisUpdateConfig().pluginName);
        return editor;
    }
    return nullptr;
}

// ==============================================================================
// Phase 11 T017 - VST3EditorDelegate: custom views, sub-controller, teardown
// ==============================================================================

VSTGUI::CView* Controller::createCustomView(VSTGUI::UTF8StringPtr name,
                                            const VSTGUI::UIAttributes& attributes,
                                            const VSTGUI::IUIDescription* /*description*/,
                                            VSTGUI::VST3Editor* editor) {
    if (name == nullptr) {
        return nullptr;
    }

    // The view factory does NOT decorate a createCustomView view with the node's
    // geometry, so the rect is built here from the uidesc attributes - Membrum's
    // pattern (plugins/membrum/src/controller/controller.cpp:1046-1052).
    VSTGUI::CPoint origin(0.0, 0.0);
    VSTGUI::CPoint size(100.0, 100.0);
    attributes.getPointAttribute("origin", origin);
    attributes.getPointAttribute("size", size);
    const VSTGUI::CRect viewRect(origin.x, origin.y, origin.x + size.x, origin.y + size.y);

    // MacroRingKnob is deliberately absent: it is a ViewCreatorAdapter (C-7a),
    // because it must accept control-tag and the rest of the CControl attribute
    // set, which a createCustomView view never receives.
    if (std::strcmp(name, "CloudView") == 0) {
        auto* cloudView = new UI::CloudView(viewRect, this);
        views_.of(editor).cloudView = cloudView;
        return cloudView;
    }
    if (std::strcmp(name, "DrawerContainer") == 0) {
        auto* drawer = new UI::DrawerContainer(viewRect);
        views_.of(editor).drawer = drawer;
        return drawer;
    }
    // The header preset button: the SHARED flat-outline renderer every other
    // plugin's Presets button uses (Krate::Plugins::drawOutlineButton). It is a
    // CControl, so verifyView() gives it its session tag (9000) and this
    // listener from the session-tag attribute - one valueChanged per click.
    // The update banner, the manual check button and the version label: the shared views every Krate editor carries.
    if (auto* shared = Krate::Plugins::createSharedEditorView(name, attributes, updateChecker_.get(), VERSION_STR,
                                                              views_.of(editor).updateBanner)) {
        return shared;
    }
    // The "ZoomMenu" editor zoom dropdown (plugins/shared/src/ui/zoom_control_view.h). It carries no session-tag,
    // so SeraphisEditSubController leaves it alone.
    if (auto* zoom = Krate::Plugins::createZoomControlView(name, attributes, editor)) {
        return zoom;
    }
    if (std::strcmp(name, "PresetButton") == 0) {
        return new Krate::Plugins::OutlineBrowserButton(viewRect, nullptr, -1, "PRESETS");
    }
    return nullptr;
}

VSTGUI::IController* Controller::createSubController(
    VSTGUI::UTF8StringPtr name,
    const VSTGUI::IUIDescription* /*description*/,
    VSTGUI::VST3Editor* editor) {

    if (name == nullptr || std::strcmp(name, "SeraphisEdit") != 0) {
        return nullptr;
    }

    // The caller owns the result: UIDescription stores it on the view as
    // kCViewControllerAttribute and CView's destructor deletes it
    // (uidescription.cpp:741-755). `editor` is the IController this one
    // delegates everything it does not claim to; it is null only in a headless
    // test that builds the sub-controller directly.
    ++views_.of(editor).subControllerInstances;
    return new UI::SeraphisEditSubController(this, editor, editor);
}

void Controller::didOpen(VSTGUI::VST3Editor* editor) {
    const EditorViews& views = views_.of(editor);

    // Start the (24 h cooldown) update check and the banner's result polling.
    if (updateChecker_) {
        updateChecker_->checkForUpdate(false);
    }
    if (views.updateBanner != nullptr) {
        views.updateBanner->startPolling();
    }

    // The seven drawer pages arrive from the uidesc AFTER DrawerContainer's
    // constructor runs, so "exactly one page visible" is established here, once
    // the tree exists (drawer_container.h:85-89).
    if (views.drawer != nullptr) {
        views.drawer->setActiveTab(0);
    }
    // The selected slot outlives the window; the new views were built on slot A.
    showSelectedSlot(views);

    // FR-047 / SC-026 (T018). REFCOUNTED, never per-view: with two editors open
    // on one instance, the first one to close must not shut the producer down
    // under the second. Only the 0 -> 1 transition opens the gate.
    //
    // The processor's own gate stays the plain std::atomic<bool> C-2 clause 6
    // describes; it never learns the view count.
    if (editorOpenCount_++ == 0) {
        UI::EditMessage message{};
        message.kind = static_cast<std::uint8_t>(0);
        message.a = 1.0f;
        sendEditMessage(message);
    }
#if KRATE_PRESENTATION_API
    presentation_->editorOpened(editor);  // last: the page and the tree are complete
#endif
}

void Controller::willClose(VSTGUI::VST3Editor* editor) {
#if KRATE_PRESENTATION_API
    presentation_->editorClosing(editor);  // first: the frame, the menus and the browser are still alive
#endif
    // The frame is about to destroy every view below, so the caches are dropped
    // FIRST - a cached raw pointer that outlives its frame is precisely the
    // editor-lifecycle use-after-free the ASan/valgrind lanes exist to catch
    // (C-7c, FR-041). Each view cancels its own timer in removed().
    // Unregisters the frame's keyboard hook while the frame is still alive.
    Krate::Plugins::closePresetBrowserIn(Krate::Plugins::frameOf(editor));
    if (const EditorViews* views = views_.find(editor); views != nullptr && views->updateBanner != nullptr) {
        views->updateBanner->stopPolling();
    }
    // This window's set only, its sub-controller count included: another window
    // keeps working.
    views_.forget(editor);

    // A gesture cannot outlive the views it was being driven from. Abandoned
    // rather than flushed: the control it came from is already gone, so the
    // flush would be authoring from a dead view. With another window open the
    // gesture may be that one's, so it is left to end by itself.
    if (views_.empty()) {
        editThrottle_ = EditThrottle{};
        mirrorBlendSnapshotValid_ = false;
    }

    // FR-047 / SC-026 (T018), the closing half. Only the 1 -> 0 transition
    // closes the gate, and the count is FLOORED at 0: an unpaired willClose()
    // (a host that closes a view it never opened through didOpen) must not
    // drive it negative, or the next didOpen would be a -1 -> 0 transition and
    // the gate would stay shut for good.
    if (editorOpenCount_ > 0) {
        if (--editorOpenCount_ == 0) {
            UI::EditMessage message{};
            message.kind = static_cast<std::uint8_t>(0);
            message.a = 0.0f;
            sendEditMessage(message);
        }
    } else {
        editorOpenCount_ = 0;
    }
}

// ==============================================================================
// Phase 11 T017 - the session-state surface the sub-controller drives (C-7b)
// ==============================================================================

void Controller::togglePresetBrowser(VSTGUI::VST3Editor* editor) {
    VSTGUI::CFrame* const frame = Krate::Plugins::frameOf(editor);
    if (frame == nullptr) {
        return;
    }
    if (auto* browser = Krate::Plugins::presetBrowserIn(frame); browser != nullptr && browser->isOpen()) {
        browser->close();
        return;
    }
#if KRATE_PRESENTATION_API
    // In the served window (the last one): closes an open menu; true when it opened the hidden browser itself.
    if (editor == views_.newestEditor() && presentation_->presetBrowserOpening()) {
        return;
    }
#endif
    openPresetBrowserIn(*frame);
}

bool Controller::openPresetBrowserIn(VSTGUI::CFrame& frame) {
    if (presetManager_ == nullptr) {
        return false;
    }
    if (auto* hidden = Krate::Plugins::presetBrowserIn(&frame)) {
        hidden->onCategoryTabChanged(-1);  // "All" with nothing selected, like a new browser
    } else {
        // "All" first, then the config's own subcategory list, so the browser's tabs
        // cannot drift from makeSeraphisPresetConfig()'s single source of truth.
        // The construction itself lives in seraphis_preset_config.h so that SC-008's
        // test asserts against THIS vector rather than a re-typed copy of it.
        Krate::Plugins::addPresetBrowser(frame, *presetManager_, makeSeraphisPresetTabLabels());
    }
    Krate::Plugins::openPresetBrowserIn(&frame);
    return true;
}

Krate::Plugins::PresetBrowserView* Controller::presetBrowserForTest() const {
    return Krate::Plugins::presetBrowserIn(Krate::Plugins::frameOf(views_.newestEditor()));
}

void Controller::toggleDrawer(VSTGUI::VST3Editor* editor) {
    if (const EditorViews* views = views_.find(editor); views != nullptr && views->drawer != nullptr) {
        views->drawer->setOpen(!views->drawer->isOpen());
        showDrawerState(*views);
    }
}

void Controller::setDrawerTab(VSTGUI::VST3Editor* editor, int index) {
    if (const EditorViews* views = views_.find(editor); views != nullptr && views->drawer != nullptr) {
        views->drawer->setActiveTab(index);
        // A tab click on a COLLAPSED drawer must open it: the pages live below
        // the 30 px strip, so switching visibility alone is invisible to the
        // user (the 2026-08-04 dead-tabs bug). setOpen(true) is idempotent, so
        // the kick-style double-fire is harmless here.
        views->drawer->setOpen(true);
        showDrawerState(*views);
    }
}

void Controller::showDrawerState(const EditorViews& views) {
    if (views.drawer != nullptr) {
        showValue(views.drawerHandle, views.drawer->isOpen() ? 1.0f : 0.0f);
    }
}

void Controller::setCloudViewEditMode(VSTGUI::VST3Editor* editor, bool edit) noexcept {
    if (const EditorViews* views = views_.find(editor); views != nullptr && views->cloudView != nullptr) {
        views->cloudView->setMode(edit ? UI::CloudView::Mode::Edit : UI::CloudView::Mode::Observe);
    }
}

void Controller::showSelectedSlot(const EditorViews& views) const {
    if (views.cloudView != nullptr) {
        views.cloudView->setSelectedSlot(selectedSlot_);
    }
    showValue(views.slotBar, static_cast<float>(selectedSlot_) / static_cast<float>(UI::kSessionSlotCount - 1));
}

void Controller::setSelectedSlot(int slot) {
    if (slot < 0 || slot > 3) {
        return;
    }
    selectedSlot_ = slot;
    // T018: a slot change ENDS any blend gesture on the display mirror, exactly
    // as kind 6 does on the processor (processor.cpp's applyEditMessage case 6).
    // Without it the next kind 4 would blend from a snapshot of the OTHER slot.
    mirrorBlendSnapshotValid_ = false;
    views_.forEach([this](const EditorViews& views) { showSelectedSlot(views); });

    UI::EditMessage message{};
    message.kind = static_cast<std::uint8_t>(6);
    message.slot = static_cast<std::uint8_t>(slot);
    sendEditMessage(message);
}

void Controller::registerMacroRing(VSTGUI::VST3Editor* editor, UI::MacroRingKnob* ring) noexcept {
    if (ring == nullptr) {
        return;
    }
    for (UI::MacroRingKnob*& cached : views_.of(editor).macroRings) {
        if (cached == ring) {
            return;
        }
        if (cached == nullptr) {
            cached = ring;
            return;
        }
    }
    // A sixth ring in the document is a uidesc defect, and SC-004 arm 1 (which
    // counts them by dynamic_cast in the built frame) is its detector. Dropping
    // the overflow here is what keeps this method from writing out of bounds.
}

void Controller::registerDrawerHandle(VSTGUI::VST3Editor* editor, VSTGUI::CControl* handle) {
    views_.of(editor).drawerHandle = handle;
}

void Controller::registerSlotBar(VSTGUI::VST3Editor* editor, VSTGUI::CControl* slotBar) {
    views_.of(editor).slotBar = slotBar;
}

// ==============================================================================
// Phase 11 T018 - the gesture throttle and its terminal flush (FR-048, SC-027)
// ==============================================================================
// UI thread only. One gesture at a time, because one pointer is in flight at a
// time; a beginEditGesture() while another gesture is live simply restarts the
// window, which is what an interrupted drag should do.

void Controller::beginEditGesture() noexcept {
    editThrottle_.active = true;
    editThrottle_.hasPending = false;
    editThrottle_.sawValue = false;
    editThrottle_.pending = UI::EditMessage{};
    // The CLOCK EPOCH, so the FIRST value of a gesture is never withheld: the
    // user must see the drag respond immediately, not 33 ms later.
    editThrottle_.lastSend = std::chrono::steady_clock::time_point{};
}

void Controller::onEditGestureValue(const UI::EditMessage& m) {
    editThrottle_.pending = m;
    editThrottle_.hasPending = true;
    editThrottle_.sawValue = true;

    // FR-046 clause 3 / FR-029: the local mirror write happens for EVERY staged
    // value, whether or not the throttle lets this one onto the wire, and it
    // never substitutes for a send.
    applyEditToMirror(m);

    const auto now = std::chrono::steady_clock::now();
    if ((now - editThrottle_.lastSend) >= kEditThrottleInterval) {
        sendEditMessage(editThrottle_.pending);
        editThrottle_.lastSend = now;
        editThrottle_.hasPending = false;
    }
}

void Controller::endEditGesture() {
    // UNCONDITIONAL for any gesture that staged a value - including the case
    // where the throttle has just sent an identical message. FR-048 accepts at
    // most one redundant duplicate; it does NOT accept a dropped final value,
    // which is what a `if (hasPending)` flush would produce whenever the user
    // released the drag inside an unexpired window.
    if (editThrottle_.sawValue) {
        sendEditMessage(editThrottle_.pending);
    }
    editThrottle_.active = false;
    editThrottle_.hasPending = false;
    editThrottle_.sawValue = false;
}

// ==============================================================================
// Phase 11 T018 - FR-046 clause 3: the ONE mirror mutation site
// ==============================================================================
// The same Layer 2 functions Processor::applyEditMessage applies, in the same
// order and with the same guards (processor.cpp:3706-3781), so the display and
// the audio move together without the mirror ever being read back from the
// processor (C-11 clause 4 - divergence is cosmetic by construction).
//
// Kinds 0 (editor gate), 2 (pan) and 3 (mask) carry no SpectralState change and
// are deliberately absent: pan and mask live on HarmonicCloud's per-partial
// override table, not in a morph slot.
void Controller::applyEditToMirror(const UI::EditMessage& m) noexcept {
    const auto slot = static_cast<std::size_t>(m.slot);
    if (slot >= slotMirror_.size()) {
        return;
    }

    switch (m.kind) {
        case 1:  // PartialRatioAmp
            Krate::DSP::setPartial(slotMirror_[slot], static_cast<std::size_t>(m.index), m.a,
                                   m.b);
            return;

        case 4: {  // BlendStates - ABSOLUTE, from the latched pristine A (Q2)
            if (!mirrorBlendSnapshotValid_) {
                return;  // no live kind-7 snapshot for this gesture -> DROPPED
            }
            // The range test happens IN FLOAT, before the cast, for the same
            // reason the processor's does: `b` carries slot B as a float and a
            // static_cast<int> of a float outside int's range is undefined.
            if (!(m.b >= 0.0f) || !(m.b < 4.0f)) {
                return;
            }
            const auto bIndex = static_cast<std::size_t>(m.b);
            slotMirror_[slot] =
                Krate::DSP::blendStates(mirrorBlendSnapshot_, slotMirror_[bIndex], m.a);
            return;
        }

        case 5:  // TiltState - `a` is an ABSOLUTE dB/oct (C-6), never a delta
            Krate::DSP::tiltState(slotMirror_[slot], m.a);
            return;

        case 6:  // SlotSelect - a slot change ENDS any gesture
            mirrorBlendSnapshotValid_ = false;
            return;

        case 7:  // BlendBegin - latches A and writes nothing
            mirrorBlendSnapshot_ = slotMirror_[slot];
            mirrorBlendSnapshotValid_ = true;
            return;

        default:
            return;
    }
}

// ==============================================================================
// Phase 11 - IDataExchangeReceiver (FR-016, SC-006 arm (h))
// ==============================================================================

void PLUGIN_API Controller::queueOpened(
    Vst::DataExchangeUserContextID /*userContextID*/,
    uint32 /*blockSize*/,
    TBool& dispatchOnBackgroundThread) {
    // UI thread. cachedCloudFrame_ is then written and read on one thread only,
    // so the cloud view's timer needs no mutex to read it.
    dispatchOnBackgroundThread = static_cast<TBool>(false);
}

void PLUGIN_API Controller::queueClosed(Vst::DataExchangeUserContextID /*userContextID*/) {
    // Nothing to release - cachedCloudFrame_ is a POD value, not a view into
    // the queue's memory.
}

void PLUGIN_API Controller::onDataExchangeBlocksReceived(
    Vst::DataExchangeUserContextID /*userContextID*/,
    uint32 numBlocks,
    Vst::DataExchangeBlock* blocks,
    TBool /*onBackgroundThread*/) {
    if (blocks == nullptr) {
        return;
    }

    // MOST RECENT WINS. Every valid block in the delivery overwrites the cache,
    // so the LAST one survives; older frames are discarded, never queued. A
    // cloud view redrawing at 30 Hz wants the newest constellation, not a
    // backlog (Membrum's rule, controller.cpp:1719-1726).
    for (uint32 i = 0; i < numBlocks; ++i) {
        if (blocks[i].data != nullptr && blocks[i].size >= sizeof(CloudFrame)) {
            std::memcpy(&cachedCloudFrame_, blocks[i].data, sizeof(CloudFrame));
        }
    }
}

// ==============================================================================
// IMessage fallback - hosts without the native DataExchange API deliver blocks
// as IMessage payloads; the SDK helper decodes them and calls
// onDataExchangeBlocksReceived() above. Returns true iff the message WAS such a
// payload, so anything else still reaches EditControllerEx1.
// ==============================================================================
tresult PLUGIN_API Controller::notify(Vst::IMessage* message) {
    if (message == nullptr) {
        return EditControllerEx1::notify(message);
    }

    if (dataExchangeReceiver_.onMessage(message)) {
        return kResultOk;
    }

    // The processor's reply to a preset save (state-path-audit T1).
    if (presetManager_ && Krate::Plugins::forwardStateBytes(message, *presetManager_)) {
        return kResultOk;
    }

    return EditControllerEx1::notify(message);
}

}  // namespace Seraphis
