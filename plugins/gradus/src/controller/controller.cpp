// ==============================================================================
// Gradus Controller Implementation
// ==============================================================================

#include "controller.h"
#include "../plugin_ids.h"
#include "../version.h"
#include "../parameters/arpeggiator_params.h"
#include "../parameters/component_state.h"
#include "../parameters/speed_curve_message.h"
#include "../preset/gradus_preset_config.h"
#include "preset/preset_state_transport.h"
#include "../update/gradus_update_config.h"

#include "ui/arp_lane_editor.h"
#include "ui/arp_modifier_lane.h"
#include "ui/arp_condition_lane.h"
#include "ui/arp_chord_lane.h"
#include "ui/arp_inversion_lane.h"
#include "ui/outline_button.h"
#include "ui/preset_overlays.h"
#include "ui/update_banner_view.h"
#include "ui/krate_vst3_editor.h"
#include "ui/editor_zoom.h"
#include "ui/zoom_control_view.h"
#include "../ui/ring_display.h"
#include "../ui/detail_strip.h"
#include "../ui/speed_curve_editor.h"
#include "../ui/speed_curve_data.h"
#include "../ui/piano_roll_view.h"

#include "vstgui/lib/controls/ccontrol.h"

#include "public.sdk/source/common/memorystream.h"
#include "base/source/fstreamer.h"

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace Gradus {

tresult PLUGIN_API Controller::initialize(FUnknown* context)
{
    tresult result = EditControllerEx1::initialize(context);
    if (result != kResultOk)
        return result;

    // Register all arpeggiator parameters (shared IDs with Ruinae)
    registerArpParams(parameters);

    // Register Sequencer Note lane parameters (spec 142, Gradus-only)
    registerSequencerNoteLaneParams(parameters);

    // Every state parameter's default is a fresh processor's value, through the one
    // state -> parameter mapping (state-path audit Phase 5): the registrations' own
    // defaults had drifted (Range Mode registered Wrap while the processor ran Clamp,
    // and 145 values normalized by another formula), and a load of an older state
    // leaves its missing sections at these defaults on both components.
    {
        auto fresh = std::make_unique<ArpeggiatorParams>();
        makeFreshArpState(*fresh);
        applyArpStateToParams(*fresh, [this](ParamID id, ParamValue value) {
            if (Parameter* param = parameters.getParameter(id)) {
                param->getInfo().defaultNormalizedValue = value;
                param->setNormalized(value);
            }
        });
    }

    // Audition sound parameters
    parameters.addParameter(STR16("Audition Enabled"), nullptr, 1,
        0.0, ParameterInfo::kCanAutomate, kAuditionEnabledId);

    parameters.addParameter(
        new RangeParameter(STR16("Audition Volume"), kAuditionVolumeId,
            STR16("%"), 0.0, 1.0, 0.7,
            0, ParameterInfo::kCanAutomate));

    parameters.addParameter(createDropdownParameter(
        STR16("Audition Waveform"), kAuditionWaveformId,
        { STR16("Sine"), STR16("Saw"), STR16("Square") }));

    parameters.addParameter(
        new RangeParameter(STR16("Audition Decay"), kAuditionDecayId,
            STR16("ms"), 10.0, 2000.0, 200.0,
            0, ParameterInfo::kCanAutomate));

    // Preset manager
    createPresetManager({}, {});

    // Update checker
    updateChecker_ = std::make_unique<Krate::Plugins::UpdateChecker>(makeGradusUpdateConfig());

    return kResultOk;
}

void Controller::createPresetManager(std::filesystem::path userDirOverride,
                                     std::filesystem::path factoryDirOverride)
{
    // One state writer, one apply path (specs/state-path-audit T1, T5): a save writes the processor's own getState
    // bytes, asked for by message (hosts do not answer IComponent on their component handler); a load runs the
    // processor's setState and mirrors the same bytes (loadComponentStateWithNotify), with no performEdit replay.
    presetManager_ = std::make_unique<Krate::Plugins::PresetManager>(
        makeGradusPresetConfig(), std::move(userDirOverride),
        std::move(factoryDirOverride));
    presetManager_->setStateRequester([this](std::uint32_t requestId) {
        return Krate::Plugins::requestProcessorState(*this, requestId);
    });
    presetManager_->setLoadProvider(
        [this](Steinberg::IBStream* stream,
               const Krate::Plugins::PresetInfo& /*info*/) -> bool {
            return loadComponentStateWithNotify(stream);
        });
}

tresult PLUGIN_API Controller::terminate()
{
    // updateChecker_ and presetManager_ stay until the destructor: an editor a host has not
    // closed yet still polls the checker (update banner, Check for Updates button) and its
    // preset browser and save dialog hold the manager, and that editor holds a reference
    // to this controller, so the destructor runs only after its views are gone
    return EditControllerEx1::terminate();
}

tresult PLUGIN_API Controller::setComponentState(IBStream* state)
{
    if (!state)
        return kResultFalse;

    // The one reader (parameters/component_state.h), into a fresh state, as
    // Processor::setState does: the same version gate, and a section an older
    // stream lacks takes its default on both components. Then the one mapping.
    auto loaded = std::make_unique<ArpeggiatorParams>();
    makeFreshArpState(*loaded);
    if (!readComponentState(state, *loaded))
        return kResultFalse;
    applyArpStateToParams(*loaded, [this](ParamID id, ParamValue value) { setParamNormalized(id, value); });
    applySpeedCurves(*loaded);

    // Audition params are session-only — not restored from presets

    return kResultOk;
}

void Controller::applySpeedCurves(const ArpeggiatorParams& state)
{
    // The state holds engine-order lanes; the editors sit in ring order. Nothing is
    // sent: the processor's setState applies the curves and depths of every load.
    for (size_t ringIdx = 0; ringIdx < kSpeedCurveRingToEngineLane.size(); ++ringIdx) {
        const SpeedCurveData& curve = state.speedCurves[kSpeedCurveRingToEngineLane[ringIdx]];
        speedCurveData_[ringIdx] = curve;
        speedCurves_.forEach([&curve, ringIdx](SpeedCurveViews& views) {
            if (views.editors[ringIdx])
                views.editors[ringIdx]->setCurveData(curve);
        });
    }
    hasSpeedCurveData_ = true;
    speedCurves_.forEach([](SpeedCurveViews& views) { refreshSpeedCurveBar(views); });
}

// ==============================================================================
// Parameter Display Formatting
// ==============================================================================

tresult PLUGIN_API Controller::getParamStringByValue(
    ParamID id, ParamValue valueNormalized, String128 string)
{
    // Try arp params first
    if (formatArpParam(id, valueNormalized, string) == kResultTrue)
        return kResultTrue;

    // Audition params
    char buf[32];
    switch (id) {
        case kAuditionVolumeId:
            snprintf(buf, sizeof(buf), "%.0f%%", valueNormalized * 100.0);
            Steinberg::UString(string, 128).fromAscii(buf);
            return kResultTrue;
        case kAuditionDecayId: {
            float ms = static_cast<float>(10.0 + valueNormalized * 1990.0);
            if (ms >= 1000.0f)
                snprintf(buf, sizeof(buf), "%.2f s", ms / 1000.0f);
            else
                snprintf(buf, sizeof(buf), "%.0f ms", ms);
            Steinberg::UString(string, 128).fromAscii(buf);
            return kResultTrue;
        }
        default:
            break;
    }

    // MIDI Delay: per-step time display (depends on sync mode)
    if (id >= kArpMidiDelayTimeStep0Id && id <= kArpMidiDelayTimeStep31Id) {
        int step = static_cast<int>(id - kArpMidiDelayTimeStep0Id);
        auto syncId = static_cast<ParamID>(kArpMidiDelayTimeModeStep0Id + step);
        auto* syncParam = getParameterObject(syncId);
        bool synced = syncParam ? (syncParam->getNormalized() >= 0.5) : true;

        if (synced) {
            // Note value display: snap to nearest of 30 entries
            int idx = std::clamp(static_cast<int>(std::round(valueNormalized * 29.0)), 0, 29);
            static constexpr const char* kNoteLabels[30] = {
                "1/64T","1/64","1/64D","1/32T","1/32","1/32D",
                "1/16T","1/16","1/16D","1/8T","1/8","1/8D",
                "1/4T","1/4","1/4D","1/2T","1/2","1/2D",
                "1/1T","1/1","1/1D","2/1T","2/1","2/1D",
                "3/1T","3/1","3/1D","4/1T","4/1","4/1D"
            };
            Steinberg::UString(string, 128).fromAscii(kNoteLabels[idx]);
        } else {
            float ms = static_cast<float>(10.0 + valueNormalized * 1990.0);
            char text[32];
            if (ms >= 1000.0f)
                snprintf(text, sizeof(text), "%.2f s", static_cast<double>(ms) / 1000.0);
            else
                snprintf(text, sizeof(text), "%.0f ms", static_cast<double>(ms));
            Steinberg::UString(string, 128).fromAscii(text);
        }
        return kResultTrue;
    }
    // MIDI Delay: feedback count
    if (id >= kArpMidiDelayFeedbackStep0Id && id <= kArpMidiDelayFeedbackStep31Id) {
        int count = static_cast<int>(std::round(valueNormalized * 16.0));
        char text[32];
        snprintf(text, sizeof(text), "%d", count);
        Steinberg::UString(string, 128).fromAscii(text);
        return kResultTrue;
    }
    // MIDI Delay: velocity decay
    if (id >= kArpMidiDelayVelDecayStep0Id && id <= kArpMidiDelayVelDecayStep31Id) {
        char text[32];
        snprintf(text, sizeof(text), "%.0f%%", valueNormalized * 100.0);
        Steinberg::UString(string, 128).fromAscii(text);
        return kResultTrue;
    }
    // MIDI Delay: pitch shift
    if (id >= kArpMidiDelayPitchShiftStep0Id && id <= kArpMidiDelayPitchShiftStep31Id) {
        int semi = static_cast<int>(std::round(valueNormalized * 48.0 - 24.0));
        char text[32];
        snprintf(text, sizeof(text), "%+d st", semi);
        Steinberg::UString(string, 128).fromAscii(text);
        return kResultTrue;
    }
    // MIDI Delay: gate scaling
    if (id >= kArpMidiDelayGateScaleStep0Id && id <= kArpMidiDelayGateScaleStep31Id) {
        float pct = static_cast<float>(0.1 + valueNormalized * 1.9) * 100.0f;
        char text[32];
        snprintf(text, sizeof(text), "%.0f%%", static_cast<double>(pct));
        Steinberg::UString(string, 128).fromAscii(text);
        return kResultTrue;
    }
    // MIDI Delay: time mode
    if (id >= kArpMidiDelayTimeModeStep0Id && id <= kArpMidiDelayTimeModeStep31Id) {
        Steinberg::UString(string, 128).fromAscii(valueNormalized >= 0.5 ? "Sync" : "Free");
        return kResultTrue;
    }
    // MIDI Delay: active toggle
    if (id >= kArpMidiDelayActiveStep0Id && id <= kArpMidiDelayActiveStep31Id) {
        Steinberg::UString(string, 128).fromAscii(valueNormalized >= 0.5 ? "On" : "Off");
        return kResultTrue;
    }

    return EditControllerEx1::getParamStringByValue(id, valueNormalized, string);
}

// ==============================================================================
// IMessage Handler
// ==============================================================================

tresult PLUGIN_API Controller::notify(IMessage* message)
{
    if (!message) return kResultFalse;

    // The processor's only message: its reply to a preset save (state-path-audit T1).
    if (presetManager_ && Krate::Plugins::forwardStateBytes(message, *presetManager_))
        return kResultOk;
    return EditControllerEx1::notify(message);
}

// ==============================================================================
// VST3Editor Delegate
// ==============================================================================

IPlugView* PLUGIN_API Controller::createView(FIDString name)
{
    if (FIDStringsEqual(name, ViewType::kEditor))
    {
        auto* view = new Krate::Plugins::KrateVST3Editor(this, "editor", "editor.uidesc");
        // Editor zoom, remembered per computer beside the update checker's state (specs/ui-zoom/plan.md 7.1).
        view->enableZoom(makeGradusUpdateConfig().pluginName);
        return view;
    }
    return nullptr;
}

VSTGUI::CView* Controller::createCustomView(
    VSTGUI::UTF8StringPtr name,
    const VSTGUI::UIAttributes& attributes,
    [[maybe_unused]] const VSTGUI::IUIDescription* description,
    VSTGUI::VST3Editor* editor)
{
    std::string viewName(name ? name : "");
    VSTGUI::CPoint origin(0, 0);
    VSTGUI::CPoint size(100, 100);
    attributes.getPointAttribute("origin", origin);
    attributes.getPointAttribute("size", size);
    VSTGUI::CRect viewRect(origin.x, origin.y, origin.x + size.x, origin.y + size.y);

    if (viewName == "PresetBrowserButton") {
        return new Krate::Plugins::OutlineActionButton(viewRect, "Presets", [editor] {
            Krate::Plugins::openPresetBrowserIn(Krate::Plugins::frameOf(editor));
        });
    }
    if (viewName == "SavePresetButton") {
        return new Krate::Plugins::OutlineActionButton(viewRect, "Save", [editor] {
            Krate::Plugins::openSavePresetDialogIn(Krate::Plugins::frameOf(editor), "Classic");
        });
    }

    // The update banner, the manual check button and the version label: the shared
    // views every Krate editor carries.
    if (auto* shared = Krate::Plugins::createSharedEditorView(
            name, attributes, updateChecker_.get(), VERSION_STR, updateBannerView_))
        return shared;

    // The "ZoomMenu" editor zoom dropdown (plugins/shared/src/ui/zoom_control_view.h).
    if (auto* zoom = Krate::Plugins::createZoomControlView(name, attributes, editor))
        return zoom;

    if (viewName == "RingDisplay") {
        auto* display = new RingDisplay(viewRect);
        ringDisplay_ = display;
        return display;
    }

    if (viewName == "DetailStrip") {
        auto* strip = new DetailStrip(viewRect);
        detailStrip_ = strip;
        return strip;
    }

    // Spec 142: Piano-roll custom view for the Sequencer Note lane.
    // Hosted inside a UIViewSwitchContainer (PianoRollContent template);
    // recreated each time the user switches Source = Sequencer, so the
    // controller's pianoRollView_ pointer is recaptured per swap.
    if (viewName == "PianoRollView") {
        auto* prv = new PianoRollView(viewRect, this);
        pianoRollView_ = prv;
        return prv;
    }

    return nullptr;
}

void Controller::didOpen(VSTGUI::VST3Editor* editor)
{
    activeEditor_ = editor;

    // Construct arp lanes and wire to ring display + detail strip
    // (must happen here, after all views are created from uidesc)
    constructArpLanes();

    // Start UI sync timer (~30fps) for thread-safe deferred view updates
    viewSyncTimer_ = VSTGUI::makeOwned<VSTGUI::CVSTGUITimer>(
        [this](VSTGUI::CVSTGUITimer*) { syncViewsFromParams(); }, 33);

    // Create preset browser and save dialog overlay views
    if (auto* frame = editor->getFrame()) {
        // The editor area in unzoomed coordinates: frame->getViewSize() is the zoomed window.
        auto frameSize = Krate::Plugins::frameDesignRect(*frame);

        if (presetManager_) {
            Krate::Plugins::addPresetBrowser(*frame, *presetManager_, getGradusTabLabels());
            Krate::Plugins::addSavePresetDialog(*frame, *presetManager_, makeGradusPresetConfig().subcategoryNames);
        }
    }

    // Start update check and banner polling
    if (updateChecker_)
        updateChecker_->checkForUpdate(false);
    if (updateBannerView_)
        updateBannerView_->startPolling();
}

void Controller::willClose([[maybe_unused]] VSTGUI::VST3Editor* editor)
{
    // Stop the sync timer before tearing down views
    viewSyncTimer_ = nullptr;

    // Stop update banner polling (view is owned by frame)
    if (updateBannerView_) {
        updateBannerView_->stopPolling();
        updateBannerView_ = nullptr;
    }

    // Null all lane pointers (VSTGUI owns their lifetime)
    velocityLane_ = nullptr;
    gateLane_ = nullptr;
    pitchLane_ = nullptr;
    ratchetLane_ = nullptr;
    modifierLane_ = nullptr;
    conditionLane_ = nullptr;
    chordLane_ = nullptr;
    inversionLane_ = nullptr;
    midiDelayLane_ = nullptr;
    ringDataBridge_.clearLanes();
    ringDisplay_ = nullptr;
    detailStrip_ = nullptr;
    laneSwingKnobs_.fill(nullptr);
    laneJitterKnobs_.fill(nullptr);
    ratchetDecayKnob_ = nullptr;
    ratchetDecayLabel_ = nullptr;
    ratchetSubSwingKnob_ = nullptr;
    ratchetSubSwingLabel_ = nullptr;
    strumTimeKnob_ = nullptr;
    strumTimeLabel_ = nullptr;
    strumDirectionMenu_ = nullptr;
    strumDirectionLabel_ = nullptr;
    velCurveKnob_ = nullptr;
    velCurveLabel_ = nullptr;
    velCurveTypeMenu_ = nullptr;
    velCurveTypeLabel_ = nullptr;
    transposeKnob_ = nullptr;
    transposeLabel_ = nullptr;
    pinNoteKnob_ = nullptr;
    pinNoteLabel_ = nullptr;
    rangeLowKnob_ = nullptr;
    rangeLowLabel_ = nullptr;
    rangeHighKnob_ = nullptr;
    rangeHighLabel_ = nullptr;
    rangeModeMenu_ = nullptr;
    pinFlagStrip_ = nullptr;
    markovEditor_ = nullptr;
    // Spec 142: piano-roll view is VSTGUI-owned via the UIViewSwitchContainer
    // template. We only drop the cache pointer here — the view is torn down
    // by the frame.
    pianoRollView_ = nullptr;
    // Unregister listeners from the speed-curve controls BEFORE removing the
    // container. It owns the toggle/label/knobs/preset as child views, so
    // frame->removeView(container) destroys them. Touching them after that —
    // even a dynamic_cast — is a use-after-free that crashes inside
    // __dynamic_cast when the host closes the editor window (EXC_BAD_ACCESS /
    // pointer-auth failure). Unregister while the controls are still alive. (W9)
    // Only this window's: another open editor keeps its own.
    if (SpeedCurveViews* views = speedCurves_.find(editor)) {
        if (auto* ctrl = dynamic_cast<VSTGUI::CControl*>(views->toggle))
            ctrl->unregisterControlListener(views->toggleListener.get());
        if (auto* ctrl = dynamic_cast<VSTGUI::CControl*>(views->presetMenu))
            ctrl->unregisterControlListener(views->presetListener.get());
        for (auto* knob : views->depthKnobs) {
            if (auto* ctrl = dynamic_cast<VSTGUI::CControl*>(knob))
                ctrl->unregisterControlListener(views->depthListener.get());
        }
        // The frame owns these views — remove after unregistering.
        if (auto* frame = editor->getFrame()) {
            for (auto* curveEditor : views->editors) {
                if (curveEditor) frame->removeView(curveEditor);
            }
            if (views->container) frame->removeView(views->container);
        }
        speedCurves_.forget(editor);
    }
    activeEditor_ = nullptr;
}

// ==============================================================================
// Speed Curve IMessage Sending
// ==============================================================================
// `laneIndex` is the engine lane (Vel, Gate, Pitch, Mod, Ratchet, Cond, Chord,
// Inv); editor call sites map their ring lane through kSpeedCurveRingToEngineLane.

void Controller::sendSpeedCurveTable(size_t laneIndex, const SpeedCurveData& data)
{
    auto msg = Steinberg::owned(allocateMessage());
    if (!msg) return;

    // Send depth value directly (bypasses parameter system which may not relay
    // programmatically-created knob values back to processParameterChanges).
    // Read from the lane's own parameter (engine order, like laneIndex): the
    // depth knob writes it before its sub-listener calls here (R-208).
    float depthVal = 0.0f;
    if (laneIndex < 8) {
        depthVal = static_cast<float>(getParamNormalized(
            static_cast<ParamID>(kArpVelocityLaneSpeedCurveDepthId + laneIndex)));
    }
    if (!fillSpeedCurveTableMessage(*msg, laneIndex, data, depthVal)) return;

    sendMessage(msg);
}

void Controller::commitSpeedCurve(size_t ringLane, const SpeedCurveData& data)
{
    speedCurveData_[ringLane] = data;
    hasSpeedCurveData_ = true;
    // The copy, not `data`: that can be the curve an editor holds and is about to be given again.
    const SpeedCurveData& kept = speedCurveData_[ringLane];
    speedCurves_.forEach([&kept, ringLane](SpeedCurveViews& views) {
        if (views.editors[ringLane])
            views.editors[ringLane]->setCurveData(kept);
        refreshSpeedCurveBar(views);
    });
    sendSpeedCurveTable(kSpeedCurveRingToEngineLane[ringLane], kept);
}

void Controller::refreshSpeedCurveBar(SpeedCurveViews& views)
{
    const int lane = views.selectedLane;
    // The MIDI Delay lane (index 8) has no speed curve — hide everything.
    const bool hasSpeedCurve = (lane >= 0 && lane < 8);
    const SpeedCurveEditor* selected = hasSpeedCurve ? views.editors[static_cast<size_t>(lane)] : nullptr;
    const bool curveEnabled = selected != nullptr && selected->curveData().enabled;
    for (int i = 0; i < 8; ++i) {
        const bool shown = i == lane && curveEnabled;
        if (views.editors[static_cast<size_t>(i)])
            views.editors[static_cast<size_t>(i)]->setVisible(shown);
        if (views.depthKnobs[static_cast<size_t>(i)])
            views.depthKnobs[static_cast<size_t>(i)]->setVisible(shown);
    }
    if (auto* toggle = dynamic_cast<VSTGUI::CControl*>(views.toggle)) {
        toggle->setValueNormalized(curveEnabled ? 1.0f : 0.0f);
        toggle->invalid();
    }
    if (views.depthLabel)
        views.depthLabel->setVisible(curveEnabled);
    if (views.presetMenu)
        views.presetMenu->setVisible(curveEnabled);
    if (curveEnabled) {
        const int presetIdx = selected->curveData().presetIndex;
        if (auto* menu = dynamic_cast<VSTGUI::COptionMenu*>(views.presetMenu);
            menu && presetIdx >= 0 && presetIdx < kSpeedCurvePresetCount)
            menu->setCurrent(presetIdx);
    }
    // Hide the entire bar on the MIDI Delay lane, otherwise resize it to match the enabled/collapsed state
    if (views.container) {
        views.container->setVisible(hasSpeedCurve);
        if (hasSpeedCurve) {
            auto r = views.container->getViewSize();
            r.right = r.left + (curveEnabled ? 208.0f : 74.0f);
            views.container->setViewSize(r);
            views.container->setMouseableArea(r);
            views.container->invalid();
        }
    }
}

} // namespace Gradus
