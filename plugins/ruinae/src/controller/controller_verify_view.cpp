// ==============================================================================
// Controller: View Wiring (verifyView)
// ==============================================================================
// Extracted from controller.cpp - handles verifyView() which wires all custom
// views created by UIDescription on editor open.
// ==============================================================================

#include "controller.h"
#include "plugin_ids.h"
#include "ui/step_pattern_editor.h"
#include "ui/arp_lane_editor.h"
#include "ui/arp_lane_container.h"
#include "ui/arp_modifier_lane.h"
#include "ui/arp_condition_lane.h"
#include "ui/arp_chord_lane.h"
#include "ui/arp_inversion_lane.h"
#include "ui/xy_morph_pad.h"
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
#include "ui/category_tab_bar.h"
#include "vstgui/lib/controls/ctextlabel.h"
#include "vstgui/lib/controls/cbuttons.h"
#include "vstgui/lib/controls/coptionmenu.h"
#include "vstgui/lib/cviewcontainer.h"
#include "controller/view_sync_rules.h"

// Parameter pack headers (for denormalization helpers)
#include "parameters/arpeggiator_params.h"
#include "parameters/distortion_params.h"

#include <cmath>
#include <string>

namespace Ruinae {

VSTGUI::CView* Controller::verifyView(
    VSTGUI::CView* view,
    const VSTGUI::UIAttributes& attributes,
    const VSTGUI::IUIDescription* /*description*/,
    VSTGUI::VST3Editor* editor) {

    EditorWindows::Window& window = windows_.of(editor);
    EditorViews& views = window.views;
    const auto onAction = [this](EditorWindows::Window& own, VSTGUI::CControl& pressed) {
        actionControlChanged(own, pressed);
    };

    // Listen to the action buttons (transforms, Euclidean regen)
    auto* control = dynamic_cast<VSTGUI::CControl*>(view);
    if (control) {
        auto tag = control->getTag();
        if (tag >= static_cast<int32_t>(kActionTransformInvertTag) &&
            tag <= static_cast<int32_t>(kActionEuclideanRegenTag)) {
            window.listen(control, onAction);
        }
    }

    // Populate the pattern preset dropdown (identified by custom-id, no control-tag)
    if (const auto* customId = attributes.getAttributeValue("custom-id")) {
        if (*customId == "preset-dropdown") {
            if (auto* menu = dynamic_cast<VSTGUI::COptionMenu*>(view)) {
                menu->addEntry("All On");
                menu->addEntry("All Off");
                menu->addEntry("Alternate");
                menu->addEntry("Ramp Up");
                menu->addEntry("Ramp Down");
                menu->addEntry("Random");
                window.listen(menu, onAction);
                views.arp.presetDropdown = menu;
            }
        }
    }

    // Wire StepPatternEditor callbacks
    auto* spe = dynamic_cast<Krate::Plugins::StepPatternEditor*>(view);
    if (spe) {
        views.arp.stepPatternEditor = spe;
        spe->setStepLevelBaseParamId(kTranceGateStepLevel0Id);

        spe->setParameterCallback(
            [this](uint32_t paramId, float normalizedValue) {
                setParamNormalized(paramId, static_cast<double>(normalizedValue));
                performEdit(paramId, static_cast<double>(normalizedValue));
            });
        spe->setBeginEditCallback(
            [this](uint32_t paramId) { beginEdit(paramId); });
        spe->setEndEditCallback(
            [this](uint32_t paramId) { endEdit(paramId); });

        // Sync current parameter values
        for (int i = 0; i < 32; ++i) {
            auto paramId = static_cast<Steinberg::Vst::ParamID>(
                kTranceGateStepLevel0Id + i);
            auto* paramObj = getParameterObject(paramId);
            if (paramObj) {
                spe->setStepLevel(i,
                    static_cast<float>(paramObj->getNormalized()));
            }
        }

        auto* numStepsParam = getParameterObject(kTranceGateNumStepsId);
        if (numStepsParam) {
            double val = numStepsParam->getNormalized();
            int steps = std::clamp(
                static_cast<int>(2.0 + std::round(val * 30.0)), 2, 32);
            spe->setNumSteps(steps);
        }

        auto* euclEnabledParam = getParameterObject(kTranceGateEuclideanEnabledId);
        if (euclEnabledParam) {
            spe->setEuclideanEnabled(euclEnabledParam->getNormalized() >= 0.5);
        }
        auto* euclHitsParam = getParameterObject(kTranceGateEuclideanHitsId);
        if (euclHitsParam) {
            int hits = std::clamp(
                static_cast<int>(std::round(euclHitsParam->getNormalized() * 32.0)), 0, 32);
            spe->setEuclideanHits(hits);
        }
        auto* euclRotParam = getParameterObject(kTranceGateEuclideanRotationId);
        if (euclRotParam) {
            int rot = std::clamp(
                static_cast<int>(std::round(euclRotParam->getNormalized() * 31.0)), 0, 31);
            spe->setEuclideanRotation(rot);
        }
        auto* phaseParam = getParameterObject(kTranceGatePhaseOffsetId);
        if (phaseParam) {
            spe->setPhaseOffset(
                static_cast<float>(phaseParam->getNormalized()));
        }
    }

    // Wire ArpLaneContainer and construct arp lanes (079-layout-framework)
    auto* arpContainer = dynamic_cast<Krate::Plugins::ArpLaneContainer*>(view);
    if (arpContainer) {
        views.arp.arpLaneContainer = arpContainer;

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

        // Construct velocity lane
        views.arp.velocityLane = new Krate::Plugins::ArpLaneEditor(
            VSTGUI::CRect(0, 0, 500, 105), nullptr, -1);
        views.arp.velocityLane->setLaneName("VEL");
        views.arp.velocityLane->setLaneType(Krate::Plugins::ArpLaneType::kVelocity);
        views.arp.velocityLane->setAccentColor(VSTGUI::CColor{208, 132, 92, 255});
        views.arp.velocityLane->setDisplayRange(0.0f, 1.0f, "1.0", "0.0");
        views.arp.velocityLane->setStepLevelBaseParamId(kArpVelocityLaneStep0Id);
        views.arp.velocityLane->setLengthParamId(kArpVelocityLaneLengthId);
        views.arp.velocityLane->setPlayheadParamId(kArpVelocityPlayheadId);
        wireLaneCallbacks(views.arp.velocityLane);
        syncBarLane(views.arp.velocityLane, kArpVelocityLaneStep0Id, kArpVelocityLaneLengthId);
        views.arp.arpLaneContainer->addLane(views.arp.velocityLane);

        // Construct gate lane
        views.arp.gateLane = new Krate::Plugins::ArpLaneEditor(
            VSTGUI::CRect(0, 0, 500, 105), nullptr, -1);
        views.arp.gateLane->setLaneName("GATE");
        views.arp.gateLane->setLaneType(Krate::Plugins::ArpLaneType::kGate);
        views.arp.gateLane->setAccentColor(VSTGUI::CColor{200, 164, 100, 255});
        views.arp.gateLane->setDisplayRange(0.0f, 2.0f, "200%", "0%");
        views.arp.gateLane->setStepLevelBaseParamId(kArpGateLaneStep0Id);
        views.arp.gateLane->setLengthParamId(kArpGateLaneLengthId);
        views.arp.gateLane->setPlayheadParamId(kArpGatePlayheadId);
        wireLaneCallbacks(views.arp.gateLane);
        syncBarLane(views.arp.gateLane, kArpGateLaneStep0Id, kArpGateLaneLengthId);
        views.arp.arpLaneContainer->addLane(views.arp.gateLane);

        // Construct pitch lane
        views.arp.pitchLane = new Krate::Plugins::ArpLaneEditor(
            VSTGUI::CRect(0, 0, 500, 105), nullptr, -1);
        views.arp.pitchLane->setLaneName("PITCH");
        views.arp.pitchLane->setLaneType(Krate::Plugins::ArpLaneType::kPitch);
        views.arp.pitchLane->setAccentColor(VSTGUI::CColor{108, 168, 160, 255});
        views.arp.pitchLane->setDisplayRange(-24.0f, 24.0f, "+24", "-24");
        views.arp.pitchLane->setStepLevelBaseParamId(kArpPitchLaneStep0Id);
        views.arp.pitchLane->setLengthParamId(kArpPitchLaneLengthId);
        views.arp.pitchLane->setPlayheadParamId(kArpPitchPlayheadId);
        wireLaneCallbacks(views.arp.pitchLane);
        syncBarLane(views.arp.pitchLane, kArpPitchLaneStep0Id, kArpPitchLaneLengthId);

        // Sync scale type for popup suffix (084-arp-scale-mode FR-018)
        {
            auto* scaleParam = getParameterObject(kArpScaleTypeId);
            if (scaleParam) {
                double scaleNorm = scaleParam->getNormalized();
                int uiIndex = std::clamp(
                    static_cast<int>(scaleNorm * (kArpScaleTypeCount - 1) + 0.5),
                    0, kArpScaleTypeCount - 1);
                int enumValue = kArpScaleDisplayOrder[static_cast<size_t>(uiIndex)];
                views.arp.pitchLane->setScaleType(enumValue);
            }
        }
        views.arp.arpLaneContainer->addLane(views.arp.pitchLane);

        // Construct chord lane (arp-chord-lane) — after pitch, before ratchet
        views.arp.chordLane = new Krate::Plugins::ArpChordLane(
            VSTGUI::CRect(0, 0, 500, 63), nullptr, -1);
        views.arp.chordLane->setLaneName("CHORD");
        views.arp.chordLane->setAccentColor(VSTGUI::CColor{168, 136, 200, 255});
        views.arp.chordLane->setStepBaseParamId(kArpChordLaneStep0Id);
        views.arp.chordLane->setLengthParamId(kArpChordLaneLengthId);
        views.arp.chordLane->setPlayheadParamId(kArpChordPlayheadId);

        views.arp.chordLane->setParameterCallback(
            [this](uint32_t paramId, float normalizedValue) {
                setParamNormalized(paramId, static_cast<double>(normalizedValue));
                performEdit(paramId, static_cast<double>(normalizedValue));
            });
        views.arp.chordLane->setBeginEditCallback(
            [this](uint32_t paramId) { beginEdit(paramId); });
        views.arp.chordLane->setEndEditCallback(
            [this](uint32_t paramId) { endEdit(paramId); });
        views.arp.chordLane->setLengthParamCallback(
            [this](uint32_t paramId, float normalizedValue) {
                beginEdit(paramId);
                setParamNormalized(paramId, static_cast<double>(normalizedValue));
                performEdit(paramId, static_cast<double>(normalizedValue));
                endEdit(paramId);
            });

        // Sync chord lane from host parameters
        for (int i = 0; i < 32; ++i) {
            auto paramId = static_cast<Steinberg::Vst::ParamID>(
                kArpChordLaneStep0Id + i);
            auto* paramObj = getParameterObject(paramId);
            if (paramObj) {
                float normalized = static_cast<float>(paramObj->getNormalized());
                auto chordIdx = static_cast<uint8_t>(
                    std::clamp(static_cast<int>(std::round(normalized * 4.0f)), 0, 4));
                views.arp.chordLane->setStepValue(i, chordIdx);
            }
        }
        {
            auto* lenParam = getParameterObject(kArpChordLaneLengthId);
            if (lenParam) {
                double val = lenParam->getNormalized();
                int steps = std::clamp(
                    static_cast<int>(1.0 + std::round(val * 31.0)), 1, 32);
                views.arp.chordLane->setNumSteps(steps);
            }
        }
        views.arp.arpLaneContainer->addLane(views.arp.chordLane);

        // Construct inversion lane (arp-chord-lane) — after chord, before ratchet
        views.arp.inversionLane = new Krate::Plugins::ArpInversionLane(
            VSTGUI::CRect(0, 0, 500, 63), nullptr, -1);
        views.arp.inversionLane->setLaneName("INV");
        views.arp.inversionLane->setAccentColor(VSTGUI::CColor{136, 168, 200, 255});
        views.arp.inversionLane->setStepBaseParamId(kArpInversionLaneStep0Id);
        views.arp.inversionLane->setLengthParamId(kArpInversionLaneLengthId);
        views.arp.inversionLane->setPlayheadParamId(kArpInversionPlayheadId);

        views.arp.inversionLane->setParameterCallback(
            [this](uint32_t paramId, float normalizedValue) {
                setParamNormalized(paramId, static_cast<double>(normalizedValue));
                performEdit(paramId, static_cast<double>(normalizedValue));
            });
        views.arp.inversionLane->setBeginEditCallback(
            [this](uint32_t paramId) { beginEdit(paramId); });
        views.arp.inversionLane->setEndEditCallback(
            [this](uint32_t paramId) { endEdit(paramId); });
        views.arp.inversionLane->setLengthParamCallback(
            [this](uint32_t paramId, float normalizedValue) {
                beginEdit(paramId);
                setParamNormalized(paramId, static_cast<double>(normalizedValue));
                performEdit(paramId, static_cast<double>(normalizedValue));
                endEdit(paramId);
            });

        // Sync inversion lane from host parameters
        for (int i = 0; i < 32; ++i) {
            auto paramId = static_cast<Steinberg::Vst::ParamID>(
                kArpInversionLaneStep0Id + i);
            auto* paramObj = getParameterObject(paramId);
            if (paramObj) {
                float normalized = static_cast<float>(paramObj->getNormalized());
                auto invIdx = static_cast<uint8_t>(
                    std::clamp(static_cast<int>(std::round(normalized * 3.0f)), 0, 3));
                views.arp.inversionLane->setStepValue(i, invIdx);
            }
        }
        {
            auto* lenParam = getParameterObject(kArpInversionLaneLengthId);
            if (lenParam) {
                double val = lenParam->getNormalized();
                int steps = std::clamp(
                    static_cast<int>(1.0 + std::round(val * 31.0)), 1, 32);
                views.arp.inversionLane->setNumSteps(steps);
            }
        }
        views.arp.arpLaneContainer->addLane(views.arp.inversionLane);

        // Sync disabled state from voice mode (chord/inversion require poly)
        {
            auto* vmParam = getParameterObject(kVoiceModeId);
            bool isMono = (vmParam != nullptr) && vmParam->getNormalized() >= 0.5;
            views.arp.chordLane->setDisabled(isMono, "Chord lane requires Poly voice mode");
            views.arp.inversionLane->setDisabled(isMono, "Inversion lane requires Poly voice mode");
        }

        // Construct ratchet lane
        views.arp.ratchetLane = new Krate::Plugins::ArpLaneEditor(
            VSTGUI::CRect(0, 0, 500, 105), nullptr, -1);
        views.arp.ratchetLane->setLaneName("RATCH");
        views.arp.ratchetLane->setLaneType(Krate::Plugins::ArpLaneType::kRatchet);
        views.arp.ratchetLane->setAccentColor(VSTGUI::CColor{152, 128, 176, 255});
        views.arp.ratchetLane->setDisplayRange(1.0f, 4.0f, "4", "1");
        views.arp.ratchetLane->setStepLevelBaseParamId(kArpRatchetLaneStep0Id);
        views.arp.ratchetLane->setLengthParamId(kArpRatchetLaneLengthId);
        views.arp.ratchetLane->setPlayheadParamId(kArpRatchetPlayheadId);
        wireLaneCallbacks(views.arp.ratchetLane);
        syncBarLane(views.arp.ratchetLane, kArpRatchetLaneStep0Id, kArpRatchetLaneLengthId);
        views.arp.arpLaneContainer->addLane(views.arp.ratchetLane);

        // Construct modifier lane
        views.arp.modifierLane = new Krate::Plugins::ArpModifierLane(
            VSTGUI::CRect(0, 0, 500, 79), nullptr, -1);
        views.arp.modifierLane->setLaneName("MOD");
        views.arp.modifierLane->setAccentColor(VSTGUI::CColor{192, 112, 124, 255});
        views.arp.modifierLane->setStepFlagBaseParamId(kArpModifierLaneStep0Id);
        views.arp.modifierLane->setLengthParamId(kArpModifierLaneLengthId);
        views.arp.modifierLane->setPlayheadParamId(kArpModifierPlayheadId);

        views.arp.modifierLane->setParameterCallback(
            [this](uint32_t paramId, float normalizedValue) {
                setParamNormalized(paramId, static_cast<double>(normalizedValue));
                performEdit(paramId, static_cast<double>(normalizedValue));
            });
        views.arp.modifierLane->setBeginEditCallback(
            [this](uint32_t paramId) { beginEdit(paramId); });
        views.arp.modifierLane->setEndEditCallback(
            [this](uint32_t paramId) { endEdit(paramId); });
        views.arp.modifierLane->setLengthParamCallback(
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
                views.arp.modifierLane->setStepFlags(i, flags);
            }
        }
        auto* modLenParam = getParameterObject(kArpModifierLaneLengthId);
        if (modLenParam) {
            double val = modLenParam->getNormalized();
            int steps = std::clamp(
                static_cast<int>(1.0 + std::round(val * 31.0)), 1, 32);
            views.arp.modifierLane->setNumSteps(steps);
        }
        views.arp.arpLaneContainer->addLane(views.arp.modifierLane);

        // Construct condition lane
        views.arp.conditionLane = new Krate::Plugins::ArpConditionLane(
            VSTGUI::CRect(0, 0, 500, 63), nullptr, -1);
        views.arp.conditionLane->setLaneName("COND");
        views.arp.conditionLane->setAccentColor(VSTGUI::CColor{124, 144, 176, 255});
        views.arp.conditionLane->setStepConditionBaseParamId(kArpConditionLaneStep0Id);
        views.arp.conditionLane->setLengthParamId(kArpConditionLaneLengthId);
        views.arp.conditionLane->setPlayheadParamId(kArpConditionPlayheadId);

        views.arp.conditionLane->setParameterCallback(
            [this](uint32_t paramId, float normalizedValue) {
                setParamNormalized(paramId, static_cast<double>(normalizedValue));
                performEdit(paramId, static_cast<double>(normalizedValue));
            });
        views.arp.conditionLane->setBeginEditCallback(
            [this](uint32_t paramId) { beginEdit(paramId); });
        views.arp.conditionLane->setEndEditCallback(
            [this](uint32_t paramId) { endEdit(paramId); });
        views.arp.conditionLane->setLengthParamCallback(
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
                views.arp.conditionLane->setStepCondition(
                    i, conditionIndexFromNormalized(paramObj->getNormalized()));
            }
        }
        auto* condLenParam = getParameterObject(kArpConditionLaneLengthId);
        if (condLenParam) {
            double val = condLenParam->getNormalized();
            int steps = std::clamp(
                static_cast<int>(1.0 + std::round(val * 31.0)), 1, 32);
            views.arp.conditionLane->setNumSteps(steps);
        }
        views.arp.arpLaneContainer->addLane(views.arp.conditionLane);

