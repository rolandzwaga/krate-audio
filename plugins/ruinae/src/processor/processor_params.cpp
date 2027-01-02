// ==============================================================================
// Processor Parameter Handling (processParameterChanges, applyParamsToEngine)
// ==============================================================================

#include "processor.h"
#include "plugin_ids.h"

#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/core/note_value.h>
#include <krate/dsp/effects/reverb.h>
#include <krate/dsp/processors/trance_gate.h>
#include "ruinae_types.h"
#include <krate/dsp/systems/oscillator_types.h>
#include <krate/dsp/systems/voice_mod_types.h>
#include <krate/dsp/primitives/lfo.h>
#include <krate/dsp/primitives/svf.h>
#include <krate/dsp/processors/mono_handler.h>
#include <krate/dsp/systems/poly_synth_engine.h>
#include <krate/dsp/core/modulation_types.h>

#include "parameters/component_state.h"
#include "parameters/dropdown_mappings.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace Ruinae {

namespace {

// ==============================================================================
// applyParamsToEngine helpers
// ==============================================================================

/// Forward one oscillator's type-specific parameters to the engine.
///
/// The values are read out in the positional order of kParamIdToOscParam and
/// forwarded through it, so this order is load-bearing -- it is what maps each
/// slot to its OscParam. Integer atomics are widened to float; the engine's
/// adapter narrows them back.
template <typename Pack, typename SetParam>
void applyOscTypeParams(const Pack& p, SetParam setParam) {
    const float values[] = {
        static_cast<float>(p.waveform.load(std::memory_order_relaxed)),          // 0: Waveform
        p.pulseWidth.load(std::memory_order_relaxed),                            // 1: PulseWidth
        p.phaseMod.load(std::memory_order_relaxed),                              // 2: PhaseModulation
        p.freqMod.load(std::memory_order_relaxed),                               // 3: FrequencyModulation
        static_cast<float>(p.pdWaveform.load(std::memory_order_relaxed)),        // 4: PDWaveform
        p.pdDistortion.load(std::memory_order_relaxed),                          // 5: PDDistortion
        p.syncRatio.load(std::memory_order_relaxed),                             // 6: SyncSlaveRatio
        static_cast<float>(p.syncWaveform.load(std::memory_order_relaxed)),      // 7: SyncSlaveWaveform
        static_cast<float>(p.syncMode.load(std::memory_order_relaxed)),          // 8: SyncMode
        p.syncAmount.load(std::memory_order_relaxed),                            // 9: SyncAmount
        p.syncPulseWidth.load(std::memory_order_relaxed),                        // 10: SyncSlavePulseWidth
        static_cast<float>(p.additivePartials.load(std::memory_order_relaxed)),  // 11: AdditiveNumPartials
        p.additiveTilt.load(std::memory_order_relaxed),                          // 12: AdditiveSpectralTilt
        p.additiveInharm.load(std::memory_order_relaxed),                        // 13: AdditiveInharmonicity
        static_cast<float>(p.chaosAttractor.load(std::memory_order_relaxed)),    // 14: ChaosAttractor
        p.chaosAmount.load(std::memory_order_relaxed),                           // 15: ChaosAmount
        p.chaosCoupling.load(std::memory_order_relaxed),                         // 16: ChaosCoupling
        static_cast<float>(p.chaosOutput.load(std::memory_order_relaxed)),       // 17: ChaosOutput
        p.particleScatter.load(std::memory_order_relaxed),                       // 18: ParticleScatter
        p.particleDensity.load(std::memory_order_relaxed),                       // 19: ParticleDensity
        p.particleLifetime.load(std::memory_order_relaxed),                      // 20: ParticleLifetime
        static_cast<float>(p.particleSpawnMode.load(std::memory_order_relaxed)), // 21: ParticleSpawnMode
        static_cast<float>(p.particleEnvType.load(std::memory_order_relaxed)),   // 22: ParticleEnvType
        p.particleDrift.load(std::memory_order_relaxed),                         // 23: ParticleDrift
        static_cast<float>(p.formantVowel.load(std::memory_order_relaxed)),      // 24: FormantVowel
        p.formantMorph.load(std::memory_order_relaxed),                          // 25: FormantMorph
        p.spectralPitch.load(std::memory_order_relaxed),                         // 26: SpectralPitchShift
        p.spectralTilt.load(std::memory_order_relaxed),                          // 27: SpectralTilt
        p.spectralFormant.load(std::memory_order_relaxed),                       // 28: SpectralFormantShift
        static_cast<float>(p.noiseColor.load(std::memory_order_relaxed)),        // 29: NoiseColor
    };
    static_assert(sizeof(values) / sizeof(values[0]) == kOscTypeSpecificParamCount,
                  "oscillator value list must stay in step with kParamIdToOscParam");

    for (size_t i = 0; i < kOscTypeSpecificParamCount; ++i) {
        setParam(kParamIdToOscParam[i], values[i]);
    }
}

} // namespace

// ==============================================================================
// Envelope forwarding
// ==============================================================================
// The amp, filter and mod envelopes were three near-identical 25-line blocks
// that differed only in which setAmp*/setFilter*/setMod* family they called. The
// setter names are formed by token pasting, which a function template cannot do
// -- passing ten callables instead would either need std::function (which may
// allocate, and this runs on the audio thread) or a ten-parameter template.
// #undef'd immediately after the three uses below. It expands to a braced block
// rather than the usual do-while wrapper, so the uses carry no trailing
// semicolon; every use here is a standalone statement, and do-while draws a
// clang-tidy warning for no benefit at this call depth.
#define RUINAE_APPLY_ENVELOPE(pack, Prefix)                                          \
    {                                                                                \
        const auto ld = [](const auto& a) { return a.load(std::memory_order_relaxed); }; \
        engine_.set##Prefix##Attack(ld((pack).attackMs));                            \
        engine_.set##Prefix##Decay(ld((pack).decayMs));                              \
        engine_.set##Prefix##Sustain(ld((pack).sustain));                            \
        engine_.set##Prefix##Release(ld((pack).releaseMs));                          \
        /* Bezier control points take precedence over the scalar curve amounts, */   \
        /* so exactly one of the two families is pushed down per envelope.      */   \
        if (ld((pack).bezierEnabled) >= 0.5f) {                                      \
            engine_.set##Prefix##AttackBezierCurve(                                  \
                ld((pack).bezierAttackCp1X), ld((pack).bezierAttackCp1Y),            \
                ld((pack).bezierAttackCp2X), ld((pack).bezierAttackCp2Y));           \
            engine_.set##Prefix##DecayBezierCurve(                                   \
                ld((pack).bezierDecayCp1X), ld((pack).bezierDecayCp1Y),              \
                ld((pack).bezierDecayCp2X), ld((pack).bezierDecayCp2Y));             \
            engine_.set##Prefix##ReleaseBezierCurve(                                 \
                ld((pack).bezierReleaseCp1X), ld((pack).bezierReleaseCp1Y),          \
                ld((pack).bezierReleaseCp2X), ld((pack).bezierReleaseCp2Y));         \
        } else {                                                                     \
            engine_.set##Prefix##AttackCurve(ld((pack).attackCurve));                \
            engine_.set##Prefix##DecayCurve(ld((pack).decayCurve));                  \
            engine_.set##Prefix##ReleaseCurve(ld((pack).releaseCurve));              \
        }                                                                            \
    }

// ==============================================================================
// Parameter Handling
// ==============================================================================

// Outside process() only (tests, fixture generators): process() hands the
// queues to the shared slicer (block_slicer.h), which delivers them to onParam.
// Here the last point of each queue goes through the shared reader.
void Processor::processParameterChanges(Steinberg::Vst::IParameterChanges* changes) {
    if (!changes) {
        return;
    }

    const Steinberg::int32 numParamsChanged = changes->getParameterCount();

    for (Steinberg::int32 i = 0; i < numParamsChanged; ++i) {
        Steinberg::Vst::IParamValueQueue* paramQueue = changes->getParameterData(i);
        Steinberg::Vst::ParamValue value = 0.0;
        if (!paramQueue || !Krate::Plugins::lastPointOf(paramQueue, value)) {
            continue;
        }
        const Steinberg::Vst::ParamID paramId = paramQueue->getParameterId();
        onParam(paramId, value, policyOf(paramId));
    }
    // No host point carries these values into process(): the next call pushes them (T3.19).
    slicer_->requestParamPush();
}

