// ==============================================================================
// Controller: View Wiring (verifyView + constructArpLanes)
// ==============================================================================
// verifyView() captures the contextual controls of a window as they are created
// from the uidesc. Lane construction happens in constructArpLanes(), called when
// the window opens, after ALL its views exist.
// ==============================================================================

#include "controller.h"
#include "../plugin_ids.h"
#include "../parameters/arpeggiator_params.h"
#include "../parameters/dropdown_mappings.h"
#include "../parameters/speed_curve_message.h"
#include "../ui/ring_display.h"
#include "../ui/detail_strip.h"
#include "../ui/pin_flag_strip.h"
#include "../ui/markov_matrix_editor.h"
#include "../ui/speed_curve_editor.h"
#include "../ui/piano_roll_view.h"
#include "ui/arp_lane_editor.h"

#include "ui/toggle_button.h"
#include "ui/arc_knob.h"
#include "vstgui/lib/controls/coptionmenu.h"
#include "vstgui/lib/cscrollview.h"
#include "vstgui/lib/cviewcontainer.h"
#include "vstgui/lib/cfont.h"
#include "ui/arp_modifier_lane.h"
#include "ui/arp_condition_lane.h"
#include "ui/arp_chord_lane.h"
#include "ui/arp_inversion_lane.h"
#include "../ui/midi_delay_lane_editor.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <random>