        // Wire transform callbacks for all 8 lanes (081-interaction-polish, T049)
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

        wireBarLaneTransform(views.arp.velocityLane, kArpVelocityLaneStep0Id);
        wireBarLaneTransform(views.arp.gateLane, kArpGateLaneStep0Id);
        wireBarLaneTransform(views.arp.pitchLane, kArpPitchLaneStep0Id);
        wireBarLaneTransform(views.arp.ratchetLane, kArpRatchetLaneStep0Id);

        if (views.arp.modifierLane) {
            views.arp.modifierLane->setTransformCallback(
                [this, lane = views.arp.modifierLane.get()](int transformType) {
                    auto type = static_cast<Krate::Plugins::TransformType>(transformType);
                    auto newValues = lane->computeTransform(type);
                    int32_t len = lane->getActiveLength();
                    for (int32_t i = 0; i < len; ++i) {
                        uint32_t paramId = kArpModifierLaneStep0Id +
                            static_cast<uint32_t>(i);
                        beginEdit(paramId);
                        performEdit(paramId, static_cast<double>(newValues[static_cast<size_t>(i)]));
                        setParamNormalized(paramId, static_cast<double>(newValues[static_cast<size_t>(i)]));
                        endEdit(paramId);
                    }
                    for (int32_t i = 0; i < len; ++i) {
                        lane->setNormalizedStepValue(i,
                            newValues[static_cast<size_t>(i)]);
                    }
                    lane->setDirty(true);
                });
        }