namespace {

/// The IDs whose controller registration has stepCount > 0 (lists, toggles,
/// types, modes, note values, sync flags, lane lengths and steps, voice mode,
/// polyphony, modulation type, delay / reverb type and enables, the UI-only
/// tags), as inclusive ranges of registered IDs: the processor never includes the
/// controller. Ruinae_BlockRate_PolicyFollowsStepCount
/// (tests/integration/controller_cell_timing_test.cpp) compares policyOf with
/// the controller's parameter list and fails on a mismatch.
constexpr Steinberg::Vst::ParamID kDiscreteParamRanges[][2] = {
        {kVoiceModeId, kSoftLimitId},
        {kOscATypeId, kOscATypeId},
        {kOscAWaveformId, kOscAWaveformId},
        {kOscAPDWaveformId, kOscAPDWaveformId},
        {kOscASyncWaveformId, kOscASyncModeId},
        {kOscAChaosAttractorId, kOscAChaosAttractorId},
        {kOscAChaosOutputId, kOscAChaosOutputId},
        {kOscAParticleSpawnModeId, kOscAParticleEnvTypeId},
        {kOscAFormantVowelId, kOscAFormantVowelId},
        {kOscANoiseColorId, kOscBTypeId},
        {kOscBWaveformId, kOscBWaveformId},
        {kOscBPDWaveformId, kOscBPDWaveformId},
        {kOscBSyncWaveformId, kOscBSyncModeId},
        {kOscBChaosAttractorId, kOscBChaosAttractorId},
        {kOscBChaosOutputId, kOscBChaosOutputId},
        {kOscBParticleSpawnModeId, kOscBParticleEnvTypeId},
        {kOscBFormantVowelId, kOscBFormantVowelId},
        {kOscBNoiseColorId, kMixerModeId},
        {kFilterTypeId, kFilterTypeId},
        {kFilterLadderSlopeId, kFilterLadderSlopeId},
        {kFilterSvfSlopeId, kFilterSvfSlopeId},
        {kFilterEnvFltSubTypeId, kFilterEnvFltSubTypeId},
        {kFilterEnvFltDirectionId, kFilterEnvFltDirectionId},
        {kDistortionTypeId, kDistortionTypeId},
        {kDistortionChaosModelId, kDistortionChaosModelId},
        {kDistortionSpectralModeId, kDistortionSpectralCurveId},
        {kDistortionFoldTypeId, kDistortionTapeModelId},
        {kDistortionRingFreqModeId, kDistortionRingFreqModeId},
        {kDistortionRingWaveformId, kDistortionRingWaveformId},
        {kTranceGateEnabledId, kTranceGateNumStepsId},
        {kTranceGateTempoSyncId, kTranceGateEuclideanRotationId},
        {kAmpEnvBezierEnabledId, kAmpEnvBezierEnabledId},
        {kFilterEnvBezierEnabledId, kFilterEnvBezierEnabledId},
        {kModEnvBezierEnabledId, kModEnvBezierEnabledId},
        {kLFO1ShapeId, kLFO1ShapeId},
        {kLFO1SyncId, kLFO1SyncId},
        {kLFO1RetriggerId, kLFO1UnipolarId},
        {kLFO1QuantizeId, kLFO1QuantizeId},
        {kLFO2ShapeId, kLFO2ShapeId},
        {kLFO2SyncId, kLFO2SyncId},
        {kLFO2RetriggerId, kLFO2UnipolarId},
        {kLFO2QuantizeId, kLFO2QuantizeId},
        {kChaosModTypeId, kChaosModTypeId},
        {kChaosModSyncId, kModMatrixSlot0DestId},
        {kModMatrixSlot1SourceId, kModMatrixSlot1DestId},
        {kModMatrixSlot2SourceId, kModMatrixSlot2DestId},
        {kModMatrixSlot3SourceId, kModMatrixSlot3DestId},
        {kModMatrixSlot4SourceId, kModMatrixSlot4DestId},
        {kModMatrixSlot5SourceId, kModMatrixSlot5DestId},
        {kModMatrixSlot6SourceId, kModMatrixSlot6DestId},
        {kModMatrixSlot7SourceId, kModMatrixSlot7DestId},
        {kModMatrixSlot0CurveId, kModMatrixSlot0CurveId},
        {kModMatrixSlot0ScaleId, kModMatrixSlot1CurveId},
        {kModMatrixSlot1ScaleId, kModMatrixSlot2CurveId},
        {kModMatrixSlot2ScaleId, kModMatrixSlot3CurveId},
        {kModMatrixSlot3ScaleId, kModMatrixSlot4CurveId},
        {kModMatrixSlot4ScaleId, kModMatrixSlot5CurveId},
        {kModMatrixSlot5ScaleId, kModMatrixSlot6CurveId},
        {kModMatrixSlot6ScaleId, kModMatrixSlot7CurveId},
        {kModMatrixSlot7ScaleId, kGlobalFilterTypeId},
        {kDelayEnabledId, kDelayTypeId},
        {kDelaySyncId, kDelayDigitalEraId},
        {kDelayDigitalLimiterId, kDelayDigitalLimiterId},
        {kDelayDigitalModWaveformId, kDelayDigitalModWaveformId},
        {kDelayDigitalWavefoldModelId, kDelayDigitalWavefoldModelId},
        {kDelayTapeSpliceEnabledId, kDelayTapeSpliceEnabledId},
        {kDelayTapeHead1EnabledId, kDelayTapeHead1EnabledId},
        {kDelayTapeHead2EnabledId, kDelayTapeHead2EnabledId},
        {kDelayTapeHead3EnabledId, kDelayTapeHead3EnabledId},
        {kDelayGranularPitchQuantId, kDelayGranularPitchQuantId},
        {kDelayGranularEnvelopeId, kDelaySpectralFFTSizeId},
        {kDelaySpectralDirectionId, kDelaySpectralCurveId},
        {kDelaySpectralFreezeId, kDelayPingPongRatioId},
        {kReverbFreezeId, kReverbFreezeId},
        {kReverbTypeId, kMonoLegatoId},
        {kMonoPortaModeId, kMonoPortaModeId},
        {kPhaserStagesId, kPhaserStagesId},
        {kPhaserWaveformId, kPhaserNoteValueId},
        {kFlangerWaveformId, kModulationTypeId},
        {kChorusVoicesId, kChorusNoteValueId},
        {kRunglerBitsId, kSettingsVelocityCurveId},
        {kSettingsVoiceAllocModeId, kSettingsGainCompensationId},
        {kSampleHoldSyncId, kSampleHoldNoteValueId},
        {kRandomSyncId, kRandomNoteValueId},
        {kHarmonizerHarmonyModeId, kHarmonizerNumVoicesId},
        {kHarmonizerVoice1IntervalId, kHarmonizerVoice1IntervalId},
        {kHarmonizerVoice2IntervalId, kHarmonizerVoice2IntervalId},
        {kHarmonizerVoice3IntervalId, kHarmonizerVoice3IntervalId},
        {kHarmonizerVoice4IntervalId, kHarmonizerVoice4IntervalId},
        {kVoiceLfoShapeId, kVoiceLfoShapeId},
        {kArpOperatingModeId, kArpNoteValueId},
        {kArpLatchModeId, kArpVelocityLaneLengthId},
        {kArpGateLaneLengthId, kArpGateLaneLengthId},
        {kArpPitchLaneLengthId, kArpAccentVelocityId},
        {kArpRatchetLaneLengthId, kArpFillToggleId},
        {kArpScaleTypeId, kArpInversionLaneSpeedId},
        {kFilterViewModeTag, kMainTabTag},
};

} // namespace

// Block-rate adoption step 3 (T3.20): real policies, no ID is BlockStart.
Krate::Plugins::AutomationPolicy Processor::policyOf(Steinberg::Vst::ParamID id) noexcept {
    using Krate::Plugins::AutomationPolicy;
    if (id == kMidiPitchBendId || id == kMidiAftertouchId || id == kMidiModWheelId) {
        // Each point a step, delivered at the engine's next modulation cell (R-006).
        return AutomationPolicy::Controller;
    }
    if (id == kFilterCutoffId) {
        // The fine tick, an exception to R1 (a) (user rulings 2026-12-05, "T3.20 (2)"
        // and "T3.20 (3)"): the comb filter glides its delay over 2 ms (kCombGlideMs),
        // so a reference cell (11.6 ms) between cutoff values clicks a resonant sweep.
        // The host curve, linear, sampled at the engine's next modulation cell (a
        // step per point would be block-size dependent); routed to its pack as before.
        return AutomationPolicy::ContinuousFine;
    }
    if (id >= kArpBaseId && id <= kArpEndId) {
        // The shared arp IDs (design 2.7): Dice Trigger (every point in order: any
        // point at or above 0.5 fires, R-142), lists and steps Discrete, rate /
        // gate / swing / spice Continuous.
        if (const auto shared = Krate::Shared::arpAutomationPolicy<ArpSharedScope>(id, kArpSharedConfig)) {
            return *shared;
        }
    }
    for (const auto& range : kDiscreteParamRanges) {
        if (id >= range[0] && id <= range[1]) {
            return AutomationPolicy::Discrete;
        }
    }
    return AutomationPolicy::Continuous;
}

template <typename Packs>
void Processor::routeParamToPacks(Packs& packs, ArpeggiatorParams& arp, Steinberg::Vst::ParamID paramId,
                                  double value) noexcept {
    // =======================================================================
    // Route parameter changes by ID range
    // =======================================================================

    if (paramId <= kGlobalEndId) {
        handleGlobalParamChange(packs.globalParams_, paramId, value);
    } else if (paramId >= kOscABaseId && paramId <= kOscAEndId) {
        handleOscAParamChange(packs.oscAParams_, paramId, value);
    } else if (paramId >= kOscBBaseId && paramId <= kOscBEndId) {
        handleOscBParamChange(packs.oscBParams_, paramId, value);
    } else if (paramId >= kMixerBaseId && paramId <= kMixerEndId) {
        handleMixerParamChange(packs.mixerParams_, paramId, value);
    } else if (paramId >= kFilterBaseId && paramId <= kFilterEndId) {
        handleFilterParamChange(packs.filterParams_, paramId, value);
    } else if (paramId >= kDistortionBaseId && paramId <= kDistortionEndId) {
        handleDistortionParamChange(packs.distortionParams_, paramId, value);
    } else if (paramId >= kTranceGateBaseId && paramId <= kTranceGateEndId) {
        handleTranceGateParamChange(packs.tranceGateParams_, paramId, value);
    } else if (paramId >= kAmpEnvBaseId && paramId <= kAmpEnvEndId) {
        handleAmpEnvParamChange(packs.ampEnvParams_, paramId, value);
    } else if (paramId >= kFilterEnvBaseId && paramId <= kFilterEnvEndId) {
        handleFilterEnvParamChange(packs.filterEnvParams_, paramId, value);
    } else if (paramId >= kModEnvBaseId && paramId <= kModEnvEndId) {
        handleModEnvParamChange(packs.modEnvParams_, paramId, value);
    } else if (paramId >= kLFO1BaseId && paramId <= kLFO1EndId) {
        handleLFO1ParamChange(packs.lfo1Params_, paramId, value);
    } else if (paramId >= kLFO2BaseId && paramId <= kLFO2EndId) {
        handleLFO2ParamChange(packs.lfo2Params_, paramId, value);
    } else if (paramId >= kChaosModBaseId && paramId <= kChaosModEndId) {
        handleChaosModParamChange(packs.chaosModParams_, paramId, value);
    } else if (paramId >= kModMatrixBaseId && paramId <= kModMatrixEndId) {
        handleModMatrixParamChange(packs.modMatrixParams_, paramId, value);
    } else if (paramId >= kGlobalFilterBaseId && paramId <= kGlobalFilterEndId) {
        handleGlobalFilterParamChange(packs.globalFilterParams_, paramId, value);
    } else if (paramId == kDelayEnabledId || paramId == kReverbEnabledId
               || paramId == kHarmonizerEnabledId) {
        const bool enabled = value >= 0.5;
        if (paramId == kDelayEnabledId) // NOLINT(bugprone-branch-clone): each branch stores to a different atomic
            packs.delayEnabled_.store(enabled, std::memory_order_relaxed);
        else if (paramId == kReverbEnabledId)
            packs.reverbEnabled_.store(enabled, std::memory_order_relaxed);
        else
            packs.harmonizerEnabled_.store(enabled, std::memory_order_relaxed);
    } else if (paramId == kModulationTypeId) {
        // ModulationType: 0=None, 1=Phaser, 2=Flanger, 3=Chorus (discrete 4-step param)
        packs.modulationType_.store(static_cast<int>(std::round(value * 3.0)), std::memory_order_relaxed);
    } else if (paramId >= kDelayBaseId && paramId <= kDelayEndId) {
        handleDelayParamChange(packs.delayParams_, paramId, value);
    } else if (paramId >= kReverbBaseId && paramId <= kReverbEndId) {
        handleReverbParamChange(packs.reverbParams_, paramId, value);
    } else if (paramId >= kFlangerRateId && paramId <= kFlangerEndId) {
        // Store to atomic param struct for state save/load
        handleFlangerParamChange(packs.flangerParams_, paramId, value);
    } else if (paramId >= kChorusBaseId && paramId <= kChorusEndId) {
        // Store to atomic param struct for state save/load
        handleChorusParamChange(packs.chorusParams_, paramId, value);
    } else if (paramId >= kPhaserBaseId && paramId <= kPhaserEndId) {
        handlePhaserParamChange(packs.phaserParams_, paramId, value);
    } else if (paramId >= kMonoBaseId && paramId <= kMonoEndId) {
        handleMonoModeParamChange(packs.monoModeParams_, paramId, value);
    } else if (paramId >= kMacroBaseId && paramId <= kMacroEndId) {
        handleMacroParamChange(packs.macroParams_, paramId, value);
    } else if (paramId >= kRunglerBaseId && paramId <= kRunglerEndId) {
        handleRunglerParamChange(packs.runglerParams_, paramId, value);
    } else if (paramId >= kSettingsBaseId && paramId <= kSettingsEndId) {
        handleSettingsParamChange(packs.settingsParams_, paramId, value);
    } else if (paramId >= kEnvFollowerBaseId && paramId <= kEnvFollowerEndId) {
        handleEnvFollowerParamChange(packs.envFollowerParams_, paramId, value);
    } else if (paramId >= kSampleHoldBaseId && paramId <= kSampleHoldEndId) {
        handleSampleHoldParamChange(packs.sampleHoldParams_, paramId, value);
    } else if (paramId >= kRandomBaseId && paramId <= kRandomEndId) {
        handleRandomParamChange(packs.randomParams_, paramId, value);
    } else if (paramId >= kPitchFollowerBaseId && paramId <= kPitchFollowerEndId) {
        handlePitchFollowerParamChange(packs.pitchFollowerParams_, paramId, value);
    } else if (paramId >= kTransientBaseId && paramId <= kTransientEndId) {
        handleTransientParamChange(packs.transientParams_, paramId, value);
    } else if (paramId >= kHarmonizerBaseId && paramId <= kHarmonizerEndId) {
        handleHarmonizerParamChange(packs.harmonizerParams_, paramId, value);
    } else if (paramId >= kVoiceLfoBaseId && paramId <= kVoiceLfoEndId) {
        handleVoiceLfoParamChange(packs.voiceLfoParams_, paramId, value);
    } else if (paramId >= kArpBaseId && paramId <= kArpEndId) {
        handleArpParamChange(arp, paramId, value);
    }
}

