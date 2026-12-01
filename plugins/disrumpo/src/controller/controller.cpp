// ==============================================================================
// Edit Controller Implementation
// ==============================================================================
// Constitution Principle I: VST3 Architecture Separation
// Constitution Principle V: VSTGUI Development
// ==============================================================================

#include "controller.h"
#include "controller/sub_controllers.h"
#include "plugin_ids.h"
#include "state_codec.h"
#include "state/component_state.h"
#include <krate/dsp/core/modulation_types.h>
#include "version.h"
#include "dsp/band_state.h"
#include "dsp/shape_slot_descriptors.h"
#include "preset/disrumpo_preset_config.h"
#include "preset/preset_state_transport.h"
#include "controller/views/spectrum_display.h"
#include "controller/views/morph_pad.h"
#include "controller/views/dynamic_node_selector.h"
#include "controller/views/node_editor_border.h"
#include "controller/views/sweep_indicator.h"
#include "controller/views/mod_slider.h"
#include "controller/views/level_meter_view.h"
#include "controller/animated_expand_controller.h"
#include "controller/keyboard_shortcut_handler.h"
#include "controller/visibility_controllers.h"
#include "controller/format_helpers.h"
#include "controller/custom_buttons.h"
#include "dsp/sweep_morph_link.h"
#include "dsp/custom_curve.h"
#include "dsp/morph_node.h"
#include "ui/preset_browser_view.h"
#include "ui/save_preset_dialog_view.h"
#include "ui/update_banner_view.h"
#include "ui/editor_zoom.h"
#include "ui/krate_vst3_editor.h"
#include "ui/zoom_control_view.h"
#include "update/disrumpo_update_config.h"
#include "platform/accessibility_helper.h"
#include "midi/midi_cc_manager.h"
#include "display/shared_display_bridge.h"
#include "display/display_bridge_log.h"

#include "base/source/fstreamer.h"
#include "base/source/fobject.h"
#include "base/source/fstring.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/base/ustring.h"
#include "public.sdk/source/vst/vstparameters.h"

#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/controls/coptionmenu.h"
#include "vstgui/uidescription/uiattributes.h"
#include "vstgui/uidescription/iuidescription.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <atomic>
#include <functional>
#include <vector>
#include <sstream>

#ifdef _WIN32
#include <windows.h>
#endif

