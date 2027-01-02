// ==============================================================================
// Gradus Controller Implementation
// ==============================================================================

#include "controller.h"
#include "source_mode_disable_list.h"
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
#include "vstgui/lib/controls/coptionmenu.h"

#include "public.sdk/source/common/memorystream.h"
#include "base/source/fstreamer.h"

#include <vector>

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

    // What the host sends the MIDI controllers to (getMidiControllerAssignment): not for the user, never saved
    parameters.addParameter(STR16("MIDI Panic"), nullptr, 0, 0.0,
        ParameterInfo::kCanAutomate | ParameterInfo::kIsHidden, kMidiPanicId);
    parameters.addParameter(STR16("Sustain Pedal"), nullptr, 1, 0.0,
        ParameterInfo::kCanAutomate | ParameterInfo::kIsHidden, kMidiSustainId);
    parameters.addParameter(STR16("Pitch Bend"), nullptr, 0, 0.5,
        ParameterInfo::kCanAutomate | ParameterInfo::kIsHidden, kMidiPitchBendId);
    parameters.addParameter(STR16("Mod Wheel"), nullptr, 0, 0.0,
        ParameterInfo::kCanAutomate | ParameterInfo::kIsHidden, kMidiModWheelId);
    parameters.addParameter(STR16("Aftertouch"), nullptr, 0, 0.0,
        ParameterInfo::kCanAutomate | ParameterInfo::kIsHidden, kMidiAftertouchId);

    // Preset manager
    createPresetManager({}, {});

    // Update checker
    updateChecker_ = std::make_unique<Krate::Plugins::UpdateChecker>(makeGradusUpdateConfig());

    configureWindows();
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
    windows_.terminate();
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
        windows_.forEach([&curve, ringIdx](EditorWindows::Window& window) {
            if (auto* editor = window->speedCurves.editors[ringIdx].get())
                editor->setCurveData(curve);
        });
    }
    hasSpeedCurveData_ = true;
    windows_.forEach([](EditorWindows::Window& window) { refreshSpeedCurveBar(window->speedCurves); });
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
// MIDI Controllers
// ==============================================================================

tresult PLUGIN_API Controller::getMidiControllerAssignment(
    int32 busIndex, int16 /*channel*/, CtrlNumber midiControllerNumber, ParamID& id)
{
    if (busIndex != 0)
        return kResultFalse;
    switch (midiControllerNumber) {
        case kCtrlAllSoundsOff:
        case kCtrlAllNotesOff:
            id = kMidiPanicId;
            return kResultOk;
        case kCtrlSustainOnOff:
            id = kMidiSustainId;
            return kResultOk;
        case kPitchBend:
            id = kMidiPitchBendId;
            return kResultOk;
        case kCtrlModWheel:
            id = kMidiModWheelId;
            return kResultOk;
        case kAfterTouch:
            id = kMidiAftertouchId;
            return kResultOk;
        default:
            return kResultFalse;
    }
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
            name, attributes, updateChecker_.get(), VERSION_STR, windows_.banner(editor)))
        return shared;

    // The "ZoomMenu" editor zoom dropdown (plugins/shared/src/ui/zoom_control_view.h).
    if (auto* zoom = Krate::Plugins::createZoomControlView(name, attributes, editor))
        return zoom;

    if (viewName == "RingDisplay") {
        auto* display = new RingDisplay(viewRect);
        windows_.of(editor)->ringDisplay = display;
        return display;
    }

    if (viewName == "DetailStrip") {
        auto* strip = new DetailStrip(viewRect);
        windows_.of(editor)->detailStrip = strip;
        return strip;
    }

    // Spec 142: Piano-roll custom view for the Sequencer Note lane.
    // Hosted inside a UIViewSwitchContainer (PianoRollContent template);
    // recreated each time the user switches Source = Sequencer. It follows its
    // parameters by itself, so the controller keeps no pointer to it.
    if (viewName == "PianoRollView")
        return new PianoRollView(viewRect, this);

    // The speed curve of that lane, on the same page
    if (auto* curveView = createSequencerCurveView(viewName, viewRect, windows_.of(editor)))
        return curveView;

    return nullptr;
}

void Controller::configureWindows()
{
    // Field by field: GCC may report the hooks that a braced list leaves out.
    EditorWindows::Hooks hooks;
    hooks.opened = [this](EditorWindows::Window& window) {
        // After all views are created from uidesc
        constructArpLanes(window);
        // Everything that the ticks before this window was open have shown in the others
        syncWindow(window, ~0u);

        std::vector<Steinberg::Vst::Parameter*> dimmed;
        dimmed.reserve(kSourceSequencerDisabledParamIds.size() + 1);
        for (const uint32_t id : kSourceSequencerDisabledParamIds)
            dimmed.push_back(getParameterObject(id));
        dimmed.push_back(getParameterObject(kSourceSeqDisabledRangeModeId));
        window.watch(dimmed, [this](EditorWindows::Window& from, ParamID) { dimForSource(from); }, false);

        if (window.frame() != nullptr && presetManager_) {
            Krate::Plugins::addPresetBrowser(*window.frame(), *presetManager_, getGradusTabLabels());
            Krate::Plugins::addSavePresetDialog(*window.frame(), *presetManager_, makeGradusPresetConfig().subcategoryNames);
        }
        if (updateChecker_)
            updateChecker_->checkForUpdate(false);
    };
    hooks.closing = [](EditorWindows::Window& window) {
        // The ring lives until the frame closes, its data only as long as the window's set.
        if (window->ringDisplay)
            window->ringDisplay->getRenderer()->setDataSource(nullptr);
    };
    // The deferred view updates of setParamNormalized, ~30fps
    hooks.tickIntervalMs = 33;
    hooks.tick = [this] { tickDirtyFlags_ = takePendingViewDirtyFlags(); };
    hooks.tickWindow = [this](EditorWindows::Window& window) { syncWindow(window, tickDirtyFlags_); };
    windows_.configure(std::move(hooks));
}