// getState's scratch copy (processor_state.cpp).
template void Processor::routeParamToPacks<ScratchStatePacks>(ScratchStatePacks&, ArpeggiatorParams&,
                                                              Steinberg::Vst::ParamID, double) noexcept;

void Processor::onParam(Steinberg::Vst::ParamID paramId, double value,
                        Krate::Plugins::AutomationPolicy /*policy*/) noexcept {
    // MIDI controllers from IMidiMapping (R-030, R-042): Controller policy, so
    // delivered at the engine's modulation cell tick after the point. Not
    // stored, so not saved.
    if (paramId == kMidiPitchBendId) {
        engine_.setPitchBend(static_cast<float>(2.0 * value - 1.0));
        return;
    }
    if (paramId == kMidiAftertouchId) {
        engine_.setAftertouch(static_cast<float>(value));
        return;
    }
    if (paramId == kMidiModWheelId) {
        if (!Krate::DSP::detail::isFinite(static_cast<float>(value))) return;
        modWheelValue_ = std::clamp(static_cast<float>(value), 0.0f, 1.0f);
        modWheelOwnsMacro1_ = true;
        engine_.setModWheel(modWheelValue_);
        return;
    }

    routeParamToPacks(*this, arpParams_, paramId, value);
    // The side effects that stay with the delivered value.
    if (paramId == kModulationTypeId) {
        engine_.effectsChain().startModCrossfade(
            static_cast<Krate::DSP::ModulationType>(modulationType_.load(std::memory_order_relaxed)));
    } else if (paramId == kMacro1ValueId) {
        modWheelOwnsMacro1_ = false;  // the knob takes Macro 1 back
    }
}

// Block-rate adoption step 2 (T3.19): the parameters are applied where they are
// delivered (and once after a push request: a state load, a voice-route message),
// no longer at every call start; the arp operating-mode change, which was
// Processor::process:transport, takes effect at the same position.
void Processor::onParamsDelivered(std::size_t offset) noexcept {
    // A Dice point rolls where it is delivered, before the arp's next slice.
    consumeDiceTrigger();

    // Apply all parameter values to the engine
    applyParamsToEngine();

    const int arpOpMode = arpParams_.operatingMode.load(std::memory_order_relaxed);
    const bool isArpRunning = (arpOpMode != kArpOff);
    const bool isArpDispatchingNotes = (arpOpMode == kArpMIDI || arpOpMode == kArpMIDIMod);

    // Operating-mode change (R-029, R-064). Leaving a mode that dispatched
    // notes (MIDI, MIDI+Mod) for one that does not (Off, Mod) releases every
    // arp note the old mode put on the engine and the MIDI output, at this
    // position. At a call start that is before the call's key events, so a key
    // pressed now is not cut. Outside a call (flushPending) the MIDI-out notes
    // stay open for a later flush.
    if (arpOpMode != prevArpOpMode_) {
        const bool wasDispatching = (prevArpOpMode_ == kArpMIDI || prevArpOpMode_ == kArpMIDIMod);
        if (wasDispatching && !isArpDispatchingNotes) {
            flushArpLedger(callData_ != nullptr ? callData_->outputEvents : nullptr,
                           static_cast<Steinberg::int32>(offset));
        }
        if (!isArpRunning) {
            // setEnabled(false) only queued the core's cleanup note-offs, and
            // the Off branch of render() never calls processBlock(): drain them
            // here so the core starts clean when it is enabled again. The ledger
            // flush above already released those notes, so the events go.
            (void)arpCore_.processBlock(slicer_->transport().at(offset, 1), arpEvents_);
        }
        if (isArpRunning && prevArpOpMode_ == kArpOff) {
            // The arp starts running: its free-running clock starts at a bar.
            arpFreeRunSamples_ = 0;
        }
        // Leaving the Mod modes: the Arp Pitch source goes neutral here, so no
        // route keeps the last arp note's offset (R-052). In the Mod modes it
        // changes at each arp NoteOn (applyArpEvent).
        const bool wasModSource = (prevArpOpMode_ == kArpMod || prevArpOpMode_ == kArpMIDIMod);
        const bool isArpModSource = (arpOpMode == kArpMod || arpOpMode == kArpMIDIMod);
        if (wasModSource && !isArpModSource) {
            engine_.setExternalSourceValue(0, 0.0f);
        }
        prevArpOpMode_ = arpOpMode;
    }

    // The arp mode render() runs with from here on.
    callArpOpMode_ = arpOpMode;

    // A running arp takes its values (with the offsets of the engine's last
    // modulation cell) where they are delivered; applyArpParams applies them only
    // while the arp is off. With a route to an arp destination they follow every
    // controller tick too (onControlTick).
    if (isArpRunning) {
        applyArpModOffsets();
    }
}

void Processor::consumeDiceTrigger() noexcept {
    // Dice trigger: consume rising edge via compare_exchange_strong (FR-036)
    bool expected = true;
    if (arpParams_.diceTrigger.compare_exchange_strong(
            expected, false, std::memory_order_relaxed)) {
        arpCore_.triggerDice();
    }
}

// ==============================================================================
// Apply Parameters to Engine
// ==============================================================================


// applyParamsToEngine() is split into one helper per parameter section,
// mirroring the handle*ParamChange split on the other side. The call order
// below is the order the original flat function used and must not be
// changed: some engine state has ordering dependencies, and the arp section
// in particular ends by enabling the core only once everything else is set.

void Processor::applyParamsToEngine() {
    applyVoiceAndOscParams();
    applyFilterParams();
    applyDistortionParams();
    applyTranceGateParams();
    applyEnvelopeParams();
    applyModSourceParams();
    applyModRoutingParams();
    applyGlobalFilterAndFxEnableParams();
    applyDelayParams();
    applyReverbParams();
    applyModulationEffectParams();
    applyHarmonizerParams();
    applyAuxModSourceParams();
    // The tempo-dependent values with the tempo cached last (render() applies a
    // new transport tempo itself, T3.19).
    applyTempoDependentParams(tempoBPM_.load(std::memory_order_relaxed));
    applyArpParams();
}

void Processor::applyTempoDependentParams(double bpm) {
    lastAppliedTempo_ = bpm;

    // --- Delay time (synced: note value at this tempo) ---
    engine_.setDelayTime(
        delayParams_.sync.load(std::memory_order_relaxed)
            ? Krate::DSP::dropdownToDelayMs(delayParams_.noteValue.load(std::memory_order_relaxed), bpm)
            : delayParams_.timeMs.load(std::memory_order_relaxed));

    // Length in quarters of a synced source's note; its rate at this tempo is bpm / 60 / beats, unclamped: the
    // engine keeps the source on the song position, which moves at the host's tempo whatever it is.
    const auto syncedBeats = [](const std::atomic<int>& noteValue) {
        const auto note = Krate::DSP::getNoteValueFromDropdown(noteValue.load(std::memory_order_relaxed));
        return static_cast<double>(Krate::DSP::getBeatsForNote(note.note, note.modifier));
    };

    // --- Sample & Hold ---
    if (sampleHoldParams_.sync.load(std::memory_order_relaxed)) {
        const double beats = syncedBeats(sampleHoldParams_.noteValue);
        engine_.setSampleHoldSyncBeats(beats);
        engine_.setSampleHoldRate(static_cast<float>(bpm / 60.0 / beats));
    } else {
        // When not synced, use Rate knob value (already clamped in handleParamChange)
        engine_.setSampleHoldSyncBeats(0.0);
        engine_.setSampleHoldRate(sampleHoldParams_.rateHz.load(std::memory_order_relaxed));
    }

    // --- Random ---
    // Note: RandomSource built-in tempo sync is NOT used. Sync is handled at processor level
    // via NoteValue-to-Hz conversion (same pattern as S&H) for consistent UX across all sources.
    if (randomParams_.sync.load(std::memory_order_relaxed)) {
        const double beats = syncedBeats(randomParams_.noteValue);
        engine_.setRandomSyncBeats(beats);
        engine_.setRandomRate(static_cast<float>(bpm / 60.0 / beats));
    } else {
        // When not synced, use Rate knob value (already clamped in handleParamChange)
        engine_.setRandomSyncBeats(0.0);
        engine_.setRandomRate(randomParams_.rateHz.load(std::memory_order_relaxed));
    }
}

