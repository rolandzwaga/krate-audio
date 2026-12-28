// ==============================================================================
// Controller: View Sync (setParamNormalized, syncAllViews)
// ==============================================================================
// Extracted from controller.cpp - handles incremental per-param view updates
// (setParamNormalized) and batch sync after preset loads (syncAllViews), each
// for every editor window.
// ==============================================================================

#include "controller.h"
#include "plugin_ids.h"
#include "ui/step_pattern_editor.h"
#include "ui/arp_lane_editor.h"
#include "ui/arp_modifier_lane.h"
#include "ui/arp_condition_lane.h"
#include "ui/arp_chord_lane.h"
#include "ui/arp_inversion_lane.h"
#include "ui/xy_morph_pad.h"
#include "ui/adsr_display.h"
#include "ui/mod_matrix_grid.h"
#include "ui/mod_ring_indicator.h"
#include "ui/euclidean_dot_display.h"
#include "ui/lfo_waveform_display.h"
#include "ui/chaos_mod_display.h"
#include "ui/rungler_display.h"
#include "ui/sample_hold_display.h"
#include "ui/random_mod_display.h"
#include "ui/adsr_expanded_overlay.h"
#include <krate/dsp/core/note_value.h>

// Parameter pack headers (for denormalization helpers)
#include "parameters/lfo1_params.h"
#include "parameters/lfo2_params.h"
#include "parameters/chaos_mod_params.h"
#include "parameters/rungler_params.h"
#include "parameters/sample_hold_params.h"
#include "parameters/random_params.h"
#include "parameters/arpeggiator_params.h"
#include "parameters/distortion_params.h"
#include "parameters/amp_env_params.h"
#include "parameters/filter_env_params.h"
#include "parameters/mod_env_params.h"
#include "parameters/harmonizer_params.h"

#include "controller/mod_ring_dest_ids.h"
#include "controller/view_sync_rules.h"

#include <cmath>