void Controller::didOpen(VSTGUI::VST3Editor* editor) { windows_.didOpen(editor); }

void Controller::willClose(VSTGUI::VST3Editor* editor) { windows_.willClose(editor); }

// ==============================================================================
// Speed Curve IMessage Sending
// ==============================================================================
// `laneIndex` is the engine lane (Vel, Gate, Pitch, Mod, Ratchet, Cond, Chord,
// Inv, MIDI Delay, Sequencer Note); editor call sites map their ring lane through kSpeedCurveRingToEngineLane.

void Controller::sendSpeedCurveTable(size_t laneIndex, const SpeedCurveData& data)
{
    auto msg = Steinberg::owned(allocateMessage());
    if (!msg) return;

    // Send depth value directly (bypasses parameter system which may not relay
    // programmatically-created knob values back to processParameterChanges).
    // Read from the lane's own parameter (engine order, like laneIndex): the
    // depth knob writes it before its sub-listener calls here (R-208).
    const auto depthVal = static_cast<float>(getParamNormalized(kSpeedCurveDepthIds[laneIndex]));
    if (!fillSpeedCurveTableMessage(*msg, laneIndex, data, depthVal)) return;

    sendMessage(msg);
}

void Controller::commitSpeedCurve(size_t ringLane, const SpeedCurveData& data)
{
    speedCurveData_[ringLane] = data;
    hasSpeedCurveData_ = true;
    // The copy, not `data`: that can be the curve an editor holds and is about to be given again.
    const SpeedCurveData& kept = speedCurveData_[ringLane];
    windows_.forEach([&kept, ringLane](EditorWindows::Window& window) {
        if (auto* editor = window->speedCurves.editors[ringLane].get())
            editor->setCurveData(kept);
        refreshSpeedCurveBar(window->speedCurves);
    });
    sendSpeedCurveTable(kSpeedCurveRingToEngineLane[ringLane], kept);
}

void Controller::switchSpeedCurve(const SpeedCurveViews& views, size_t ringLane, bool on)
{
    const auto* editor = views.editors[ringLane].get();
    if (!editor) return;
    auto data = editor->curveData();
    data.enabled = on;
    commitSpeedCurve(ringLane, data);
}

void Controller::refreshSpeedCurveBar(SpeedCurveViews& views)
{
    // The piano-roll page: the curve lies between the header and the notes.
    if (auto* editor = views.editors[SpeedCurveViews::kSequencerNoteLane].get()) {
        const bool on = editor->curveData().enabled;
        editor->setVisible(on);
        if (views.sequencerToggle) {
            views.sequencerToggle->setValueNormalized(on ? 1.0f : 0.0f);
            views.sequencerToggle->invalid();
        }
        if (views.sequencerPresetMenu) {
            views.sequencerPresetMenu->setVisible(on);
            const int shape = editor->curveData().presetIndex;
            if (shape >= 0 && shape < kSpeedCurvePresetCount)
                views.sequencerPresetMenu->setCurrent(shape);
        }
        if (views.sequencerScroll) {
            auto r = views.sequencerScroll->getViewSize();
            r.top = on ? editor->getViewSize().bottom : editor->getViewSize().top;
            views.sequencerScroll->setViewSize(r);
            views.sequencerScroll->setMouseableArea(r);
            views.sequencerScroll->invalid();
        }
    }

    const auto lane = static_cast<size_t>(views.selectedLane);
    const SpeedCurveEditor* selected = views.editors[lane].get();
    const bool curveEnabled = selected != nullptr && selected->curveData().enabled;
    for (size_t i = 0; i < views.depthKnobs.size(); ++i) {
        const bool shown = i == lane && curveEnabled;
        if (views.editors[i])
            views.editors[i]->setVisible(shown);
        if (views.depthKnobs[i])
            views.depthKnobs[i]->setVisible(shown);
    }
    if (views.toggle) {
        views.toggle->setValueNormalized(curveEnabled ? 1.0f : 0.0f);
        views.toggle->invalid();
    }
    if (views.depthLabel)
        views.depthLabel->setVisible(curveEnabled);
    if (views.presetMenu)
        views.presetMenu->setVisible(curveEnabled);
    if (curveEnabled) {
        const int presetIdx = selected->curveData().presetIndex;
        if (views.presetMenu && presetIdx >= 0 && presetIdx < kSpeedCurvePresetCount)
            views.presetMenu->setCurrent(presetIdx);
    }
    // Resize the bar to match the enabled/collapsed state
    if (views.container) {
        auto r = views.container->getViewSize();
        r.right = r.left + (curveEnabled ? 208.0f : 74.0f);
        views.container->setViewSize(r);
        views.container->setMouseableArea(r);
        views.container->invalid();
    }
}

} // namespace Gradus