/// Apply voice-level globals, both oscillators and the mixer.
void Processor::applyVoiceAndOscParams() {
    using namespace Krate::DSP;

    // --- Global ---
    engine_.setMasterGain(globalParams_.masterGain.load(std::memory_order_relaxed));
    engine_.setMode(globalParams_.voiceMode.load(std::memory_order_relaxed) == 0
        ? VoiceMode::Poly : VoiceMode::Mono);
    engine_.setPolyphony(static_cast<size_t>(
        globalParams_.polyphony.load(std::memory_order_relaxed)));
    engine_.setSoftLimitEnabled(globalParams_.softLimit.load(std::memory_order_relaxed));
    engine_.setStereoWidth(globalParams_.width.load(std::memory_order_relaxed));
    engine_.setStereoSpread(globalParams_.spread.load(std::memory_order_relaxed));

    // --- OSC A ---
    engine_.setOscAType(static_cast<OscType>(
        oscAParams_.type.load(std::memory_order_relaxed)));
    engine_.setOscATuneSemitones(oscAParams_.tuneSemitones.load(std::memory_order_relaxed));
    engine_.setOscAFineCents(oscAParams_.fineCents.load(std::memory_order_relaxed));
    engine_.setOscALevel(oscAParams_.level.load(std::memory_order_relaxed));
    engine_.setOscAStartPhase(oscAParams_.phase.load(std::memory_order_relaxed));

    // --- OSC B ---
    engine_.setOscBType(static_cast<OscType>(
        oscBParams_.type.load(std::memory_order_relaxed)));
    engine_.setOscBTuneSemitones(oscBParams_.tuneSemitones.load(std::memory_order_relaxed));
    engine_.setOscBFineCents(oscBParams_.fineCents.load(std::memory_order_relaxed));
    engine_.setOscBLevel(oscBParams_.level.load(std::memory_order_relaxed));
    engine_.setOscBStartPhase(oscBParams_.phase.load(std::memory_order_relaxed));

    // --- OSC A / OSC B Type-Specific Parameters (068-osc-type-params) ---
    applyOscTypeParams(oscAParams_, [this](Krate::DSP::OscParam param, float value) {
        engine_.setOscAParam(param, value);
    });
    applyOscTypeParams(oscBParams_, [this](Krate::DSP::OscParam param, float value) {
        engine_.setOscBParam(param, value);
    });

    // --- Mixer ---
    engine_.setMixMode(static_cast<MixMode>(
        mixerParams_.mode.load(std::memory_order_relaxed)));
    engine_.setMixPosition(mixerParams_.position.load(std::memory_order_relaxed));
    engine_.setMixTilt(mixerParams_.tilt.load(std::memory_order_relaxed));
    engine_.setMixShift(mixerParams_.shift.load(std::memory_order_relaxed));
}

/// Apply the per-voice filter.
void Processor::applyFilterParams() {
    using namespace Krate::DSP;

    // --- Filter ---
    engine_.setFilterType(static_cast<RuinaeFilterType>(
        filterParams_.type.load(std::memory_order_relaxed)));
    engine_.setFilterCutoff(filterParams_.cutoffHz.load(std::memory_order_relaxed));
    engine_.setFilterResonance(filterParams_.resonance.load(std::memory_order_relaxed));
    engine_.setFilterEnvAmount(filterParams_.envAmount.load(std::memory_order_relaxed));
    engine_.setFilterKeyTrack(filterParams_.keyTrack.load(std::memory_order_relaxed));
    engine_.setFilterLadderSlope(filterParams_.ladderSlope.load(std::memory_order_relaxed));
    engine_.setFilterLadderDrive(filterParams_.ladderDrive.load(std::memory_order_relaxed));
    engine_.setFilterFormantMorph(filterParams_.formantMorph.load(std::memory_order_relaxed));
    engine_.setFilterFormantGender(filterParams_.formantGender.load(std::memory_order_relaxed));
    engine_.setFilterCombDamping(filterParams_.combDamping.load(std::memory_order_relaxed));
    engine_.setFilterSvfSlope(filterParams_.svfSlope.load(std::memory_order_relaxed));
    engine_.setFilterSvfDrive(filterParams_.svfDrive.load(std::memory_order_relaxed));
    engine_.setFilterSvfGain(filterParams_.svfGain.load(std::memory_order_relaxed));
    engine_.setFilterEnvSubType(filterParams_.envSubType.load(std::memory_order_relaxed));
    engine_.setFilterEnvSensitivity(filterParams_.envSensitivity.load(std::memory_order_relaxed));
    engine_.setFilterEnvDepth(filterParams_.envDepth.load(std::memory_order_relaxed));
    engine_.setFilterEnvAttack(filterParams_.envAttack.load(std::memory_order_relaxed));
    engine_.setFilterEnvRelease(filterParams_.envRelease.load(std::memory_order_relaxed));
    engine_.setFilterEnvDirection(filterParams_.envDirection.load(std::memory_order_relaxed));
    engine_.setFilterSelfOscGlide(filterParams_.selfOscGlide.load(std::memory_order_relaxed));
    engine_.setFilterSelfOscExtMix(filterParams_.selfOscExtMix.load(std::memory_order_relaxed));
    engine_.setFilterSelfOscShape(filterParams_.selfOscShape.load(std::memory_order_relaxed));
    engine_.setFilterSelfOscRelease(filterParams_.selfOscRelease.load(std::memory_order_relaxed));
}

/// Apply the distortion stage.
void Processor::applyDistortionParams() {
    using namespace Krate::DSP;

    // --- Distortion ---
    engine_.setDistortionType(static_cast<RuinaeDistortionType>(
        distortionParams_.type.load(std::memory_order_relaxed)));
    engine_.setDistortionDrive(distortionParams_.drive.load(std::memory_order_relaxed));
    engine_.setDistortionCharacter(distortionParams_.character.load(std::memory_order_relaxed));
    engine_.setDistortionMix(distortionParams_.mix.load(std::memory_order_relaxed));

    // Distortion type-specific params
    engine_.setDistortionChaosModel(distortionParams_.chaosModel.load(std::memory_order_relaxed));
    engine_.setDistortionChaosSpeed(distortionParams_.chaosSpeed.load(std::memory_order_relaxed));
    engine_.setDistortionChaosCoupling(distortionParams_.chaosCoupling.load(std::memory_order_relaxed));

    engine_.setDistortionSpectralMode(distortionParams_.spectralMode.load(std::memory_order_relaxed));
    engine_.setDistortionSpectralCurve(distortionParams_.spectralCurve.load(std::memory_order_relaxed));
    engine_.setDistortionSpectralBits(distortionParams_.spectralBits.load(std::memory_order_relaxed));

    engine_.setDistortionGrainSize(distortionParams_.grainSize.load(std::memory_order_relaxed));
    engine_.setDistortionGrainDensity(distortionParams_.grainDensity.load(std::memory_order_relaxed));
    engine_.setDistortionGrainVariation(distortionParams_.grainVariation.load(std::memory_order_relaxed));
    engine_.setDistortionGrainJitter(distortionParams_.grainJitter.load(std::memory_order_relaxed));

    engine_.setDistortionFoldType(distortionParams_.foldType.load(std::memory_order_relaxed));

    engine_.setDistortionTapeModel(distortionParams_.tapeModel.load(std::memory_order_relaxed));
    engine_.setDistortionTapeSaturation(distortionParams_.tapeSaturation.load(std::memory_order_relaxed));
    engine_.setDistortionTapeBias(distortionParams_.tapeBias.load(std::memory_order_relaxed));

    engine_.setDistortionRingFreq(distortionParams_.ringFreq.load(std::memory_order_relaxed));
    engine_.setDistortionRingFreqMode(distortionParams_.ringFreqMode.load(std::memory_order_relaxed));
    engine_.setDistortionRingRatio(distortionParams_.ringRatio.load(std::memory_order_relaxed));
    engine_.setDistortionRingWaveform(distortionParams_.ringWaveform.load(std::memory_order_relaxed));
    engine_.setDistortionRingStereoSpread(distortionParams_.ringStereoSpread.load(std::memory_order_relaxed));
}

/// Apply the trance gate.
void Processor::applyTranceGateParams() {
    using namespace Krate::DSP;

    // --- Trance Gate ---
    engine_.setTranceGateEnabled(tranceGateParams_.enabled.load(std::memory_order_relaxed));
    {
        TranceGateParams tgp;
        tgp.numSteps = tranceGateParams_.numSteps.load(std::memory_order_relaxed);
        tgp.rateHz = tranceGateParams_.rateHz.load(std::memory_order_relaxed);
        tgp.depth = tranceGateParams_.depth.load(std::memory_order_relaxed);
        tgp.attackMs = tranceGateParams_.attackMs.load(std::memory_order_relaxed);
        tgp.releaseMs = tranceGateParams_.releaseMs.load(std::memory_order_relaxed);
        tgp.phaseOffset = tranceGateParams_.phaseOffset.load(std::memory_order_relaxed);
        tgp.tempoSync = tranceGateParams_.tempoSync.load(std::memory_order_relaxed);
        auto tgNoteMapping = getNoteValueFromDropdown(
            tranceGateParams_.noteValue.load(std::memory_order_relaxed));
        tgp.noteValue = tgNoteMapping.note;
        tgp.noteModifier = tgNoteMapping.modifier;
        tgp.retriggerDepth = tranceGateParams_.retriggerDepth.load(std::memory_order_relaxed);
        tgp.perVoice = false;  // Trance gate runs as free-running clock, not reset on noteOn
        engine_.setTranceGateParams(tgp);

        // Apply step levels to DSP engine
        for (int i = 0; i < 32; ++i) {
            engine_.setTranceGateStep(i,
                tranceGateParams_.stepLevels[static_cast<size_t>(i)].load(
                    std::memory_order_relaxed));
        }
    }
}

/// Apply the amp, filter and mod envelopes.
void Processor::applyEnvelopeParams() {
    using namespace Krate::DSP;

    // --- Amp / Filter / Mod Envelopes ---
    RUINAE_APPLY_ENVELOPE(ampEnvParams_, Amp)
    RUINAE_APPLY_ENVELOPE(filterEnvParams_, Filter)
    RUINAE_APPLY_ENVELOPE(modEnvParams_, Mod)

#undef RUINAE_APPLY_ENVELOPE

    // --- Velocity > Amp (R-018) ---
    engine_.setAmpVelocityAmount(ampEnvParams_.velocityAmount.load(std::memory_order_relaxed));
}