        if (views.arp.conditionLane) {
            views.arp.conditionLane->setTransformCallback(
                [this, lane = views.arp.conditionLane.get()](int transformType) {
                    auto type = static_cast<Krate::Plugins::TransformType>(transformType);
                    auto newValues = lane->computeTransform(type);
                    int32_t len = lane->getActiveLength();
                    for (int32_t i = 0; i < len; ++i) {
                        uint32_t paramId = kArpConditionLaneStep0Id +
                            static_cast<uint32_t>(i);
                        beginEdit(paramId);
                        performEdit(paramId, static_cast<double>(newValues[static_cast<size_t>(i)]));
                        setParamNormalized(paramId, static_cast<double>(newValues[static_cast<size_t>(i)]));
                        endEdit(paramId);
                    }
                    for (int32_t i = 0; i < len; ++i) {
                        lane->setNormalizedStepValue(i,
                            newValues[static_cast<size_t>(i)]);
                    }
                    lane->setDirty(true);
                });
        }

        if (views.arp.chordLane) {
            views.arp.chordLane->setTransformCallback(
                [this, lane = views.arp.chordLane.get()](int transformType) {
                    auto type = static_cast<Krate::Plugins::TransformType>(transformType);
                    auto newValues = lane->computeTransform(type);
                    int32_t len = lane->getActiveLength();
                    for (int32_t i = 0; i < len; ++i) {
                        uint32_t paramId = kArpChordLaneStep0Id +
                            static_cast<uint32_t>(i);
                        beginEdit(paramId);
                        performEdit(paramId, static_cast<double>(newValues[static_cast<size_t>(i)]));
                        setParamNormalized(paramId, static_cast<double>(newValues[static_cast<size_t>(i)]));
                        endEdit(paramId);
                    }
                    for (int32_t i = 0; i < len; ++i) {
                        lane->setNormalizedStepValue(i,
                            newValues[static_cast<size_t>(i)]);
                    }
                    lane->setDirty(true);
                });
        }