namespace Gradus {

namespace {

/// The power switch and the shape menu of a speed curve. Bound to no parameter: the caller listens to them.
Krate::Plugins::ToggleButton* makeCurveToggle(const VSTGUI::CRect& rect)
{
    auto* toggle = new Krate::Plugins::ToggleButton(rect, nullptr, -1);
    toggle->setOnColor(VSTGUI::CColor(208, 132, 92, 255));
    toggle->setOffColor(VSTGUI::CColor(80, 80, 96, 255));
    toggle->setIconStyle(Krate::Plugins::IconStyle::kPower);
    toggle->setValueNormalized(0.0);
    toggle->setTooltipText("Enable speed curve for this lane");
    return toggle;
}

VSTGUI::COptionMenu* makeCurvePresetMenu(const VSTGUI::CRect& rect)
{
    auto* presetMenu = new VSTGUI::COptionMenu(rect, nullptr, -1);
    presetMenu->setFont(VSTGUI::kNormalFontSmaller);
    presetMenu->setFontColor(VSTGUI::CColor(208, 208, 216, 255));
    presetMenu->setBackColor(VSTGUI::CColor(42, 42, 62, 255));
    presetMenu->setFrameColor(VSTGUI::CColor(80, 80, 96, 255));
    for (int p = 0; p < kSpeedCurvePresetCount; ++p) {
        presetMenu->addEntry(
            speedCurvePresetName(static_cast<SpeedCurvePreset>(p)));
    }
    presetMenu->setVisible(false);
    return presetMenu;
}

/// Gives the curve of `ringLane` the shape that `menu` shows.
void applyChosenPreset(const SpeedCurveViews& views, size_t ringLane, const VSTGUI::COptionMenu* menu)
{
    auto* editor = views.editors[ringLane].get();
    if (menu && editor)
        editor->applyPreset(static_cast<SpeedCurvePreset>(menu->getCurrentIndex()));
}

} // namespace

// ==============================================================================
// verifyView — Capture view pointers only
// ==============================================================================

VSTGUI::CView* Controller::verifyView(
    VSTGUI::CView* view,
    const VSTGUI::UIAttributes& attributes,
    const VSTGUI::IUIDescription* /*description*/,
    VSTGUI::VST3Editor* editor) {
    EditorViews& views = windows_.of(editor).views;

    // Spec 142: populate the Sequencer Note lane Steps dropdown (1..32). The
    // underlying parameter stays a RangeParameter (changing the type to
    // StringListParameter at the same ID breaks host parameter caches and
    // prevents the editor from loading — see commit 92c56583 / dbc5d679).
    // COptionMenu's menu entries are added manually here so the dropdown
    // renders properly while the param type remains unchanged.
    if (auto* menu = dynamic_cast<VSTGUI::COptionMenu*>(view)) {
        if (menu->getTag() == kArpSequencerNoteLaneLengthId &&
            menu->getNbEntries() == 0) {
            for (int i = 1; i <= 32; ++i) {
                char buf[8];
                snprintf(buf, sizeof(buf), "%d", i);
                menu->addEntry(buf);
            }
        }
    }

    // The piano roll makes room for the speed curve of its lane, which the uidesc has behind it.
    if (dynamic_cast<VSTGUI::CScrollView*>(view) != nullptr)
        views.speedCurves.sequencerScroll = view;
    if (view != nullptr && view == views.speedCurves.editors[SpeedCurveViews::kSequencerNoteLane].get())
        refreshSpeedCurveBar(views.speedCurves);

    // Capture contextual labels by custom-view-name (no control-tag available)
    if (const auto* nameAttr = attributes.getAttributeValue("custom-view-name")) {
        const std::string& name = *nameAttr;
        if (name == "RatchetDecayLabel") {
            views.ratchetDecayLabel = view;
            view->setVisible(false);
        } else if (name == "RatchetSubSwingLabel") {
            views.ratchetSubSwingLabel = view;
            view->setVisible(false);
        } else if (name == "StrumTimeLabel") {
            views.strumTimeLabel = view;
            view->setVisible(false);
        } else if (name == "StrumDirectionLabel") {
            views.strumDirectionLabel = view;
            view->setVisible(false);
        } else if (name == "VelCurveLabel") {
            views.velCurveLabel = view;
            view->setVisible(false);
        } else if (name == "VelCurveTypeLabel") {
            views.velCurveTypeLabel = view;
            view->setVisible(false);
        } else if (name == "TransposeLabel") {
            views.transposeLabel = view;
            view->setVisible(false);
        } else if (name == "PinNoteLabel") {
            views.pinNoteLabel = view;
            view->setVisible(false);
        } else if (name == "RangeLoLabel") {
            views.rangeLowLabel = view;
            view->setVisible(false);
        } else if (name == "RangeHiLabel") {
            views.rangeHighLabel = view;
            view->setVisible(false);
        } else if (name == "AccentVelocityLabel") {
            views.accentVelocityLabel = view;
            view->setVisible(false);
        }
    }

    // Capture per-lane swing knobs by control-tag
    if (auto* ctrl = dynamic_cast<VSTGUI::CControl*>(view)) {
        int32_t tag = ctrl->getTag();
        // Map param order (Vel, Gate, Pitch, Mod, Ratchet, Cond, Chord, Inv)
        // to UI lane index (0=Vel, 1=Gate, 2=Pitch, 3=Mod, 4=Cond, 5=Ratchet, 6=Chord, 7=Inv)
        static constexpr int kParamToLane[8] = {0, 1, 2, 3, 5, 4, 6, 7};

        if (tag >= static_cast<int32_t>(kArpVelocityLaneSwingId) &&
            tag <= static_cast<int32_t>(kArpInversionLaneSwingId)) {
            int laneIdx = static_cast<int>(tag - kArpVelocityLaneSwingId);
            int uiLane = kParamToLane[laneIdx];
            if (uiLane >= 0 && uiLane < 8) {
                views.laneSwingKnobs[uiLane] = view;
                view->setVisible(uiLane == 0);
            }
        }
        // v1.5 Part 2: Per-lane length jitter knobs
        if (tag >= static_cast<int32_t>(kArpVelocityLaneJitterId) &&
            tag <= static_cast<int32_t>(kArpInversionLaneJitterId)) {
            int laneIdx = static_cast<int>(tag - kArpVelocityLaneJitterId);
            int uiLane = kParamToLane[laneIdx];
            if (uiLane >= 0 && uiLane < 8) {
                views.laneJitterKnobs[uiLane] = view;
                view->setVisible(uiLane == 0);
            }
        }
        // v1.5: Ratchet Decay knob — only visible when Ratchet lane (5) selected
        if (tag == kArpRatchetDecayId) {
            views.ratchetDecayKnob = view;
            view->setVisible(false); // hidden until Ratchet tab selected
        }
        // Ratchet sub-step shuffle — also Ratchet lane only
        if (tag == kArpRatchetSwingId) {
            views.ratchetSubSwingKnob = view;
            view->setVisible(false);
        }
        // v1.5: Strum controls — only visible when Chord (6) or Inversion (7) selected
        if (tag == kArpStrumTimeId) {
            views.strumTimeKnob = view;
            view->setVisible(false);
        }
        if (tag == kArpStrumDirectionId) {
            views.strumDirectionMenu = view;
            view->setVisible(false);
        }
        // v1.5 Part 2: Velocity Curve controls — only visible when Velocity (0) selected
        if (tag == kArpVelocityCurveAmountId) {
            views.velCurveKnob = view;
            view->setVisible(false);
        }
        if (tag == kArpVelocityCurveTypeId) {
            views.velCurveTypeMenu = view;
            view->setVisible(false);
        }
        // v1.5 Part 3: Pitch-lane contextual controls — only visible when Pitch (2) selected
        if (tag == kArpTransposeId) {
            views.transposeKnob = view;
            view->setVisible(false);
        }
        if (tag == kArpPinNoteId) {
            views.pinNoteKnob = view;
            view->setVisible(false);
        }
        if (tag == kArpRangeLowId) {
            views.rangeLowKnob = view;
            view->setVisible(false);
        }
        if (tag == kArpRangeHighId) {
            views.rangeHighKnob = view;
            view->setVisible(false);
        }
        if (tag == kArpRangeModeId) {
            views.rangeModeMenu = view;
            view->setVisible(false);
        }
        // Accent velocity — only visible when Modifier (3) selected
        if (tag == kArpAccentVelocityId) {
            views.accentVelocityKnob = view;
            view->setVisible(false);
        }
        // (Speed curve depth knobs are created programmatically in constructArpLanes)
    }

    return view;
}

// ==============================================================================
// constructArpLanes — Called when the window opens, after all its views exist
// ==============================================================================

void Controller::constructArpLanes(EditorWindows::Window& window)
{
    EditorViews& views = window.views;
    if (!views.ringDisplay || !views.detailStrip) return;

    // Helper: wire speed param for any lane type
    auto wireSpeedParam = [this](Krate::Plugins::IArpLane* lane, uint32_t speedParamId) {
        lane->setSpeedParamId(speedParamId);
        lane->setSpeedParamCallback(
            [this](uint32_t paramId, float normalizedValue) {
                beginEdit(paramId);
                setParamNormalized(paramId, static_cast<double>(normalizedValue));
                performEdit(paramId, static_cast<double>(normalizedValue));
                endEdit(paramId);
            });
        auto* param = getParameterObject(speedParamId);
        if (param) {
            double norm = param->getNormalized();
            if (norm > 0.01) {
                int idx = std::clamp(
                    static_cast<int>(std::round(norm * 9.0)), 0, 9);
                lane->setSpeedMultiplier(kLaneSpeedValues[idx]);
            }
        }
    };

    // Helper: wire standard callbacks for a bar-type lane
    auto wireLaneCallbacks = [this](Krate::Plugins::ArpLaneEditor* lane) {
        lane->setParameterCallback(
            [this](uint32_t paramId, float normalizedValue) {
                setParamNormalized(paramId, static_cast<double>(normalizedValue));
                performEdit(paramId, static_cast<double>(normalizedValue));
            });
        lane->setBeginEditCallback(
            [this](uint32_t paramId) { beginEdit(paramId); });
        lane->setEndEditCallback(
            [this](uint32_t paramId) { endEdit(paramId); });
        lane->setLengthParamCallback(
            [this](uint32_t paramId, float normalizedValue) {
                beginEdit(paramId);
                setParamNormalized(paramId, static_cast<double>(normalizedValue));
                performEdit(paramId, static_cast<double>(normalizedValue));
                endEdit(paramId);
            });
    };

    // Helper: sync bar lane steps from current parameters
    auto syncBarLane = [this](Krate::Plugins::ArpLaneEditor* lane,
                               uint32_t stepBaseId, uint32_t lengthId) {
        for (int i = 0; i < 32; ++i) {
            auto paramId = static_cast<Steinberg::Vst::ParamID>(stepBaseId + i);
            auto* paramObj = getParameterObject(paramId);
            if (paramObj) {
                lane->setStepLevel(i,
                    static_cast<float>(paramObj->getNormalized()));
            }
        }
        auto* lenParam = getParameterObject(lengthId);
        if (lenParam) {
            double val = lenParam->getNormalized();
            int steps = std::clamp(
                static_cast<int>(1.0 + std::round(val * 31.0)), 1, 32);
            lane->setNumSteps(steps);
        }
    };

    // ========================================================================
    // Construct velocity lane
    // ========================================================================
    auto* velLane = new Krate::Plugins::ArpLaneEditor(
        VSTGUI::CRect(0, 0, 500, 105), nullptr, -1);
    velLane->setLaneName("VEL");
    velLane->setLaneType(Krate::Plugins::ArpLaneType::kVelocity);
    velLane->setAccentColor(VSTGUI::CColor{208, 132, 92, 255});
    velLane->setDisplayRange(0.0f, 1.0f, "1.0", "0.0");
    velLane->setStepLevelBaseParamId(kArpVelocityLaneStep0Id);
    velLane->setLengthParamId(kArpVelocityLaneLengthId);
    velLane->setPlayheadParamId(kArpVelocityPlayheadId);
    wireLaneCallbacks(velLane);
    syncBarLane(velLane, kArpVelocityLaneStep0Id, kArpVelocityLaneLengthId);
    wireSpeedParam(velLane, kArpVelocityLaneSpeedId);
    views.velocityLane.set(velLane, velLane);
    views.detailStrip->setLane(0, velLane);

    // ========================================================================
    // Construct gate lane
    // ========================================================================
    auto* gLane = new Krate::Plugins::ArpLaneEditor(
        VSTGUI::CRect(0, 0, 500, 105), nullptr, -1);
    gLane->setLaneName("GATE");
    gLane->setLaneType(Krate::Plugins::ArpLaneType::kGate);
    gLane->setAccentColor(VSTGUI::CColor{200, 164, 100, 255});
    gLane->setDisplayRange(0.0f, 2.0f, "200%", "0%");
    gLane->setStepLevelBaseParamId(kArpGateLaneStep0Id);
    gLane->setLengthParamId(kArpGateLaneLengthId);
    gLane->setPlayheadParamId(kArpGatePlayheadId);
    wireLaneCallbacks(gLane);
    syncBarLane(gLane, kArpGateLaneStep0Id, kArpGateLaneLengthId);
    wireSpeedParam(gLane, kArpGateLaneSpeedId);
    views.gateLane.set(gLane, gLane);
    views.detailStrip->setLane(1, gLane);

    // ========================================================================
    // Construct pitch lane
    // ========================================================================
    auto* pLane = new Krate::Plugins::ArpLaneEditor(
        VSTGUI::CRect(0, 0, 500, 105), nullptr, -1);
    pLane->setLaneName("PITCH");
    pLane->setLaneType(Krate::Plugins::ArpLaneType::kPitch);
    pLane->setAccentColor(VSTGUI::CColor{108, 168, 160, 255});
    pLane->setDisplayRange(-24.0f, 24.0f, "+24", "-24");
    pLane->setStepLevelBaseParamId(kArpPitchLaneStep0Id);
    pLane->setLengthParamId(kArpPitchLaneLengthId);
    pLane->setPlayheadParamId(kArpPitchPlayheadId);
    wireLaneCallbacks(pLane);
    syncBarLane(pLane, kArpPitchLaneStep0Id, kArpPitchLaneLengthId);
    {
        auto* scaleParam = getParameterObject(kArpScaleTypeId);
        if (scaleParam) {
            double scaleNorm = scaleParam->getNormalized();
            int uiIndex = std::clamp(
                static_cast<int>(scaleNorm * (kArpScaleTypeCount - 1) + 0.5),
                0, kArpScaleTypeCount - 1);
            int enumValue = kArpScaleDisplayOrder[static_cast<size_t>(uiIndex)];
            pLane->setScaleType(enumValue);
        }
    }
    wireSpeedParam(pLane, kArpPitchLaneSpeedId);
    views.pitchLane.set(pLane, pLane);
    views.detailStrip->setLane(2, pLane);

    // ========================================================================
    // Construct chord lane
    // ========================================================================
    auto* chdLane = new Krate::Plugins::ArpChordLane(
        VSTGUI::CRect(0, 0, 500, 63), nullptr, -1);
    chdLane->setLaneName("CHORD");
    chdLane->setAccentColor(VSTGUI::CColor{168, 136, 200, 255});
    chdLane->setStepBaseParamId(kArpChordLaneStep0Id);
    chdLane->setLengthParamId(kArpChordLaneLengthId);
    chdLane->setPlayheadParamId(kArpChordPlayheadId);
    chdLane->setParameterCallback(
        [this](uint32_t paramId, float normalizedValue) {
            setParamNormalized(paramId, static_cast<double>(normalizedValue));
            performEdit(paramId, static_cast<double>(normalizedValue));
        });
    chdLane->setBeginEditCallback(
        [this](uint32_t paramId) { beginEdit(paramId); });
    chdLane->setEndEditCallback(
        [this](uint32_t paramId) { endEdit(paramId); });
    chdLane->setLengthParamCallback(
        [this](uint32_t paramId, float normalizedValue) {
            beginEdit(paramId);
            setParamNormalized(paramId, static_cast<double>(normalizedValue));
            performEdit(paramId, static_cast<double>(normalizedValue));
            endEdit(paramId);
        });
    for (int i = 0; i < 32; ++i) {
        auto paramId = static_cast<Steinberg::Vst::ParamID>(
            kArpChordLaneStep0Id + i);
        auto* paramObj = getParameterObject(paramId);
        if (paramObj) {
            float normalized = static_cast<float>(paramObj->getNormalized());
            auto chordIdx = static_cast<uint8_t>(
                std::clamp(static_cast<int>(std::round(normalized * 4.0f)), 0, 4));
            chdLane->setStepValue(i, chordIdx);
        }
    }
    {
        auto* lenParam = getParameterObject(kArpChordLaneLengthId);
        if (lenParam) {
            double val = lenParam->getNormalized();
            int steps = std::clamp(
                static_cast<int>(1.0 + std::round(val * 31.0)), 1, 32);
            chdLane->setNumSteps(steps);
        }
    }
    wireSpeedParam(chdLane, kArpChordLaneSpeedId);
    views.chordLane.set(chdLane, chdLane);
    views.detailStrip->setLane(6, chdLane);

    // ========================================================================
    // Construct inversion lane
    // ========================================================================
    auto* invLane = new Krate::Plugins::ArpInversionLane(
        VSTGUI::CRect(0, 0, 500, 63), nullptr, -1);
    invLane->setLaneName("INV");
    invLane->setAccentColor(VSTGUI::CColor{136, 168, 200, 255});
    invLane->setStepBaseParamId(kArpInversionLaneStep0Id);
    invLane->setLengthParamId(kArpInversionLaneLengthId);
    invLane->setPlayheadParamId(kArpInversionPlayheadId);
    invLane->setParameterCallback(
        [this](uint32_t paramId, float normalizedValue) {
            setParamNormalized(paramId, static_cast<double>(normalizedValue));
            performEdit(paramId, static_cast<double>(normalizedValue));
        });
    invLane->setBeginEditCallback(
        [this](uint32_t paramId) { beginEdit(paramId); });
    invLane->setEndEditCallback(
        [this](uint32_t paramId) { endEdit(paramId); });
    invLane->setLengthParamCallback(
        [this](uint32_t paramId, float normalizedValue) {
            beginEdit(paramId);
            setParamNormalized(paramId, static_cast<double>(normalizedValue));
            performEdit(paramId, static_cast<double>(normalizedValue));
            endEdit(paramId);
        });
    for (int i = 0; i < 32; ++i) {
        auto paramId = static_cast<Steinberg::Vst::ParamID>(
            kArpInversionLaneStep0Id + i);
        auto* paramObj = getParameterObject(paramId);
        if (paramObj) {
            float normalized = static_cast<float>(paramObj->getNormalized());
            auto invIdx = static_cast<uint8_t>(
                std::clamp(static_cast<int>(std::round(normalized * 3.0f)), 0, 3));
            invLane->setStepValue(i, invIdx);
        }
    }
    {
        auto* lenParam = getParameterObject(kArpInversionLaneLengthId);
        if (lenParam) {
            double val = lenParam->getNormalized();
            int steps = std::clamp(
                static_cast<int>(1.0 + std::round(val * 31.0)), 1, 32);
            invLane->setNumSteps(steps);
        }
    }
    wireSpeedParam(invLane, kArpInversionLaneSpeedId);
    views.inversionLane.set(invLane, invLane);
    views.detailStrip->setLane(7, invLane);

    // ========================================================================
    // Construct MIDI delay lane (multi-knob grid editor)
    // ========================================================================
    auto* delayLane = new MidiDelayLaneEditor(
        VSTGUI::CRect(0, 0, 500, 400));
    delayLane->setLengthParamId(kArpMidiDelayLaneLengthId);
    delayLane->setParameterCallback(
        [this](uint32_t paramId, float normalizedValue) {
            setParamNormalized(paramId, static_cast<double>(normalizedValue));
            performEdit(paramId, static_cast<double>(normalizedValue));
        });
    delayLane->setBeginEditCallback(
        [this](uint32_t paramId) { beginEdit(paramId); });
    delayLane->setEndEditCallback(
        [this](uint32_t paramId) { endEdit(paramId); });
    delayLane->setLengthParamCallback(
        [this](uint32_t paramId, float normalizedValue) {
            beginEdit(paramId);
            setParamNormalized(paramId, static_cast<double>(normalizedValue));
            performEdit(paramId, static_cast<double>(normalizedValue));
            endEdit(paramId);
        });

    // Sync all 6 per-step parameter rows from current host state
    for (int step = 0; step < 32; ++step) {
        auto syncRow = [&](MidiDelayLaneEditor::KnobRow row, uint32_t baseId) {
            auto pid = static_cast<Steinberg::Vst::ParamID>(baseId + step);
            auto* param = getParameterObject(pid);
            if (param) {
                float val = static_cast<float>(param->getNormalized());
                delayLane->setStepValue(step, row, val);
            }
        };
        syncRow(MidiDelayLaneEditor::KnobRow::kActive,    kArpMidiDelayActiveStep0Id);
        syncRow(MidiDelayLaneEditor::KnobRow::kTimeMode,  kArpMidiDelayTimeModeStep0Id);
        syncRow(MidiDelayLaneEditor::KnobRow::kDelayTime,  kArpMidiDelayTimeStep0Id);
        syncRow(MidiDelayLaneEditor::KnobRow::kFeedback,   kArpMidiDelayFeedbackStep0Id);
        syncRow(MidiDelayLaneEditor::KnobRow::kVelDecay,   kArpMidiDelayVelDecayStep0Id);
        syncRow(MidiDelayLaneEditor::KnobRow::kPitchShift, kArpMidiDelayPitchShiftStep0Id);
        syncRow(MidiDelayLaneEditor::KnobRow::kGateScale,  kArpMidiDelayGateScaleStep0Id);
    }
    wireSpeedParam(delayLane, kArpMidiDelayLaneSpeedId);
    views.midiDelayLane.set(delayLane, delayLane);
    views.detailStrip->setLane(8, delayLane);

    // Sync lane length AFTER setLane so the view has its final size
    // (rebuildControls needs the actual dimensions to position knobs)
    {
        auto* lenParam = getParameterObject(kArpMidiDelayLaneLengthId);
        if (lenParam) {
            double val = lenParam->getNormalized();
            int steps = std::clamp(
                static_cast<int>(1.0 + std::round(val * 31.0)), 1, 32);
            delayLane->setNumSteps(steps);
        } else {
            delayLane->setNumSteps(16);  // trigger rebuildControls with final size
        }
    }

    // ========================================================================
    // Construct ratchet lane
    // ========================================================================
    auto* ratLane = new Krate::Plugins::ArpLaneEditor(
        VSTGUI::CRect(0, 0, 500, 105), nullptr, -1);
    ratLane->setLaneName("RATCH");
    ratLane->setLaneType(Krate::Plugins::ArpLaneType::kRatchet);
    ratLane->setAccentColor(VSTGUI::CColor{152, 128, 176, 255});
    ratLane->setDisplayRange(1.0f, 4.0f, "4", "1");
    ratLane->setStepLevelBaseParamId(kArpRatchetLaneStep0Id);
    ratLane->setLengthParamId(kArpRatchetLaneLengthId);
    ratLane->setPlayheadParamId(kArpRatchetPlayheadId);
    wireLaneCallbacks(ratLane);
    syncBarLane(ratLane, kArpRatchetLaneStep0Id, kArpRatchetLaneLengthId);
    wireSpeedParam(ratLane, kArpRatchetLaneSpeedId);
    views.ratchetLane.set(ratLane, ratLane);
    views.detailStrip->setLane(5, ratLane);

    // ========================================================================
    // Construct modifier lane
    // ========================================================================
    auto* modLane = new Krate::Plugins::ArpModifierLane(
        VSTGUI::CRect(0, 0, 500, 79), nullptr, -1);
    modLane->setLaneName("MOD");
    modLane->setAccentColor(VSTGUI::CColor{192, 112, 124, 255});
    modLane->setStepFlagBaseParamId(kArpModifierLaneStep0Id);
    modLane->setLengthParamId(kArpModifierLaneLengthId);
    modLane->setPlayheadParamId(kArpModifierPlayheadId);
    modLane->setParameterCallback(
        [this](uint32_t paramId, float normalizedValue) {
            setParamNormalized(paramId, static_cast<double>(normalizedValue));
            performEdit(paramId, static_cast<double>(normalizedValue));
        });
    modLane->setBeginEditCallback(
        [this](uint32_t paramId) { beginEdit(paramId); });
    modLane->setEndEditCallback(
        [this](uint32_t paramId) { endEdit(paramId); });
    modLane->setLengthParamCallback(
        [this](uint32_t paramId, float normalizedValue) {
            beginEdit(paramId);
            setParamNormalized(paramId, static_cast<double>(normalizedValue));
            performEdit(paramId, static_cast<double>(normalizedValue));
            endEdit(paramId);
        });
    for (int i = 0; i < 32; ++i) {
        auto paramId = static_cast<Steinberg::Vst::ParamID>(
            kArpModifierLaneStep0Id + i);
        auto* paramObj = getParameterObject(paramId);
        if (paramObj) {
            float normalized = static_cast<float>(paramObj->getNormalized());
            auto flags = static_cast<uint8_t>(
                std::clamp(static_cast<int>(std::round(normalized * 255.0f)), 0, 255));
            modLane->setStepFlags(i, flags);
        }
    }
    auto* modLenParam = getParameterObject(kArpModifierLaneLengthId);
    if (modLenParam) {
        double val = modLenParam->getNormalized();
        int steps = std::clamp(
            static_cast<int>(1.0 + std::round(val * 31.0)), 1, 32);
        modLane->setNumSteps(steps);
    }
    wireSpeedParam(modLane, kArpModifierLaneSpeedId);
    views.modifierLane.set(modLane, modLane);
    views.detailStrip->setLane(3, modLane);

    // ========================================================================
    // Construct condition lane
    // ========================================================================
    auto* condLane = new Krate::Plugins::ArpConditionLane(
        VSTGUI::CRect(0, 0, 500, 63), nullptr, -1);
    condLane->setLaneName("COND");
    condLane->setAccentColor(VSTGUI::CColor{124, 144, 176, 255});
    condLane->setStepConditionBaseParamId(kArpConditionLaneStep0Id);
    condLane->setLengthParamId(kArpConditionLaneLengthId);
    condLane->setPlayheadParamId(kArpConditionPlayheadId);
    condLane->setParameterCallback(
        [this](uint32_t paramId, float normalizedValue) {
            setParamNormalized(paramId, static_cast<double>(normalizedValue));
            performEdit(paramId, static_cast<double>(normalizedValue));
        });
    condLane->setBeginEditCallback(
        [this](uint32_t paramId) { beginEdit(paramId); });
    condLane->setEndEditCallback(
        [this](uint32_t paramId) { endEdit(paramId); });
    condLane->setLengthParamCallback(
        [this](uint32_t paramId, float normalizedValue) {
            beginEdit(paramId);
            setParamNormalized(paramId, static_cast<double>(normalizedValue));
            performEdit(paramId, static_cast<double>(normalizedValue));
            endEdit(paramId);
        });
    for (int i = 0; i < 32; ++i) {
        auto paramId = static_cast<Steinberg::Vst::ParamID>(
            kArpConditionLaneStep0Id + i);
        auto* paramObj = getParameterObject(paramId);
        if (paramObj) {
            float normalized = static_cast<float>(paramObj->getNormalized());
            auto condIndex = static_cast<uint8_t>(
                std::clamp(static_cast<int>(std::round(normalized * 17.0f)), 0, 17));
            condLane->setStepCondition(i, condIndex);
        }
    }
    auto* condLenParam = getParameterObject(kArpConditionLaneLengthId);
    if (condLenParam) {
        double val = condLenParam->getNormalized();
        int steps = std::clamp(
            static_cast<int>(1.0 + std::round(val * 31.0)), 1, 32);
        condLane->setNumSteps(steps);
    }
    wireSpeedParam(condLane, kArpConditionLaneSpeedId);
    views.conditionLane.set(condLane, condLane);
    views.detailStrip->setLane(4, condLane);

    // ========================================================================
    // v1.6: Construct Pin Flag Strip (Pitch lane contextual)
    // ========================================================================
    // 32-cell toggle row placed in DetailStrip's reserved pin-row slot,
    // immediately above the lane editors (which DetailStrip::setLane has
    // already positioned at DetailStrip::laneTop()).
    //
    // Horizontal frame matches the pitch lane's *bar area*, not the full
    // lane width: the left edge is inset by ArpLaneEditor::kStepContentLeftMargin
    // (40px) so each pin cell lines up column-by-column with the pitch bar
    // underneath. Only visible when Pitch lane is active.
    {
        const auto stripSize = views.detailStrip->getViewSize();
        const VSTGUI::CCoord stripWidth = stripSize.getWidth();
        const VSTGUI::CCoord pinTop    = DetailStrip::pinRowTop();
        const VSTGUI::CCoord pinBottom = pinTop + DetailStrip::pinRowHeight();
        const auto pinLeft = static_cast<VSTGUI::CCoord>(
            Krate::Plugins::ArpLaneEditor::kStepContentLeftMargin);
        VSTGUI::CRect pinRect(pinLeft, pinTop, stripWidth, pinBottom);
        auto* pinStrip = new PinFlagStrip(pinRect);
        pinStrip->setParameterCallback(
            [this](Steinberg::Vst::ParamID paramId, float normalizedValue) {
                setParamNormalized(paramId, static_cast<double>(normalizedValue));
                performEdit(paramId, static_cast<double>(normalizedValue));
            });
        pinStrip->setBeginEditCallback(
            [this](Steinberg::Vst::ParamID paramId) { beginEdit(paramId); });
        pinStrip->setEndEditCallback(
            [this](Steinberg::Vst::ParamID paramId) { endEdit(paramId); });

        // Initialize each cell from current parameter state
        for (int i = 0; i < 32; ++i) {
            const auto paramId = static_cast<Steinberg::Vst::ParamID>(
                kArpPinFlagStep0Id + i);
            auto* paramObj = getParameterObject(paramId);
            if (paramObj) {
                pinStrip->setStepValue(i,
                    static_cast<float>(paramObj->getNormalized()));
            }
        }

        // Sync visible cell count to the pitch lane's current active length
        // so cells align 1:1 with the pitch bars underneath. Kept in sync by
        // Controller::setParamNormalized (see controller_view_sync.cpp).
        if (auto* lenParam = getParameterObject(kArpPitchLaneLengthId)) {
            const double lenNorm = lenParam->getNormalized();
            const int steps = std::clamp(
                static_cast<int>(1.0 + std::round(lenNorm * 31.0)), 1, 32);
            pinStrip->setNumSteps(steps);
        }

        // Hidden until Pitch lane selected; visibility managed below.
        pinStrip->setVisible(false);
        views.detailStrip->addView(pinStrip);
        views.pinFlagStrip = pinStrip;
    }

    // ========================================================================
    // Construct Markov Matrix Editor
    // ========================================================================
    // 7x7 probability matrix editor. Visible only when the current arp mode
    // is Markov (index 11). Added to the frame (not DetailStrip) so it can
    // overlay the RingDisplay at its top-left corner. Anchored at (12, 120)
    // in frame coordinates — just below the control bars, visually anchored
    // to the Pattern dropdown in the top-left.
    //
    // Two states: expanded (160x160 full 7x7 grid) and collapsed (32x32
    // trigger button). Starts expanded when first created; user can minimize
    // via the "-" button in the editor's top-right corner. While Markov mode
    // is active but the editor is collapsed, the trigger button remains in
    // the top-left corner of the ring display.
    if (auto* frame = window.frame()) {
        VSTGUI::CRect anchor(12.0, 120.0, 12.0, 120.0);  // top-left point
        auto* editor = new MarkovMatrixEditor(anchor);

        editor->setParameterCallback(
            [this](Steinberg::Vst::ParamID paramId, float normalizedValue) {
                onMarkovEditorEdit(paramId, static_cast<double>(normalizedValue));
            });
        editor->setBeginEditCallback(
            [this](Steinberg::Vst::ParamID paramId) { beginEdit(paramId); });
        editor->setEndEditCallback(
            [this](Steinberg::Vst::ParamID paramId) { endEdit(paramId); });

        // Initialize cells from current parameter state
        std::array<float, Krate::DSP::kMarkovMatrixSize> cells{};
        for (int i = 0; i < 49; ++i) {
            const auto paramId = static_cast<Steinberg::Vst::ParamID>(
                kArpMarkovCell00Id + i);
            auto* paramObj = getParameterObject(paramId);
            if (paramObj) {
                cells[static_cast<std::size_t>(i)] = static_cast<float>(paramObj->getNormalized());
                editor->setCellValueFlat(i, cells[static_cast<std::size_t>(i)]);
            }
        }

        // Initialize preset dropdown from current parameter state (Custom when the cells no longer match it)
        if (auto* presetParam = getParameterObject(kArpMarkovPresetId)) {
            const int idx = std::clamp(
                static_cast<int>(presetParam->getNormalized() * 5.0 + 0.5),
                0, 5);
            editor->setPresetValue(MarkovMatrixEditorLogic::shownPresetIndex(idx, cells));
        }

        // Reflect current arp mode: visible only when mode == Markov
        bool showMarkov = false;
        if (auto* modeParam = getParameterObject(kArpModeId)) {
            const int modeIdx = std::clamp(
                static_cast<int>(modeParam->getNormalized() * 11.0 + 0.5),
                0, 11);
            showMarkov = (modeIdx == 11);
        }
        editor->setVisible(showMarkov);

        frame->addView(editor);
        views.markovEditor = editor;
    }

    // ========================================================================
    // Wire transform callbacks
    // ========================================================================
    auto wireBarLaneTransform = [this](
        Krate::Plugins::ArpLaneEditor* lane, uint32_t stepBaseParamId) {
        if (!lane) return;
        lane->setTransformCallback(
            [this, lane, stepBaseParamId](int transformType) {
                auto type = static_cast<Krate::Plugins::TransformType>(transformType);
                auto newValues = lane->computeTransform(type);
                int32_t len = lane->getActiveLength();
                for (int32_t i = 0; i < len; ++i) {
                    uint32_t paramId = stepBaseParamId + static_cast<uint32_t>(i);
                    beginEdit(paramId);
                    performEdit(paramId, static_cast<double>(newValues[static_cast<size_t>(i)]));
                    setParamNormalized(paramId, static_cast<double>(newValues[static_cast<size_t>(i)]));
                    endEdit(paramId);
                }
                for (int32_t i = 0; i < len; ++i) {
                    lane->setNormalizedStepValue(i, newValues[static_cast<size_t>(i)]);
                }
                lane->setDirty(true);
            });
    };

    wireBarLaneTransform(velLane, kArpVelocityLaneStep0Id);
    wireBarLaneTransform(gLane, kArpGateLaneStep0Id);
    wireBarLaneTransform(pLane, kArpPitchLaneStep0Id);
    wireBarLaneTransform(ratLane, kArpRatchetLaneStep0Id);

    auto wireNonBarTransform = [this](auto* lane, uint32_t stepBaseParamId) {
        if (!lane) return;
        lane->setTransformCallback(
            [this, lane, stepBaseParamId](int transformType) {
                auto type = static_cast<Krate::Plugins::TransformType>(transformType);
                auto newValues = lane->computeTransform(type);
                int32_t len = lane->getActiveLength();
                for (int32_t i = 0; i < len; ++i) {
                    uint32_t paramId = stepBaseParamId + static_cast<uint32_t>(i);
                    beginEdit(paramId);
                    performEdit(paramId, static_cast<double>(newValues[static_cast<size_t>(i)]));
                    setParamNormalized(paramId, static_cast<double>(newValues[static_cast<size_t>(i)]));
                    endEdit(paramId);
                }
                for (int32_t i = 0; i < len; ++i) {
                    lane->setNormalizedStepValue(i, newValues[static_cast<size_t>(i)]);
                }
                lane->setDirty(true);
            });
    };

    wireNonBarTransform(modLane, kArpModifierLaneStep0Id);
    wireNonBarTransform(condLane, kArpConditionLaneStep0Id);
    wireNonBarTransform(chdLane, kArpChordLaneStep0Id);
    wireNonBarTransform(invLane, kArpInversionLaneStep0Id);

    // --- MIDI Delay lane transforms (shift left/right, randomize) ---
    if (delayLane) {
        delayLane->setTransformCallback(
            [this, delayLane](int transformType) {
                auto type = static_cast<Krate::Plugins::TransformType>(transformType);
                int32_t len = delayLane->getActiveLength();
                if (len <= 0) return;

                // Per-row param base IDs matching KnobRow order
                static constexpr uint32_t kRowBaseIds[] = {
                    kArpMidiDelayActiveStep0Id,
                    kArpMidiDelayTimeModeStep0Id,
                    kArpMidiDelayTimeStep0Id,
                    kArpMidiDelayFeedbackStep0Id,
                    kArpMidiDelayVelDecayStep0Id,
                    kArpMidiDelayPitchShiftStep0Id,
                    kArpMidiDelayGateScaleStep0Id,
                };
                static constexpr int kRows = 7;

                if (type == Krate::Plugins::TransformType::kShiftLeft ||
                    type == Krate::Plugins::TransformType::kShiftRight) {
                    // Rotate all rows together by 1 step
                    for (int row = 0; row < kRows; ++row) {
                        auto knobRow = static_cast<MidiDelayLaneEditor::KnobRow>(row);
                        std::array<float, 32> vals{};
                        for (int i = 0; i < len; ++i)
                            vals[i] = delayLane->getStepValue(i, knobRow);

                        std::array<float, 32> shifted{};
                        for (int i = 0; i < len; ++i) {
                            int src = (type == Krate::Plugins::TransformType::kShiftLeft)
                                ? (i + 1) % len : (i - 1 + len) % len;
                            shifted[i] = vals[src];
                        }

                        for (int i = 0; i < len; ++i) {
                            uint32_t paramId = kRowBaseIds[row] + static_cast<uint32_t>(i);
                            beginEdit(paramId);
                            performEdit(paramId, static_cast<double>(shifted[i]));
                            setParamNormalized(paramId, static_cast<double>(shifted[i]));
                            endEdit(paramId);
                            delayLane->setStepValue(i, knobRow, shifted[i]);
                        }
                    }
                } else if (type == Krate::Plugins::TransformType::kRandomize) {
                    // Randomize all per-step values with sensible ranges
                    std::mt19937 rng(static_cast<unsigned>(
                        std::chrono::steady_clock::now().time_since_epoch().count()));
                    std::uniform_real_distribution<float> dist01(0.0f, 1.0f);
                    for (int i = 0; i < len; ++i) {
                        for (int row = 0; row < kRows; ++row) {
                            auto knobRow = static_cast<MidiDelayLaneEditor::KnobRow>(row);
                            float val = dist01(rng);
                            uint32_t paramId = kRowBaseIds[row] + static_cast<uint32_t>(i);
                            beginEdit(paramId);
                            performEdit(paramId, static_cast<double>(val));
                            setParamNormalized(paramId, static_cast<double>(val));
                            endEdit(paramId);
                            delayLane->setStepValue(i, knobRow, val);
                        }
                    }
                }
                delayLane->setDirty(true);
            });
    }

    wireCopyPasteCallbacks(window);

    // ========================================================================
    // Per-lane Speed Curve Editors (overlay on lane editor area)
    // ========================================================================
    SpeedCurveViews& curves = views.speedCurves;  // not for a callback: it goes when this window closes
    {
        // Position the overlay to match the lane editor's bar area (where
        // step rectangles are drawn), excluding the header, phase-offset
        // strip, step labels, and playback indicator.
        auto stripSize = views.detailStrip->getViewSize();
        constexpr float kBarAreaTopInset = 28.0f; // header(16) + phaseOffset(12)
        constexpr float kBarAreaBottomInset = 20.0f; // stepLabels(12) + playbackIndicator(8)
        constexpr float kBarAreaLeftInset = 40.0f; // kStepContentLeftMargin
        VSTGUI::CRect overlayRect(
            stripSize.left + kBarAreaLeftInset,
            stripSize.top + DetailStrip::laneTop() + kBarAreaTopInset,
            stripSize.right,
            stripSize.bottom - kBarAreaBottomInset);

        for (size_t i = 0; i < SpeedCurveViews::kSequencerNoteLane; ++i) {
            auto* editor = new SpeedCurveEditor(overlayRect);
            editor->setVisible(false);
            // Committed callback: sends IMessage on mouse-up / preset change
            editor->setCurveCommittedCallback(
                [this, i](const SpeedCurveData& data) { commitSpeedCurve(i, data); });
            curves.editors[i] = editor;
            // Add to the DetailStrip's parent (the frame) so it overlays
            if (auto* frame = window.frame())
                frame->addView(editor);
        }

        // The curves of the last load, with the edits since
        if (hasSpeedCurveData_) {
            for (size_t i = 0; i < SpeedCurveViews::kSequencerNoteLane; ++i)
                curves.editors[i]->setCurveData(speedCurveData_[i]);
        }

        // Create speed curve control bar in a container with background,
        // in the strip's own row for it (above the pin row).
        if (auto* frame = window.frame()) {
            // Container starts narrow (just the toggle) and grows when enabled
            constexpr float kContainerY = DetailStrip::speedCurveRowTop();
            constexpr float kContainerH = DetailStrip::speedCurveRowHeight();
            constexpr float kCollapsedW = 74.0f;  // toggle + "Speed Curve" label + padding
            VSTGUI::CRect containerRect(
                stripSize.left, stripSize.top + kContainerY,
                stripSize.left + kCollapsedW, stripSize.top + kContainerY + kContainerH);
            auto* container = new VSTGUI::CViewContainer(containerRect);
            container->setBackgroundColor(VSTGUI::CColor(26, 26, 46, 255)); // matches bg
            curves.container = container;
            frame->addView(container);

            // All child coordinates are local to the container (0,0 = top-left)
            // Layout: [power toggle 14x14] [4px gap] [Depth label 36x14] [knob 18x18] [4px] [preset 70x14]

            // Toggle button
            VSTGUI::CRect toggleRect(2, 0, 16, 14);
            auto* toggle = makeCurveToggle(toggleRect);
            curves.toggle = toggle;
            container->addView(toggle);

            // "Speed Curve" label (always visible)
            VSTGUI::CRect speedLabelRect(17, 0, 78, 14);
            auto* speedLabel = new VSTGUI::CTextLabel(speedLabelRect);
            speedLabel->setFont(VSTGUI::kNormalFontSmaller);
            speedLabel->setFontColor(VSTGUI::CColor(144, 144, 152, 255));
            speedLabel->setBackColor(VSTGUI::CColor(0, 0, 0, 0));
            speedLabel->setFrameColor(VSTGUI::CColor(0, 0, 0, 0));
            speedLabel->setText("Speed Curve");
            speedLabel->setHoriAlign(VSTGUI::kLeftText);
            container->addView(speedLabel);

            // "Depth" label
            VSTGUI::CRect depthLabelRect(74, 0, 110, 14);
            auto* depthLabel = new VSTGUI::CTextLabel(depthLabelRect);
            depthLabel->setFont(VSTGUI::kNormalFontSmaller);
            depthLabel->setFontColor(VSTGUI::CColor(144, 144, 152, 255));
            depthLabel->setBackColor(VSTGUI::CColor(0, 0, 0, 0));
            depthLabel->setFrameColor(VSTGUI::CColor(0, 0, 0, 0));
            depthLabel->setText("Depth");
            depthLabel->setHoriAlign(VSTGUI::kRightText);
            depthLabel->setVisible(false);
            curves.depthLabel = depthLabel;
            container->addView(depthLabel);

            // One depth knob (ArcKnob) per lane, stacked at same position, toggled per lane
            static constexpr std::array<VSTGUI::CColor, kLaneCount> kLaneColors = {{
                {208, 132, 92, 255},  // velocity
                {200, 164, 100, 255}, // gate
                {108, 168, 160, 255}, // pitch
                {192, 112, 124, 255}, // modifier
                {124, 144, 176, 255}, // condition
                {152, 128, 176, 255}, // ratchet
                {168, 140, 200, 255}, // chord
                {136, 168, 200, 255}, // inversion
                {212, 168, 86, 255},  // MIDI delay
            }};
            VSTGUI::CRect knobRect(112, -2, 130, 16);
            for (size_t i = 0; i < kLaneColors.size(); ++i) {
                const auto depthId = kSpeedCurveDepthIds[kSpeedCurveRingToEngineLane[i]];
                // Primary listener: VST3Editor for host parameter wiring. It binds a control
                // that is no view of the uidesc only when its tag changes, hence setTag.
                auto* knob = new Krate::Plugins::ArcKnob(knobRect, window.editor(), -1);
                knob->setTag(static_cast<int32_t>(depthId));
                knob->setArcColor(kLaneColors[i]);
                knob->setGuideColor(VSTGUI::CColor(64, 64, 80, 255));
                knob->setMin(0.0f);
                knob->setMax(1.0f);
                knob->setDefaultValue(0.5f);
                knob->setValueNormalized(static_cast<float>(getParamNormalized(depthId)));
                knob->setTooltipText("How much the speed curve affects step timing");
                knob->setVisible(false);
                // Sends the updated depth via IMessage alongside the current curve table,
                // so the processor always has both values. Only for the user's edits: the
                // knob also reports the values that the host gives it.
                window.listen(knob, [this, lane = i](EditorWindows::Window& from, const VSTGUI::CControl& control) {
                    if (!control.isEditing()) return;
                    if (const auto* editor = from->speedCurves.editors[lane].get())
                        sendSpeedCurveTable(kSpeedCurveRingToEngineLane[lane], editor->curveData());
                });
                curves.depthKnobs[i] = knob;
                container->addView(knob);
            }

            // Preset dropdown
            VSTGUI::CRect presetRect(134, 0, 204, 14);
            auto* presetMenu = makeCurvePresetMenu(presetRect);
            curves.presetMenu = presetMenu;
            container->addView(presetMenu);

            // The switch and the preset menu act on the lane that their window shows
            window.listen(toggle, [this](EditorWindows::Window& from, const VSTGUI::CControl& control) {
                switchSpeedCurve(from->speedCurves, static_cast<size_t>(from->speedCurves.selectedLane),
                                 control.getValueNormalized() > 0.5f);
            });
            window.listen(presetMenu, [](EditorWindows::Window& from, VSTGUI::CControl&) {
                applyChosenPreset(from->speedCurves, static_cast<size_t>(from->speedCurves.selectedLane),
                                  from->speedCurves.presetMenu.get());
            });
        }
    }

    // ========================================================================
    // Wire ring data bridge
    // ========================================================================
    views.ringDataBridge.setLane(0, views.velocityLane);
    views.ringDataBridge.setLane(1, views.gateLane);
    views.ringDataBridge.setLane(2, views.pitchLane);
    views.ringDataBridge.setLane(3, views.modifierLane);
    views.ringDataBridge.setLane(4, views.conditionLane);
    views.ringDataBridge.setLane(5, views.ratchetLane);
    views.ringDataBridge.setLane(6, views.chordLane);
    views.ringDataBridge.setLane(7, views.inversionLane);

    // Connect ring renderer to data bridge
    auto* renderer = views.ringDisplay->getRenderer();
    if (renderer) {
        renderer->setDataSource(&views.ringDataBridge);

        // Sync step counts to geometry. RingGeometry::hitTest reads
        // laneStepCounts_ in RING order, so seed it from the ring data bridge
        // (populated in ring order just above) -- getArpLane(i) would swap the
        // Modifier/Condition/Ratchet counts. The kDirtyLaneLengths update path
        // in controller_view_sync.cpp already re-seeds in ring order; this is
        // the init path agreeing with it.
        auto& geo = renderer->geometry();
        for (int i = 0; i < 8; ++i) {
            auto* lane = views.ringDataBridge.laneAt(i);
            if (lane)
                geo.setLaneStepCount(i, lane->getActiveLength());
        }

        // Sync Euclidean state
        auto* eucEnabledParam = getParameterObject(kArpEuclideanEnabledId);
        auto* eucHitsParam = getParameterObject(kArpEuclideanHitsId);
        auto* eucStepsParam = getParameterObject(kArpEuclideanStepsId);
        auto* eucRotParam = getParameterObject(kArpEuclideanRotationId);
        if (eucEnabledParam && eucHitsParam && eucStepsParam && eucRotParam) {
            views.ringDataBridge.setEuclideanState(
                eucEnabledParam->getNormalized() > 0.5,
                static_cast<int>(std::round(eucHitsParam->getNormalized() * 32.0)),
                std::clamp(2 + static_cast<int>(std::round(eucStepsParam->getNormalized() * 30.0)), 2, 32),
                static_cast<int>(std::round(eucRotParam->getNormalized() * 31.0)));
        }

        // Wire ring edit callbacks. The renderer reports lane indices in RING
        // order, which differs from getArpLane order at 3/4/5 -- resolve them
        // with getRingLaneStepBaseParamId, not getArpLaneStepBaseParamId.
        renderer->setBeginEditCallback(
            [this](int laneIndex, int step) {
                uint32_t paramId = getRingLaneStepBaseParamId(laneIndex)
                    + static_cast<uint32_t>(step);
                beginEdit(paramId);
            });
        renderer->setEndEditCallback(
            [this](int laneIndex, int step) {
                uint32_t paramId = getRingLaneStepBaseParamId(laneIndex)
                    + static_cast<uint32_t>(step);
                endEdit(paramId);
            });
        renderer->setValueChangeCallback(
            [this](int laneIndex, int step, float value) {
                uint32_t paramId = getRingLaneStepBaseParamId(laneIndex)
                    + static_cast<uint32_t>(step);
                setParamNormalized(paramId, static_cast<double>(value));
                performEdit(paramId, static_cast<double>(value));
            });

        // Wire bidirectional selection: detail strip ↔ ring renderer
        views.detailStrip->setLaneSelectedCallback(
            [ref = window.ref()](int laneIndex) {
                if (auto* w = ref.get()) showLaneControls(*w, laneIndex);
            });
        renderer->setLaneSelectedCallback(
            [ref = window.ref()](int laneIndex) {
                auto* w = ref.get();
                if (w && w->views.detailStrip)
                    w->views.detailStrip->selectLane(laneIndex);
            });

        // Initialize contextual visibility for the default-selected lane.
        // DetailStrip::selectLane(selectedLane_) is a no-op because the
        // selected lane is already selectedLane_, so we invoke the logic
        // directly with the current selected lane index.
        showLaneControls(window, views.detailStrip->selectedLane());

        renderer->invalid();
    }
}

// ==============================================================================
// createSequencerCurveView — the speed curve of the Sequencer Note lane
// ==============================================================================
// Three views of the page that editor.uidesc shows while Source is Sequencer. They come and go with it, so each one
// takes its present state here or, once the last one is there, from refreshSpeedCurveBar (verifyView).

VSTGUI::CView* Controller::createSequencerCurveView(const std::string& name, const VSTGUI::CRect& rect,
                                                    EditorWindows::Window& window)
{
    constexpr size_t kLane = SpeedCurveViews::kSequencerNoteLane;
    SpeedCurveViews& curves = window->speedCurves;  // not for a callback: it goes when this window closes

    if (name == "SequencerCurveSwitch") {
        auto* toggle = makeCurveToggle(rect);
        curves.sequencerToggle = toggle;
        window.listen(toggle, [this](EditorWindows::Window& from, const VSTGUI::CControl& control) {
            switchSpeedCurve(from->speedCurves, kLane, control.getValueNormalized() > 0.5f);
        });
        return toggle;
    }
    if (name == "SequencerCurveShape") {
        auto* menu = makeCurvePresetMenu(rect);
        curves.sequencerPresetMenu = menu;
        window.listen(menu, [](EditorWindows::Window& from, VSTGUI::CControl&) {
            applyChosenPreset(from->speedCurves, kLane, from->speedCurves.sequencerPresetMenu.get());
        });
        return menu;
    }
    if (name == "SequencerCurveEditor") {
        auto* editor = new SpeedCurveEditor(rect);
        editor->setCurveData(speedCurveData_[kLane]);
        editor->setCurveCommittedCallback([this](const SpeedCurveData& data) { commitSpeedCurve(kLane, data); });
        curves.editors[kLane] = editor;
        return editor;
    }
    return nullptr;
}

// ==============================================================================
// showLaneControls — the contextual controls of the chosen lane
// ==============================================================================

void Controller::showLaneControls(EditorWindows::Window& window, int laneIndex)
{
    EditorViews& views = window.views;
    if (views.ringDisplay) {
        views.ringDisplay->getRenderer()->setSelectedLane(laneIndex);
        views.ringDisplay->getRenderer()->invalid();
    }
    const auto show = [](const EditorViews::Slot& slot, bool visible) {
        if (slot) slot->setVisible(visible);
    };
    // Swing + jitter knobs (per-lane, stacked)
    for (int i = 0; i < 8; ++i) {
        show(views.laneSwingKnobs[static_cast<size_t>(i)], i == laneIndex);
        show(views.laneJitterKnobs[static_cast<size_t>(i)], i == laneIndex);
    }
    // UI lane 5 = Ratchet
    const bool showDecay = (laneIndex == 5);
    show(views.ratchetDecayKnob, showDecay);
    show(views.ratchetDecayLabel, showDecay);
    show(views.ratchetSubSwingKnob, showDecay);
    show(views.ratchetSubSwingLabel, showDecay);
    // UI lanes 6 = Chord, 7 = Inversion
    const bool showStrum = (laneIndex == 6 || laneIndex == 7);
    show(views.strumTimeKnob, showStrum);
    show(views.strumTimeLabel, showStrum);
    show(views.strumDirectionMenu, showStrum);
    show(views.strumDirectionLabel, showStrum);
    // UI lane 0 = Velocity
    const bool showVelCurve = (laneIndex == 0);
    show(views.velCurveKnob, showVelCurve);
    show(views.velCurveLabel, showVelCurve);
    show(views.velCurveTypeMenu, showVelCurve);
    show(views.velCurveTypeLabel, showVelCurve);
    // UI lane 2 = Pitch
    const bool showPitchContext = (laneIndex == 2);
    show(views.transposeKnob, showPitchContext);
    show(views.transposeLabel, showPitchContext);
    show(views.pinNoteKnob, showPitchContext);
    show(views.pinNoteLabel, showPitchContext);
    show(views.rangeLowKnob, showPitchContext);
    show(views.rangeLowLabel, showPitchContext);
    show(views.rangeHighKnob, showPitchContext);
    show(views.rangeHighLabel, showPitchContext);
    show(views.rangeModeMenu, showPitchContext);
    if (views.pinFlagStrip) views.pinFlagStrip->setVisible(showPitchContext);
    // UI lane 3 = Modifier
    const bool showAccent = (laneIndex == 3);
    show(views.accentVelocityKnob, showAccent);
    show(views.accentVelocityLabel, showAccent);
    // The speed curve editor and bar of the lane
    views.speedCurves.selectedLane = laneIndex;
    refreshSpeedCurveBar(views.speedCurves);
}

} // namespace Gradus