/// Apply the LFOs and the chaos generator.
void Processor::applyModSourceParams() {
    using namespace Krate::DSP;

    // --- LFO 1 ---
    engine_.setGlobalLFO1Rate(lfo1Params_.rateHz.load(std::memory_order_relaxed));
    engine_.setGlobalLFO1Waveform(static_cast<Waveform>(
        lfo1Params_.shape.load(std::memory_order_relaxed)));
    engine_.setGlobalLFO1TempoSync(lfo1Params_.sync.load(std::memory_order_relaxed));
    engine_.setGlobalLFO1PhaseOffset(lfo1Params_.phaseOffset.load(std::memory_order_relaxed));
    engine_.setGlobalLFO1Retrigger(lfo1Params_.retrigger.load(std::memory_order_relaxed));
    {
        auto mapping = getNoteValueFromDropdown(
            lfo1Params_.noteValue.load(std::memory_order_relaxed));
        engine_.setGlobalLFO1NoteValue(mapping.note, mapping.modifier);
    }
    engine_.setGlobalLFO1Unipolar(lfo1Params_.unipolar.load(std::memory_order_relaxed));
    engine_.setGlobalLFO1Depth(lfo1Params_.depth.load(std::memory_order_relaxed));
    engine_.setGlobalLFO1FadeIn(lfo1Params_.fadeInMs.load(std::memory_order_relaxed));
    engine_.setGlobalLFO1Symmetry(lfo1Params_.symmetry.load(std::memory_order_relaxed));
    engine_.setGlobalLFO1Quantize(lfo1Params_.quantizeSteps.load(std::memory_order_relaxed));

    // --- LFO 2 ---
    engine_.setGlobalLFO2Rate(lfo2Params_.rateHz.load(std::memory_order_relaxed));
    engine_.setGlobalLFO2Waveform(static_cast<Waveform>(
        lfo2Params_.shape.load(std::memory_order_relaxed)));
    engine_.setGlobalLFO2TempoSync(lfo2Params_.sync.load(std::memory_order_relaxed));
    engine_.setGlobalLFO2PhaseOffset(lfo2Params_.phaseOffset.load(std::memory_order_relaxed));
    engine_.setGlobalLFO2Retrigger(lfo2Params_.retrigger.load(std::memory_order_relaxed));
    {
        auto mapping = getNoteValueFromDropdown(
            lfo2Params_.noteValue.load(std::memory_order_relaxed));
        engine_.setGlobalLFO2NoteValue(mapping.note, mapping.modifier);
    }
    engine_.setGlobalLFO2Unipolar(lfo2Params_.unipolar.load(std::memory_order_relaxed));
    engine_.setGlobalLFO2Depth(lfo2Params_.depth.load(std::memory_order_relaxed));
    engine_.setGlobalLFO2FadeIn(lfo2Params_.fadeInMs.load(std::memory_order_relaxed));
    engine_.setGlobalLFO2Symmetry(lfo2Params_.symmetry.load(std::memory_order_relaxed));
    engine_.setGlobalLFO2Quantize(lfo2Params_.quantizeSteps.load(std::memory_order_relaxed));

    // --- Voice LFO (per voice) ---
    engine_.setVoiceLfoRate(voiceLfoParams_.rateHz.load(std::memory_order_relaxed));
    engine_.setVoiceLfoWaveform(static_cast<Waveform>(
        voiceLfoParams_.shape.load(std::memory_order_relaxed)));

    // --- Chaos Mod ---
    engine_.setChaosSpeed(chaosModParams_.rateHz.load(std::memory_order_relaxed));
    engine_.setChaosModel(static_cast<ChaosModel>(
        chaosModParams_.type.load(std::memory_order_relaxed)));
    engine_.setChaosTempoSync(chaosModParams_.sync.load(std::memory_order_relaxed));
    engine_.setChaosDepth(chaosModParams_.depth.load(std::memory_order_relaxed));
    {
        auto mapping = getNoteValueFromDropdown(
            chaosModParams_.noteValue.load(std::memory_order_relaxed));
        engine_.setChaosNoteValue(mapping.note, mapping.modifier);
    }
}

/// Apply the global mod matrix and the per-voice routes.
void Processor::applyModRoutingParams() {
    using namespace Krate::DSP;

    // --- Mod Matrix (8 slots) ---
    bool arpRouted = false;
    for (int i = 0; i < 8; ++i) {
        const auto& slot = modMatrixParams_.slots[static_cast<size_t>(i)];
        // Clamped again here, at the cast (R-095): the loader and the handler clamp too
        const int srcInt = std::clamp(slot.source.load(std::memory_order_relaxed), 0,
                                      Ruinae::kModSourceCount - 1);
        const int dstInt = std::clamp(slot.dest.load(std::memory_order_relaxed), 0,
                                      Ruinae::kModDestCount - 1);
        auto src = static_cast<ModSource>(srcInt);
        auto dst = modDestFromIndex(dstInt);
        float amt = slot.amount.load(std::memory_order_relaxed);
        int curveIdx = std::clamp(slot.curve.load(std::memory_order_relaxed), 0, 3);
        int scaleIdx = std::clamp(slot.scale.load(std::memory_order_relaxed), 0, 4);
        bool bypass = slot.bypass.load(std::memory_order_relaxed) != 0;
        float smoothMs = slot.smoothMs.load(std::memory_order_relaxed);
        auto curve = static_cast<ModCurve>(curveIdx);
        float scaleMul = modScaleMultiplier(scaleIdx);
        engine_.setGlobalModRoute(i, src, dst, amt, curve, scaleMul, bypass, smoothMs);
        // A route to an arp destination (bypassed too: its offset may still be
        // smoothing out) makes the running arp read its offsets at every
        // controller tick (onControlTick, BR-175).
        arpRouted = arpRouted || (dst >= RuinaeModDest::ArpRate && dst <= RuinaeModDest::ArpSpice);

    }
    // A route that left the arp leaves its last offset until the engine's next modulation cell, which starts every
    // destination at exactly 0: the ticks go on so that the arp reads that 0 (RUI-007).
    for (const auto dest : {RuinaeModDest::ArpRate, RuinaeModDest::ArpGateLength, RuinaeModDest::ArpOctaveRange,
                            RuinaeModDest::ArpSwing, RuinaeModDest::ArpSpice}) {
        arpRouted = arpRouted || engine_.getGlobalModOffset(dest) != 0.0f;
    }
    arpModRouted_ = arpRouted;

    // --- Voice Mod Routes (per-voice modulation routing) ---
    {
        using Krate::DSP::VoiceModSource;
        using Krate::DSP::VoiceModDest;

        // Fixed per-destination scales: convert raw offset to physical units
        // These match the scales used throughout the engine and tests.
        engine_.setVoiceModRouteScale(VoiceModDest::FilterCutoff, 48.0f);      // semitones
        engine_.setVoiceModRouteScale(VoiceModDest::FilterResonance, kVoiceRouteResonanceQ); // Q
        engine_.setVoiceModRouteScale(VoiceModDest::MorphPosition, 1.0f);      // linear
        engine_.setVoiceModRouteScale(VoiceModDest::DistortionDrive, 1.0f);    // linear
        engine_.setVoiceModRouteScale(VoiceModDest::TranceGateDepth, 1.0f);    // linear
        engine_.setVoiceModRouteScale(VoiceModDest::OscAPitch, 24.0f);         // semitones
        engine_.setVoiceModRouteScale(VoiceModDest::OscBPitch, 24.0f);         // semitones
        engine_.setVoiceModRouteScale(VoiceModDest::OscALevel, 1.0f);         // linear
        engine_.setVoiceModRouteScale(VoiceModDest::OscBLevel, 1.0f);         // linear
        engine_.setVoiceModRouteScale(VoiceModDest::SpectralTilt, 12.0f);     // dB/octave

        // Voice routes carry the voice tab's UI index (Krate::Plugins::ModDestination),
        // which is not the DSP enum: UI 7 is Spectral Tilt, DSP 7 is OscALevel (R-039).
        static constexpr VoiceModDest kUiVoiceDestToDsp[] = {
            VoiceModDest::FilterCutoff,    VoiceModDest::FilterResonance,
            VoiceModDest::MorphPosition,   VoiceModDest::DistortionDrive,
            VoiceModDest::TranceGateDepth, VoiceModDest::OscAPitch,
            VoiceModDest::OscBPitch,       VoiceModDest::SpectralTilt,
        };
        static_assert(std::size(kUiVoiceDestToDsp)
                      == static_cast<size_t>(Krate::Plugins::kNumVoiceDestinations));

        // One consistent table, or last block's if this read raced a write (R-007);
        // a raced read asks the next call to push again, which retries it (T3.19).
        if (!voiceRoutes_.tryLoadAll(appliedVoiceRoutes_)) {
            slicer_->requestParamPush();
        }
        for (int i = 0; i < Krate::Plugins::kMaxVoiceRoutes; ++i) {
            const auto& r = appliedVoiceRoutes_[static_cast<size_t>(i)];

            Krate::DSP::VoiceModRoute dspRoute;
            dspRoute.source = static_cast<VoiceModSource>(r.source);
            dspRoute.destination = kUiVoiceDestToDsp[std::min(
                static_cast<size_t>(r.destination), std::size(kUiVoiceDestToDsp) - 1)];

            dspRoute.amount = r.amount;
            dspRoute.curve = static_cast<ModCurve>(std::clamp(static_cast<int>(r.curve), 0, 3));
            dspRoute.smoothMs = r.smoothMs;
            // The Scale multiplies the contribution after the amount clamp (R-053)
            dspRoute.scale = modScaleMultiplier(static_cast<int>(r.scale));

            // Only activate if the route is active and not bypassed
            if (r.active != 0 && r.bypass == 0) {
                engine_.setVoiceModRoute(i, dspRoute);
            } else {
                // Clear inactive/bypassed routes
                dspRoute.amount = 0.0f;
                engine_.setVoiceModRoute(i, dspRoute);
            }
        }
    }
}

/// Apply the global filter and the FX enable flags.
void Processor::applyGlobalFilterAndFxEnableParams() {
    using namespace Krate::DSP;

    // --- Global Filter ---
    engine_.setGlobalFilterEnabled(globalFilterParams_.enabled.load(std::memory_order_relaxed));
    {
        int typeIdx = globalFilterParams_.type.load(std::memory_order_relaxed);
        // Map 0-3 to LP, HP, BP, Notch
        SVFMode modes[] = { SVFMode::Lowpass, SVFMode::Highpass,
                            SVFMode::Bandpass, SVFMode::Notch };
        engine_.setGlobalFilterType(modes[std::clamp(typeIdx, 0, 3)]);
    }
    engine_.setGlobalFilterCutoff(globalFilterParams_.cutoffHz.load(std::memory_order_relaxed));
    engine_.setGlobalFilterResonance(globalFilterParams_.resonance.load(std::memory_order_relaxed));

    // --- FX Enable ---
    engine_.setDelayEnabled(delayEnabled_.load(std::memory_order_relaxed));
    engine_.setReverbEnabled(reverbEnabled_.load(std::memory_order_relaxed));
    engine_.effectsChain().setModulationType(
        static_cast<Krate::DSP::ModulationType>(modulationType_.load(std::memory_order_relaxed)));
}