namespace Ruinae {

// ==============================================================================
// setParamNormalized: Incremental per-param view updates, in every editor window
// ==============================================================================

Steinberg::tresult PLUGIN_API Controller::setParamNormalized(
    Steinberg::Vst::ParamID tag, Steinberg::Vst::ParamValue value) {

    // Let the base class handle its bookkeeping first
    auto result = EditControllerEx1::setParamNormalized(tag, value);

    // No pointer clearing here: the base call above can already have switched a
    // template (the incoming views are cached by now), and a slot empties itself
    // when its view is destroyed (view_slot.h).

    // The processor publishes the modulated morph position (R-005): from now on
    // the poll timer, not the Mixer Position / Tilt parameters, moves the pad.
    if (tag == kMorphPadModXId || tag == kMorphPadModYId)
        morphPadFollowsProcessor_ = true;

    // During bulk parameter loads (preset switching), skip per-param view updates.
    // syncAllViews() will do a single batch sync afterwards.
    if (bulkParamLoad_)
        return result;

    if (tag == kSidechainActiveId)
        sidechainActive_ = value >= 0.5;

    windows_.forEach([this, tag, value](EditorWindows::Window& window) { showParameter(window, tag, value); });

    return result;
}

void Controller::showParameter(EditorWindows::Window& window, Steinberg::Vst::ParamID tag,
                               Steinberg::Vst::ParamValue value) {
    EditorViews& views = window.views;

    // Push trance gate parameter changes to StepPatternEditor
    if (views.arp.stepPatternEditor) {
        if (tag >= kTranceGateStepLevel0Id && tag <= kTranceGateStepLevel31Id) {
            int stepIndex = static_cast<int>(tag - kTranceGateStepLevel0Id);
            views.arp.stepPatternEditor->setStepLevel(stepIndex, static_cast<float>(value));
        } else if (tag == kTranceGateNumStepsId) {
            int steps = std::clamp(
                static_cast<int>(2.0 + std::round(value * 30.0)), 2, 32);
            views.arp.stepPatternEditor->setNumSteps(steps);
        } else if (tag == kTranceGateEuclideanEnabledId) {
            views.arp.stepPatternEditor->setEuclideanEnabled(value >= 0.5);
            if (views.arp.euclideanControlsGroup)
                views.arp.euclideanControlsGroup->setVisible(value >= 0.5);
        } else if (tag == kTranceGateEuclideanHitsId) {
            int hits = std::clamp(
                static_cast<int>(std::round(value * 32.0)), 0, 32);
            views.arp.stepPatternEditor->setEuclideanHits(hits);
        } else if (tag == kTranceGateEuclideanRotationId) {
            int rot = std::clamp(
                static_cast<int>(std::round(value * 31.0)), 0, 31);
            views.arp.stepPatternEditor->setEuclideanRotation(rot);
        } else if (tag == kTranceGatePhaseOffsetId) {
            views.arp.stepPatternEditor->setPhaseOffset(static_cast<float>(value));
        }
    }

    // Push velocity lane parameter changes to ArpLaneEditor (079-layout-framework)
    if (views.arp.velocityLane) {
        if (tag >= kArpVelocityLaneStep0Id && tag <= kArpVelocityLaneStep31Id) {
            int stepIndex = static_cast<int>(tag - kArpVelocityLaneStep0Id);
            views.arp.velocityLane->setStepLevel(stepIndex, static_cast<float>(value));
            views.arp.velocityLane->setDirty(true);
        } else if (tag == kArpVelocityLaneLengthId) {
            int steps = std::clamp(
                static_cast<int>(1.0 + std::round(value * 31.0)), 1, 32);
            views.arp.velocityLane->setNumSteps(steps);
            views.arp.velocityLane->setDirty(true);
        }
    }

    // Push gate lane parameter changes to ArpLaneEditor (079-layout-framework, US2)
    if (views.arp.gateLane) {
        if (tag >= kArpGateLaneStep0Id && tag <= kArpGateLaneStep31Id) {
            int stepIndex = static_cast<int>(tag - kArpGateLaneStep0Id);
            views.arp.gateLane->setStepLevel(stepIndex, static_cast<float>(value));
            views.arp.gateLane->setDirty(true);
        } else if (tag == kArpGateLaneLengthId) {
            int steps = std::clamp(
                static_cast<int>(1.0 + std::round(value * 31.0)), 1, 32);
            views.arp.gateLane->setNumSteps(steps);
            views.arp.gateLane->setDirty(true);
        }
    }

    // Push pitch lane parameter changes (080-specialized-lane-types)
    if (views.arp.pitchLane) {
        if (tag >= kArpPitchLaneStep0Id && tag < kArpPitchLaneStep0Id + 32) {
            int stepIndex = static_cast<int>(tag - kArpPitchLaneStep0Id);
            views.arp.pitchLane->setStepLevel(stepIndex, static_cast<float>(value));
            views.arp.pitchLane->setDirty(true);
        } else if (tag == kArpPitchLaneLengthId) {
            int steps = std::clamp(
                static_cast<int>(1.0 + std::round(value * 31.0)), 1, 32);
            views.arp.pitchLane->setNumSteps(steps);
            views.arp.pitchLane->setDirty(true);
        }
    }

    // Push ratchet lane parameter changes (080-specialized-lane-types)
    if (views.arp.ratchetLane) {
        if (tag >= kArpRatchetLaneStep0Id && tag < kArpRatchetLaneStep0Id + 32) {
            int stepIndex = static_cast<int>(tag - kArpRatchetLaneStep0Id);
            views.arp.ratchetLane->setStepLevel(stepIndex, static_cast<float>(value));
            views.arp.ratchetLane->setDirty(true);
        } else if (tag == kArpRatchetLaneLengthId) {
            int steps = std::clamp(
                static_cast<int>(1.0 + std::round(value * 31.0)), 1, 32);
            views.arp.ratchetLane->setNumSteps(steps);
            views.arp.ratchetLane->setDirty(true);
        }
    }

    // Push modifier lane parameter changes (080-specialized-lane-types)
    if (views.arp.modifierLane) {
        if (tag >= kArpModifierLaneStep0Id && tag < kArpModifierLaneStep0Id + 32) {
            int stepIndex = static_cast<int>(tag - kArpModifierLaneStep0Id);
            auto flags = static_cast<uint8_t>(
                std::clamp(static_cast<int>(std::round(value * 255.0)), 0, 255));
            views.arp.modifierLane->setStepFlags(stepIndex, flags);
            views.arp.modifierLane->setDirty(true);
        } else if (tag == kArpModifierLaneLengthId) {
            int steps = std::clamp(
                static_cast<int>(1.0 + std::round(value * 31.0)), 1, 32);
            views.arp.modifierLane->setNumSteps(steps);
            views.arp.modifierLane->setDirty(true);
        }
    }

    // Push condition lane parameter changes (080-specialized-lane-types)
    if (views.arp.conditionLane) {
        if (tag >= kArpConditionLaneStep0Id && tag < kArpConditionLaneStep0Id + 32) {
            int stepIndex = static_cast<int>(tag - kArpConditionLaneStep0Id);
            views.arp.conditionLane->setStepCondition(stepIndex, conditionIndexFromNormalized(value));
            views.arp.conditionLane->setDirty(true);
        } else if (tag == kArpConditionLaneLengthId) {
            int steps = std::clamp(
                static_cast<int>(1.0 + std::round(value * 31.0)), 1, 32);
            views.arp.conditionLane->setNumSteps(steps);
            views.arp.conditionLane->setDirty(true);
        }
    }

    // Push chord lane parameter changes (arp-chord-lane)
    if (views.arp.chordLane) {
        if (tag >= kArpChordLaneStep0Id && tag < kArpChordLaneStep0Id + 32) {
            int stepIndex = static_cast<int>(tag - kArpChordLaneStep0Id);
            auto chordIdx = static_cast<uint8_t>(
                std::clamp(static_cast<int>(std::round(value * 4.0)), 0, 4));
            views.arp.chordLane->setStepValue(stepIndex, chordIdx);
            views.arp.chordLane->setDirty(true);
        } else if (tag == kArpChordLaneLengthId) {
            int steps = std::clamp(
                static_cast<int>(1.0 + std::round(value * 31.0)), 1, 32);
            views.arp.chordLane->setNumSteps(steps);
            views.arp.chordLane->setDirty(true);
        }
    }

    // Push inversion lane parameter changes (arp-chord-lane)
    if (views.arp.inversionLane) {
        if (tag >= kArpInversionLaneStep0Id && tag < kArpInversionLaneStep0Id + 32) {
            int stepIndex = static_cast<int>(tag - kArpInversionLaneStep0Id);
            auto invIdx = static_cast<uint8_t>(
                std::clamp(static_cast<int>(std::round(value * 3.0)), 0, 3));
            views.arp.inversionLane->setStepValue(stepIndex, invIdx); // NOLINT(readability-suspicious-call-argument): order is correct — stepIndex is the step position, invIdx is the inversion value
            views.arp.inversionLane->setDirty(true);
        } else if (tag == kArpInversionLaneLengthId) {
            int steps = std::clamp(
                static_cast<int>(1.0 + std::round(value * 31.0)), 1, 32);
            views.arp.inversionLane->setNumSteps(steps);
            views.arp.inversionLane->setDirty(true);
        }
    }

    // 081-interaction-polish US5: Push arp Euclidean parameter changes to
    // EuclideanDotDisplay and linear overlays on bar lanes
    if (tag == kArpEuclideanHitsId || tag == kArpEuclideanStepsId ||
        tag == kArpEuclideanRotationId || tag == kArpEuclideanEnabledId) {
        showArpEuclidean(views);
    }

    // Toggle LFO Rate/NoteValue visibility based on sync state
    if (tag == kLFO1SyncId) {
        if (views.mod.lfo1RateGroup) views.mod.lfo1RateGroup->setVisible(value < 0.5);
        if (views.mod.lfo1NoteValueGroup) views.mod.lfo1NoteValueGroup->setVisible(value >= 0.5);
    }
    if (tag == kLFO2SyncId) {
        if (views.mod.lfo2RateGroup) views.mod.lfo2RateGroup->setVisible(value < 0.5);
        if (views.mod.lfo2NoteValueGroup) views.mod.lfo2NoteValueGroup->setVisible(value >= 0.5);
    }

    // Update LFO waveform displays when relevant parameters change
    if (views.mod.lfo1WaveformDisplay) {
        if (tag == kLFO1ShapeId)
            views.mod.lfo1WaveformDisplay->setShape(static_cast<int>(value * 5.0 + 0.5));
        else if (tag == kLFO1SymmetryId)
            views.mod.lfo1WaveformDisplay->setSymmetry(static_cast<float>(value));
        else if (tag == kLFO1QuantizeId)
            views.mod.lfo1WaveformDisplay->setQuantizeSteps(lfoQuantizeFromNormalized(value));
        else if (tag == kLFO1UnipolarId)
            views.mod.lfo1WaveformDisplay->setUnipolar(value >= 0.5);
        else if (tag == kLFO1PhaseOffsetId)
            views.mod.lfo1WaveformDisplay->setPhaseOffset(static_cast<float>(value));
        else if (tag == kLFO1DepthId)
            views.mod.lfo1WaveformDisplay->setDepth(static_cast<float>(value));
        else if (tag == kLFO1FadeInId)
            views.mod.lfo1WaveformDisplay->setFadeInMs(lfoFadeInFromNormalized(value));
        if (tag == kLFO1RateId || tag == kLFO1SyncId || tag == kLFO1NoteValueId)
            views.mod.lfo1WaveformDisplay->setFrequencyHz(
                modSourceDisplayRateHz(kLFO1SyncId, kLFO1RateId, kLFO1NoteValueId,
                                       &lfoRateFromNormalized));
    }
    if (views.mod.lfo2WaveformDisplay) {
        if (tag == kLFO2ShapeId)
            views.mod.lfo2WaveformDisplay->setShape(static_cast<int>(value * 5.0 + 0.5));
        else if (tag == kLFO2SymmetryId)
            views.mod.lfo2WaveformDisplay->setSymmetry(static_cast<float>(value));
        else if (tag == kLFO2QuantizeId)
            views.mod.lfo2WaveformDisplay->setQuantizeSteps(lfoQuantizeFromNormalized(value));
        else if (tag == kLFO2UnipolarId)
            views.mod.lfo2WaveformDisplay->setUnipolar(value >= 0.5);
        else if (tag == kLFO2PhaseOffsetId)
            views.mod.lfo2WaveformDisplay->setPhaseOffset(static_cast<float>(value));
        else if (tag == kLFO2DepthId)
            views.mod.lfo2WaveformDisplay->setDepth(static_cast<float>(value));
        else if (tag == kLFO2FadeInId)
            views.mod.lfo2WaveformDisplay->setFadeInMs(lfoFadeInFromNormalized(value));
        if (tag == kLFO2RateId || tag == kLFO2SyncId || tag == kLFO2NoteValueId)
            views.mod.lfo2WaveformDisplay->setFrequencyHz(
                modSourceDisplayRateHz(kLFO2SyncId, kLFO2RateId, kLFO2NoteValueId,
                                       &lfoRateFromNormalized));
    }
    if (tag == kChaosModSyncId) {
        if (views.mod.chaosRateGroup) views.mod.chaosRateGroup->setVisible(value < 0.5);
        if (views.mod.chaosNoteValueGroup) views.mod.chaosNoteValueGroup->setVisible(value >= 0.5);
    }
    // Update chaos mod display when type, rate, depth, sync, or note value changes
    if (views.mod.chaosModDisplay) {
        if (tag == kChaosModTypeId)
            views.mod.chaosModDisplay->setModel(static_cast<int>(value * (kChaosTypeCount - 1) + 0.5));
        if (tag == kChaosModRateId || tag == kChaosModSyncId || tag == kChaosModNoteValueId)
            views.mod.chaosModDisplay->setSpeed(
                modSourceDisplayRateHz(kChaosModSyncId, kChaosModRateId, kChaosModNoteValueId,
                                       &chaosSpeedFromNormalized));
        if (tag == kChaosModDepthId)
            views.mod.chaosModDisplay->setDepth(static_cast<float>(value));
    }
    // Update rungler display when any rungler parameter changes
    if (views.mod.runglerDisplay) {
        if (tag == kRunglerOsc1FreqId)
            views.mod.runglerDisplay->setOsc1Freq(runglerFreqFromNormalized(value));
        if (tag == kRunglerOsc2FreqId)
            views.mod.runglerDisplay->setOsc2Freq(runglerFreqFromNormalized(value));
        if (tag == kRunglerDepthId)
            views.mod.runglerDisplay->setDepth(static_cast<float>(value));
        if (tag == kRunglerFilterId)
            views.mod.runglerDisplay->setFilterAmount(static_cast<float>(value));
        if (tag == kRunglerBitsId)
            views.mod.runglerDisplay->setBits(runglerBitsFromNormalized(value));
        if (tag == kRunglerLoopModeId)
            views.mod.runglerDisplay->setLoopMode(value >= 0.5);
    }
    // Update S&H display when rate, slew, sync, or note value changes
    if (views.mod.sampleHoldDisplay) {
        if (tag == kSampleHoldRateId || tag == kSampleHoldSyncId || tag == kSampleHoldNoteValueId)
            views.mod.sampleHoldDisplay->setRate(
                modSourceDisplayRateHz(kSampleHoldSyncId, kSampleHoldRateId, kSampleHoldNoteValueId,
                                       &sampleHoldRateFromNormalized));
        if (tag == kSampleHoldSlewId)
            views.mod.sampleHoldDisplay->setSlew(sampleHoldSlewFromNormalized(value));
    }
    // Update random display when rate, smoothness, sync, or note value changes
    if (views.mod.randomModDisplay) {
        if (tag == kRandomRateId || tag == kRandomSyncId || tag == kRandomNoteValueId)
            views.mod.randomModDisplay->setRate(
                modSourceDisplayRateHz(kRandomSyncId, kRandomRateId, kRandomNoteValueId,
                                       &sampleHoldRateFromNormalized));
        if (tag == kRandomSmoothnessId)
            views.mod.randomModDisplay->setSmoothness(static_cast<float>(value));
    }
    if (tag == kSampleHoldSyncId) {
        if (views.mod.shRateGroup) views.mod.shRateGroup->setVisible(value < 0.5);
        if (views.mod.shNoteValueGroup) views.mod.shNoteValueGroup->setVisible(value >= 0.5);
    }
    if (tag == kRandomSyncId) {
        if (views.mod.randomRateGroup) views.mod.randomRateGroup->setVisible(value < 0.5);
        if (views.mod.randomNoteValueGroup) views.mod.randomNoteValueGroup->setVisible(value >= 0.5);
    }
    // Update sidechain indicator on all 3 audio-dependent mod source views
    if (tag == kSidechainActiveId) {
        updateSidechainIndicator(views.mod.sidechainIndicatorEnvFollower);
        updateSidechainIndicator(views.mod.sidechainIndicatorPitchFollower);
        updateSidechainIndicator(views.mod.sidechainIndicatorTransient);
    }
    if (tag == kDelaySyncId) {
        if (views.fx.delayTimeGroup) views.fx.delayTimeGroup->setVisible(value < 0.5);
        if (views.fx.delayNoteValueGroup) views.fx.delayNoteValueGroup->setVisible(value >= 0.5);
    }
    if (tag == kPhaserSyncId) {
        if (views.fx.phaserRateGroup) views.fx.phaserRateGroup->setVisible(value < 0.5);
        if (views.fx.phaserNoteValueGroup) views.fx.phaserNoteValueGroup->setVisible(value >= 0.5);
    }
    if (tag == kFlangerSyncId) {
        if (views.fx.flangerRateGroup) views.fx.flangerRateGroup->setVisible(value < 0.5);
        if (views.fx.flangerNoteValueGroup) views.fx.flangerNoteValueGroup->setVisible(value >= 0.5);
    }
    if (tag == kChorusSyncId) {
        if (views.fx.chorusRateGroup) views.fx.chorusRateGroup->setVisible(value < 0.5);
        if (views.fx.chorusNoteValueGroup) views.fx.chorusNoteValueGroup->setVisible(value >= 0.5);
    }
    if (tag == kModulationTypeId) {
        // 4-step: 0=None, 1=Phaser, 2=Flanger, 3=Chorus. Normalized: 0.0, 0.333, 0.667, 1.0
        int modType = static_cast<int>(value * 3.0 + 0.5);
        if (views.fx.noModulationGroup) views.fx.noModulationGroup->setVisible(modType == 0);
        if (views.fx.phaserControlsGroup) views.fx.phaserControlsGroup->setVisible(modType == 1);
        if (views.fx.flangerControlsGroup) views.fx.flangerControlsGroup->setVisible(modType == 2);
        if (views.fx.chorusControlsGroup) views.fx.chorusControlsGroup->setVisible(modType == 3);
    }
    if (tag == kTranceGateTempoSyncId) {
        if (views.arp.tranceGateRateGroup) views.arp.tranceGateRateGroup->setVisible(value < 0.5);
        if (views.arp.tranceGateNoteValueGroup) views.arp.tranceGateNoteValueGroup->setVisible(value >= 0.5);
    }
    if (tag == kArpTempoSyncId) {
        if (views.arp.arpRateGroup) views.arp.arpRateGroup->setVisible(value < 0.5);
        if (views.arp.arpNoteValueGroup) views.arp.arpNoteValueGroup->setVisible(value >= 0.5);
    }
    if (tag == kVoiceModeId) {
        if (views.synth.polyGroup) views.synth.polyGroup->setVisible(value < 0.5);
        if (views.synth.monoGroup) views.synth.monoGroup->setVisible(value >= 0.5);
        bool isMono = value >= 0.5;
        if (views.arp.chordLane)
            views.arp.chordLane->setDisabled(isMono, "Chord lane requires Poly voice mode");
        if (views.arp.inversionLane)
            views.arp.inversionLane->setDisabled(isMono, "Inversion lane requires Poly voice mode");
    }

    // Harmonizer voice row dimming based on NumVoices
    if (tag == kHarmonizerNumVoicesId)
        dimHarmonizerRows(views);

    // Arp Scale Mode dimming (084-arp-scale-mode FR-011)
    if (tag == kArpScaleTypeId) {
        bool isChromatic = (value < 0.01);
        float alpha = isChromatic ? 0.35f : 1.0f;
        if (views.arp.arpRootNoteGroup) {
            views.arp.arpRootNoteGroup->setAlphaValue(alpha);
            views.arp.arpRootNoteGroup->setMouseEnabled(!isChromatic);
        }
        if (views.arp.arpQuantizeInputGroup) {
            views.arp.arpQuantizeInputGroup->setAlphaValue(alpha);
            views.arp.arpQuantizeInputGroup->setMouseEnabled(!isChromatic);
        }
        if (views.arp.pitchLane) {
            int uiIndex = std::clamp(
                static_cast<int>(value * (kArpScaleTypeCount - 1) + 0.5),
                0, kArpScaleTypeCount - 1);
            int enumValue = kArpScaleDisplayOrder[static_cast<size_t>(uiIndex)];
            views.arp.pitchLane->setScaleType(enumValue);
        }
    }

    // PW knob visual disable (068-osc-type-params FR-016)
    if (tag == kOscAWaveformId) applyOscPwDimming(views.synth.oscAPWKnob, value);
    if (tag == kOscBWaveformId) applyOscPwDimming(views.synth.oscBPWKnob, value);
    // Spectral distortion control dimming
    if (tag == kDistortionSpectralModeId) {
        int mode = std::clamp(
            static_cast<int>(value * (kSpectralModeCount - 1) + 0.5),
            0, kSpectralModeCount - 1);
        bool isBitcrush = (mode == 3);
        if (views.synth.spectralCurveDropdown) {
            views.synth.spectralCurveDropdown->setAlphaValue(isBitcrush ? 0.35f : 1.0f);
            views.synth.spectralCurveDropdown->setMouseEnabled(!isBitcrush);
        }
        if (views.synth.spectralBitsGroup) {
            views.synth.spectralBitsGroup->setAlphaValue(isBitcrush ? 1.0f : 0.35f);
            views.synth.spectralBitsGroup->setMouseEnabled(isBitcrush);
        }
    }
    // Push mixer parameter changes to XYMorphPad
    if (views.synth.xyMorphPad && !morphPadFollowsProcessor_) {
        if (tag == kMixerPositionId) {
            views.synth.xyMorphPad->setMorphPosition(
                static_cast<float>(value), views.synth.xyMorphPad->getMorphY());
        } else if (tag == kMixerTiltId) {
            views.synth.xyMorphPad->setMorphPosition(
                views.synth.xyMorphPad->getMorphX(), static_cast<float>(value));
        }
    }

    // Push envelope parameter changes to ADSRDisplay instances
    syncAdsrParamToDisplay(tag, value, views.synth.ampEnvDisplay,
        kAmpEnvAttackId, kAmpEnvAttackCurveId,
        kAmpEnvBezierEnabledId, kAmpEnvBezierAttackCp1XId);
    syncAdsrParamToDisplay(tag, value, views.synth.filterEnvDisplay,
        kFilterEnvAttackId, kFilterEnvAttackCurveId,
        kFilterEnvBezierEnabledId, kFilterEnvBezierAttackCp1XId);
    syncAdsrParamToDisplay(tag, value, views.synth.modEnvDisplay,
        kModEnvAttackId, kModEnvAttackCurveId,
        kModEnvBezierEnabledId, kModEnvBezierAttackCp1XId);

    // Forward to expanded ADSR display if open and matching current envelope
    if (views.overlay.adsrExpandedOverlay && views.overlay.adsrExpandedOverlay->isOpen()) {
        auto* expandedDisplay = views.overlay.adsrExpandedOverlay->getDisplay();
        if (expandedDisplay) {
            if (views.overlay.envelope == EnvelopeType::kAmp) {
                syncAdsrParamToDisplay(tag, value, expandedDisplay,
                    kAmpEnvAttackId, kAmpEnvAttackCurveId,
                    kAmpEnvBezierEnabledId, kAmpEnvBezierAttackCp1XId);
            } else if (views.overlay.envelope == EnvelopeType::kFilter) {
                syncAdsrParamToDisplay(tag, value, expandedDisplay,
                    kFilterEnvAttackId, kFilterEnvAttackCurveId,
                    kFilterEnvBezierEnabledId, kFilterEnvBezierAttackCp1XId);
            } else if (views.overlay.envelope == EnvelopeType::kMod) {
                syncAdsrParamToDisplay(tag, value, expandedDisplay,
                    kModEnvAttackId, kModEnvAttackCurveId,
                    kModEnvBezierEnabledId, kModEnvBezierAttackCp1XId);
            }
        }
    }

    // Push mod matrix parameter changes to ModMatrixGrid and ModRingIndicators
    if (tag >= kModMatrixBaseId && tag <= kModMatrixDetailEndId) {
        syncModMatrixGrid(window);
        rebuildRingIndicators(window);
    }

    // Sync destination knob value to ModRingIndicator base value
    for (int i = 0; i < kMaxRingIndicators; ++i) {
        if (views.synth.ringIndicators[static_cast<size_t>(i)] &&
            kVoiceDestParamIds[static_cast<size_t>(i)] == tag) {
            views.synth.ringIndicators[static_cast<size_t>(i)]->setBaseValue(
                static_cast<float>(value));
            break;
        }
    }
}

// ==============================================================================
// syncAllViews: Batch sync after preset load
// ==============================================================================
// Called once after setComponentState() or loadComponentStateWithNotify() to
// sync all custom views of every window from current parameter state. Replaces
// thousands of per-param invalidRect() calls: the caller hides the frames
// meanwhile (EditorWindows::hideFrames), and each is repainted once.

void Controller::syncAllViews() {
    sidechainActive_ = getParamNormalized(kSidechainActiveId) >= 0.5;
    windows_.forEach([this](EditorWindows::Window& window) { syncWindow(window); });
}

void Controller::syncWindow(EditorWindows::Window& window) {
    EditorViews& views = window.views;

    // Helper: read a normalized param value, return 0.0 if not found
    auto paramNorm = [this](Steinberg::Vst::ParamID id) -> double {
        auto* p = getParameterObject(id);
        return p ? p->getNormalized() : 0.0;
    };
    // Helper: read normalized param → clamped int
    auto paramInt = [&](Steinberg::Vst::ParamID id, double scale,
                        double offset, int lo, int hi) -> int {
        return std::clamp(
            static_cast<int>(offset + std::round(paramNorm(id) * scale)),
            lo, hi);
    };

    // ---- StepPatternEditor (trance gate) ----
    if (views.arp.stepPatternEditor) {
        for (int i = 0; i < 32; ++i) {
            auto stepVal = static_cast<float>(
                paramNorm(kTranceGateStepLevel0Id + static_cast<uint32_t>(i)));
            views.arp.stepPatternEditor->setStepLevel(i, stepVal);
        }
        int numSteps = paramInt(kTranceGateNumStepsId, 30.0, 2.0, 2, 32);
        views.arp.stepPatternEditor->setNumSteps(numSteps);
        bool eucEnabled = paramNorm(kTranceGateEuclideanEnabledId) >= 0.5;
        views.arp.stepPatternEditor->setEuclideanEnabled(eucEnabled);
        int eucHits = paramInt(kTranceGateEuclideanHitsId, 32.0, 0.0, 0, 32);
        views.arp.stepPatternEditor->setEuclideanHits(eucHits);
        int eucRot = paramInt(kTranceGateEuclideanRotationId, 31.0, 0.0, 0, 31);
        views.arp.stepPatternEditor->setEuclideanRotation(eucRot);
        views.arp.stepPatternEditor->setPhaseOffset(
            static_cast<float>(paramNorm(kTranceGatePhaseOffsetId)));

        if (views.arp.euclideanControlsGroup)
            views.arp.euclideanControlsGroup->setVisible(eucEnabled);
    }

    // ---- Arp lane editors (velocity, gate, pitch, ratchet, modifier, condition) ----
    auto syncBarLane = [&](Krate::Plugins::ArpLaneEditor* lane,
                           Steinberg::Vst::ParamID stepBase,
                           Steinberg::Vst::ParamID lengthId) {
        if (!lane) return;
        for (int i = 0; i < 32; ++i) {
            lane->setStepLevel(i, static_cast<float>(
                paramNorm(stepBase + static_cast<uint32_t>(i))));
        }
        int steps = paramInt(lengthId, 31.0, 1.0, 1, 32);
        lane->setNumSteps(steps);
        lane->setDirty(true);
    };
    syncBarLane(views.arp.velocityLane, kArpVelocityLaneStep0Id, kArpVelocityLaneLengthId);
    syncBarLane(views.arp.gateLane, kArpGateLaneStep0Id, kArpGateLaneLengthId);
    syncBarLane(views.arp.pitchLane, kArpPitchLaneStep0Id, kArpPitchLaneLengthId);
    syncBarLane(views.arp.ratchetLane, kArpRatchetLaneStep0Id, kArpRatchetLaneLengthId);

    // Modifier lane (flags, not float levels)
    if (views.arp.modifierLane) {
        for (int i = 0; i < 32; ++i) {
            auto flags = static_cast<uint8_t>(std::clamp(
                static_cast<int>(std::round(
                    paramNorm(kArpModifierLaneStep0Id + static_cast<uint32_t>(i)) * 255.0)),
                0, 255));
            views.arp.modifierLane->setStepFlags(i, flags);
        }
        int modSteps = paramInt(kArpModifierLaneLengthId, 31.0, 1.0, 1, 32);
        views.arp.modifierLane->setNumSteps(modSteps);
        views.arp.modifierLane->setDirty(true);
    }

    // Condition lane (condition indices, not float levels)
    if (views.arp.conditionLane) {
        for (int i = 0; i < 32; ++i) {
            views.arp.conditionLane->setStepCondition(
                i, conditionIndexFromNormalized(
                       paramNorm(kArpConditionLaneStep0Id + static_cast<uint32_t>(i))));
        }
        int condSteps = paramInt(kArpConditionLaneLengthId, 31.0, 1.0, 1, 32);
        views.arp.conditionLane->setNumSteps(condSteps);
        views.arp.conditionLane->setDirty(true);
    }

    // Chord lane (chord indices)
    if (views.arp.chordLane) {
        for (int i = 0; i < 32; ++i) {
            auto chordIdx = static_cast<uint8_t>(std::clamp(
                static_cast<int>(std::round(
                    paramNorm(kArpChordLaneStep0Id + static_cast<uint32_t>(i)) * 4.0)),
                0, 4));
            views.arp.chordLane->setStepValue(i, chordIdx);
        }
        int chordSteps = paramInt(kArpChordLaneLengthId, 31.0, 1.0, 1, 32);
        views.arp.chordLane->setNumSteps(chordSteps);
        views.arp.chordLane->setDirty(true);
    }

    // Inversion lane (inversion indices)
    if (views.arp.inversionLane) {
        for (int i = 0; i < 32; ++i) {
            auto invIdx = static_cast<uint8_t>(std::clamp(
                static_cast<int>(std::round(
                    paramNorm(kArpInversionLaneStep0Id + static_cast<uint32_t>(i)) * 3.0)),
                0, 3));
            views.arp.inversionLane->setStepValue(i, invIdx);
        }
        int invSteps = paramInt(kArpInversionLaneLengthId, 31.0, 1.0, 1, 32);
        views.arp.inversionLane->setNumSteps(invSteps);
        views.arp.inversionLane->setDirty(true);
    }

    // ---- Arp Euclidean overlay + dot display ----
    showArpEuclidean(views);

    // ---- Visibility toggles (sync groups) ----
    auto syncVisGroup = [&](Steinberg::Vst::ParamID syncId,
                            VSTGUI::CView* freeGroup,
                            VSTGUI::CView* syncGroup) {
        double v = paramNorm(syncId);
        if (freeGroup) freeGroup->setVisible(v < 0.5);
        if (syncGroup) syncGroup->setVisible(v >= 0.5);
    };
    syncVisGroup(kLFO1SyncId, views.mod.lfo1RateGroup, views.mod.lfo1NoteValueGroup);
    syncVisGroup(kLFO2SyncId, views.mod.lfo2RateGroup, views.mod.lfo2NoteValueGroup);

    // ---- Mod-source displays (same helpers as verifyView) ----
    syncLfoWaveformDisplay(views.mod.lfo1WaveformDisplay, 0);
    syncLfoWaveformDisplay(views.mod.lfo2WaveformDisplay, 1);
    syncChaosModDisplay(views.mod.chaosModDisplay);
    syncRunglerDisplay(views.mod.runglerDisplay);
    syncSampleHoldDisplay(views.mod.sampleHoldDisplay);
    syncRandomModDisplay(views.mod.randomModDisplay);
    // Sync sidechain indicators
    updateSidechainIndicator(views.mod.sidechainIndicatorEnvFollower);
    updateSidechainIndicator(views.mod.sidechainIndicatorPitchFollower);
    updateSidechainIndicator(views.mod.sidechainIndicatorTransient);
    syncVisGroup(kChaosModSyncId, views.mod.chaosRateGroup, views.mod.chaosNoteValueGroup);
    syncVisGroup(kSampleHoldSyncId, views.mod.shRateGroup, views.mod.shNoteValueGroup);
    syncVisGroup(kRandomSyncId, views.mod.randomRateGroup, views.mod.randomNoteValueGroup);
    syncVisGroup(kDelaySyncId, views.fx.delayTimeGroup, views.fx.delayNoteValueGroup);
    syncVisGroup(kPhaserSyncId, views.fx.phaserRateGroup, views.fx.phaserNoteValueGroup);
    syncVisGroup(kFlangerSyncId, views.fx.flangerRateGroup, views.fx.flangerNoteValueGroup);
    syncVisGroup(kChorusSyncId, views.fx.chorusRateGroup, views.fx.chorusNoteValueGroup);

    // Sync modulation type visibility (None / Phaser / Flanger / Chorus)
    {
        auto* modParam = getParameterObject(kModulationTypeId);
        int modType = modParam ? static_cast<int>(modParam->getNormalized() * 3.0 + 0.5) : 0;
        if (views.fx.noModulationGroup) views.fx.noModulationGroup->setVisible(modType == 0);
        if (views.fx.phaserControlsGroup) views.fx.phaserControlsGroup->setVisible(modType == 1);
        if (views.fx.flangerControlsGroup) views.fx.flangerControlsGroup->setVisible(modType == 2);
        if (views.fx.chorusControlsGroup) views.fx.chorusControlsGroup->setVisible(modType == 3);
    }
    syncVisGroup(kTranceGateTempoSyncId, views.arp.tranceGateRateGroup, views.arp.tranceGateNoteValueGroup);
    syncVisGroup(kArpTempoSyncId, views.arp.arpRateGroup, views.arp.arpNoteValueGroup);

    // Poly/Mono
    {
        double vm = paramNorm(kVoiceModeId);
        if (views.synth.polyGroup) views.synth.polyGroup->setVisible(vm < 0.5);
        if (views.synth.monoGroup) views.synth.monoGroup->setVisible(vm >= 0.5);
        bool isMono = vm >= 0.5;
        if (views.arp.chordLane)
            views.arp.chordLane->setDisabled(isMono, "Chord lane requires Poly voice mode");
        if (views.arp.inversionLane)
            views.arp.inversionLane->setDisabled(isMono, "Inversion lane requires Poly voice mode");
    }

    // ---- Harmonizer voice row dimming ----
    dimHarmonizerRows(views);

    // ---- Arp Scale Mode dimming ----
    {
        double scaleNorm = paramNorm(kArpScaleTypeId);
        bool isChromatic = (scaleNorm < 0.01);
        float alpha = isChromatic ? 0.35f : 1.0f;
        if (views.arp.arpRootNoteGroup) {
            views.arp.arpRootNoteGroup->setAlphaValue(alpha);
            views.arp.arpRootNoteGroup->setMouseEnabled(!isChromatic);
        }
        if (views.arp.arpQuantizeInputGroup) {
            views.arp.arpQuantizeInputGroup->setAlphaValue(alpha);
            views.arp.arpQuantizeInputGroup->setMouseEnabled(!isChromatic);
        }
        if (views.arp.pitchLane) {
            int uiIndex = std::clamp(
                static_cast<int>(scaleNorm * (kArpScaleTypeCount - 1) + 0.5),
                0, kArpScaleTypeCount - 1);
            int enumValue = kArpScaleDisplayOrder[static_cast<size_t>(uiIndex)];
            views.arp.pitchLane->setScaleType(enumValue);
        }
    }

    // ---- PW knob dimming ----
    applyOscPwDimming(views.synth.oscAPWKnob, paramNorm(kOscAWaveformId));
    applyOscPwDimming(views.synth.oscBPWKnob, paramNorm(kOscBWaveformId));

    // ---- Spectral distortion control dimming ----
    {
        double modeNorm = paramNorm(kDistortionSpectralModeId);
        int mode = std::clamp(
            static_cast<int>(modeNorm * (kSpectralModeCount - 1) + 0.5),
            0, kSpectralModeCount - 1);
        bool isBitcrush = (mode == 3);
        if (views.synth.spectralCurveDropdown) {
            views.synth.spectralCurveDropdown->setAlphaValue(isBitcrush ? 0.35f : 1.0f);
            views.synth.spectralCurveDropdown->setMouseEnabled(!isBitcrush);
        }
        if (views.synth.spectralBitsGroup) {
            views.synth.spectralBitsGroup->setAlphaValue(isBitcrush ? 1.0f : 0.35f);
            views.synth.spectralBitsGroup->setMouseEnabled(isBitcrush);
        }
    }

    // ---- XYMorphPad ----
    if (views.synth.xyMorphPad && !morphPadFollowsProcessor_) {
        views.synth.xyMorphPad->setMorphPosition(
            static_cast<float>(paramNorm(kMixerPositionId)),
            static_cast<float>(paramNorm(kMixerTiltId)));
    }

    // ---- ADSR Displays ----
    syncAdsrDisplay(views.synth.ampEnvDisplay,
        kAmpEnvAttackId, kAmpEnvAttackCurveId,
        kAmpEnvBezierEnabledId, kAmpEnvBezierAttackCp1XId);
    syncAdsrDisplay(views.synth.filterEnvDisplay,
        kFilterEnvAttackId, kFilterEnvAttackCurveId,
        kFilterEnvBezierEnabledId, kFilterEnvBezierAttackCp1XId);
    syncAdsrDisplay(views.synth.modEnvDisplay,
        kModEnvAttackId, kModEnvAttackCurveId,
        kModEnvBezierEnabledId, kModEnvBezierAttackCp1XId);

    // ---- Mod Matrix Grid + Ring Indicators ----
    syncModMatrixGrid(window);
    rebuildRingIndicators(window);

    // Sync destination knob base values to ring indicators
    for (int i = 0; i < kMaxRingIndicators; ++i) {
        if (views.synth.ringIndicators[static_cast<size_t>(i)]) {
            auto* param = getParameterObject(kVoiceDestParamIds[static_cast<size_t>(i)]);
            if (param) {
                views.synth.ringIndicators[static_cast<size_t>(i)]->setBaseValue(
                    static_cast<float>(param->getNormalized()));
            }
        }
    }

    // ---- Expanded ADSR overlay ----
    if (views.overlay.adsrExpandedOverlay && views.overlay.adsrExpandedOverlay->isOpen()) {
        auto* expandedDisplay = views.overlay.adsrExpandedOverlay->getDisplay();
        if (expandedDisplay) {
            if (views.overlay.envelope == EnvelopeType::kAmp) {
                syncAdsrDisplay(expandedDisplay,
                    kAmpEnvAttackId, kAmpEnvAttackCurveId,
                    kAmpEnvBezierEnabledId, kAmpEnvBezierAttackCp1XId);
            } else if (views.overlay.envelope == EnvelopeType::kFilter) {
                syncAdsrDisplay(expandedDisplay,
                    kFilterEnvAttackId, kFilterEnvAttackCurveId,
                    kFilterEnvBezierEnabledId, kFilterEnvBezierAttackCp1XId);
            } else if (views.overlay.envelope == EnvelopeType::kMod) {
                syncAdsrDisplay(expandedDisplay,
                    kModEnvAttackId, kModEnvAttackCurveId,
                    kModEnvBezierEnabledId, kModEnvBezierAttackCp1XId);
            }
        }
    }
}

// ==============================================================================
// Rules for several views at once: setParamNormalized, syncAllViews and
// verifyView go through these too.
// ==============================================================================

void Controller::showArpEuclidean(EditorViews& views) {
    const auto count = [this](Steinberg::Vst::ParamID id, int lo, int hi) {
        return std::clamp(lo + static_cast<int>(std::round(getParamNormalized(id) * (hi - lo))), lo, hi);
    };
    const int hits = count(kArpEuclideanHitsId, 0, 32);
    const int steps = count(kArpEuclideanStepsId, 2, 32);
    const int rotation = count(kArpEuclideanRotationId, 0, 31);
    const bool enabled = getParamNormalized(kArpEuclideanEnabledId) >= 0.5;

    if (views.arp.euclideanDotDisplay) {
        views.arp.euclideanDotDisplay->setSteps(steps);
        views.arp.euclideanDotDisplay->setHits(hits);
        views.arp.euclideanDotDisplay->setRotation(rotation);
        views.arp.euclideanDotDisplay->invalid();
    }
    const std::array<Krate::Plugins::IArpLane*, ArpViews::kLaneCount> lanes{
        views.arp.velocityLane, views.arp.gateLane, views.arp.pitchLane, views.arp.ratchetLane,
        views.arp.modifierLane, views.arp.conditionLane, views.arp.chordLane, views.arp.inversionLane};
    for (auto* lane : lanes) {
        if (lane) lane->setEuclideanOverlay(hits, steps, rotation, enabled);
    }
    if (views.arp.arpEuclideanGroup) views.arp.arpEuclideanGroup->setVisible(enabled);
}

void Controller::dimHarmonizerRows(EditorViews& views) {
    const auto voices = static_cast<size_t>(
        getParamNormalized(kHarmonizerNumVoicesId) * (kHarmonizerNumVoicesCount - 1) + 0.5) + 1;
    for (size_t row = 0; row < views.fx.harmonizerVoiceRows.size(); ++row) {
        if (views.fx.harmonizerVoiceRows[row])
            views.fx.harmonizerVoiceRows[row]->setAlphaValue(row < voices ? 1.0f : 0.3f);
    }
}

// ==============================================================================
// Mod-source display helpers (R-108): setParamNormalized, syncAllViews and
// verifyView all go through these, so the three paths cannot drift apart.
// ==============================================================================

float Controller::modSourceDisplayRateHz(Steinberg::Vst::ParamID syncId,
                                         Steinberg::Vst::ParamID rateId,
                                         Steinberg::Vst::ParamID noteValueId,
                                         float (*rateFromNormalized)(double)) {
    auto* syncParam = getParameterObject(syncId);
    if (syncParam && syncParam->getNormalized() >= 0.5) {
        auto* nvParam = getParameterObject(noteValueId);
        return syncedDisplayRateHz(
            nvParam ? nvParam->getNormalized()
                    : static_cast<double>(Krate::DSP::kNoteValueDefaultIndex) /
                          (Krate::DSP::kNoteValueDropdownCount - 1));
    }
    auto* rateParam = getParameterObject(rateId);
    return rateParam ? rateFromNormalized(rateParam->getNormalized()) : 1.0f;
}

void Controller::syncLfoWaveformDisplay(Krate::Plugins::LfoWaveformDisplay* display,
                                        int lfoIndex) {
    if (!display) return;
    struct LfoIds {
        Steinberg::Vst::ParamID shape, symmetry, quantize, unipolar, phase,
            rate, sync, noteValue, depth, fadeIn;
    };
    static constexpr std::array<LfoIds, 2> kLfoIds{{
        {.shape = kLFO1ShapeId, .symmetry = kLFO1SymmetryId, .quantize = kLFO1QuantizeId,
         .unipolar = kLFO1UnipolarId, .phase = kLFO1PhaseOffsetId, .rate = kLFO1RateId,
         .sync = kLFO1SyncId, .noteValue = kLFO1NoteValueId, .depth = kLFO1DepthId,
         .fadeIn = kLFO1FadeInId},
        {.shape = kLFO2ShapeId, .symmetry = kLFO2SymmetryId, .quantize = kLFO2QuantizeId,
         .unipolar = kLFO2UnipolarId, .phase = kLFO2PhaseOffsetId, .rate = kLFO2RateId,
         .sync = kLFO2SyncId, .noteValue = kLFO2NoteValueId, .depth = kLFO2DepthId,
         .fadeIn = kLFO2FadeInId},
    }};
    const auto& ids = kLfoIds.at(static_cast<size_t>(lfoIndex));
    auto norm = [this](Steinberg::Vst::ParamID id) {
        auto* p = getParameterObject(id);
        return p ? p->getNormalized() : 0.0;
    };
    display->setShape(static_cast<int>(norm(ids.shape) * 5.0 + 0.5));
    display->setSymmetry(static_cast<float>(norm(ids.symmetry)));
    display->setQuantizeSteps(lfoQuantizeFromNormalized(norm(ids.quantize)));
    display->setUnipolar(norm(ids.unipolar) >= 0.5);
    display->setPhaseOffset(static_cast<float>(norm(ids.phase)));
    display->setDepth(static_cast<float>(norm(ids.depth)));
    display->setFadeInMs(lfoFadeInFromNormalized(norm(ids.fadeIn)));
    display->setFrequencyHz(
        modSourceDisplayRateHz(ids.sync, ids.rate, ids.noteValue, &lfoRateFromNormalized));
}

void Controller::syncChaosModDisplay(Krate::Plugins::ChaosModDisplay* display) {
    if (!display) return;
    auto* typeParam = getParameterObject(kChaosModTypeId);
    display->setModel(static_cast<int>(
        (typeParam ? typeParam->getNormalized() : 0.0) * (kChaosTypeCount - 1) + 0.5));
    display->setSpeed(modSourceDisplayRateHz(
        kChaosModSyncId, kChaosModRateId, kChaosModNoteValueId, &chaosSpeedFromNormalized));
    auto* depthParam = getParameterObject(kChaosModDepthId);
    display->setDepth(static_cast<float>(depthParam ? depthParam->getNormalized() : 0.0));
}

void Controller::syncRunglerDisplay(Krate::Plugins::RunglerDisplay* display) {
    if (!display) return;
    auto norm = [this](Steinberg::Vst::ParamID id) {
        auto* p = getParameterObject(id);
        return p ? p->getNormalized() : 0.0;
    };
    display->setOsc1Freq(runglerFreqFromNormalized(norm(kRunglerOsc1FreqId)));
    display->setOsc2Freq(runglerFreqFromNormalized(norm(kRunglerOsc2FreqId)));
    display->setDepth(static_cast<float>(norm(kRunglerDepthId)));
    display->setFilterAmount(static_cast<float>(norm(kRunglerFilterId)));
    display->setBits(runglerBitsFromNormalized(norm(kRunglerBitsId)));
    display->setLoopMode(norm(kRunglerLoopModeId) >= 0.5);
}

void Controller::syncSampleHoldDisplay(Krate::Plugins::SampleHoldDisplay* display) {
    if (!display) return;
    display->setRate(modSourceDisplayRateHz(
        kSampleHoldSyncId, kSampleHoldRateId, kSampleHoldNoteValueId, &sampleHoldRateFromNormalized));
    auto* slewParam = getParameterObject(kSampleHoldSlewId);
    display->setSlew(
        sampleHoldSlewFromNormalized(slewParam ? slewParam->getNormalized() : 0.0));
}

void Controller::syncRandomModDisplay(Krate::Plugins::RandomModDisplay* display) {
    if (!display) return;
    display->setRate(modSourceDisplayRateHz(
        kRandomSyncId, kRandomRateId, kRandomNoteValueId, &sampleHoldRateFromNormalized));
    auto* smoothParam = getParameterObject(kRandomSmoothnessId);
    display->setSmoothness(
        static_cast<float>(smoothParam ? smoothParam->getNormalized() : 0.0));
}

} // namespace Ruinae