namespace Disrumpo {

// ==============================================================================
// Custom Button onClick implementations (need Controller definition)
// ==============================================================================

void PresetBrowserButton::onClick() {
    if (controller_) controller_->openPresetBrowser();
}

void SavePresetButton::onClick() {
    if (controller_) controller_->openSavePresetDialog();
}

// ==============================================================================
// Controller Implementation
// ==============================================================================

Controller::~Controller() {
    // Ensure visibility controllers are cleaned up
    for (auto& vc : biasKnobVisibilityControllers_) {
        if (auto* cvc = dynamic_cast<ContainerVisibilityController*>(vc.get())) {
            cvc->deactivate();
        }
    }
    for (auto& vc : bandVisibilityControllers_) {
        if (vc) {
            if (auto* cvc = dynamic_cast<ContainerVisibilityController*>(vc.get())) {
                cvc->deactivate();
            }
        }
    }
}

// ==============================================================================
// IPluginBase
// ==============================================================================

Steinberg::tresult PLUGIN_API Controller::initialize(FUnknown* context) {
    // Always call parent first
    Steinberg::tresult result = EditControllerEx1::initialize(context);
    if (result != Steinberg::kResultTrue) {
        return result;
    }

    // Register all parameters (FR-004 through FR-006)
    registerGlobalParams();
    registerSweepParams();
    registerModulationParams();
    registerBandParams();
    registerNodeParams();

    // MIDI CC Manager (Spec 012)
    midiCCManager_ = std::make_unique<Krate::Plugins::MidiCCManager>();

    // Preset Manager (Spec 010)
    createPresetManager({}, {});

    // Update checker
    updateChecker_ = std::make_unique<Krate::Plugins::UpdateChecker>(makeDisrumpoUpdateConfig());

    return Steinberg::kResultTrue;
}

void Controller::createPresetManager(std::filesystem::path userDirOverride,
                                     std::filesystem::path factoryDirOverride) {
    // One state writer, one apply path (specs/state-path-audit T1, T2, T5): a save writes the processor's own
    // getState bytes, asked for by message (the controller's re-serializer, which wrote an empty Comp chunk, is
    // gone); a load runs the processor's loadState and mirrors the same bytes through the one parser, both keeping
    // their own instance ID, with no performEdit replay.
    presetManager_ = std::make_unique<Krate::Plugins::PresetManager>(
        makeDisrumpoPresetConfig(), std::move(userDirOverride), std::move(factoryDirOverride));
    presetManager_->setStateRequester(
        [this](std::uint32_t requestId) { return Krate::Plugins::requestProcessorState(*this, requestId); });
    presetManager_->setLoadProvider(
        [this](Steinberg::IBStream* state, const Krate::Plugins::PresetInfo& /*info*/) -> bool {
            return Krate::Plugins::loadPresetStateSinglePath(
                *this, state,
                [this](Steinberg::IBStream* mirror) { return applyComponentState(mirror, /*adoptInstanceId*/ false); },
                Krate::Plugins::PresetLoadKind{.kind = kPresetLoadKeepInstanceIdKind});
        });
}

Steinberg::tresult PLUGIN_API Controller::terminate() {
    editorClosing_.store(true, std::memory_order_release);
    instanceId_ = 0;  // an editor still open reads no processor display from here on
    sharedDisplay_ = nullptr;
    // updateChecker_ stays until the destructor: an editor a host has not closed yet still
    // polls it (update banner, Check for Updates button), and that editor holds a reference
    // to this controller, so the destructor runs only after its views are gone
    return EditControllerEx1::terminate();
}

// ==============================================================================
// IEditController - State (setComponentState, getState, setState)
// ==============================================================================

// ==============================================================================
// State -> parameters (state-path audit Phase 5)
// ==============================================================================
// The controller reads a component state with readComponentState (state/component_state.h), the one reader
// Processor::setState uses too: every version gate and migration lives there. applyStateToParams then maps the
// sections the stream carried onto the normalized parameters, the only conversion left on this side (the VST3
// boundary). A section the stream did not carry leaves its parameters as they are, as the processor keeps its live
// values for it.

namespace {

/// Param ID of custom-curve breakpoint `index`'s X (or Y) coordinate.
Steinberg::Vst::ParamID customCurvePointParamId(int index, bool y) {
    const auto base = static_cast<uint8_t>(y ? SweepParamType::kSweepCustomCurveP0Y : SweepParamType::kSweepCustomCurveP0X);
    return makeSweepParamId(static_cast<SweepParamType>(base + index * 2));
}

/// A linear range's value -> the normalized parameter that toPlain turns back into it exactly.
double rangeNorm(const LinearRange& range, float plain) {
    return static_cast<double>(range.toStoredNorm(plain));
}

double noteNorm(Krate::DSP::NoteValue note, Krate::DSP::NoteModifier modifier) {
    return listIndexToNorm(noteToStreamIndex(note, modifier), kNoteValueCount);
}

double onOff(bool on) { return on ? 1.0 : 0.0; }

}  // namespace

void Controller::applyStateToParams(const ComponentState& s, const ComponentStateTrailer& trailer,
                                    bool adoptInstanceId) {
    const auto set = [this](Steinberg::Vst::ParamID id, double value) { setParamNormalized(id, value); };

    // Global parameters (v1+)
    set(makeGlobalParamId(GlobalParamType::kGlobalInputGain), s.inputGain);
    set(makeGlobalParamId(GlobalParamType::kGlobalOutputGain), s.outputGain);
    set(makeGlobalParamId(GlobalParamType::kGlobalMix), s.globalMix);

    // Band management (v2+)
    if (s.hasBands) {
        set(makeGlobalParamId(GlobalParamType::kGlobalBandCount), listIndexToNorm(s.bandCount - 1, kMaxBands));
        for (int b = 0; b < kMaxBands; ++b) {
            const auto band = static_cast<uint8_t>(b);
            const auto& bs = s.bandStates[static_cast<size_t>(b)];
            if (auto* gainParam = getParameterObject(makeBandParamId(band, BandParamType::kBandGain)))
                set(gainParam->getInfo().id, gainParam->toNormalized(bs.gainDb));
            if (auto* panParam = getParameterObject(makeBandParamId(band, BandParamType::kBandPan)))
                set(panParam->getInfo().id, panParam->toNormalized(bs.pan));
            set(makeBandParamId(band, BandParamType::kBandSolo), onOff(bs.solo));
            set(makeBandParamId(band, BandParamType::kBandBypass), onOff(bs.bypass));
            set(makeBandParamId(band, BandParamType::kBandMute), onOff(bs.mute));
        }
    }
    for (int c = 0; c < kMaxBands - 1; ++c) {
        if (s.hasCrossover[static_cast<size_t>(c)])
            set(makeCrossoverParamId(static_cast<uint8_t>(c)), crossoverHzToNormExact(s.crossoverHz[static_cast<size_t>(c)]));
    }

    // Sweep System (v4+)
    if (s.hasSweep) {
        set(makeSweepParamId(SweepParamType::kSweepEnable), onOff(s.sweepEnabled));
        set(makeSweepParamId(SweepParamType::kSweepFrequency),
            storedNormFor(s.sweepFrequencyHz, sweepFreqHzToNorm(s.sweepFrequencyHz),
                          [](float norm) { return sweepFreqNormToHz(norm); }));
        set(makeSweepParamId(SweepParamType::kSweepWidth), s.sweepWidthNorm);
        set(makeSweepParamId(SweepParamType::kSweepIntensity), s.sweepIntensityNorm);
        set(makeSweepParamId(SweepParamType::kSweepFalloff), onOff(s.sweepFalloff != SweepFalloff::Sharp));
        set(makeSweepParamId(SweepParamType::kSweepMorphLink),
            listIndexToNorm(static_cast<int>(s.sweepMorphLink), kMorphLinkModeCount));

        set(makeSweepParamId(SweepParamType::kSweepLFOEnable), onOff(s.sweepLfoEnabled));
        set(makeSweepParamId(SweepParamType::kSweepLFORate), lfoRateHzToStoredNorm(s.sweepLfoRateHz));
        set(makeSweepParamId(SweepParamType::kSweepLFOWaveform),
            listIndexToNorm(static_cast<int>(s.sweepLfoWaveform), kLfoShapeCount));
        set(makeSweepParamId(SweepParamType::kSweepLFODepth), s.sweepLfoDepth);
        set(makeSweepParamId(SweepParamType::kSweepLFOSync), onOff(s.sweepLfoSync));
        set(makeSweepParamId(SweepParamType::kSweepLFONoteValue), noteNorm(s.sweepLfoNoteValue, s.sweepLfoNoteModifier));

        set(makeSweepParamId(SweepParamType::kSweepEnvEnable), onOff(s.sweepEnvEnabled));
        set(makeSweepParamId(SweepParamType::kSweepEnvAttack), rangeNorm(kSweepEnvAttackMsRange, s.sweepEnvAttackMs));
        set(makeSweepParamId(SweepParamType::kSweepEnvRelease), rangeNorm(kSweepEnvReleaseMsRange, s.sweepEnvReleaseMs));
        set(makeSweepParamId(SweepParamType::kSweepEnvSensitivity), s.sweepEnvSensitivity);

        // Custom Curve: mirrored into the curve params, which the preset writer stores
        const int pointCount = std::clamp(s.customCurve.getBreakpointCount(), kMinBreakpoints, kMaxBreakpoints);
        set(makeSweepParamId(SweepParamType::kSweepCustomCurvePointCount),
            listIndexToNorm(pointCount - kMinBreakpoints, kMaxBreakpoints - kMinBreakpoints + 1));
        for (int i = 0; i < pointCount; ++i) {
            const auto bp = s.customCurve.getBreakpoint(i);
            set(customCurvePointParamId(i, false), static_cast<double>(bp.x));
            set(customCurvePointParamId(i, true), static_cast<double>(bp.y));
        }
    }

    // Modulation System (v5+)
    if (s.hasModulation) {
        const auto lfo = [&](const ModLfoState& l, ModParamType rate, ModParamType shape, ModParamType phase,
                             ModParamType sync, ModParamType note, ModParamType unipolar, ModParamType retrigger) {
            set(makeModParamId(rate), lfoRateHzToStoredNorm(l.rateHz));
            set(makeModParamId(shape), listIndexToNorm(static_cast<int>(l.waveform), kLfoShapeCount));
            set(makeModParamId(phase), rangeNorm(kLfoPhaseDegRange, l.phaseDeg));
            set(makeModParamId(sync), onOff(l.tempoSync));
            set(makeModParamId(note), noteNorm(l.noteValue, l.noteModifier));
            set(makeModParamId(unipolar), onOff(l.unipolar));
            set(makeModParamId(retrigger), onOff(l.retrigger));
        };
        lfo(s.lfo1, ModParamType::kLFO1Rate, ModParamType::kLFO1Shape, ModParamType::kLFO1Phase,
            ModParamType::kLFO1Sync, ModParamType::kLFO1NoteValue, ModParamType::kLFO1Unipolar,
            ModParamType::kLFO1Retrigger);
        lfo(s.lfo2, ModParamType::kLFO2Rate, ModParamType::kLFO2Shape, ModParamType::kLFO2Phase,
            ModParamType::kLFO2Sync, ModParamType::kLFO2NoteValue, ModParamType::kLFO2Unipolar,
            ModParamType::kLFO2Retrigger);

        set(makeModParamId(ModParamType::kEnvFollowerAttack), rangeNorm(kEnvFollowerAttackMsRange, s.envFollowerAttackMs));
        set(makeModParamId(ModParamType::kEnvFollowerRelease), rangeNorm(kEnvFollowerReleaseMsRange, s.envFollowerReleaseMs));
        set(makeModParamId(ModParamType::kEnvFollowerSensitivity), s.envFollowerSensitivity);
        set(makeModParamId(ModParamType::kEnvFollowerSource),
            listIndexToNorm(static_cast<int>(s.envFollowerSource), kEnvFollowerSourceCount));

        set(makeModParamId(ModParamType::kRandomRate), rangeNorm(kRandomRateHzRange, s.randomRateHz));
        set(makeModParamId(ModParamType::kRandomSmoothness), s.randomSmoothness);
        set(makeModParamId(ModParamType::kRandomSync), onOff(s.randomTempoSync));

        set(makeModParamId(ModParamType::kChaosModel), listIndexToNorm(static_cast<int>(s.chaosModel), kChaosModelCount));
        set(makeModParamId(ModParamType::kChaosSpeed), rangeNorm(kChaosSpeedRange, s.chaosSpeed));
        set(makeModParamId(ModParamType::kChaosCoupling), s.chaosCoupling);

        set(makeModParamId(ModParamType::kSampleHoldSource),
            listIndexToNorm(static_cast<int>(s.sampleHoldSource), kSampleHoldSourceCount));
        set(makeModParamId(ModParamType::kSampleHoldRate), rangeNorm(kSampleHoldRateHzRange, s.sampleHoldRateHz));
        set(makeModParamId(ModParamType::kSampleHoldSlew), rangeNorm(kSampleHoldSlewMsRange, s.sampleHoldSlewMs));

        set(makeModParamId(ModParamType::kPitchFollowerMinHz), rangeNorm(kPitchFollowerMinHzRange, s.pitchFollowerMinHz));
        set(makeModParamId(ModParamType::kPitchFollowerMaxHz), rangeNorm(kPitchFollowerMaxHzRange, s.pitchFollowerMaxHz));
        set(makeModParamId(ModParamType::kPitchFollowerConfidence), s.pitchFollowerConfidence);
        set(makeModParamId(ModParamType::kPitchFollowerTrackingSpeed),
            rangeNorm(kPitchFollowerTrackingMsRange, s.pitchFollowerTrackingMs));

        set(makeModParamId(ModParamType::kTransientSensitivity), s.transientSensitivity);
        set(makeModParamId(ModParamType::kTransientAttack), rangeNorm(kTransientAttackMsRange, s.transientAttackMs));
        set(makeModParamId(ModParamType::kTransientDecay), rangeNorm(kTransientDecayMsRange, s.transientDecayMs));

        if (s.hasRungler) {
            set(makeModParamId(ModParamType::kRunglerRate), rangeNorm(kRunglerRateHzRange, s.runglerRateHz));
            set(makeModParamId(ModParamType::kRunglerDepth), s.runglerDepth);
            set(makeModParamId(ModParamType::kRunglerBits),
                listIndexToNorm(static_cast<int>(s.runglerBits) - 4, kRunglerBitsCount));
            set(makeModParamId(ModParamType::kRunglerLoop), onOff(s.runglerLoop));
        }

        constexpr ModParamType macroParams[4][4] = {
            {ModParamType::kMacro1Value, ModParamType::kMacro1Min, ModParamType::kMacro1Max, ModParamType::kMacro1Curve},
            {ModParamType::kMacro2Value, ModParamType::kMacro2Min, ModParamType::kMacro2Max, ModParamType::kMacro2Curve},
            {ModParamType::kMacro3Value, ModParamType::kMacro3Min, ModParamType::kMacro3Max, ModParamType::kMacro3Curve},
            {ModParamType::kMacro4Value, ModParamType::kMacro4Min, ModParamType::kMacro4Max, ModParamType::kMacro4Curve},
        };
        for (size_t m = 0; m < 4; ++m) {
            const auto& macro = s.macros[m];
            set(makeModParamId(macroParams[m][0]), macro.value);
            set(makeModParamId(macroParams[m][1]), macro.minOutput);
            set(makeModParamId(macroParams[m][2]), macro.maxOutput);
            set(makeModParamId(macroParams[m][3]), listIndexToNorm(static_cast<int>(macro.curve), Krate::DSP::kModCurveCount));
        }

        constexpr auto kTotalDestsI = static_cast<int>(ModDest::kTotalDestinations);
        for (uint8_t r = 0; r < 32; ++r) {
            const auto& routing = s.routings[r];
            set(makeRoutingParamId(r, 0), listIndexToNorm(static_cast<int>(routing.source), kUIModSourceCount));
            set(makeRoutingParamId(r, 1), listIndexToNorm(static_cast<int>(routing.destParamId), kTotalDestsI));
            set(makeRoutingParamId(r, 2), (static_cast<double>(routing.amount) + 1.0) / 2.0);
            set(makeRoutingParamId(r, 3), listIndexToNorm(static_cast<int>(routing.curve), Krate::DSP::kModCurveCount));
        }
    }

    // Morph Node State (v6+)
    if (s.hasMorph) {
        for (int b = 0; b < kMaxBands; ++b) {
            const auto band = static_cast<uint8_t>(b);
            const auto& cache = s.morph[static_cast<size_t>(b)];
            const auto& bs = s.bandStates[static_cast<size_t>(b)];
            set(makeBandParamId(band, BandParamType::kBandMorphXLink), listIndexToNorm(static_cast<int>(bs.xLink), kMorphLinkModeCount));
            set(makeBandParamId(band, BandParamType::kBandMorphYLink), listIndexToNorm(static_cast<int>(bs.yLink), kMorphLinkModeCount));
            set(makeBandParamId(band, BandParamType::kBandMorphX), static_cast<double>(cache.morphX));
            set(makeBandParamId(band, BandParamType::kBandMorphY), static_cast<double>(cache.morphY));
            set(makeBandParamId(band, BandParamType::kBandMorphMode), listIndexToNorm(static_cast<int>(cache.morphMode), kMorphModeCount));
            set(makeBandParamId(band, BandParamType::kBandActiveNodes), listIndexToNorm(cache.activeNodeCount - 1, kMaxMorphNodes));
            // kMorphSmoothingMsRange.toNorm in double precision (the range starts at 0 ms)
            static_assert(kMorphSmoothingMsRange.min == 0.0f);
            set(makeBandParamId(band, BandParamType::kBandMorphSmoothing),
                static_cast<double>(cache.morphSmoothingMs) / static_cast<double>(kMorphSmoothingMsRange.span));

            for (int n = 0; n < kMaxMorphNodes; ++n) {
                const auto node = static_cast<uint8_t>(n);
                const auto& mn = cache.nodes[static_cast<size_t>(n)];
                set(makeNodeParamId(band, node, NodeParamType::kNodeType), listIndexToNorm(static_cast<int>(mn.type), kDistortionTypeCount));
                set(makeNodeParamId(band, node, NodeParamType::kNodeDrive), static_cast<double>(mn.commonParams.drive) / 10.0);
                set(makeNodeParamId(band, node, NodeParamType::kNodeMix), static_cast<double>(mn.commonParams.mix));
                set(makeNodeParamId(band, node, NodeParamType::kNodeTone),
                    (static_cast<double>(mn.commonParams.toneHz) - 200.0) / 7800.0);
                // Bias, Folds and Bit Depth as the node's type maps them from its slots (from v9; the reader
                // applies the slots), so the node parameters mirror the slot that wins in the processor
                // (follow-ups 34 and 87, user ruling 2026-11-09)
                set(makeNodeParamId(band, node, NodeParamType::kNodeBias), (static_cast<double>(mn.params.bias) + 1.0) / 2.0);
                set(makeNodeParamId(band, node, NodeParamType::kNodeFolds), nodeFoldsToNorm(mn.params.folds));
                set(makeNodeParamId(band, node, NodeParamType::kNodeBitDepth), nodeBitDepthToNorm(mn.params.bitDepth));
                // The shape slots (v8 and older: the reader's migration puts Bias, Folds and Bit Depth in them)
                for (int sl = 0; sl < MorphNode::kShapeSlotCount; ++sl) {
                    const auto shapeType = static_cast<NodeParamType>(static_cast<uint8_t>(NodeParamType::kNodeShape0) + sl);
                    set(makeNodeParamId(band, node, shapeType), static_cast<double>(mn.shapeSlots[sl]));
                }
                shapeShadowStorage_[static_cast<size_t>(b)][static_cast<size_t>(n)] = cache.shapeShadow[static_cast<size_t>(n)];
                // The MorphPad node positions: the state's, or (a state without them) the corners and the line spot
                // 1D Linear gave the node then, as the reader sets them
                set(makeNodeParamId(band, node, NodeParamType::kNodePosX), static_cast<double>(mn.posX));
                set(makeNodeParamId(band, node, NodeParamType::kNodePosY), static_cast<double>(mn.posY));
                set(makeNodeParamId(band, node, NodeParamType::kNodeLinePos), static_cast<double>(mn.linePos));
            }
        }

        // Sync proxy params from selected node's actual values
        for (int b = 0; b < kMaxBands; ++b) {
            auto band = static_cast<uint8_t>(b);
            auto* selParam = getParameterObject(makeBandParamId(band, BandParamType::kBandSelectedNode));
            int selNode = 0;
            if (selParam)
                selNode = std::clamp(static_cast<int>(selParam->getNormalized() * 3.0 + 0.5), 0, 3);
            auto nodeIdx = static_cast<uint8_t>(selNode);

            auto* nodeTypeParam = getParameterObject(makeNodeParamId(band, nodeIdx, NodeParamType::kNodeType));
            if (nodeTypeParam)
                set(makeBandParamId(band, BandParamType::kBandDisplayedType), nodeTypeParam->getNormalized());

            for (int i = 0; i < kNumDisplayedProxyParams; ++i) {
                auto* actualParam = getParameterObject(makeNodeParamId(band, nodeIdx, kProxyIndexToNodeParam[i]));
                if (actualParam)
                    set(makeBandParamId(band, kProxyIndexToBandParam[i]), actualParam->getNormalized());
            }
        }
    }

    // SharedDisplayBridge: a host load adopts the state's instance ID
    if (trailer.hasInstanceId && adoptInstanceId) {
        instanceId_ = static_cast<uint64_t>(trailer.instanceId);
        sharedDisplay_ = static_cast<SharedDisplay*>(
            Krate::Plugins::SharedDisplayBridge::instance().lookupInstance(instanceId_));
        KRATE_BRIDGE_LOG("Disrumpo::Controller::setComponentState() — id=0x%llx, bridge=%s",
            static_cast<unsigned long long>(instanceId_),
            sharedDisplay_ ? "found" : "NOT found");
    }
}

Steinberg::tresult PLUGIN_API Controller::setComponentState(Steinberg::IBStream* state) {
    return applyComponentState(state, /*adoptInstanceId*/ true);
}

Steinberg::tresult Controller::applyComponentState(Steinberg::IBStream* state, bool adoptInstanceId) {
    if (!state) return Steinberg::kResultFalse;

    // The reader's seed is a fresh processor's state: a field a truncated section lacks maps to its default
    auto s = std::make_unique<ComponentState>();
    ComponentStateTrailer trailer;
    if (readComponentState(state, *s, trailer) == ComponentStateRead::Refused) return Steinberg::kResultFalse;

    bulkParamLoad_ = true;
    FrameInvalidationGuard frameGuard(activeEditor_);
    applyStateToParams(*s, trailer, adoptInstanceId);
    bulkParamLoad_ = false;
    syncAllViews();
    return Steinberg::kResultOk;
}

// Controller state: int32 version, two unused doubles (old window size), then
// int32 size + global MIDI CC mapping blob; version 3 adds int32 size + the
// per-preset mapping blob ("Save Mapping with Preset", D-058).
namespace {
constexpr Steinberg::int32 kControllerStateVersion = 3;

bool writeMidiBlob(Steinberg::IBStream* state, Steinberg::IBStreamer& streamer, std::vector<uint8_t> blob) {
    const auto size = static_cast<Steinberg::int32>(blob.size());
    if (!streamer.writeInt32(size)) return false;
    return size == 0 || state->write(blob.data(), size, nullptr) == Steinberg::kResultOk;
}

/// Largest MIDI blob accepted (D-059): a uint32 count plus at most 128 CC mappings.
/// MidiCCManager writes 6 bytes per mapping; the bound allows 8 (fix plan T4.21).
constexpr Steinberg::int32 kMaxMidiBlobSize = 4 + 128 * 8;

/// Reads one size-prefixed blob; empty on a missing or short blob. A size above
/// kMaxMidiBlobSize (corrupt or hostile state) sets `rejected` and allocates nothing.
std::vector<uint8_t> readMidiBlob(Steinberg::IBStream* state, Steinberg::IBStreamer& streamer, bool& rejected) {
    Steinberg::int32 size = 0;
    if (!streamer.readInt32(size) || size <= 0) return {};
    if (size > kMaxMidiBlobSize) {
        rejected = true;
        return {};
    }
    std::vector<uint8_t> blob(static_cast<size_t>(size));
    Steinberg::int32 got = 0;
    if (state->read(blob.data(), size, &got) != Steinberg::kResultOk || got != size) return {};
    return blob;
}
}  // namespace

Steinberg::tresult PLUGIN_API Controller::getState(Steinberg::IBStream* state) {
    Steinberg::IBStreamer streamer(state, kLittleEndian);
    if (!streamer.writeInt32(kControllerStateVersion)) return Steinberg::kResultFalse;
    if (!streamer.writeDouble(0.0)) return Steinberg::kResultFalse;
    if (!streamer.writeDouble(0.0)) return Steinberg::kResultFalse;

    if (!writeMidiBlob(state, streamer, midiCCManager_ ? midiCCManager_->serializeGlobalMappings() : std::vector<uint8_t>{}))
        return Steinberg::kResultFalse;
    if (!writeMidiBlob(state, streamer, midiCCManager_ ? midiCCManager_->serializePresetMappings() : std::vector<uint8_t>{}))
        return Steinberg::kResultFalse;

    return Steinberg::kResultOk;
}

Steinberg::tresult PLUGIN_API Controller::setState(Steinberg::IBStream* state) {
    Steinberg::IBStreamer streamer(state, kLittleEndian);
    int32_t version = 0;
    if (!streamer.readInt32(version)) return Steinberg::kResultOk;

    if (version >= 2) {
        double unusedWidth = 0.0;
        double unusedHeight = 0.0;
        streamer.readDouble(unusedWidth);
        streamer.readDouble(unusedHeight);

        bool rejected = false;
        const auto globalBlob = readMidiBlob(state, streamer, rejected);
        const auto presetBlob =
            (version >= 3 && !rejected) ? readMidiBlob(state, streamer, rejected) : std::vector<uint8_t>{};
        if (rejected) return Steinberg::kResultOk;  // corrupt MIDI section: keep the current mappings
        if (midiCCManager_) {
            if (!globalBlob.empty())
                midiCCManager_->deserializeGlobalMappings(globalBlob.data(), globalBlob.size());
            // Per-preset mappings are replaced by the state's (none before version 3)
            if (presetBlob.empty() || !midiCCManager_->deserializePresetMappings(presetBlob.data(), presetBlob.size()))
                midiCCManager_->clearPresetMappings();
            notifyMidiMappingChanged();
        }
    }

    return Steinberg::kResultOk;
}

// ==============================================================================
// IMidiMapping (FR-028, FR-029)
// ==============================================================================

Steinberg::tresult PLUGIN_API Controller::getMidiControllerAssignment(
    Steinberg::int32 busIndex, Steinberg::int16 /*channel*/,
    Steinberg::Vst::CtrlNumber midiControllerNumber,
    Steinberg::Vst::ParamID& id) {

    if (busIndex != 0) return Steinberg::kResultFalse;

    if (midiCCManager_) {
        auto ccNum = static_cast<uint8_t>(midiControllerNumber);
        if (midiCCManager_->getMidiControllerAssignment(ccNum, id))
            return Steinberg::kResultTrue;
    }

    return Steinberg::kResultFalse;
}

// ==============================================================================
// IMidiLearn: the host reports live CCs here; an armed context-menu learn completes
// ==============================================================================

Steinberg::tresult PLUGIN_API Controller::onLiveMIDIControllerInput(
    Steinberg::int32 busIndex, Steinberg::int16 /*channel*/,
    Steinberg::Vst::CtrlNumber midiCC) {
    if (busIndex != 0 || midiCC < 0 || midiCC >= 128) return Steinberg::kResultFalse;
    if (!midiCCManager_ || !midiCCManager_->isLearning()) return Steinberg::kResultOk;

    // processCCMessage completes the learn (an LSB CC 32-63 keeps it armed); no
    // value is reported here, so no parameter callback.
    if (midiCCManager_->processCCMessage(static_cast<uint8_t>(midiCC), 0, nullptr)) {
        setParamNormalized(makeGlobalParamId(GlobalParamType::kGlobalMidiLearnActive), 0.0);
        notifyMidiMappingChanged();
    }
    return Steinberg::kResultOk;
}

void Controller::notifyMidiMappingChanged() {
    if (componentHandler) componentHandler->restartComponent(Steinberg::Vst::kMidiCCAssignmentChanged);
}

Steinberg::IPlugView* PLUGIN_API Controller::createView(Steinberg::FIDString name) {
    if (std::strcmp(name, Steinberg::Vst::ViewType::kEditor) == 0) {
        auto* editor = new Krate::Plugins::KrateVST3Editor(this, "editor", "editor.uidesc");
        editor->enableZoom(makeDisrumpoUpdateConfig().pluginName);

        {
            auto* mpParam = getParameterObject(
                makeGlobalParamId(GlobalParamType::kGlobalModPanelVisible));
            bool modVis = (mpParam != nullptr) && (mpParam->getNormalized() >= 0.5);
            double extraH = modVis ? ModPanelToggleController::kModPanelHeight : 0.0;
            editor->setEditorSizeConstrains(
                VSTGUI::CPoint(834, 500 + extraH),
                VSTGUI::CPoint(1400, 840 + extraH));
        }

        return editor;
    }
    return nullptr;
}

Steinberg::tresult PLUGIN_API Controller::getParamStringByValue(
    Steinberg::Vst::ParamID id,
    Steinberg::Vst::ParamValue valueNormalized,
    Steinberg::Vst::String128 string) {

    // Check for node parameters
    if (isNodeParamId(id)) {
        NodeParamType paramType = extractNodeParamType(id);

        if (paramType == NodeParamType::kNodeDrive) {
            auto* param = getParameterObject(id);
            if (param) {
                double plainValue = param->toPlain(valueNormalized);
                floatToString128(plainValue, 1, string);
                return Steinberg::kResultTrue;
            }
        }

        const auto paramByte = static_cast<uint8_t>(paramType);
        if (paramByte >= static_cast<uint8_t>(NodeParamType::kNodeShape0) &&
            paramByte <= static_cast<uint8_t>(NodeParamType::kNodeShape9)) {
            uint8_t band = extractBandFromNodeParam(id);
            const uint8_t node = extractNode(id);
            // The slot's meaning is the owning node's type, not the selected node's (D-073)
            auto* typeParam = getParameterObject(makeNodeParamId(band, node, NodeParamType::kNodeType));
            if (typeParam) {
                int typeIdx = static_cast<int>(typeParam->getNormalized() * 25.0 + 0.5);
                auto distType = static_cast<DistortionType>(std::clamp(typeIdx, 0, 25));
                int slot = paramByte - static_cast<uint8_t>(NodeParamType::kNodeShape0);
                std::array<float, kShapeSlotDescriptorCount> slots{};
                for (int k = 0; k < kShapeSlotDescriptorCount; ++k) {
                    slots[static_cast<size_t>(k)] = static_cast<float>(getParamNormalized(makeNodeParamId(
                        band, node,
                        static_cast<NodeParamType>(static_cast<uint8_t>(NodeParamType::kNodeShape0) + k))));
                }
                slots[static_cast<size_t>(slot)] = static_cast<float>(valueNormalized);
                if (formatShapeSlot(distType, slot, static_cast<float>(valueNormalized), slots.data(), string))
                    return Steinberg::kResultTrue;
            }
        }

        if (paramType == NodeParamType::kNodeMix) {
            auto* param = getParameterObject(id);
            if (param) {
                double plainValue = param->toPlain(valueNormalized);
                int percent = static_cast<int>(std::round(plainValue));
                intToString128(percent, string);
                appendToString128(string, STR16("%"));
                return Steinberg::kResultTrue;
            }
        }
    }

    // Check for band parameters
    if (isBandParamId(id)) {
        BandParamType paramType = extractBandParamType(id);

        if (paramType == BandParamType::kBandGain) {
            auto* param = getParameterObject(id);
            if (param) {
                double plainValue = param->toPlain(valueNormalized);
                floatToString128(plainValue, 1, string);
                appendToString128(string, STR16(" dB"));
                return Steinberg::kResultTrue;
            }
        }

        if (paramType == BandParamType::kBandDisplayedDrive) {
            auto* param = getParameterObject(id);
            if (param) {
                double plainValue = param->toPlain(valueNormalized);
                floatToString128(plainValue, 1, string);
                return Steinberg::kResultTrue;
            }
        }

        if (paramType == BandParamType::kBandDisplayedMix) {
            auto* param = getParameterObject(id);
            if (param) {
                double plainValue = param->toPlain(valueNormalized);
                int percent = static_cast<int>(std::round(plainValue));
                intToString128(percent, string);
                appendToString128(string, STR16("%"));
                return Steinberg::kResultTrue;
            }
        }

        {
            const auto paramByte = static_cast<uint8_t>(paramType);
            const auto shape0Byte = static_cast<uint8_t>(BandParamType::kBandDisplayedShape0);
            const auto shape9Byte = static_cast<uint8_t>(BandParamType::kBandDisplayedShape9);
            if (paramByte >= shape0Byte && paramByte <= shape9Byte) {
                uint8_t band = extractBandIndex(id);
                auto displayedTypeId = makeBandParamId(band, BandParamType::kBandDisplayedType);
                auto* dtParam = getParameterObject(displayedTypeId);
                if (dtParam) {
                    int typeIdx = static_cast<int>(dtParam->getNormalized() * 25.0 + 0.5);
                    auto distType = static_cast<DistortionType>(std::clamp(typeIdx, 0, 25));
                    int slot = paramByte - shape0Byte;
                    std::array<float, kShapeSlotDescriptorCount> slots{};
                    for (int k = 0; k < kShapeSlotDescriptorCount; ++k) {
                        slots[static_cast<size_t>(k)] = static_cast<float>(getParamNormalized(makeBandParamId(
                            band, static_cast<BandParamType>(shape0Byte + k))));
                    }
                    slots[static_cast<size_t>(slot)] = static_cast<float>(valueNormalized);
                    if (formatShapeSlot(distType, slot, static_cast<float>(valueNormalized), slots.data(), string))
                        return Steinberg::kResultTrue;
                }
            }
        }

        if (paramType == BandParamType::kBandPan) {
            auto* param = getParameterObject(id);
            if (param) {
                double plainValue = param->toPlain(valueNormalized);
                if (std::abs(plainValue) < 0.01) {
                    const Steinberg::Vst::TChar* center = STR16("Center");
                    for (int i = 0; center[i] && i < 127; ++i) {
                        string[i] = center[i];
                        string[i + 1] = 0;
                    }
                } else if (plainValue < 0) {
                    int percent = static_cast<int>(std::round(std::abs(plainValue) * 100.0));
                    intToString128(percent, string);
                    appendToString128(string, STR16("% L"));
                } else {
                    int percent = static_cast<int>(std::round(plainValue * 100.0));
                    intToString128(percent, string);
                    appendToString128(string, STR16("% R"));
                }
                return Steinberg::kResultTrue;
            }
        }
    }

    // Check for global parameters
    if (isGlobalParamId(id)) {
        if (id == makeGlobalParamId(GlobalParamType::kGlobalMix)) {
            auto* param = getParameterObject(id);
            if (param) {
                double plainValue = param->toPlain(valueNormalized);
                int percent = static_cast<int>(std::round(plainValue));
                intToString128(percent, string);
                appendToString128(string, STR16("%"));
                return Steinberg::kResultTrue;
            }
        }

        if (id == makeGlobalParamId(GlobalParamType::kGlobalInputGain) ||
            id == makeGlobalParamId(GlobalParamType::kGlobalOutputGain)) {
            auto* param = getParameterObject(id);
            if (param) {
                double plainValue = param->toPlain(valueNormalized);
                floatToString128(plainValue, 1, string);
                appendToString128(string, STR16(" dB"));
                return Steinberg::kResultTrue;
            }
        }
    }

    return EditControllerEx1::getParamStringByValue(id, valueNormalized, string);
}

Steinberg::tresult PLUGIN_API Controller::getParamValueByString(
    Steinberg::Vst::ParamID id,
    Steinberg::Vst::TChar* string,
    Steinberg::Vst::ParamValue& valueNormalized) {
    return EditControllerEx1::getParamValueByString(id, string, valueNormalized);
}

Steinberg::tresult PLUGIN_API Controller::setParamNormalized(
    Steinberg::Vst::ParamID tag,
    Steinberg::Vst::ParamValue value) {
    if (tag != kLatencyOutputId) {
        return EditControllerEx1::setParamNormalized(tag, value);
    }
    // The processor wrote a new reported latency (D-026): tell the host on this thread
    const bool changed = getParamNormalized(tag) != value;
    const auto result = EditControllerEx1::setParamNormalized(tag, value);
    if (changed && componentHandler) {
        componentHandler->restartComponent(Steinberg::Vst::kLatencyChanged);
    }
    return result;
}

// ==============================================================================
// VST3EditorDelegate - Custom Views, Sub-Controllers, didOpen, willClose
// ==============================================================================
// These methods remain in controller.cpp as they use many Controller members
// and are the core UI lifecycle. See the original file for full implementations.
// The createCustomView, createSubController, didOpen, willClose methods
// are preserved exactly as they were (lines 3665-4692 of original).

VSTGUI::CView* Controller::createCustomView(
    VSTGUI::UTF8StringPtr name,
    const VSTGUI::UIAttributes& attributes,
    const VSTGUI::IUIDescription* description,
    VSTGUI::VST3Editor* editor) {

    // Level meters: InputLevelMeter, OutputLevelMeter, Band1LevelMeter ... Band4LevelMeter
    {
        using Source = LevelMeterView::Source;
        static constexpr std::array<std::pair<std::string_view, Source>, 6> kMeters{{
            {"InputLevelMeter", Source::Input},
            {"OutputLevelMeter", Source::Output},
            {"Band1LevelMeter", Source::Band0},
            {"Band2LevelMeter", Source::Band1},
            {"Band3LevelMeter", Source::Band2},
            {"Band4LevelMeter", Source::Band3},
        }};
        for (const auto& [meterName, source] : kMeters) {
            if (meterName != name) continue;
            VSTGUI::CPoint origin(0, 0);
            VSTGUI::CPoint size(14, 36);
            attributes.getPointAttribute("origin", origin);
            attributes.getPointAttribute("size", size);
            const auto color = [description](const char* colorName) {
                VSTGUI::CColor c{128, 128, 128, 255};
                if (description != nullptr) description->getColor(colorName, c);
                return c;
            };
            static constexpr std::array<const char*, 4> kBandColors{"band-1", "band-2", "band-3", "band-4"};
            const auto bandIndex = static_cast<size_t>(
                source >= Source::Band0 ? static_cast<int>(source) - static_cast<int>(Source::Band0) : 0);
            const LevelMeterView::Colors colors{.track = color("slider-track"),
                                                .low = color("meter-low"),
                                                .mid = color("meter-mid"),
                                                .clip = color("meter-clip"),
                                                .band = color(kBandColors[bandIndex])};
            return new LevelMeterView(VSTGUI::CRect(origin, size), source, colors);
        }
    }

    if (std::strcmp(name, "SpectrumDisplay") == 0) {
        VSTGUI::CPoint origin;
        VSTGUI::CPoint size;
        const std::string* originStr = attributes.getAttributeValue("origin");
        const std::string* sizeStr = attributes.getAttributeValue("size");
        if (originStr) {
            double x = 0.0;
            double y = 0.0;
            if (sscanf(originStr->c_str(), "%lf, %lf", &x, &y) == 2)
                origin = VSTGUI::CPoint(x, y);
        }
        if (sizeStr) {
            double w = 980.0;
            double h = 200.0;
            if (sscanf(sizeStr->c_str(), "%lf, %lf", &w, &h) == 2)
                size = VSTGUI::CPoint(w, h);
        } else {
            size = VSTGUI::CPoint(980.0, 200.0);
        }

        VSTGUI::CRect rect(origin, size);
        auto* spectrumDisplay = new SpectrumDisplay(rect);

        auto* bandCountParam = getParameterObject(makeGlobalParamId(GlobalParamType::kGlobalBandCount));
        if (bandCountParam) {
            float normalized = static_cast<float>(bandCountParam->getNormalized());
            int bandCount = static_cast<int>(std::round(normalized * 3.0f)) + 1;
            spectrumDisplay->setNumBands(bandCount);
        }

        for (int i = 0; i < kMaxBands - 1; ++i) {
            auto* crossoverParam = getParameterObject(makeCrossoverParamId(static_cast<uint8_t>(i)));
            if (crossoverParam)
                spectrumDisplay->setCrossoverFrequency(
                    i, crossoverNormToHz(static_cast<float>(crossoverParam->getNormalized())));
        }

        spectrumDisplay_ = spectrumDisplay;
        if (spectrumDataAvailable_) {
            spectrumDisplay_->setSpectrumFIFOs(&localInputFIFO_, &localOutputFIFO_);
            if (cachedSpectrumSampleRate_ > 0.0)
                spectrumDisplay_->startAnalysis(cachedSpectrumSampleRate_);
        }

        auto* bridge = new CrossoverDragBridge(this);
        crossoverDragBridge_ = Steinberg::owned(bridge);
        spectrumDisplay->setListener(bridge);

        return spectrumDisplay;
    }

    if (std::strcmp(name, "MorphPad") == 0) {
        VSTGUI::CPoint origin;
        VSTGUI::CPoint size;
        const std::string* originStr = attributes.getAttributeValue("origin");
        const std::string* sizeStr = attributes.getAttributeValue("size");
        if (originStr) {
            double x = 0.0;
            double y = 0.0;
            if (sscanf(originStr->c_str(), "%lf, %lf", &x, &y) == 2)
                origin = VSTGUI::CPoint(x, y);
        }
        if (sizeStr) {
            double w = 250.0;
            double h = 200.0;
            if (sscanf(sizeStr->c_str(), "%lf, %lf", &w, &h) == 2)
                size = VSTGUI::CPoint(w, h);
        } else {
            size = VSTGUI::CPoint(250.0, 200.0);
        }

        int bandIndex = 0;
        const std::string* bandStr = attributes.getAttributeValue("band");
        if (bandStr) {
            bandIndex = std::stoi(*bandStr);
            bandIndex = std::clamp(bandIndex, 0, kMaxBands - 1);
        }

        Steinberg::Vst::ParamID activeNodesParamId = makeBandParamId(
            static_cast<uint8_t>(bandIndex), BandParamType::kBandActiveNodes);

        VSTGUI::CRect rect(origin, size);
        auto* morphPad = new MorphPad(rect, this, activeNodesParamId);

        Steinberg::Vst::ParamID morphXParamId = makeBandParamId(
            static_cast<uint8_t>(bandIndex), BandParamType::kBandMorphX);
        morphPad->setTag(static_cast<int32_t>(morphXParamId));
        morphPad->setListener(editor);

        Steinberg::Vst::ParamID morphYParamId = makeBandParamId(
            static_cast<uint8_t>(bandIndex), BandParamType::kBandMorphY);
        morphPad->bindMorphParams(morphXParamId, morphYParamId);
        morphPad->bindBandParams(
            makeBandParamId(static_cast<uint8_t>(bandIndex), BandParamType::kBandMorphMode),
            makeBandParamId(static_cast<uint8_t>(bandIndex), BandParamType::kBandSelectedNode));
        std::array<Steinberg::Vst::ParamID, kMaxMorphNodes> nodePosXIds{};
        std::array<Steinberg::Vst::ParamID, kMaxMorphNodes> nodePosYIds{};
        std::array<Steinberg::Vst::ParamID, kMaxMorphNodes> nodeLineIds{};
        for (int n = 0; n < kMaxMorphNodes; ++n) {
            nodePosXIds[static_cast<size_t>(n)] = makeNodeParamId(
                static_cast<uint8_t>(bandIndex), static_cast<uint8_t>(n), NodeParamType::kNodePosX);
            nodePosYIds[static_cast<size_t>(n)] = makeNodeParamId(
                static_cast<uint8_t>(bandIndex), static_cast<uint8_t>(n), NodeParamType::kNodePosY);
            nodeLineIds[static_cast<size_t>(n)] = makeNodeParamId(
                static_cast<uint8_t>(bandIndex), static_cast<uint8_t>(n), NodeParamType::kNodeLinePos);
        }
        morphPad->bindNodePositionParams(nodePosXIds, nodePosYIds, nodeLineIds);

        auto* morphXParam = getParameterObject(morphXParamId);
        auto* morphYParam = getParameterObject(makeBandParamId(
            static_cast<uint8_t>(bandIndex), BandParamType::kBandMorphY));

        if (morphXParam && morphYParam) {
            float morphX = static_cast<float>(morphXParam->getNormalized());
            float morphY = static_cast<float>(morphYParam->getNormalized());
            morphPad->setMorphPosition(morphX, morphY);
            morphPad->setValue(morphX);
        }

        for (int n = 0; n < 4; ++n) {
            auto* nodeTypeParam = getParameterObject(makeNodeParamId(
                static_cast<uint8_t>(bandIndex), static_cast<uint8_t>(n), NodeParamType::kNodeType));
            if (nodeTypeParam) {
                int typeIndex = static_cast<int>(std::round(nodeTypeParam->getNormalized() * 25.0));
                morphPad->setNodeType(n, static_cast<DistortionType>(typeIndex));
            }
        }

        morphPads_[bandIndex] = morphPad;
        return morphPad;
    }

    if (std::strcmp(name, "DynamicNodeSelector") == 0) {
        VSTGUI::CPoint origin;
        VSTGUI::CPoint size;
        const std::string* originStr = attributes.getAttributeValue("origin");
        const std::string* sizeStr = attributes.getAttributeValue("size");
        if (originStr) {
            double x = 0.0;
            double y = 0.0;
            if (sscanf(originStr->c_str(), "%lf, %lf", &x, &y) == 2)
                origin = VSTGUI::CPoint(x, y);
        }
        if (sizeStr) {
            double w = 140.0;
            double h = 22.0;
            if (sscanf(sizeStr->c_str(), "%lf, %lf", &w, &h) == 2)
                size = VSTGUI::CPoint(w, h);
        } else {
            size = VSTGUI::CPoint(140.0, 22.0);
        }

        int bandIndex = 0;
        const std::string* bandStr = attributes.getAttributeValue("band");
        if (bandStr) {
            bandIndex = std::stoi(*bandStr);
            bandIndex = std::clamp(bandIndex, 0, kMaxBands - 1);
        }

        Steinberg::Vst::ParamID activeNodesParamId = makeBandParamId(
            static_cast<uint8_t>(bandIndex), BandParamType::kBandActiveNodes);
        Steinberg::Vst::ParamID selectedNodeParamId = makeBandParamId(
            static_cast<uint8_t>(bandIndex), BandParamType::kBandSelectedNode);

        VSTGUI::CRect rect(origin, size);
        auto* nodeSelector = new DynamicNodeSelector(
            rect, this, activeNodesParamId, selectedNodeParamId);
        nodeSelector->setTag(static_cast<int32_t>(selectedNodeParamId));

        const std::string* autoHideStr = attributes.getAttributeValue("auto-hide-single");
        if (autoHideStr && *autoHideStr == "true") {
            // Lives on a Shape page that the UIViewSwitchContainer frees on every
            // switch back to Main: never cached (D-061). Its destructor deactivates it.
            nodeSelector->setAutoHideForSingleNode(true);
            if (accessibilityPrefs_.highContrastEnabled) nodeSelector->setHighContrastMode(true);
        } else {
            dynamicNodeSelectors_[bandIndex] = nodeSelector;
            nodeSelector->registerViewListener(this);  // viewWillDelete clears the slot
        }

        return nodeSelector;
    }

    if (std::strcmp(name, "NodeEditorBorder") == 0) {
        VSTGUI::CPoint origin;
        VSTGUI::CPoint size;
        const std::string* originStr = attributes.getAttributeValue("origin");
        const std::string* sizeStr = attributes.getAttributeValue("size");
        if (originStr) {
            double x = 0.0;
            double y = 0.0;
            if (sscanf(originStr->c_str(), "%lf, %lf", &x, &y) == 2)
                origin = VSTGUI::CPoint(x, y);
        }
        if (sizeStr) {
            double w = 280.0;
            double h = 230.0;
            if (sscanf(sizeStr->c_str(), "%lf, %lf", &w, &h) == 2)
                size = VSTGUI::CPoint(w, h);
        } else {
            size = VSTGUI::CPoint(280.0, 230.0);
        }

        int bandIndex = 0;
        const std::string* bandStr = attributes.getAttributeValue("band");
        if (bandStr) {
            bandIndex = std::stoi(*bandStr);
            bandIndex = std::clamp(bandIndex, 0, kMaxBands - 1);
        }

        Steinberg::Vst::ParamID selectedNodeParamId = makeBandParamId(
            static_cast<uint8_t>(bandIndex), BandParamType::kBandSelectedNode);

        VSTGUI::CRect rect(origin, size);
        return new NodeEditorBorder(rect, this, selectedNodeParamId);
    }

    if (std::strcmp(name, "SweepIndicator") == 0) {
        VSTGUI::CPoint origin;
        VSTGUI::CPoint size;
        const std::string* originStr = attributes.getAttributeValue("origin");
        const std::string* sizeStr = attributes.getAttributeValue("size");
        if (originStr) {
            double x = 0.0;
            double y = 0.0;
            if (sscanf(originStr->c_str(), "%lf, %lf", &x, &y) == 2)
                origin = VSTGUI::CPoint(x, y);
        }
        if (sizeStr) {
            double w = 980.0;
            double h = 200.0;
            if (sscanf(sizeStr->c_str(), "%lf, %lf", &w, &h) == 2)
                size = VSTGUI::CPoint(w, h);
        } else {
            size = VSTGUI::CPoint(980.0, 200.0);
        }

        VSTGUI::CRect rect(origin, size);
        auto* sweepIndicator = new SweepIndicator(rect);

        auto* sweepEnableParam = getParameterObject(makeSweepParamId(SweepParamType::kSweepEnable));
        if (sweepEnableParam)
            sweepIndicator->setEnabled(sweepEnableParam->getNormalized() >= 0.5);

        auto* sweepFreqParam = getParameterObject(makeSweepParamId(SweepParamType::kSweepFrequency));
        auto* sweepWidthParam = getParameterObject(makeSweepParamId(SweepParamType::kSweepWidth));
        auto* sweepIntensityParam = getParameterObject(makeSweepParamId(SweepParamType::kSweepIntensity));
        auto* sweepFalloffParam = getParameterObject(makeSweepParamId(SweepParamType::kSweepFalloff));

        if (sweepFreqParam && sweepWidthParam && sweepIntensityParam) {
            const float freqHz = sweepFreqNormToHz(static_cast<float>(sweepFreqParam->getNormalized()));
            const float widthOct = kSweepWidthOctRange.toPlain(static_cast<float>(sweepWidthParam->getNormalized()));
            const float intensity =
                kSweepIntensityRange.toPlain(static_cast<float>(sweepIntensityParam->getNormalized()));
            sweepIndicator->setPosition(freqHz, widthOct, intensity);
        }

        if (sweepFalloffParam) {
            sweepIndicator->setFalloffMode(
                sweepFalloffParam->getNormalized() >= 0.5
                    ? SweepFalloff::Smooth : SweepFalloff::Sharp);
        }

        sweepIndicator_ = sweepIndicator;
        return sweepIndicator;
    }

    if (std::strcmp(name, "PresetBrowserButton") == 0) {
        VSTGUI::CPoint origin(0, 0);
        VSTGUI::CPoint size(80, 25);
        attributes.getPointAttribute("origin", origin);
        attributes.getPointAttribute("size", size);
        VSTGUI::CRect rect(origin.x, origin.y, origin.x + size.x, origin.y + size.y);
        return new PresetBrowserButton(rect, this);
    }

    if (std::strcmp(name, "SavePresetButton") == 0) {
        VSTGUI::CPoint origin(0, 0);
        VSTGUI::CPoint size(60, 25);
        attributes.getPointAttribute("origin", origin);
        attributes.getPointAttribute("size", size);
        VSTGUI::CRect rect(origin.x, origin.y, origin.x + size.x, origin.y + size.y);
        return new SavePresetButton(rect, this);
    }

    // The update banner, the manual check button and the version label: the shared
    // views every Krate editor carries.
    if (auto* shared = Krate::Plugins::createSharedEditorView(
            name, attributes, updateChecker_.get(), VERSION_STR, updateBannerView_)) {
        return shared;
    }

    // The editor zoom dropdown (specs/ui-zoom), in the header after the title.
    if (auto* zoom = Krate::Plugins::createZoomControlView(name, attributes, editor)) {
        return zoom;
    }

    return nullptr;
}

VSTGUI::IController* Controller::createSubController(
    VSTGUI::UTF8StringPtr name,
    const VSTGUI::IUIDescription* /*description*/,
    VSTGUI::VST3Editor* editor) {

    std::string_view sv(name);
    if (sv.size() > 1) {
        char lastChar = sv.back();
        if (lastChar >= '0' && lastChar <= '3') {
            int bandIndex = lastChar - '0';
            auto prefix = sv.substr(0, sv.size() - 1);
            if (prefix == "BandShapeTab" || prefix == "BandMainTab")
                return new BandSubController(bandIndex, editor);
            if (prefix == "BandExpandedStrip")
                return new BandExpandedStripController(bandIndex, editor);
        }
    }
    return nullptr;
}

void Controller::didOpen(VSTGUI::VST3Editor* editor) {
    editorClosing_.store(false, std::memory_order_release);
    spectrumDataAvailable_ = false;
    activeEditor_ = editor;
    // Level meters start from this session's audio
    pendingMeters_ = MeterWindow{};
    lastMeterTick_ = {};
    // Tier 3: look the processor's display up again in every editor session; the
    // processor may have been replaced or re-registered since the last one (D-057/D-070)
    if (instanceId_ != 0)
        sharedDisplay_ = static_cast<SharedDisplay*>(
            Krate::Plugins::SharedDisplayBridge::instance().lookupInstance(instanceId_));

    auto* bandCountParam = getParameterObject(makeGlobalParamId(GlobalParamType::kGlobalBandCount));
    if (bandCountParam) {
        for (int b = 0; b < kMaxBands; ++b) {
            float threshold = (static_cast<float>(b) - 0.5f) / 3.0f;
            Steinberg::int32 containerTag = 9000 + b;
            bandVisibilityControllers_[b] = new ContainerVisibilityController(
                &activeEditor_, bandCountParam, containerTag, threshold, false);
        }
        bandCountDisplayController_ = new BandCountDisplayController(
            &spectrumDisplay_, bandCountParam, &keyboardHandler_);
    }

    {
        std::array<Steinberg::Vst::Parameter*, CrossoverParamObserver::kNumCrossovers> crossoverParams{};
        for (int i = 0; i < CrossoverParamObserver::kNumCrossovers; ++i)
            crossoverParams[static_cast<size_t>(i)] =
                getParameterObject(makeCrossoverParamId(static_cast<uint8_t>(i)));
        crossoverParamObserver_ = Steinberg::owned(new CrossoverParamObserver(&spectrumDisplay_, crossoverParams));
    }

    if (auto* spectrumModeParam = getParameterObject(makeGlobalParamId(GlobalParamType::kGlobalSpectrumMode)))
        spectrumModeController_ = new SpectrumModeController(&spectrumDisplay_, spectrumModeParam);

    for (int b = 0; b < kMaxBands; ++b) {
        auto* expandedParam = getParameterObject(
            makeBandParamId(static_cast<uint8_t>(b), BandParamType::kBandExpanded));
        if (expandedParam) {
            Steinberg::int32 expandedContainerTag = 9100 + b;
            Steinberg::int32 parentBandTag = 9000 + b;
            expandedVisibilityControllers_[b] = new AnimatedExpandController(
                &activeEditor_, expandedParam, expandedContainerTag,
                290.0f, 250, parentBandTag, b, 690.0f, bandCountParam);
        }
    }

    auto* modPanelParam = getParameterObject(makeGlobalParamId(GlobalParamType::kGlobalModPanelVisible));
    if (modPanelParam)
        modPanelVisController_ = new ModPanelToggleController(&activeEditor_, modPanelParam, 9300);

    {
        double initWidth = 1000.0;
        double initHeight = 600.0;
        auto* mpParam = getParameterObject(makeGlobalParamId(GlobalParamType::kGlobalModPanelVisible));
        if (mpParam && mpParam->getNormalized() >= 0.5)
            initHeight += ModPanelToggleController::kModPanelHeight;
        // requestResize takes window pixels: the design size times the zoom the editor opened at.
        if (auto* frame = editor->getFrame())
            editor->requestResize(Krate::Plugins::frameWindowSize(*frame, VSTGUI::CPoint(initWidth, initHeight)));
    }

    {
        auto* frame = editor->getFrame();
        if (frame) {
            int bandCount = 4;
            auto* bcParam = getParameterObject(makeGlobalParamId(GlobalParamType::kGlobalBandCount));
            if (bcParam)
                bandCount = static_cast<int>(std::round(bcParam->getNormalized() * 3.0)) + 1;

            keyboardHandler_ = std::make_unique<KeyboardShortcutHandler>(this, frame, bandCount);

            if (midiCCManager_) {
                keyboardHandler_->setEscapeCallback([this]() {
                    if (midiCCManager_ && midiCCManager_->isLearning()) {
                        midiCCManager_->cancelLearn();
                        setParamNormalized(makeGlobalParamId(GlobalParamType::kGlobalMidiLearnActive), 0.0);
                    }
                });
            }

            // The preset overlays own the keyboard while open (D-068)
            keyboardHandler_->setOverlayOpenQuery([this]() {
                return (presetBrowserView_ && presetBrowserView_->isOpen())
                    || (savePresetDialogView_ && savePresetDialogView_->isOpen());
            });

            frame->registerKeyboardHook(keyboardHandler_.get());
            frame->setFocusDrawingEnabled(true);
            frame->setFocusColor(VSTGUI::CColor(0x3A, 0x96, 0xDD));
            frame->setFocusWidth(2.0);
        }
    }

    accessibilityPrefs_ = Krate::Plugins::queryAccessibilityPreferences();
    if (accessibilityPrefs_.reducedMotionPreferred) {
        for (auto& vc : expandedVisibilityControllers_) {
            if (auto* aec = dynamic_cast<AnimatedExpandController*>(vc.get()))
                aec->setAnimationsEnabled(false);
        }
    }

    if (accessibilityPrefs_.highContrastEnabled) {
        auto& colors = accessibilityPrefs_.colors;
        auto toCColor = [](uint32_t argb) {
            return VSTGUI::CColor(
                static_cast<uint8_t>((argb >> 16) & 0xFF),
                static_cast<uint8_t>((argb >> 8) & 0xFF),
                static_cast<uint8_t>(argb & 0xFF),
                static_cast<uint8_t>((argb >> 24) & 0xFF));
        };
        auto borderColor = toCColor(colors.border);
        auto bgColor = toCColor(colors.background);
        auto accentColor = toCColor(colors.accent);

        auto* frame = editor->getFrame();
        if (frame) frame->setBackgroundColor(bgColor);
        if (spectrumDisplay_) spectrumDisplay_->setHighContrastMode(true, borderColor, bgColor, accentColor);
        for (auto* mp : morphPads_) { if (mp) mp->setHighContrastMode(true, borderColor, accentColor); }
        if (sweepIndicator_) sweepIndicator_->setHighContrastMode(true, accentColor);
        for (auto* dns : dynamicNodeSelectors_) { if (dns) dns->setHighContrastMode(true); }
    }

    for (int b = 0; b < kMaxBands; ++b) {
        nodeSelectionControllers_[b] = new NodeSelectionController(
            this, static_cast<uint8_t>(b), &shapeShadowStorage_[b]);
    }

    // The header Bias knob and its label (one group, holding the Bias proxy) show only while the
    // selected node's type has its own Bias slot: the other types do not use bias (user ruling
    // 2026-11-10). The displayed type follows the selected node and its type changes.
    for (int b = 0; b < kMaxBands; ++b) {
        const auto band = static_cast<uint8_t>(b);
        if (auto* typeParam = getParameterObject(makeBandParamId(band, BandParamType::kBandDisplayedType))) {
            biasKnobVisibilityControllers_[b] = new ContainerVisibilityController(
                &activeEditor_, typeParam,
                static_cast<Steinberg::int32>(makeBandParamId(band, BandParamType::kBandDisplayedBias)),
                [](double norm) {
                    return biasShapeSlot(static_cast<DistortionType>(normToListIndex(norm, kDistortionTypeCount))) >= 0;
                });
        }
    }

    sweepVisualizationController_ = new SweepVisualizationController(
        this, &sweepIndicator_, &spectrumDisplay_);

    sweepVisualizationTimer_ = VSTGUI::makeOwned<VSTGUI::CVSTGUITimer>(
        [this](VSTGUI::CVSTGUITimer* /*timer*/) { onEditorTimer(); }, 33);

    if (presetManager_) {
        auto* frame = editor->getFrame();
        if (frame) {
            const auto frameSize = Krate::Plugins::frameDesignRect(*frame);
            presetBrowserView_ = new Krate::Plugins::PresetBrowserView(
                frameSize, presetManager_.get(), getDisrumpoTabLabels());
            frame->addView(presetBrowserView_);
            savePresetDialogView_ = new Krate::Plugins::SavePresetDialogView(
                frameSize, presetManager_.get());
            frame->addView(savePresetDialogView_);
        }
    }

    if (updateChecker_) updateChecker_->checkForUpdate(false);
    if (updateBannerView_) updateBannerView_->startPolling();
}

void Controller::onEditorTimer() {
    if (sweepIndicator_ && sweepIndicator_->isEnabled())
        sweepIndicator_->setDirty();
    // Tier 3 fallback: no DataExchange block for ~330 ms (no queue, or one the host
    // stopped draining, e.g. reopened on a thread without a message loop): the
    // displays read the processor's SharedDisplay until DataExchange blocks return.
    // The processor may have terminated since the last tick, so it is looked up again.
    if (fallbackTickCounter_ < kDataExchangeStallTicks)
        ++fallbackTickCounter_;
    sharedDisplay_ = instanceId_ != 0
        ? static_cast<SharedDisplay*>(Krate::Plugins::SharedDisplayBridge::instance().lookupInstance(instanceId_))
        : nullptr;
    if (fallbackTickCounter_ < kDataExchangeStallTicks || sharedDisplay_ == nullptr) {
        tier3Active_ = false;
    } else {
        if (!tier3Active_) {
            if (dataExchangeActive_)
                KRATE_BRIDGE_LOG("Disrumpo::Controller — DataExchange stalled, Tier 3 fallback ACTIVATED");
            else
                KRATE_BRIDGE_LOG("Disrumpo::Controller — Tier 3 fallback ACTIVATED (no DataExchange after ~330ms)");
            if (dataExchangeActive_ && sharedDisplay_->meters) {
                // The windows SharedMeters holds unread were shown through DataExchange
                MeterWindow shown;
                (void)sharedDisplay_->meters->consume(shown);
            }
            tier3Active_ = true;
            dataExchangeActive_ = false;
            spectrumDataAvailable_ = true;
            if (spectrumDisplay_) {
                spectrumDisplay_->setSpectrumFIFOs(&localInputFIFO_, &localOutputFIFO_);
                const float sr = sharedDisplay_->sampleRate->load(std::memory_order_acquire);
                if (sr > 0.0f)
                    spectrumDisplay_->startAnalysis(sr);
            }
        }
        if (tier3Source_ != sharedDisplay_) {
            // A new source: start from its latest FIFO-full
            tier3Source_ = sharedDisplay_;
            const auto start = [](size_t total) { return total > kTier3CopyMax ? total - kTier3CopyMax : 0; };
            tier3InputRead_ = start(sharedDisplay_->inputFIFO->totalWritten());
            tier3OutputRead_ = start(sharedDisplay_->outputFIFO->totalWritten());
        }
        copyTier3Samples(*sharedDisplay_->inputFIFO, localInputFIFO_, tier3InputRead_);
        copyTier3Samples(*sharedDisplay_->outputFIFO, localOutputFIFO_, tier3OutputRead_);

        // Level meters: the processor's SharedMeters
        MeterWindow window;
        if (sharedDisplay_->meters && sharedDisplay_->meters->consume(window)) {
            mergeMeterWindow(pendingMeters_, window);
            pendingMeterSampleRate_ = sharedDisplay_->sampleRate->load(std::memory_order_acquire);
        }

        // Mod rings: the processor's latest offsets (user ruling: mod rings in fallback)
        if (sharedDisplay_->modOffsets) {
            for (size_t d = 0; d < cachedModOffsets_.size(); ++d)
                cachedModOffsets_[d] = (*sharedDisplay_->modOffsets)[d].load(std::memory_order_relaxed);
        }
    }
    if (activeEditor_) {
        if (auto* frame = activeEditor_->getFrame())
            updateModSliders(frame);
    }
    const auto now = std::chrono::steady_clock::now();
    const double dt = lastMeterTick_ == std::chrono::steady_clock::time_point{}
        ? 0.0
        : std::clamp(std::chrono::duration<double>(now - lastMeterTick_).count(), 0.0, 0.25);
    lastMeterTick_ = now;
    if (activeEditor_) {
        if (auto* frame = activeEditor_->getFrame())
            updateLevelMeters(frame, dt);
    }
    pendingMeters_ = MeterWindow{};
}

void Controller::copyTier3Samples(Krate::DSP::SpectrumFIFO<8192>& from, Krate::DSP::SpectrumFIFO<8192>& to,
                                  size_t& readPos) {
    const size_t total = from.totalWritten();
    readPos = std::min(readPos, total);  // another processor's FIFO behind the same address
    const size_t count = std::min(total - readPos, tier3Scratch_.size());
    if (count > 0 && from.readLatest(tier3Scratch_.data(), count) == count)
        to.push(tier3Scratch_.data(), count);
    readPos = total;
}

void Controller::updateLevelMeters(VSTGUI::CViewContainer* container, double dtSeconds) {
    if (!container) return;
    container->forEachChild([this, dtSeconds](VSTGUI::CView* child) {
        if (auto* meter = dynamic_cast<LevelMeterView*>(child)) {
            if (pendingMeters_.numSamples > 0)
                meter->pushWindow(pendingMeters_, pendingMeterSampleRate_);
            meter->advance(dtSeconds);
        }
        if (auto* vc = dynamic_cast<VSTGUI::CViewContainer*>(child))
            updateLevelMeters(vc, dtSeconds);
    });
}

void Controller::willClose(VSTGUI::VST3Editor* editor) {
    // FIRST: set guard flag and kill all timers/async callbacks to prevent
    // races with DataExchange or timer callbacks during teardown
    editorClosing_.store(true, std::memory_order_release);
    if (sweepVisualizationTimer_) { sweepVisualizationTimer_->stop(); sweepVisualizationTimer_ = nullptr; }
    if (spectrumDisplay_) spectrumDisplay_->stopAnalysis();

    // Now safe to tear down visibility controllers and views
    for (auto& vc : bandVisibilityControllers_) {
        if (vc) {
            if (auto* cvc = dynamic_cast<ContainerVisibilityController*>(vc.get())) cvc->deactivate();
            vc = nullptr;
        }
    }
    for (auto& vc : expandedVisibilityControllers_) {
        if (vc) {
            if (auto* aec = dynamic_cast<AnimatedExpandController*>(vc.get())) aec->deactivate();
            vc = nullptr;
        }
    }
    for (auto& nsc : nodeSelectionControllers_) {
        if (nsc) {
            if (auto* c = dynamic_cast<NodeSelectionController*>(nsc.get())) c->deactivate();
            nsc = nullptr;
        }
    }
    for (auto& vc : biasKnobVisibilityControllers_) {
        if (vc) {
            if (auto* cvc = dynamic_cast<ContainerVisibilityController*>(vc.get())) cvc->deactivate();
            vc = nullptr;
        }
    }
    for (auto& dns : dynamicNodeSelectors_) {
        if (dns) {
            dns->unregisterViewListener(this);
            dns->deactivate();
            dns = nullptr;
        }
    }
    for (auto& mp : morphPads_) { if (mp) { mp->deactivate(); mp = nullptr; } }
    if (sweepVisualizationController_) {
        if (auto* svc = dynamic_cast<SweepVisualizationController*>(sweepVisualizationController_.get())) svc->deactivate();
        sweepVisualizationController_ = nullptr;
    }
    if (bandCountDisplayController_) {
        if (auto* bcdc = dynamic_cast<BandCountDisplayController*>(bandCountDisplayController_.get())) bcdc->deactivate();
        bandCountDisplayController_ = nullptr;
    }
    if (crossoverParamObserver_) {
        if (auto* cpo = dynamic_cast<CrossoverParamObserver*>(crossoverParamObserver_.get())) cpo->deactivate();
        crossoverParamObserver_ = nullptr;
    }
    if (spectrumModeController_) {
        if (auto* smc = dynamic_cast<SpectrumModeController*>(spectrumModeController_.get())) smc->deactivate();
        spectrumModeController_ = nullptr;
    }
    if (keyboardHandler_) {
        auto* frame = editor->getFrame();
        if (frame) frame->unregisterKeyboardHook(keyboardHandler_.get());
        keyboardHandler_.reset();
    }
    if (modPanelVisController_) {
        if (auto* mtc = dynamic_cast<ModPanelToggleController*>(modPanelVisController_.get())) mtc->deactivate();
        modPanelVisController_ = nullptr;
    }
    presetBrowserView_ = nullptr;
    savePresetDialogView_ = nullptr;
    if (crossoverDragBridge_) {
        if (auto* bridge = dynamic_cast<CrossoverDragBridge*>(crossoverDragBridge_.get())) bridge->deactivate();
        crossoverDragBridge_ = nullptr;
    }
    sweepIndicator_ = nullptr;
    spectrumDisplay_ = nullptr;
    dataExchangeActive_ = false;
    fallbackTickCounter_ = 0;
    tier3Active_ = false;
    tier3Source_ = nullptr;
    activeEditor_ = nullptr;
    if (updateBannerView_) { updateBannerView_->stopPolling(); updateBannerView_ = nullptr; }
    (void)editor;
}

// ==============================================================================
// MIDI Learn Context Menu (Spec 012 FR-031)
// ==============================================================================

bool Controller::findParameter(
    const VSTGUI::CPoint& pos,
    Steinberg::Vst::ParamID& paramID,
    VSTGUI::VST3Editor* editor) {
    if (!editor) return false;
    auto* frame = editor->getFrame();
    if (!frame) return false;
    VSTGUI::CPoint localPos(pos);
    auto* hitView = frame->getViewAt(localPos, VSTGUI::GetViewOptions().deep());
    if (!hitView) return false;
    auto* control = dynamic_cast<VSTGUI::CControl*>(hitView);
    if (!control) return false;
    auto tag = control->getTag();
    if (tag < 0) return false;
    paramID = static_cast<Steinberg::Vst::ParamID>(tag);
    return true;
}

VSTGUI::COptionMenu* Controller::createContextMenu(
    const VSTGUI::CPoint& pos,
    VSTGUI::VST3Editor* editor) {

    Steinberg::Vst::ParamID paramId = 0;
    if (!findParameter(pos, paramId, editor)) return nullptr;
    if (!midiCCManager_) return nullptr;

    auto* menu = new VSTGUI::COptionMenu();
    {
        VSTGUI::CCommandMenuItem::Desc desc("MIDI Learn");
        auto* learnItem = new VSTGUI::CCommandMenuItem(std::move(desc));
        learnItem->setActions([this, paramId](VSTGUI::CCommandMenuItem*) { startMidiLearn(paramId); });
        menu->addEntry(learnItem);
    }

    uint8_t existingCC = 0;
    if (midiCCManager_->getCCForParam(paramId, existingCC)) {
        {
            VSTGUI::CCommandMenuItem::Desc clearDesc("Clear MIDI Learn");
            auto* clearItem = new VSTGUI::CCommandMenuItem(std::move(clearDesc));
            clearItem->setActions([this, paramId](VSTGUI::CCommandMenuItem*) { clearMidiLearn(paramId); });
            menu->addEntry(clearItem);
        }
        Krate::Plugins::MidiCCMapping mapping;
        if (midiCCManager_->getMapping(existingCC, mapping)) {
            VSTGUI::CCommandMenuItem::Desc presetDesc("Save Mapping with Preset");
            auto* presetItem = new VSTGUI::CCommandMenuItem(std::move(presetDesc));
            presetItem->setActions([this, paramId](VSTGUI::CCommandMenuItem*) { toggleMidiMappingScope(paramId); });
            menu->addEntry(presetItem);
        }
    }

    return menu;
}

void Controller::startMidiLearn(Steinberg::Vst::ParamID paramId) {
    if (!midiCCManager_) return;
    midiCCManager_->startLearn(paramId);
    setParamNormalized(makeGlobalParamId(GlobalParamType::kGlobalMidiLearnActive), 1.0);
}

void Controller::clearMidiLearn(Steinberg::Vst::ParamID paramId) {
    if (!midiCCManager_) return;
    midiCCManager_->removeMappingsForParam(paramId);
    notifyMidiMappingChanged();
}

void Controller::toggleMidiMappingScope(Steinberg::Vst::ParamID paramId) {
    if (!midiCCManager_) return;
    uint8_t cc = 0;
    Krate::Plugins::MidiCCMapping mapping;
    if (!midiCCManager_->getCCForParam(paramId, cc) || !midiCCManager_->getMapping(cc, mapping)) return;
    if (!mapping.isPerPreset) {
        midiCCManager_->removeGlobalMapping(cc);
        midiCCManager_->addPresetMapping(cc, paramId, mapping.is14Bit);
    } else {
        midiCCManager_->removePresetMapping(cc);
        midiCCManager_->addGlobalMapping(cc, paramId, mapping.is14Bit);
    }
    notifyMidiMappingChanged();
}

// ==============================================================================
// Preset Browser (Spec 010)
// ==============================================================================

void Controller::openPresetBrowser() {
    if (presetBrowserView_ && !presetBrowserView_->isOpen()) presetBrowserView_->open();
}

void Controller::openSavePresetDialog() {
    if (savePresetDialogView_ && !savePresetDialogView_->isOpen()) savePresetDialogView_->open("");
}

void Controller::closePresetBrowser() {
    if (presetBrowserView_ && presetBrowserView_->isOpen()) presetBrowserView_->close();
}

std::vector<const VSTGUI::CView*> Controller::cachedNodeSelectorsForTest() const {
    std::vector<const VSTGUI::CView*> views;
    for (const auto* dns : dynamicNodeSelectors_) { if (dns) views.push_back(dns); }
    return views;
}

void Controller::viewWillDelete(VSTGUI::CView* view) {
    for (auto& dns : dynamicNodeSelectors_) {
        if (dns == view) dns = nullptr;
    }
    view->unregisterViewListener(this);
}

// ==============================================================================
// Bulk Parameter Load - Batch View Sync
// ==============================================================================

void Controller::syncAllViews() {
    // Custom views are driven by FIFOs/timers/IDependent, not per-param pushes.
    // The FrameInvalidationGuard's full-frame repaint handles VSTGUI controls.
}

// ==============================================================================
// IDataExchangeReceiver implementation (Spectrum Analyzer)
// ==============================================================================

void PLUGIN_API Controller::queueOpened(
    Steinberg::Vst::DataExchangeUserContextID /*userContextID*/,
    Steinberg::uint32 /*blockSize*/,
    Steinberg::TBool& dispatchOnBackgroundThread)
{
    dispatchOnBackgroundThread = static_cast<Steinberg::TBool>(false);
}

void PLUGIN_API Controller::queueClosed(
    Steinberg::Vst::DataExchangeUserContextID /*userContextID*/)
{
}

void PLUGIN_API Controller::onDataExchangeBlocksReceived(
    Steinberg::Vst::DataExchangeUserContextID /*userContextID*/,
    Steinberg::uint32 numBlocks,
    Steinberg::Vst::DataExchangeBlock* blocks,
    Steinberg::TBool /*onBackgroundThread*/)
{
    if (editorClosing_.load(std::memory_order_acquire))
        return;

    for (Steinberg::uint32 i = 0; i < numBlocks; ++i) {
        if (blocks[i].data && blocks[i].size >= sizeof(SpectrumBlock)) {
            const auto* specBlock = static_cast<const SpectrumBlock*>(blocks[i].data);
            if (specBlock->numSamples > 0 && specBlock->numSamples <= kSpectrumBlockMaxSamples) {
                localInputFIFO_.push(specBlock->inputSamples, specBlock->numSamples);
                localOutputFIFO_.push(specBlock->outputSamples, specBlock->numSamples);
                cachedSpectrumSampleRate_ = specBlock->sampleRate;
                std::copy_n(specBlock->modOffsets, kSpectrumBlockModOffsets, cachedModOffsets_.begin());
                mergeMeterWindow(pendingMeters_, specBlock->meters);
                pendingMeterSampleRate_ = specBlock->sampleRate;
                if (!dataExchangeActive_)
                    KRATE_BRIDGE_LOG("Disrumpo::Controller — DataExchange data received (Tier 1/2 active)");
                dataExchangeActive_ = true;
                fallbackTickCounter_ = 0;
                if (!spectrumDataAvailable_) {
                    spectrumDataAvailable_ = true;
                    if (spectrumDisplay_) {
                        spectrumDisplay_->setSpectrumFIFOs(&localInputFIFO_, &localOutputFIFO_);
                        spectrumDisplay_->startAnalysis(cachedSpectrumSampleRate_);
                    }
                }
            }
        }
    }
}

// ==============================================================================
// IMessage Handling
// ==============================================================================

Steinberg::tresult PLUGIN_API Controller::notify(Steinberg::Vst::IMessage* message) {
    if (!message) return Steinberg::kInvalidArgument;
    if (presetManager_ && Krate::Plugins::forwardStateBytes(message, *presetManager_)) return Steinberg::kResultOk;
    if (editorClosing_.load(std::memory_order_acquire))
        return Steinberg::Vst::EditControllerEx1::notify(message);
    if (dataExchangeReceiver_.onMessage(message)) return Steinberg::kResultOk;

    return Steinberg::Vst::EditControllerEx1::notify(message);
}

void Controller::updateModSliders(VSTGUI::CViewContainer* container) {
    if (!container) return;
    container->forEachChild([this](VSTGUI::CView* child) {
        if (auto* ms = dynamic_cast<ModSlider*>(child)) {
            if (ms->getModDestId() < cachedModOffsets_.size())
                ms->setModulationOffset(cachedModOffsets_[ms->getModDestId()]);
        }
        if (auto* vc = dynamic_cast<VSTGUI::CViewContainer*>(child))
            updateModSliders(vc);
    });
}

} // namespace Disrumpo