/// Apply the delay slot, including its type-specific settings.
void Processor::applyDelayParams() {
    using namespace Krate::DSP;

    // --- Delay ---
    engine_.setDelayType(static_cast<RuinaeDelayType>(
        delayParams_.type.load(std::memory_order_relaxed)));
    // The delay time depends on the tempo: applyTempoDependentParams (T3.19).
    engine_.setDelayFeedback(delayParams_.feedback.load(std::memory_order_relaxed));
    engine_.setDelayMix(delayParams_.mix.load(std::memory_order_relaxed));

    // --- Delay type-specific ---
    // Digital
    engine_.setDelayDigitalEra(delayParams_.digitalEra.load(std::memory_order_relaxed));
    engine_.setDelayDigitalAge(delayParams_.digitalAge.load(std::memory_order_relaxed));
    engine_.setDelayDigitalLimiter(delayParams_.digitalLimiter.load(std::memory_order_relaxed));
    engine_.setDelayDigitalModDepth(delayParams_.digitalModDepth.load(std::memory_order_relaxed));
    engine_.setDelayDigitalModRate(delayParams_.digitalModRateHz.load(std::memory_order_relaxed));
    engine_.setDelayDigitalModWaveform(delayParams_.digitalModWaveform.load(std::memory_order_relaxed));
    engine_.setDelayDigitalWidth(delayParams_.digitalWidth.load(std::memory_order_relaxed));
    engine_.setDelayDigitalWavefoldAmount(delayParams_.digitalWavefoldAmt.load(std::memory_order_relaxed));
    engine_.setDelayDigitalWavefoldModel(delayParams_.digitalWavefoldModel.load(std::memory_order_relaxed));
    engine_.setDelayDigitalWavefoldSymmetry(delayParams_.digitalWavefoldSym.load(std::memory_order_relaxed));
    // Tape
    engine_.setDelayTapeMotorInertia(delayParams_.tapeInertiaMs.load(std::memory_order_relaxed));
    engine_.setDelayTapeWear(delayParams_.tapeWear.load(std::memory_order_relaxed));
    engine_.setDelayTapeSaturation(delayParams_.tapeSaturation.load(std::memory_order_relaxed));
    engine_.setDelayTapeAge(delayParams_.tapeAge.load(std::memory_order_relaxed));
    engine_.setDelayTapeSpliceEnabled(delayParams_.tapeSpliceEnabled.load(std::memory_order_relaxed));
    engine_.setDelayTapeSpliceIntensity(delayParams_.tapeSpliceIntensity.load(std::memory_order_relaxed));
    engine_.setDelayTapeHeadEnabled(0, delayParams_.tapeHead1Enabled.load(std::memory_order_relaxed));
    engine_.setDelayTapeHeadLevel(0, delayParams_.tapeHead1Level.load(std::memory_order_relaxed));
    engine_.setDelayTapeHeadPan(0, delayParams_.tapeHead1Pan.load(std::memory_order_relaxed));
    engine_.setDelayTapeHeadEnabled(1, delayParams_.tapeHead2Enabled.load(std::memory_order_relaxed));
    engine_.setDelayTapeHeadLevel(1, delayParams_.tapeHead2Level.load(std::memory_order_relaxed));
    engine_.setDelayTapeHeadPan(1, delayParams_.tapeHead2Pan.load(std::memory_order_relaxed));
    engine_.setDelayTapeHeadEnabled(2, delayParams_.tapeHead3Enabled.load(std::memory_order_relaxed));
    engine_.setDelayTapeHeadLevel(2, delayParams_.tapeHead3Level.load(std::memory_order_relaxed));
    engine_.setDelayTapeHeadPan(2, delayParams_.tapeHead3Pan.load(std::memory_order_relaxed));
    // Granular
    engine_.setDelayGranularSize(delayParams_.granularSizeMs.load(std::memory_order_relaxed));
    engine_.setDelayGranularDensity(delayParams_.granularDensity.load(std::memory_order_relaxed));
    engine_.setDelayGranularPitch(delayParams_.granularPitch.load(std::memory_order_relaxed));
    engine_.setDelayGranularPitchSpray(delayParams_.granularPitchSpray.load(std::memory_order_relaxed));
    engine_.setDelayGranularPitchQuant(delayParams_.granularPitchQuant.load(std::memory_order_relaxed));
    engine_.setDelayGranularPositionSpray(delayParams_.granularPosSpray.load(std::memory_order_relaxed));
    engine_.setDelayGranularReverseProb(delayParams_.granularReverseProb.load(std::memory_order_relaxed));
    engine_.setDelayGranularPanSpray(delayParams_.granularPanSpray.load(std::memory_order_relaxed));
    engine_.setDelayGranularJitter(delayParams_.granularJitter.load(std::memory_order_relaxed));
    engine_.setDelayGranularTexture(delayParams_.granularTexture.load(std::memory_order_relaxed));
    engine_.setDelayGranularWidth(delayParams_.granularWidth.load(std::memory_order_relaxed));
    engine_.setDelayGranularEnvelope(delayParams_.granularEnvelope.load(std::memory_order_relaxed));
    engine_.setDelayGranularFreeze(delayParams_.granularFreeze.load(std::memory_order_relaxed));
    // Spectral
    engine_.setDelaySpectralFFTSize(delayParams_.spectralFFTSize.load(std::memory_order_relaxed));
    engine_.setDelaySpectralSpread(delayParams_.spectralSpreadMs.load(std::memory_order_relaxed));
    engine_.setDelaySpectralDirection(delayParams_.spectralDirection.load(std::memory_order_relaxed));
    engine_.setDelaySpectralCurve(delayParams_.spectralCurve.load(std::memory_order_relaxed));
    engine_.setDelaySpectralTilt(delayParams_.spectralTilt.load(std::memory_order_relaxed));
    engine_.setDelaySpectralDiffusion(delayParams_.spectralDiffusion.load(std::memory_order_relaxed));
    engine_.setDelaySpectralWidth(delayParams_.spectralWidth.load(std::memory_order_relaxed));
    engine_.setDelaySpectralFreeze(delayParams_.spectralFreeze.load(std::memory_order_relaxed));
    // PingPong
    engine_.setDelayPingPongRatio(delayParams_.pingPongRatio.load(std::memory_order_relaxed));
    engine_.setDelayPingPongCrossFeed(delayParams_.pingPongCrossFeed.load(std::memory_order_relaxed));
    engine_.setDelayPingPongWidth(delayParams_.pingPongWidth.load(std::memory_order_relaxed));
    engine_.setDelayPingPongModDepth(delayParams_.pingPongModDepth.load(std::memory_order_relaxed));
    engine_.setDelayPingPongModRate(delayParams_.pingPongModRateHz.load(std::memory_order_relaxed));
}

/// Apply the reverb slot.
void Processor::applyReverbParams() {
    using namespace Krate::DSP;

    // --- Reverb ---
    {
        ReverbParams rp;
        rp.roomSize = reverbParams_.size.load(std::memory_order_relaxed);
        rp.damping = reverbParams_.damping.load(std::memory_order_relaxed);
        rp.width = reverbParams_.width.load(std::memory_order_relaxed);
        rp.mix = reverbParams_.mix.load(std::memory_order_relaxed);
        rp.preDelayMs = reverbParams_.preDelayMs.load(std::memory_order_relaxed);
        rp.diffusion = reverbParams_.diffusion.load(std::memory_order_relaxed);
        rp.freeze = reverbParams_.freeze.load(std::memory_order_relaxed);
        rp.modRate = reverbParams_.modRateHz.load(std::memory_order_relaxed);
        rp.modDepth = reverbParams_.modDepth.load(std::memory_order_relaxed);
        engine_.setReverbParams(rp);
    }
    engine_.setReverbType(reverbParams_.reverbType.load(std::memory_order_relaxed));
}

/// Apply the phaser, flanger and chorus.
void Processor::applyModulationEffectParams() {
    using namespace Krate::DSP;

    // --- Phaser ---
    engine_.setPhaserRate(phaserParams_.rateHz.load(std::memory_order_relaxed));
    engine_.setPhaserDepth(phaserParams_.depth.load(std::memory_order_relaxed));
    engine_.setPhaserFeedback(phaserParams_.feedback.load(std::memory_order_relaxed));
    engine_.setPhaserMix(phaserParams_.mix.load(std::memory_order_relaxed));
    engine_.setPhaserStages(phaserStagesFromIndex(
        phaserParams_.stages.load(std::memory_order_relaxed)));
    engine_.setPhaserCenterFrequency(phaserParams_.centerFreqHz.load(std::memory_order_relaxed));
    engine_.setPhaserStereoSpread(phaserParams_.stereoSpread.load(std::memory_order_relaxed));
    engine_.setPhaserWaveform(phaserParams_.waveform.load(std::memory_order_relaxed));
    engine_.setPhaserTempoSync(phaserParams_.sync.load(std::memory_order_relaxed));
    {
        auto mapping = getNoteValueFromDropdown(
            phaserParams_.noteValue.load(std::memory_order_relaxed));
        engine_.setPhaserNoteValue(mapping.note, mapping.modifier);
    }

    // --- Flanger ---
    // Re-applied from the atomics every block, like every other effect. Driving
    // the DSP only from live change-points left it at reset defaults after a
    // preset load, since applyPresetSnapshot() resets the engine. The
    // atomics are already denormalized and clamped by handleFlangerParamChange,
    // so nothing is rescaled here.
    {
        auto& flanger = engine_.effectsChain().flanger();
        flanger.setRate(flangerParams_.rateHz.load(std::memory_order_relaxed));
        flanger.setDepth(flangerParams_.depth.load(std::memory_order_relaxed));
        flanger.setFeedback(flangerParams_.feedback.load(std::memory_order_relaxed));
        flanger.setMix(flangerParams_.mix.load(std::memory_order_relaxed));
        flanger.setStereoSpread(flangerParams_.stereoSpread.load(std::memory_order_relaxed));
        flanger.setWaveform(static_cast<Krate::DSP::Waveform>(
            flangerParams_.waveform.load(std::memory_order_relaxed)));
        flanger.setTempoSync(flangerParams_.sync.load(std::memory_order_relaxed));
        auto mapping = getNoteValueFromDropdown(
            flangerParams_.noteValue.load(std::memory_order_relaxed));
        flanger.setNoteValue(mapping.note, mapping.modifier);
    }

    // --- Chorus ---
    {
        auto& chorus = engine_.effectsChain().chorus();
        chorus.setRate(chorusParams_.rateHz.load(std::memory_order_relaxed));
        chorus.setDepth(chorusParams_.depth.load(std::memory_order_relaxed));
        chorus.setFeedback(chorusParams_.feedback.load(std::memory_order_relaxed));
        chorus.setMix(chorusParams_.mix.load(std::memory_order_relaxed));
        chorus.setStereoSpread(chorusParams_.stereoSpread.load(std::memory_order_relaxed));
        chorus.setVoices(chorusParams_.voices.load(std::memory_order_relaxed));
        chorus.setWaveform(static_cast<Krate::DSP::Waveform>(
            chorusParams_.waveform.load(std::memory_order_relaxed)));
        chorus.setTempoSync(chorusParams_.sync.load(std::memory_order_relaxed));
        auto mapping = getNoteValueFromDropdown(
            chorusParams_.noteValue.load(std::memory_order_relaxed));
        chorus.setNoteValue(mapping.note, mapping.modifier);
    }
}