        if (views.arp.inversionLane) {
            views.arp.inversionLane->setTransformCallback(
                [this, lane = views.arp.inversionLane.get()](int transformType) {
                    auto type = static_cast<Krate::Plugins::TransformType>(transformType);
                    auto newValues = lane->computeTransform(type);
                    int32_t len = lane->getActiveLength();
                    for (int32_t i = 0; i < len; ++i) {
                        uint32_t paramId = kArpInversionLaneStep0Id +
                            static_cast<uint32_t>(i);
                        beginEdit(paramId);
                        performEdit(paramId, static_cast<double>(newValues[static_cast<size_t>(i)]));
                        setParamNormalized(paramId, static_cast<double>(newValues[static_cast<size_t>(i)]));
                        endEdit(paramId);
                    }
                    for (int32_t i = 0; i < len; ++i) {
                        lane->setNormalizedStepValue(i,
                            newValues[static_cast<size_t>(i)]);
                    }
                    lane->setDirty(true);
                });
        }

        showArpEuclidean(views);
        wireCopyPasteCallbacks(window);
    }

    // Wire XYMorphPad callbacks
    auto* xyPad = dynamic_cast<Krate::Plugins::XYMorphPad*>(view);
    if (xyPad) {
        views.synth.xyMorphPad = xyPad;
        xyPad->setController(this);
        xyPad->setSecondaryParamId(kMixerTiltId);

        auto* posParam = getParameterObject(kMixerPositionId);
        auto* tiltParam = getParameterObject(kMixerTiltId);
        float initX = posParam
            ? static_cast<float>(posParam->getNormalized()) : 0.5f;
        float initY = tiltParam
            ? static_cast<float>(tiltParam->getNormalized()) : 0.5f;
        xyPad->setMorphPosition(initX, initY);
    }

    // Wire ADSRDisplay callbacks
    auto* adsrDisplay = dynamic_cast<Krate::Plugins::ADSRDisplay*>(view);
    if (adsrDisplay) {
        wireAdsrDisplay(window, adsrDisplay);
    }

    // Wire ModMatrixGrid callbacks (T047, T048, T049)
    auto* modGrid = dynamic_cast<Krate::Plugins::ModMatrixGrid*>(view);
    if (modGrid) {
        views.mod.modMatrixGrid = modGrid;
        wireModMatrixGrid(window, modGrid);
    }

    // Wire ModRingIndicator overlays (T069)
    auto* ringIndicator = dynamic_cast<Krate::Plugins::ModRingIndicator*>(view);
    if (ringIndicator) {
        const int destination = ringIndicator->getDestinationIndex();
        if (destination >= 0 && destination < kMaxRingIndicators)
            views.synth.ringIndicators[static_cast<size_t>(destination)] = ringIndicator;
        wireModRingIndicator(window, ringIndicator);
    }

    // Wire ModHeatmap cell click callback (T155)
    auto* heatmap = dynamic_cast<Krate::Plugins::ModHeatmap*>(view);
    if (heatmap) {
        heatmap->setCellClickCallback(
            [ref = window.ref()](int sourceIndex, int destIndex) {
                auto* const own = ref.get();
                if (own != nullptr && (*own)->mod.modMatrixGrid)
                    (*own)->mod.modMatrixGrid->selectRoute(sourceIndex, destIndex);
            });
        if (views.mod.modMatrixGrid) {
            views.mod.modMatrixGrid->setHeatmap(heatmap);
        }
    }

    // Wire CategoryTabBar selection callback (T075)
    auto* tabBar = dynamic_cast<Krate::Plugins::CategoryTabBar*>(view);
    if (tabBar) {
        tabBar->setSelectionCallback([ref = window.ref()](int tab) {
            auto* const own = ref.get();
            if (own != nullptr && (*own)->mod.modMatrixGrid)
                (*own)->mod.modMatrixGrid->setActiveTab(tab);
        });
    }

    // PW knob visual disable (068-osc-type-params FR-016)
    {
        const auto* viewName = attributes.getAttributeValue("custom-view-name");
        if (viewName) {
            if (*viewName == "OscAPWKnob") {
                views.synth.oscAPWKnob = view;
                auto* wfParam = getParameterObject(kOscAWaveformId);
                if (wfParam) applyOscPwDimming(view, wfParam->getNormalized());
            } else if (*viewName == "OscBPWKnob") {
                views.synth.oscBPWKnob = view;
                auto* wfParam = getParameterObject(kOscBWaveformId);
                if (wfParam) applyOscPwDimming(view, wfParam->getNormalized());
            } else if (*viewName == "SpectralCurveDropdown") {
                views.synth.spectralCurveDropdown = view;
                auto* modeParam = getParameterObject(kDistortionSpectralModeId);
                int mode = 0;
                if (modeParam) {
                    mode = std::clamp(
                        static_cast<int>(modeParam->getNormalized() * (kSpectralModeCount - 1) + 0.5),
                        0, kSpectralModeCount - 1);
                }
                bool isBitcrush = (mode == 3);
                view->setAlphaValue(isBitcrush ? 0.35f : 1.0f);
                view->setMouseEnabled(!isBitcrush);
            }

            // LFO Waveform Displays
            auto* lfoDisplay = dynamic_cast<Krate::Plugins::LfoWaveformDisplay*>(view);
            if (lfoDisplay) {
                if (*viewName == "LFO1WaveformDisplay") {
                    views.mod.lfo1WaveformDisplay = lfoDisplay;
                    syncLfoWaveformDisplay(lfoDisplay, 0);
                } else if (*viewName == "LFO2WaveformDisplay") {
                    views.mod.lfo2WaveformDisplay = lfoDisplay;
                    syncLfoWaveformDisplay(lfoDisplay, 1);
                }
            }

            // Chaos Mod Display
            auto* chaosDisplay = dynamic_cast<Krate::Plugins::ChaosModDisplay*>(view);
            if (chaosDisplay && viewName && *viewName == "ChaosModDisplay") {
                views.mod.chaosModDisplay = chaosDisplay;
                syncChaosModDisplay(chaosDisplay);
            }

            // Rungler Display
            auto* runglerDisp = dynamic_cast<Krate::Plugins::RunglerDisplay*>(view);
            if (runglerDisp && viewName && *viewName == "RunglerDisplay") {
                views.mod.runglerDisplay = runglerDisp;
                syncRunglerDisplay(runglerDisp);
            }

            // Sample & Hold Display
            auto* shDisp = dynamic_cast<Krate::Plugins::SampleHoldDisplay*>(view);
            if (shDisp && viewName && *viewName == "SampleHoldDisplay") {
                views.mod.sampleHoldDisplay = shDisp;
                syncSampleHoldDisplay(shDisp);
            }

            // Random Mod Display
            auto* rndDisp = dynamic_cast<Krate::Plugins::RandomModDisplay*>(view);
            if (rndDisp && viewName && *viewName == "RandomModDisplay") {
                views.mod.randomModDisplay = rndDisp;
                syncRandomModDisplay(rndDisp);
            }
        }
    }

    // Wire sidechain indicator labels
    {
        auto* textLabel = dynamic_cast<VSTGUI::CTextLabel*>(view);
        if (textLabel) {
            const auto* scName = attributes.getAttributeValue("custom-view-name");
            if (scName) {
                if (*scName == "SidechainIndicatorEnvFollower") {
                    views.mod.sidechainIndicatorEnvFollower = textLabel;
                    updateSidechainIndicator(textLabel);
                } else if (*scName == "SidechainIndicatorPitchFollower") {
                    views.mod.sidechainIndicatorPitchFollower = textLabel;
                    updateSidechainIndicator(textLabel);
                } else if (*scName == "SidechainIndicatorTransient") {
                    views.mod.sidechainIndicatorTransient = textLabel;
                    updateSidechainIndicator(textLabel);
                }
            }
        }
    }

    // Wire named containers by custom-view-name
    auto* container = dynamic_cast<VSTGUI::CViewContainer*>(view);
    if (container) {
        const auto* name = attributes.getAttributeValue("custom-view-name");
        if (name) {
            bool matchedVoiceRow = false;
            for (int vi = 0; vi < 4; ++vi) {
                // Match "HarmonizerVoice1" through "HarmonizerVoice4"
                std::string voiceName = "HarmonizerVoice" + std::to_string(vi + 1);
                if (*name == voiceName) {
                    views.fx.harmonizerVoiceRows[static_cast<size_t>(vi)] = container;
                    dimHarmonizerRows(views);
                    matchedVoiceRow = true;
                    break;
                }
            }
            if (!matchedVoiceRow) {
            if (*name == "LFO1RateGroup") {
                views.mod.lfo1RateGroup = container;
                auto* syncParam = getParameterObject(kLFO1SyncId);
                bool syncOn = (syncParam != nullptr) && syncParam->getNormalized() >= 0.5;
                container->setVisible(!syncOn);
            } else if (*name == "LFO2RateGroup") {
                views.mod.lfo2RateGroup = container;
                auto* syncParam = getParameterObject(kLFO2SyncId);
                bool syncOn = (syncParam != nullptr) && syncParam->getNormalized() >= 0.5;
                container->setVisible(!syncOn);
            } else if (*name == "LFO1NoteValueGroup") {
                views.mod.lfo1NoteValueGroup = container;
                auto* syncParam = getParameterObject(kLFO1SyncId);
                bool syncOn = (syncParam != nullptr) && syncParam->getNormalized() >= 0.5;
                container->setVisible(syncOn);
            } else if (*name == "LFO2NoteValueGroup") {
                views.mod.lfo2NoteValueGroup = container;
                auto* syncParam = getParameterObject(kLFO2SyncId);
                bool syncOn = (syncParam != nullptr) && syncParam->getNormalized() >= 0.5;
                container->setVisible(syncOn);
            } else if (*name == "ChaosRateGroup") {
                views.mod.chaosRateGroup = container;
                auto* syncParam = getParameterObject(kChaosModSyncId);
                bool syncOn = (syncParam != nullptr) && syncParam->getNormalized() >= 0.5;
                container->setVisible(!syncOn);
            } else if (*name == "ChaosNoteValueGroup") {
                views.mod.chaosNoteValueGroup = container;
                auto* syncParam = getParameterObject(kChaosModSyncId);
                bool syncOn = (syncParam != nullptr) && syncParam->getNormalized() >= 0.5;
                container->setVisible(syncOn);
            } else if (*name == "SHRateGroup") {
                views.mod.shRateGroup = container;
                auto* syncParam = getParameterObject(kSampleHoldSyncId);
                bool syncOn = (syncParam != nullptr) && syncParam->getNormalized() >= 0.5;
                container->setVisible(!syncOn);
            } else if (*name == "SHNoteValueGroup") {
                views.mod.shNoteValueGroup = container;
                auto* syncParam = getParameterObject(kSampleHoldSyncId);
                bool syncOn = (syncParam != nullptr) && syncParam->getNormalized() >= 0.5;
                container->setVisible(syncOn);
            } else if (*name == "RandomRateGroup") {
                views.mod.randomRateGroup = container;
                auto* syncParam = getParameterObject(kRandomSyncId);
                bool syncOn = (syncParam != nullptr) && syncParam->getNormalized() >= 0.5;
                container->setVisible(!syncOn);
            } else if (*name == "RandomNoteValueGroup") {
                views.mod.randomNoteValueGroup = container;
                auto* syncParam = getParameterObject(kRandomSyncId);
                bool syncOn = (syncParam != nullptr) && syncParam->getNormalized() >= 0.5;
                container->setVisible(syncOn);
            } else if (*name == "DelayTimeGroup") {
                views.fx.delayTimeGroup = container;
                auto* syncParam = getParameterObject(kDelaySyncId);
                bool syncOn = (syncParam != nullptr) && syncParam->getNormalized() >= 0.5;
                container->setVisible(!syncOn);
            } else if (*name == "DelayNoteValueGroup") {
                views.fx.delayNoteValueGroup = container;
                auto* syncParam = getParameterObject(kDelaySyncId);
                bool syncOn = (syncParam != nullptr) && syncParam->getNormalized() >= 0.5;
                container->setVisible(syncOn);
            } else if (*name == "PhaserRateGroup") {
                views.fx.phaserRateGroup = container;
                auto* syncParam = getParameterObject(kPhaserSyncId);
                bool syncOn = (syncParam != nullptr) && syncParam->getNormalized() >= 0.5;
                container->setVisible(!syncOn);
            } else if (*name == "PhaserNoteValueGroup") {
                views.fx.phaserNoteValueGroup = container;
                auto* syncParam = getParameterObject(kPhaserSyncId);
                bool syncOn = (syncParam != nullptr) && syncParam->getNormalized() >= 0.5;
                container->setVisible(syncOn);
            } else if (*name == "NoModulationGroup") {
                views.fx.noModulationGroup = container;
                auto* modParam = getParameterObject(kModulationTypeId);
                int modType = modParam ? static_cast<int>(modParam->getNormalized() * 3.0 + 0.5) : 0;
                container->setVisible(modType == 0);
            } else if (*name == "PhaserControlsGroup") {
                views.fx.phaserControlsGroup = container;
                auto* modParam = getParameterObject(kModulationTypeId);
                int modType = modParam ? static_cast<int>(modParam->getNormalized() * 3.0 + 0.5) : 0;
                container->setVisible(modType == 1);
            } else if (*name == "FlangerControlsGroup") {
                views.fx.flangerControlsGroup = container;
                auto* modParam = getParameterObject(kModulationTypeId);
                int modType = modParam ? static_cast<int>(modParam->getNormalized() * 3.0 + 0.5) : 0;
                container->setVisible(modType == 2);
            } else if (*name == "ChorusControlsGroup") {
                views.fx.chorusControlsGroup = container;
                auto* modParam = getParameterObject(kModulationTypeId);
                int modType = modParam ? static_cast<int>(modParam->getNormalized() * 3.0 + 0.5) : 0;
                container->setVisible(modType == 3);
            } else if (*name == "ChorusRateGroup") {
                views.fx.chorusRateGroup = container;
                auto* syncParam = getParameterObject(kChorusSyncId);
                bool syncOn = (syncParam != nullptr) && syncParam->getNormalized() >= 0.5;
                container->setVisible(!syncOn);
            } else if (*name == "ChorusNoteValueGroup") {
                views.fx.chorusNoteValueGroup = container;
                auto* syncParam = getParameterObject(kChorusSyncId);
                bool syncOn = (syncParam != nullptr) && syncParam->getNormalized() >= 0.5;
                container->setVisible(syncOn);
            } else if (*name == "FlangerRateGroup") {
                views.fx.flangerRateGroup = container;
                auto* syncParam = getParameterObject(kFlangerSyncId);
                bool syncOn = (syncParam != nullptr) && syncParam->getNormalized() >= 0.5;
                container->setVisible(!syncOn);
            } else if (*name == "FlangerNoteValueGroup") {
                views.fx.flangerNoteValueGroup = container;
                auto* syncParam = getParameterObject(kFlangerSyncId);
                bool syncOn = (syncParam != nullptr) && syncParam->getNormalized() >= 0.5;
                container->setVisible(syncOn);
            } else if (*name == "TranceGateRateGroup") {
                views.arp.tranceGateRateGroup = container;
                auto* syncParam = getParameterObject(kTranceGateTempoSyncId);
                bool syncOn = (syncParam != nullptr) && syncParam->getNormalized() >= 0.5;
                container->setVisible(!syncOn);
            } else if (*name == "TranceGateNoteValueGroup") {
                views.arp.tranceGateNoteValueGroup = container;
                auto* syncParam = getParameterObject(kTranceGateTempoSyncId);
                bool syncOn = (syncParam != nullptr) && syncParam->getNormalized() >= 0.5;
                container->setVisible(syncOn);
            } else if (*name == "ArpRateGroup") {
                views.arp.arpRateGroup = container;
                auto* syncParam = getParameterObject(kArpTempoSyncId);
                bool syncOn = (syncParam != nullptr) && syncParam->getNormalized() >= 0.5;
                container->setVisible(!syncOn);
            } else if (*name == "ArpNoteValueGroup") {
                views.arp.arpNoteValueGroup = container;
                auto* syncParam = getParameterObject(kArpTempoSyncId);
                bool syncOn = (syncParam != nullptr) && syncParam->getNormalized() >= 0.5;
                container->setVisible(syncOn);
            } else if (*name == "EuclideanControlsGroup") {
                views.arp.euclideanControlsGroup = container;
                auto* param = getParameterObject(kTranceGateEuclideanEnabledId);
                bool enabled = (param != nullptr) && param->getNormalized() >= 0.5;
                container->setVisible(enabled);
            } else if (*name == "PolyGroup") {
                views.synth.polyGroup = container;
                auto* voiceModeParam = getParameterObject(kVoiceModeId);
                bool isMono = (voiceModeParam != nullptr) && voiceModeParam->getNormalized() >= 0.5;
                container->setVisible(!isMono);
            } else if (*name == "MonoGroup") {
                views.synth.monoGroup = container;
                auto* voiceModeParam = getParameterObject(kVoiceModeId);
                bool isMono = (voiceModeParam != nullptr) && voiceModeParam->getNormalized() >= 0.5;
                container->setVisible(isMono);
            } else if (*name == "SettingsDrawer") {
                views.overlay.settingsDrawer = container;
            } else if (*name == "ArpEuclideanGroup") {
                views.arp.arpEuclideanGroup = container;
                auto* param = getParameterObject(kArpEuclideanEnabledId);
                bool enabled = (param != nullptr) && param->getNormalized() >= 0.5;
                container->setVisible(enabled);
            } else if (*name == "ArpRootNoteGroup") {
                views.arp.arpRootNoteGroup = container;
                auto* scaleParam = getParameterObject(kArpScaleTypeId);
                bool isChromaticInit = (scaleParam == nullptr) || scaleParam->getNormalized() < 0.01;
                container->setAlphaValue(isChromaticInit ? 0.35f : 1.0f);
                container->setMouseEnabled(!isChromaticInit);
            } else if (*name == "ArpQuantizeInputGroup") {
                views.arp.arpQuantizeInputGroup = container;
                auto* scaleParam = getParameterObject(kArpScaleTypeId);
                bool isChromaticInit = (scaleParam == nullptr) || scaleParam->getNormalized() < 0.01;
                container->setAlphaValue(isChromaticInit ? 0.35f : 1.0f);
                container->setMouseEnabled(!isChromaticInit);
            } else if (*name == "SpectralBitsGroup") {
                views.synth.spectralBitsGroup = container;
                auto* modeParam = getParameterObject(kDistortionSpectralModeId);
                int mode = 0;
                if (modeParam) {
                    mode = std::clamp(
                        static_cast<int>(modeParam->getNormalized() * (kSpectralModeCount - 1) + 0.5),
                        0, kSpectralModeCount - 1);
                }
                bool isBitcrush = (mode == 3);
                container->setAlphaValue(isBitcrush ? 1.0f : 0.35f);
                container->setMouseEnabled(isBitcrush);
            }
            }  // if (!matchedVoiceRow)
        }
    }

    // Settings drawer and dice: capture the buttons and listen to them
    auto* ctrl = dynamic_cast<VSTGUI::CControl*>(view);
    if (ctrl) {
        auto tag = ctrl->getTag();
        if (tag == static_cast<int32_t>(kActionSettingsToggleTag)) {
            views.overlay.gearButton = ctrl;
            window.listen(ctrl, onAction);
        }
        if (tag == static_cast<int32_t>(kActionSettingsOverlayTag)) {
            views.overlay.settingsOverlay = view;
            view->setVisible(false);
            window.listen(ctrl, onAction);
        }
        if (tag == static_cast<int32_t>(kArpDiceTriggerId)) {
            views.arp.diceButton = ctrl;
            window.listen(ctrl, onAction);
        }
    }

    // Wire EuclideanDotDisplay
    auto* eucDotDisplay = dynamic_cast<Krate::Plugins::EuclideanDotDisplay*>(view);
    if (eucDotDisplay) {
        views.arp.euclideanDotDisplay = eucDotDisplay;

        auto* hitsParam = getParameterObject(kArpEuclideanHitsId);
        if (hitsParam) {
            int hits = std::clamp(
                static_cast<int>(std::round(hitsParam->getNormalized() * 32.0)),
                0, 32);
            eucDotDisplay->setHits(hits);
        }
        auto* stepsParam = getParameterObject(kArpEuclideanStepsId);
        if (stepsParam) {
            int steps = std::clamp(
                static_cast<int>(2.0 + std::round(stepsParam->getNormalized() * 30.0)),
                2, 32);
            eucDotDisplay->setSteps(steps);
        }
        auto* rotParam = getParameterObject(kArpEuclideanRotationId);
        if (rotParam) {
            int rot = std::clamp(
                static_cast<int>(std::round(rotParam->getNormalized() * 31.0)),
                0, 31);
            eucDotDisplay->setRotation(rot);
        }
    }

    return view;
}

} // namespace Ruinae