/// Apply the harmonizer.
void Processor::applyHarmonizerParams() {
    using namespace Krate::DSP;

    // --- Harmonizer ---
    engine_.setHarmonizerEnabled(harmonizerEnabled_.load(std::memory_order_relaxed));
    engine_.setHarmonizerHarmonyMode(harmonizerParams_.harmonyMode.load(std::memory_order_relaxed));
    engine_.setHarmonizerKey(harmonizerParams_.key.load(std::memory_order_relaxed));
    engine_.setHarmonizerScale(harmonizerParams_.scale.load(std::memory_order_relaxed));
    engine_.setHarmonizerPitchShiftMode(harmonizerParams_.pitchShiftMode.load(std::memory_order_relaxed));
    engine_.setHarmonizerFormantPreserve(harmonizerParams_.formantPreserve.load(std::memory_order_relaxed));
    engine_.setHarmonizerNumVoices(harmonizerParams_.numVoices.load(std::memory_order_relaxed));
    engine_.setHarmonizerDryLevel(harmonizerParams_.dryLevelDb.load(std::memory_order_relaxed));
    engine_.setHarmonizerWetLevel(harmonizerParams_.wetLevelDb.load(std::memory_order_relaxed));
    for (int v = 0; v < 4; ++v) {
        auto vi = static_cast<size_t>(v);
        engine_.setHarmonizerVoiceInterval(v,
            harmonizerParams_.voiceInterval[vi].load(std::memory_order_relaxed));
        engine_.setHarmonizerVoiceLevel(v,
            harmonizerParams_.voiceLevelDb[vi].load(std::memory_order_relaxed));
        engine_.setHarmonizerVoicePan(v,
            harmonizerParams_.voicePan[vi].load(std::memory_order_relaxed));
        engine_.setHarmonizerVoiceDelay(v,
            harmonizerParams_.voiceDelayMs[vi].load(std::memory_order_relaxed));
        engine_.setHarmonizerVoiceDetune(v,
            harmonizerParams_.voiceDetuneCents[vi].load(std::memory_order_relaxed));
    }
}

/// Apply macros, rungler, settings, mono mode and the four follower sources.
void Processor::applyAuxModSourceParams() {
    using namespace Krate::DSP;

    // --- Macros --- (Macro 1 follows the mod wheel while the wheel owns it)
    for (int i = 0; i < 4; ++i) {
        engine_.setMacroValue(static_cast<size_t>(i),
            (i == 0 && modWheelOwnsMacro1_) ? modWheelValue_
                                            : macroParams_.values[i].load(std::memory_order_relaxed));
    }

    // --- Rungler ---
    engine_.setRunglerOsc1Freq(runglerParams_.osc1FreqHz.load(std::memory_order_relaxed));
    engine_.setRunglerOsc2Freq(runglerParams_.osc2FreqHz.load(std::memory_order_relaxed));
    engine_.setRunglerDepth(runglerParams_.depth.load(std::memory_order_relaxed));
    engine_.setRunglerFilter(runglerParams_.filter.load(std::memory_order_relaxed));
    engine_.setRunglerBits(static_cast<size_t>(runglerParams_.bits.load(std::memory_order_relaxed)));
    engine_.setRunglerLoopMode(runglerParams_.loopMode.load(std::memory_order_relaxed));

    // --- Settings ---
    engine_.setPitchBendRange(settingsParams_.pitchBendRangeSemitones.load(std::memory_order_relaxed));
    engine_.setVelocityCurve(static_cast<Krate::DSP::VelocityCurve>(
        settingsParams_.velocityCurve.load(std::memory_order_relaxed)));
    engine_.setTuningReference(settingsParams_.tuningReferenceHz.load(std::memory_order_relaxed));
    engine_.setAllocationMode(static_cast<Krate::DSP::AllocationMode>(
        settingsParams_.voiceAllocMode.load(std::memory_order_relaxed)));
    engine_.setStealMode(static_cast<Krate::DSP::StealMode>(
        settingsParams_.voiceStealMode.load(std::memory_order_relaxed)));
    engine_.setGainCompensationEnabled(settingsParams_.gainCompensation.load(std::memory_order_relaxed));

    // --- Mono Mode ---
    engine_.setMonoPriority(static_cast<MonoMode>(
        monoModeParams_.priority.load(std::memory_order_relaxed)));
    engine_.setLegato(monoModeParams_.legato.load(std::memory_order_relaxed));
    engine_.setMonoPortamentoTime(monoModeParams_.portamentoTimeMs.load(std::memory_order_relaxed));
    engine_.setPortamentoMode(static_cast<PortaMode>(
        monoModeParams_.portaMode.load(std::memory_order_relaxed)));

    // --- Env Follower ---
    engine_.setEnvFollowerSensitivity(envFollowerParams_.sensitivity.load(std::memory_order_relaxed));
    engine_.setEnvFollowerAttack(envFollowerParams_.attackMs.load(std::memory_order_relaxed));
    engine_.setEnvFollowerRelease(envFollowerParams_.releaseMs.load(std::memory_order_relaxed));

    // --- Sample & Hold --- (the rate depends on the tempo: applyTempoDependentParams, T3.19)
    engine_.setSampleHoldSlew(sampleHoldParams_.slewMs.load(std::memory_order_relaxed));

    // --- Random --- (the rate depends on the tempo: applyTempoDependentParams, T3.19)
    engine_.setRandomSmoothness(randomParams_.smoothness.load(std::memory_order_relaxed));

    // --- Pitch Follower ---
    engine_.setPitchFollowerMinHz(pitchFollowerParams_.minHz.load(std::memory_order_relaxed));
    engine_.setPitchFollowerMaxHz(pitchFollowerParams_.maxHz.load(std::memory_order_relaxed));
    engine_.setPitchFollowerConfidence(pitchFollowerParams_.confidence.load(std::memory_order_relaxed));
    engine_.setPitchFollowerTrackingSpeed(pitchFollowerParams_.speedMs.load(std::memory_order_relaxed));

    // --- Transient ---
    engine_.setTransientSensitivity(transientParams_.sensitivity.load(std::memory_order_relaxed));
    engine_.setTransientAttack(transientParams_.attackMs.load(std::memory_order_relaxed));
    engine_.setTransientDecay(transientParams_.decayMs.load(std::memory_order_relaxed));
}

/// Apply the arpeggiator and all of its lanes.
void Processor::applyArpParams() {
    using namespace Krate::DSP;

    // --- Arpeggiator (FR-009) ---
    // IMPORTANT: Only call setters when the value actually changes.
    // Several ArpeggiatorCore setters (setMode, setRetrigger) reset internal
    // state (step index, swing counter). Calling them unconditionally every
    // block would prevent the arp from ever advancing past step 0.
    {
        const auto modeInt = arpParams_.mode.load(std::memory_order_relaxed);
        const auto mode = static_cast<ArpMode>(modeInt);
        if (mode != prevArpMode_) {
            arpCore_.setMode(mode);
            prevArpMode_ = mode;
        }
    }
    {
        const auto octaveMode = static_cast<OctaveMode>(
            arpParams_.octaveMode.load(std::memory_order_relaxed));
        if (octaveMode != prevArpOctaveMode_) {
            arpCore_.setOctaveMode(octaveMode);
            prevArpOctaveMode_ = octaveMode;
        }
    }
    {
        const auto noteValue = arpParams_.noteValue.load(std::memory_order_relaxed);
        if (noteValue != prevArpNoteValue_) {
            auto mapping = getNoteValueFromDropdown(noteValue);
            arpCore_.setNoteValue(mapping.note, mapping.modifier);
            prevArpNoteValue_ = noteValue;
        }
    }

    // While the arp runs, its modulated values (rate, gate, octave, swing,
    // spice) are applied by applyArpModOffsets (onParamsDelivered, onControlTick,
    // T3.21); when it is off the raw parameters apply here.
    const int arpOpModeParam = arpParams_.operatingMode.load(std::memory_order_relaxed);
    if (arpOpModeParam == kArpOff) {
        // Arp disabled: use raw params, no mod reads (FR-015)
        arpCore_.setTempoSync(arpParams_.tempoSync.load(std::memory_order_relaxed));
        arpCore_.setFreeRate(arpParams_.freeRate.load(std::memory_order_relaxed));
        arpCore_.setRateScale(1.0f);
        arpCore_.setGateLength(arpParams_.gateLength.load(std::memory_order_relaxed));
        {
            const auto octaveRange = arpParams_.octaveRange.load(std::memory_order_relaxed);
            if (octaveRange != prevArpOctaveRange_) {
                arpCore_.setOctaveRange(octaveRange);
                prevArpOctaveRange_ = octaveRange;
            }
        }
        arpCore_.setSwing(arpParams_.swing.load(std::memory_order_relaxed));
        arpCore_.setSpice(arpParams_.spice.load(std::memory_order_relaxed));
    }
    {
        const auto latchMode = static_cast<LatchMode>(
            arpParams_.latchMode.load(std::memory_order_relaxed));
        if (latchMode != prevArpLatchMode_) {
            arpCore_.setLatchMode(latchMode);
            prevArpLatchMode_ = latchMode;
        }
    }
    {
        const auto retrigger = static_cast<ArpRetriggerMode>(
            arpParams_.retrigger.load(std::memory_order_relaxed));
        if (retrigger != prevArpRetrigger_) {
            arpCore_.setRetrigger(retrigger);
            prevArpRetrigger_ = retrigger;
        }
    }
    // --- Velocity Lane (072-independent-lanes, US1) ---
    // Expand to max length before writing steps to prevent index clamping,
    // then set the actual length afterward.
    {
        const auto velLen = arpParams_.velocityLaneLength.load(std::memory_order_relaxed);
        arpCore_.velocityLane().setLength(kMaxArpSteps);
        for (int i = 0; i < kMaxArpSteps; ++i) {
            arpCore_.velocityLane().setStep(
                static_cast<size_t>(i),
                arpParams_.velocityLaneSteps[i].load(std::memory_order_relaxed));
        }
        arpCore_.velocityLane().setLength(static_cast<size_t>(velLen));
    }
    // --- Gate Lane (072-independent-lanes, US2) ---
    {
        const auto gateLen = arpParams_.gateLaneLength.load(std::memory_order_relaxed);
        arpCore_.gateLane().setLength(kMaxArpSteps);
        for (int i = 0; i < kMaxArpSteps; ++i) {
            arpCore_.gateLane().setStep(
                static_cast<size_t>(i),
                arpParams_.gateLaneSteps[i].load(std::memory_order_relaxed));
        }
        arpCore_.gateLane().setLength(static_cast<size_t>(gateLen));
    }
    // --- Pitch Lane (072-independent-lanes, US3) ---
    {
        const auto pitchLen = arpParams_.pitchLaneLength.load(std::memory_order_relaxed);
        arpCore_.pitchLane().setLength(kMaxArpSteps);
        for (int i = 0; i < kMaxArpSteps; ++i) {
            int val = std::clamp(
                arpParams_.pitchLaneSteps[i].load(std::memory_order_relaxed), -24, 24);
            arpCore_.pitchLane().setStep(
                static_cast<size_t>(i), static_cast<int8_t>(val));
        }
        arpCore_.pitchLane().setLength(static_cast<size_t>(pitchLen));
    }
    // --- Modifier Lane (073-per-step-mods) ---
    {
        const auto modLen = arpParams_.modifierLaneLength.load(std::memory_order_relaxed);
        arpCore_.modifierLane().setLength(kMaxArpSteps);  // Expand first (FR-031)
        for (int i = 0; i < kMaxArpSteps; ++i) {
            arpCore_.modifierLane().setStep(
                static_cast<size_t>(i),
                static_cast<uint8_t>(arpParams_.modifierLaneSteps[i].load(
                    std::memory_order_relaxed)));
        }
        arpCore_.modifierLane().setLength(static_cast<size_t>(modLen));  // Shrink to actual
    }
    arpCore_.setAccentVelocity(arpParams_.accentVelocity.load(std::memory_order_relaxed));
    arpCore_.setSlideTime(arpParams_.slideTime.load(std::memory_order_relaxed));
    // Slide time: the glide of arp slide steps, Poly and Mono (FR-034)
    engine_.setSlideTime(arpParams_.slideTime.load(std::memory_order_relaxed));
    // --- Ratchet Lane (074-ratcheting, FR-035) ---
    {
        const auto ratchetLen = arpParams_.ratchetLaneLength.load(std::memory_order_relaxed);
        arpCore_.ratchetLane().setLength(kMaxArpSteps);  // Expand first
        for (int i = 0; i < kMaxArpSteps; ++i) {
            int val = std::clamp(
                arpParams_.ratchetLaneSteps[i].load(std::memory_order_relaxed), 1, 4);
            arpCore_.ratchetLane().setStep(
                static_cast<size_t>(i), static_cast<uint8_t>(val));
        }
        arpCore_.ratchetLane().setLength(static_cast<size_t>(ratchetLen));  // Shrink to actual
    }

    // --- Euclidean Timing (075-euclidean-timing) ---
    // Prescribed call order: steps -> hits -> rotation -> enabled (FR-032)
    arpCore_.setEuclideanSteps(
        arpParams_.euclideanSteps.load(std::memory_order_relaxed));
    arpCore_.setEuclideanHits(
        arpParams_.euclideanHits.load(std::memory_order_relaxed));
    arpCore_.setEuclideanRotation(
        arpParams_.euclideanRotation.load(std::memory_order_relaxed));
    arpCore_.setEuclideanEnabled(
        arpParams_.euclideanEnabled.load(std::memory_order_relaxed));

    // --- Condition Lane (076-conditional-trigs) ---
    {
        const auto condLen = arpParams_.conditionLaneLength.load(std::memory_order_relaxed);
        arpCore_.conditionLane().setLength(kMaxArpSteps);  // Expand first
        for (int i = 0; i < kMaxArpSteps; ++i) {
            int val = std::clamp(
                arpParams_.conditionLaneSteps[i].load(std::memory_order_relaxed), 0, 17);
            arpCore_.conditionLane().setStep(
                static_cast<size_t>(i), static_cast<uint8_t>(val));
        }
        arpCore_.conditionLane().setLength(static_cast<size_t>(condLen));  // Shrink to actual
    }
    arpCore_.setFillActive(arpParams_.fillToggle.load(std::memory_order_relaxed));

    // --- Dice & Humanize (077-spice-dice-humanize) ---
    // NOTE: setSpice() moved into arp-enabled mod block above (078-modulation-integration)
    // Dice trigger: consume rising edge (FR-036); onParamsDelivered rolls a host
    // point where it is delivered, this catches a trigger set outside process().
    consumeDiceTrigger();
    arpCore_.setHumanize(arpParams_.humanize.load(std::memory_order_relaxed));

    // --- Ratchet Swing (078-ratchet-swing) ---
    arpCore_.setRatchetSwing(arpParams_.ratchetSwing.load(std::memory_order_relaxed));

    // --- Scale Mode (084-arp-scale-mode) ---
    // These setters do NOT reset arp state, so they can be called unconditionally every block.
    {
        const auto scaleType = static_cast<Krate::DSP::ScaleType>(
            arpParams_.scaleType.load(std::memory_order_relaxed));
        arpCore_.setScaleType(scaleType);
    }
    {
        const auto rootNote = arpParams_.rootNote.load(std::memory_order_relaxed);
        arpCore_.setRootNote(rootNote);
    }
    {
        const auto quantize = arpParams_.scaleQuantizeInput.load(std::memory_order_relaxed);
        arpCore_.setScaleQuantizeInput(quantize);
    }

    // --- Chord Lane (arp-chord-lane) ---
    {
        const auto chordLen = arpParams_.chordLaneLength.load(std::memory_order_relaxed);
        arpCore_.chordLane().setLength(kMaxArpSteps);  // Expand first
        for (int i = 0; i < kMaxArpSteps; ++i) {
            int val = std::clamp(
                arpParams_.chordLaneSteps[i].load(std::memory_order_relaxed), 0, 4);
            arpCore_.chordLane().setStep(
                static_cast<size_t>(i), static_cast<uint8_t>(val));
        }
        arpCore_.chordLane().setLength(static_cast<size_t>(chordLen));  // Shrink to actual
    }
    {
        const auto invLen = arpParams_.inversionLaneLength.load(std::memory_order_relaxed);
        arpCore_.inversionLane().setLength(kMaxArpSteps);  // Expand first
        for (int i = 0; i < kMaxArpSteps; ++i) {
            int val = std::clamp(
                arpParams_.inversionLaneSteps[i].load(std::memory_order_relaxed), 0, 3);
            arpCore_.inversionLane().setStep(
                static_cast<size_t>(i), static_cast<uint8_t>(val));
        }
        arpCore_.inversionLane().setLength(static_cast<size_t>(invLen));  // Shrink to actual
    }
    arpCore_.setVoicingMode(static_cast<Krate::DSP::VoicingMode>(
        arpParams_.voicingMode.load(std::memory_order_relaxed)));

    // Per-lane speed multipliers
    arpCore_.setLaneSpeed(0, arpParams_.velocityLaneSpeed.load(std::memory_order_relaxed));
    arpCore_.setLaneSpeed(1, arpParams_.gateLaneSpeed.load(std::memory_order_relaxed));
    arpCore_.setLaneSpeed(2, arpParams_.pitchLaneSpeed.load(std::memory_order_relaxed));
    arpCore_.setLaneSpeed(3, arpParams_.modifierLaneSpeed.load(std::memory_order_relaxed));
    arpCore_.setLaneSpeed(4, arpParams_.ratchetLaneSpeed.load(std::memory_order_relaxed));
    arpCore_.setLaneSpeed(5, arpParams_.conditionLaneSpeed.load(std::memory_order_relaxed));
    arpCore_.setLaneSpeed(6, arpParams_.chordLaneSpeed.load(std::memory_order_relaxed));
    arpCore_.setLaneSpeed(7, arpParams_.inversionLaneSpeed.load(std::memory_order_relaxed));

    // FR-017: setEnabled() LAST -- cleanup note-offs depend on all other params
    arpCore_.setEnabled(arpOpModeParam != kArpOff);
}

/// The arp's modulation offsets (078-modulation-integration), applied to the
/// running arp where parameters are delivered and, while a global route targets
/// an arp destination, at every controller tick (onControlTick, T3.21).
void Processor::applyArpModOffsets() {
    using namespace Krate::DSP;

    // --- Arp Modulation (078-modulation-integration) ---
    // Read mod offsets and apply to arp parameters when arp is running (FR-015).
    {
        const float rateOffset = engine_.getGlobalModOffset(
            RuinaeModDest::ArpRate);
        const float gateOffset = engine_.getGlobalModOffset(
            RuinaeModDest::ArpGateLength);
        const float octaveOffset = engine_.getGlobalModOffset(
            RuinaeModDest::ArpOctaveRange);
        const float swingOffset = engine_.getGlobalModOffset(
            RuinaeModDest::ArpSwing);
        const float spiceOffset = engine_.getGlobalModOffset(
            RuinaeModDest::ArpSpice);

        // --- Rate modulation (FR-008, FR-014) ---
        const bool tempoSync = arpParams_.tempoSync.load(std::memory_order_relaxed);
        const float baseRate = arpParams_.freeRate.load(std::memory_order_relaxed);

        arpCore_.setTempoSync(tempoSync);
        if (tempoSync) {
            // Tempo sync: the offset scales the synced step and the arp stays
            // on the host grid (R-049).
            arpCore_.setFreeRate(baseRate);
            arpCore_.setRateScale(1.0f + 0.5f * rateOffset);
        } else {
            arpCore_.setRateScale(1.0f);
            const float effectiveRate = std::clamp(
                baseRate * (1.0f + 0.5f * rateOffset), 0.5f, 50.0f);
            arpCore_.setFreeRate(effectiveRate);
        }

        // --- Gate length modulation (FR-009) ---
        {
            const float baseGate = arpParams_.gateLength.load(std::memory_order_relaxed);
            const float effectiveGate = std::clamp(
                baseGate + 100.0f * gateOffset, 1.0f, 200.0f);
            arpCore_.setGateLength(effectiveGate);
        }

        // --- Octave range modulation (FR-010, 078-modulation-integration) ---
        // Integer destination: rounded to nearest integer, +/-3 octaves, clamped [1, 4].
        // prevArpOctaveRange_ tracks the EFFECTIVE (modulated) value, not the raw base.
        {
            const int baseOctave = arpParams_.octaveRange.load(std::memory_order_relaxed);
            const int effectiveOctave = std::clamp(
                baseOctave + static_cast<int>(std::round(3.0f * octaveOffset)),
                1, 4);
            if (effectiveOctave != prevArpOctaveRange_) {
                arpCore_.setOctaveRange(effectiveOctave);
                prevArpOctaveRange_ = effectiveOctave;
            }
        }

        // --- Swing modulation (FR-011, 078-modulation-integration) ---
        // Additive +/-50 points, clamped [0, 75]%.
        // setSwing() takes 0-75 percent as-is, NOT normalized 0-1
        {
            const float baseSwing = arpParams_.swing.load(std::memory_order_relaxed);
            const float effectiveSwing = std::clamp(
                baseSwing + 50.0f * swingOffset, 0.0f, 75.0f);
            arpCore_.setSwing(effectiveSwing);
        }

        // --- Spice modulation (FR-012, 078-modulation-integration) ---
        // Bipolar additive: effectiveSpice = baseSpice + offset, clamped [0, 1]
        {
            const float baseSpice = arpParams_.spice.load(std::memory_order_relaxed);
            const float effectiveSpice = std::clamp(
                baseSpice + spiceOffset, 0.0f, 1.0f);
            arpCore_.setSpice(effectiveSpice);
        }
    }
}

} // namespace Ruinae
