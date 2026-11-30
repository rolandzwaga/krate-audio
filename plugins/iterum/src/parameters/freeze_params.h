#pragma once

// ==============================================================================
// Freeze Mode Parameters
// ==============================================================================
// Parameter pack for Freeze Mode (spec 031) and Pattern Freeze (spec 069)
// ID Range: 1000-1099
// ==============================================================================

#include "plugin_ids.h"
#include "controller/parameter_helpers.h"
#include "parameters/param_display.h"
#include "parameters/note_value_ui.h"
#include "pluginterfaces/base/ftypes.h"
#include "pluginterfaces/base/ustring.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "public.sdk/source/vst/vstparameters.h"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include "base/source/fstreamer.h"

#include <krate/dsp/core/pattern_freeze_types.h>

#include <algorithm>
#include <atomic>
#include <cmath>

namespace Iterum {

// ==============================================================================
// Parameter Storage
// ==============================================================================

struct FreezeParams {
    // Dry/Wet Mix (shared by all pattern types)
    std::atomic<float> dryWet{1.0f};             // 0-1 (fresh default 100 %: design 3.3)

    // Pattern Freeze parameters (spec 069)
    std::atomic<int> patternType{static_cast<int>(Krate::DSP::kDefaultPatternType)};
    std::atomic<float> sliceLengthMs{Krate::DSP::PatternFreezeConstants::kDefaultSliceLengthMs};
    std::atomic<int> sliceMode{static_cast<int>(Krate::DSP::kDefaultSliceMode)};

    std::atomic<int> euclideanSteps{Krate::DSP::PatternFreezeConstants::kDefaultEuclideanSteps};
    std::atomic<int> euclideanHits{Krate::DSP::PatternFreezeConstants::kDefaultEuclideanHits};
    std::atomic<int> euclideanRotation{Krate::DSP::PatternFreezeConstants::kDefaultEuclideanRotation};
    std::atomic<int> patternRate{Parameters::kNoteValueDefaultIndex};

    std::atomic<float> granularDensity{Krate::DSP::PatternFreezeConstants::kDefaultGranularDensityHz};
    std::atomic<float> granularPositionJitter{Krate::DSP::PatternFreezeConstants::kDefaultPositionJitter};
    std::atomic<float> granularSizeJitter{Krate::DSP::PatternFreezeConstants::kDefaultSizeJitter};
    std::atomic<float> granularGrainSize{Krate::DSP::PatternFreezeConstants::kDefaultGranularGrainSizeMs};

    std::atomic<int> droneVoiceCount{Krate::DSP::PatternFreezeConstants::kDefaultDroneVoices};
    std::atomic<int> droneInterval{static_cast<int>(Krate::DSP::kDefaultPitchInterval)};
    std::atomic<float> droneDrift{Krate::DSP::PatternFreezeConstants::kDefaultDroneDrift};
    std::atomic<float> droneDriftRate{Krate::DSP::PatternFreezeConstants::kDefaultDroneDriftRateHz};

    std::atomic<int> noiseColor{static_cast<int>(Krate::DSP::kDefaultNoiseColor)};
    std::atomic<int> noiseBurstRate{Parameters::kNoteValueDefaultIndex};
    std::atomic<int> noiseFilterType{0};
    std::atomic<float> noiseFilterCutoff{Krate::DSP::PatternFreezeConstants::kDefaultNoiseFilterCutoffHz};
    std::atomic<float> noiseFilterSweep{Krate::DSP::PatternFreezeConstants::kDefaultNoiseFilterSweep};

    std::atomic<float> envelopeAttackMs{Krate::DSP::PatternFreezeConstants::kDefaultEnvelopeAttackMs};
    std::atomic<float> envelopeReleaseMs{Krate::DSP::PatternFreezeConstants::kDefaultEnvelopeReleaseMs};
    std::atomic<int> envelopeShape{static_cast<int>(Krate::DSP::kDefaultEnvelopeShape)};

    // Capture parameters (specs/iterum-freeze/design.md 3.1; the state tail of 5.1)
    std::atomic<int> hold{0};                                                          // 0 Off, 1 On
    std::atomic<int> captureLength{static_cast<int>(Krate::DSP::kDefaultCaptureLength)};  // 0-3: 1/4 .. 2/1
    std::atomic<int> dryMode{static_cast<int>(Krate::DSP::kDefaultDryMode)};              // 0 Mix, 1 Insert

    // The normalized Hits and Rotation, not persisted: a Steps change recomputes both absolute values from them,
    // as the readout does (design 3.4)
    std::atomic<double> euclideanHitsNorm{
        static_cast<double>(Krate::DSP::PatternFreezeConstants::kDefaultEuclideanHits - 1) /
        static_cast<double>(Krate::DSP::PatternFreezeConstants::kDefaultEuclideanSteps - 1)};
    std::atomic<double> euclideanRotationNorm{0.0};
};

// ==============================================================================
// FreezeState: the saved fields, plain (state-path Phase 5)
// ==============================================================================
// What the component state holds for this mode, in FreezeParams' units. The one
// writer and reader (parameters/component_state.h) go through it.
struct FreezeState {
    float dryWet{1.0f};
    int patternType{static_cast<int>(Krate::DSP::kDefaultPatternType)};
    float sliceLengthMs{Krate::DSP::PatternFreezeConstants::kDefaultSliceLengthMs};
    int sliceMode{static_cast<int>(Krate::DSP::kDefaultSliceMode)};
    int euclideanSteps{Krate::DSP::PatternFreezeConstants::kDefaultEuclideanSteps};
    int euclideanHits{Krate::DSP::PatternFreezeConstants::kDefaultEuclideanHits};
    int euclideanRotation{Krate::DSP::PatternFreezeConstants::kDefaultEuclideanRotation};
    int patternRate{Parameters::kNoteValueDefaultIndex};
    float granularDensity{Krate::DSP::PatternFreezeConstants::kDefaultGranularDensityHz};
    float granularPositionJitter{Krate::DSP::PatternFreezeConstants::kDefaultPositionJitter};
    float granularSizeJitter{Krate::DSP::PatternFreezeConstants::kDefaultSizeJitter};
    float granularGrainSize{Krate::DSP::PatternFreezeConstants::kDefaultGranularGrainSizeMs};
    int droneVoiceCount{Krate::DSP::PatternFreezeConstants::kDefaultDroneVoices};
    int droneInterval{static_cast<int>(Krate::DSP::kDefaultPitchInterval)};
    float droneDrift{Krate::DSP::PatternFreezeConstants::kDefaultDroneDrift};
    float droneDriftRate{Krate::DSP::PatternFreezeConstants::kDefaultDroneDriftRateHz};
    int noiseColor{static_cast<int>(Krate::DSP::kDefaultNoiseColor)};
    int noiseBurstRate{Parameters::kNoteValueDefaultIndex};
    int noiseFilterType{0};
    float noiseFilterCutoff{Krate::DSP::PatternFreezeConstants::kDefaultNoiseFilterCutoffHz};
    float noiseFilterSweep{Krate::DSP::PatternFreezeConstants::kDefaultNoiseFilterSweep};
    float envelopeAttackMs{Krate::DSP::PatternFreezeConstants::kDefaultEnvelopeAttackMs};
    float envelopeReleaseMs{Krate::DSP::PatternFreezeConstants::kDefaultEnvelopeReleaseMs};
    int envelopeShape{static_cast<int>(Krate::DSP::kDefaultEnvelopeShape)};
    int hold{0};
    int captureLength{static_cast<int>(Krate::DSP::kDefaultCaptureLength)};
    int dryMode{static_cast<int>(Krate::DSP::kDefaultDryMode)};
};

/// The saved fields of @p params.
inline FreezeState toFreezeState(const FreezeParams& params) {
    FreezeState s;
    s.dryWet = params.dryWet.load(std::memory_order_relaxed);
    s.patternType = params.patternType.load(std::memory_order_relaxed);
    s.sliceLengthMs = params.sliceLengthMs.load(std::memory_order_relaxed);
    s.sliceMode = params.sliceMode.load(std::memory_order_relaxed);
    s.euclideanSteps = params.euclideanSteps.load(std::memory_order_relaxed);
    s.euclideanHits = params.euclideanHits.load(std::memory_order_relaxed);
    s.euclideanRotation = params.euclideanRotation.load(std::memory_order_relaxed);
    s.patternRate = params.patternRate.load(std::memory_order_relaxed);
    s.granularDensity = params.granularDensity.load(std::memory_order_relaxed);
    s.granularPositionJitter = params.granularPositionJitter.load(std::memory_order_relaxed);
    s.granularSizeJitter = params.granularSizeJitter.load(std::memory_order_relaxed);
    s.granularGrainSize = params.granularGrainSize.load(std::memory_order_relaxed);
    s.droneVoiceCount = params.droneVoiceCount.load(std::memory_order_relaxed);
    s.droneInterval = params.droneInterval.load(std::memory_order_relaxed);
    s.droneDrift = params.droneDrift.load(std::memory_order_relaxed);
    s.droneDriftRate = params.droneDriftRate.load(std::memory_order_relaxed);
    s.noiseColor = params.noiseColor.load(std::memory_order_relaxed);
    s.noiseBurstRate = params.noiseBurstRate.load(std::memory_order_relaxed);
    s.noiseFilterType = params.noiseFilterType.load(std::memory_order_relaxed);
    s.noiseFilterCutoff = params.noiseFilterCutoff.load(std::memory_order_relaxed);
    s.noiseFilterSweep = params.noiseFilterSweep.load(std::memory_order_relaxed);
    s.envelopeAttackMs = params.envelopeAttackMs.load(std::memory_order_relaxed);
    s.envelopeReleaseMs = params.envelopeReleaseMs.load(std::memory_order_relaxed);
    s.envelopeShape = params.envelopeShape.load(std::memory_order_relaxed);
    s.hold = params.hold.load(std::memory_order_relaxed);
    s.captureLength = params.captureLength.load(std::memory_order_relaxed);
    s.dryMode = params.dryMode.load(std::memory_order_relaxed);
    return s;
}

/// Stores @p s into @p params.
inline void applyFreezeState(const FreezeState& s, FreezeParams& params) {
    params.dryWet.store(s.dryWet, std::memory_order_relaxed);
    params.patternType.store(s.patternType, std::memory_order_relaxed);
    params.sliceLengthMs.store(s.sliceLengthMs, std::memory_order_relaxed);
    params.sliceMode.store(s.sliceMode, std::memory_order_relaxed);
    params.euclideanSteps.store(s.euclideanSteps, std::memory_order_relaxed);
    params.euclideanHits.store(s.euclideanHits, std::memory_order_relaxed);
    params.euclideanRotation.store(s.euclideanRotation, std::memory_order_relaxed);
    params.patternRate.store(s.patternRate, std::memory_order_relaxed);
    params.granularDensity.store(s.granularDensity, std::memory_order_relaxed);
    params.granularPositionJitter.store(s.granularPositionJitter, std::memory_order_relaxed);
    params.granularSizeJitter.store(s.granularSizeJitter, std::memory_order_relaxed);
    params.granularGrainSize.store(s.granularGrainSize, std::memory_order_relaxed);
    params.droneVoiceCount.store(s.droneVoiceCount, std::memory_order_relaxed);
    params.droneInterval.store(s.droneInterval, std::memory_order_relaxed);
    params.droneDrift.store(s.droneDrift, std::memory_order_relaxed);
    params.droneDriftRate.store(s.droneDriftRate, std::memory_order_relaxed);
    params.noiseColor.store(s.noiseColor, std::memory_order_relaxed);
    params.noiseBurstRate.store(s.noiseBurstRate, std::memory_order_relaxed);
    params.noiseFilterType.store(s.noiseFilterType, std::memory_order_relaxed);
    params.noiseFilterCutoff.store(s.noiseFilterCutoff, std::memory_order_relaxed);
    params.noiseFilterSweep.store(s.noiseFilterSweep, std::memory_order_relaxed);
    params.envelopeAttackMs.store(s.envelopeAttackMs, std::memory_order_relaxed);
    params.envelopeReleaseMs.store(s.envelopeReleaseMs, std::memory_order_relaxed);
    params.envelopeShape.store(s.envelopeShape, std::memory_order_relaxed);
    params.hold.store(s.hold, std::memory_order_relaxed);
    params.captureLength.store(s.captureLength, std::memory_order_relaxed);
    params.dryMode.store(s.dryMode, std::memory_order_relaxed);

    // The normalized Hits / Rotation a later Steps change recomputes from (design 3.4)
    const int steps = s.euclideanSteps;
    if (steps > 1) {
        params.euclideanHitsNorm.store(
            static_cast<double>(s.euclideanHits - 1) / static_cast<double>(steps - 1), std::memory_order_relaxed);
        params.euclideanRotationNorm.store(
            static_cast<double>(s.euclideanRotation) / static_cast<double>(steps - 1), std::memory_order_relaxed);
    }
}

// ==============================================================================
// Parameter Change Handler
// ==============================================================================

inline void handleFreezeParamChange(
    FreezeParams& params,
    Steinberg::Vst::ParamID id,
    Steinberg::Vst::ParamValue normalizedValue) {

    using namespace Steinberg;

    switch (id) {
        case kFreezeMixId:
            // 0-1
            params.dryWet.store(
                static_cast<float>(normalizedValue),
                std::memory_order_relaxed);
            break;

        // Pattern Freeze parameters (spec 069)
        case kFreezePatternTypeId:
            // 4 pattern types: Euclidean(0), GranularScatter(1), HarmonicDrones(2), NoiseBursts(3)
            // Normalized range is 0.0-1.0 for N items, formula: index = normalizedValue * (N-1) + 0.5
            params.patternType.store(
                static_cast<int>(normalizedValue * 3.0 + 0.5),
                std::memory_order_relaxed);
            break;

        case kFreezeSliceLengthId:
            params.sliceLengthMs.store(
                static_cast<float>(
                    Krate::DSP::PatternFreezeConstants::kMinSliceLengthMs +
                    normalizedValue * (Krate::DSP::PatternFreezeConstants::kMaxSliceLengthMs -
                                       Krate::DSP::PatternFreezeConstants::kMinSliceLengthMs)),
                std::memory_order_relaxed);
            break;

        case kFreezeSliceModeId:
            params.sliceMode.store(
                normalizedValue >= 0.5 ? 1 : 0,
                std::memory_order_relaxed);
            break;

        case kFreezeEuclideanStepsId: {
            const int steps = static_cast<int>(
                Krate::DSP::PatternFreezeConstants::kMinEuclideanSteps +
                normalizedValue * (Krate::DSP::PatternFreezeConstants::kMaxEuclideanSteps -
                                   Krate::DSP::PatternFreezeConstants::kMinEuclideanSteps) + 0.5);
            params.euclideanSteps.store(steps, std::memory_order_relaxed);
            // Hits and Rotation follow from their normalized values at the new Steps, as the readout shows them
            // (design 3.4)
            params.euclideanHits.store(
                static_cast<int>(1 + params.euclideanHitsNorm.load(std::memory_order_relaxed) * (steps - 1) + 0.5),
                std::memory_order_relaxed);
            params.euclideanRotation.store(
                static_cast<int>(params.euclideanRotationNorm.load(std::memory_order_relaxed) * (steps - 1) + 0.5),
                std::memory_order_relaxed);
            break;
        }

        case kFreezeEuclideanHitsId: {
            int steps = params.euclideanSteps.load(std::memory_order_relaxed);
            params.euclideanHitsNorm.store(normalizedValue, std::memory_order_relaxed);
            params.euclideanHits.store(
                static_cast<int>(1 + normalizedValue * (steps - 1) + 0.5),
                std::memory_order_relaxed);
            break;
        }

        case kFreezeEuclideanRotationId: {
            int steps = params.euclideanSteps.load(std::memory_order_relaxed);
            params.euclideanRotationNorm.store(normalizedValue, std::memory_order_relaxed);
            params.euclideanRotation.store(
                static_cast<int>(normalizedValue * (steps - 1) + 0.5),
                std::memory_order_relaxed);
            break;
        }

        case kFreezePatternRateId:
            params.patternRate.store(
                static_cast<int>(normalizedValue * (Parameters::kNoteValueDropdownCount - 1) + 0.5),
                std::memory_order_relaxed);
            break;

        case kFreezeGranularDensityId:
            params.granularDensity.store(
                static_cast<float>(
                    Krate::DSP::PatternFreezeConstants::kMinGranularDensityHz +
                    normalizedValue * (Krate::DSP::PatternFreezeConstants::kMaxGranularDensityHz -
                                       Krate::DSP::PatternFreezeConstants::kMinGranularDensityHz)),
                std::memory_order_relaxed);
            break;

        case kFreezeGranularPositionJitterId:
            params.granularPositionJitter.store(
                static_cast<float>(normalizedValue),
                std::memory_order_relaxed);
            break;

        case kFreezeGranularSizeJitterId:
            params.granularSizeJitter.store(
                static_cast<float>(normalizedValue),
                std::memory_order_relaxed);
            break;

        case kFreezeGranularGrainSizeId:
            params.granularGrainSize.store(
                static_cast<float>(
                    Krate::DSP::PatternFreezeConstants::kMinGranularGrainSizeMs +
                    normalizedValue * (Krate::DSP::PatternFreezeConstants::kMaxGranularGrainSizeMs -
                                       Krate::DSP::PatternFreezeConstants::kMinGranularGrainSizeMs)),
                std::memory_order_relaxed);
            break;

        case kFreezeDroneVoiceCountId:
            params.droneVoiceCount.store(
                static_cast<int>(
                    Krate::DSP::PatternFreezeConstants::kMinDroneVoices +
                    normalizedValue * (Krate::DSP::PatternFreezeConstants::kMaxDroneVoices -
                                       Krate::DSP::PatternFreezeConstants::kMinDroneVoices) + 0.5),
                std::memory_order_relaxed);
            break;

        case kFreezeDroneIntervalId:
            params.droneInterval.store(
                static_cast<int>(normalizedValue * 5.0 + 0.5),
                std::memory_order_relaxed);
            break;

        case kFreezeDroneDriftId:
            params.droneDrift.store(
                static_cast<float>(normalizedValue),
                std::memory_order_relaxed);
            break;

        case kFreezeDroneDriftRateId:
            params.droneDriftRate.store(
                static_cast<float>(
                    Krate::DSP::PatternFreezeConstants::kMinDroneDriftRateHz +
                    normalizedValue * (Krate::DSP::PatternFreezeConstants::kMaxDroneDriftRateHz -
                                       Krate::DSP::PatternFreezeConstants::kMinDroneDriftRateHz)),
                std::memory_order_relaxed);
            break;

        case kFreezeNoiseColorId:
            // 8 noise types: White, Pink, Brown, Blue, Violet, Grey, Velvet, Radio
            params.noiseColor.store(
                static_cast<int>(normalizedValue * 7.0 + 0.5),
                std::memory_order_relaxed);
            break;

        case kFreezeNoiseBurstRateId:
            params.noiseBurstRate.store(
                static_cast<int>(normalizedValue * (Parameters::kNoteValueDropdownCount - 1) + 0.5),
                std::memory_order_relaxed);
            break;

        case kFreezeNoiseFilterTypeId:
            params.noiseFilterType.store(
                static_cast<int>(normalizedValue * 2.0 + 0.5),
                std::memory_order_relaxed);
            break;

        case kFreezeNoiseFilterCutoffId:
            params.noiseFilterCutoff.store(
                static_cast<float>(20.0 * std::pow(1000.0, normalizedValue)),
                std::memory_order_relaxed);
            break;

        case kFreezeNoiseFilterSweepId:
            params.noiseFilterSweep.store(
                static_cast<float>(normalizedValue),
                std::memory_order_relaxed);
            break;

        case kFreezeEnvelopeAttackId:
            params.envelopeAttackMs.store(
                static_cast<float>(
                    Krate::DSP::PatternFreezeConstants::kMinEnvelopeAttackMs +
                    normalizedValue * (Krate::DSP::PatternFreezeConstants::kMaxEnvelopeAttackMs -
                                       Krate::DSP::PatternFreezeConstants::kMinEnvelopeAttackMs)),
                std::memory_order_relaxed);
            break;

        case kFreezeEnvelopeReleaseId:
            params.envelopeReleaseMs.store(
                static_cast<float>(
                    Krate::DSP::PatternFreezeConstants::kMinEnvelopeReleaseMs +
                    normalizedValue * (Krate::DSP::PatternFreezeConstants::kMaxEnvelopeReleaseMs -
                                       Krate::DSP::PatternFreezeConstants::kMinEnvelopeReleaseMs)),
                std::memory_order_relaxed);
            break;

        case kFreezeEnvelopeShapeId:
            params.envelopeShape.store(
                normalizedValue >= 0.5 ? 1 : 0,
                std::memory_order_relaxed);
            break;

        // Capture parameters (design 3.1)
        case kFreezeHoldId:
            params.hold.store(normalizedValue >= 0.5 ? 1 : 0, std::memory_order_relaxed);
            break;

        case kFreezeCaptureLengthId:
            params.captureLength.store(
                std::clamp(static_cast<int>(normalizedValue * (Krate::DSP::kCaptureLengthCount - 1) + 0.5), 0,
                           Krate::DSP::kCaptureLengthCount - 1),
                std::memory_order_relaxed);
            break;

        case kFreezeDryModeId:
            params.dryMode.store(normalizedValue >= 0.5 ? 1 : 0, std::memory_order_relaxed);
            break;
        default:
            break;
    }
}

// ==============================================================================
// Parameter Registration (for Controller)
// ==============================================================================

inline void registerFreezeParams(Steinberg::Vst::ParameterContainer& parameters) {
    using namespace Steinberg;
    using namespace Steinberg::Vst;

    // Dry/Wet Mix (0-100%)
    parameters.addParameter(
        STR16("Freeze Dry/Wet"),
        STR16("%"),
        0,
        1.0,  // default: 100% (design 3.3; Dry Mode Insert keeps the music going)
        ParameterInfo::kCanAutomate,
        kFreezeMixId);

    // ==========================================================================
    // Pattern Freeze Parameters (spec 069)
    // ==========================================================================

    // Pattern Type dropdown (Euclidean, Granular Scatter, Harmonic Drones, Noise Bursts)
    parameters.addParameter(createDropdownParameterWithDefault(
        STR16("Freeze Pattern Type"), kFreezePatternTypeId,
        0,  // default: Euclidean
        {STR16("Euclidean"), STR16("Granular Scatter"), STR16("Harmonic Drones"),
         STR16("Noise Bursts")}
    ));

    // Slice Length (10-2000ms)
    parameters.addParameter(
        STR16("Freeze Slice Length"),
        STR16("ms"),
        0,
        (Krate::DSP::PatternFreezeConstants::kDefaultSliceLengthMs -
         Krate::DSP::PatternFreezeConstants::kMinSliceLengthMs) /
        (Krate::DSP::PatternFreezeConstants::kMaxSliceLengthMs -
         Krate::DSP::PatternFreezeConstants::kMinSliceLengthMs),
        ParameterInfo::kCanAutomate,
        kFreezeSliceLengthId);

    // Slice Mode (Fixed/Variable)
    parameters.addParameter(createDropdownParameterWithDefault(
        STR16("Freeze Slice Mode"), kFreezeSliceModeId,
        0,  // default: Fixed
        {STR16("Fixed"), STR16("Variable")}
    ));

    // Euclidean Steps (2-32)
    parameters.addParameter(
        STR16("Freeze Euclidean Steps"),
        nullptr,
        30,  // stepCount: 30 steps (2-32 = 30 values)
        static_cast<ParamValue>(Krate::DSP::PatternFreezeConstants::kDefaultEuclideanSteps -
                                 Krate::DSP::PatternFreezeConstants::kMinEuclideanSteps) /
        static_cast<ParamValue>(Krate::DSP::PatternFreezeConstants::kMaxEuclideanSteps -
                                 Krate::DSP::PatternFreezeConstants::kMinEuclideanSteps),
        ParameterInfo::kCanAutomate,
        kFreezeEuclideanStepsId);

    // Euclidean Hits (1-steps)
    parameters.addParameter(
        STR16("Freeze Euclidean Hits"),
        nullptr,
        0,  // continuous - will be clamped to steps
        static_cast<ParamValue>(Krate::DSP::PatternFreezeConstants::kDefaultEuclideanHits - 1) /
        static_cast<ParamValue>(Krate::DSP::PatternFreezeConstants::kDefaultEuclideanSteps - 1),
        ParameterInfo::kCanAutomate,
        kFreezeEuclideanHitsId);

    // Euclidean Rotation (0-steps-1)
    parameters.addParameter(
        STR16("Freeze Euclidean Rotation"),
        nullptr,
        0,
        0,  // default: 0 rotation
        ParameterInfo::kCanAutomate,
        kFreezeEuclideanRotationId);

    // Pattern Rate (note value)
    parameters.addParameter(createNoteValueDropdown(
        STR16("Freeze Pattern Rate"), kFreezePatternRateId,
        Parameters::kNoteValueDropdownStrings,
        Parameters::kNoteValueDropdownCount,
        Parameters::kNoteValueDefaultIndex
    ));

    // Granular Density (1-50 Hz)
    parameters.addParameter(
        STR16("Freeze Granular Density"),
        STR16("Hz"),
        0,
        (Krate::DSP::PatternFreezeConstants::kDefaultGranularDensityHz -
         Krate::DSP::PatternFreezeConstants::kMinGranularDensityHz) /
        (Krate::DSP::PatternFreezeConstants::kMaxGranularDensityHz -
         Krate::DSP::PatternFreezeConstants::kMinGranularDensityHz),
        ParameterInfo::kCanAutomate,
        kFreezeGranularDensityId);

    // Granular Position Jitter (0-100%)
    parameters.addParameter(
        STR16("Freeze Position Jitter"),
        STR16("%"),
        0,
        Krate::DSP::PatternFreezeConstants::kDefaultPositionJitter,
        ParameterInfo::kCanAutomate,
        kFreezeGranularPositionJitterId);

    // Granular Size Jitter (0-100%)
    parameters.addParameter(
        STR16("Freeze Size Jitter"),
        STR16("%"),
        0,
        Krate::DSP::PatternFreezeConstants::kDefaultSizeJitter,
        ParameterInfo::kCanAutomate,
        kFreezeGranularSizeJitterId);

    // Granular Grain Size (10-500ms)
    parameters.addParameter(
        STR16("Freeze Grain Size"),
        STR16("ms"),
        0,
        (Krate::DSP::PatternFreezeConstants::kDefaultGranularGrainSizeMs -
         Krate::DSP::PatternFreezeConstants::kMinGranularGrainSizeMs) /
        (Krate::DSP::PatternFreezeConstants::kMaxGranularGrainSizeMs -
         Krate::DSP::PatternFreezeConstants::kMinGranularGrainSizeMs),
        ParameterInfo::kCanAutomate,
        kFreezeGranularGrainSizeId);

    // Drone Voice Count (1-4)
    parameters.addParameter(
        STR16("Freeze Drone Voices"),
        nullptr,
        3,  // stepCount: 3 (1-4 = 3 steps)
        static_cast<ParamValue>(Krate::DSP::PatternFreezeConstants::kDefaultDroneVoices -
                                 Krate::DSP::PatternFreezeConstants::kMinDroneVoices) /
        static_cast<ParamValue>(Krate::DSP::PatternFreezeConstants::kMaxDroneVoices -
                                 Krate::DSP::PatternFreezeConstants::kMinDroneVoices),
        ParameterInfo::kCanAutomate,
        kFreezeDroneVoiceCountId);

    // Drone Interval (pitch intervals)
    parameters.addParameter(createDropdownParameterWithDefault(
        STR16("Freeze Drone Interval"), kFreezeDroneIntervalId,
        5,  // default: Octave (index 5)
        {STR16("Unison"), STR16("Minor 3rd"), STR16("Major 3rd"),
         STR16("Perfect 4th"), STR16("Perfect 5th"), STR16("Octave")}
    ));

    // Drone Drift (0-100%)
    parameters.addParameter(
        STR16("Freeze Drone Drift"),
        STR16("%"),
        0,
        Krate::DSP::PatternFreezeConstants::kDefaultDroneDrift,
        ParameterInfo::kCanAutomate,
        kFreezeDroneDriftId);

    // Drone Drift Rate (0.1-2.0 Hz)
    parameters.addParameter(
        STR16("Freeze Drift Rate"),
        STR16("Hz"),
        0,
        (Krate::DSP::PatternFreezeConstants::kDefaultDroneDriftRateHz -
         Krate::DSP::PatternFreezeConstants::kMinDroneDriftRateHz) /
        (Krate::DSP::PatternFreezeConstants::kMaxDroneDriftRateHz -
         Krate::DSP::PatternFreezeConstants::kMinDroneDriftRateHz),
        ParameterInfo::kCanAutomate,
        kFreezeDroneDriftRateId);

    // Noise Color (8 types: White, Pink, Brown, Blue, Violet, Grey, Velvet, Radio)
    parameters.addParameter(createDropdownParameterWithDefault(
        STR16("Freeze Noise Color"), kFreezeNoiseColorId,
        1,  // default: Pink (index 1)
        {STR16("White"), STR16("Pink"), STR16("Brown"), STR16("Blue"),
         STR16("Violet"), STR16("Grey"), STR16("Velvet"), STR16("Radio")}
    ));

    // Noise Burst Rate (note value)
    parameters.addParameter(createNoteValueDropdown(
        STR16("Freeze Noise Burst Rate"), kFreezeNoiseBurstRateId,
        Parameters::kNoteValueDropdownStrings,
        Parameters::kNoteValueDropdownCount,
        Parameters::kNoteValueDefaultIndex
    ));

    // Noise Filter Type
    parameters.addParameter(createDropdownParameterWithDefault(
        STR16("Freeze Noise Filter Type"), kFreezeNoiseFilterTypeId,
        0,  // default: LowPass
        {STR16("LowPass"), STR16("HighPass"), STR16("BandPass")}
    ));

    // Noise Filter Cutoff (20-20000Hz)
    parameters.addParameter(
        STR16("Freeze Noise Filter Cutoff"),
        STR16("Hz"),
        0,
        std::log(Krate::DSP::PatternFreezeConstants::kDefaultNoiseFilterCutoffHz / 20.0f) /
        std::log(1000.0f),  // Log scale for frequency
        ParameterInfo::kCanAutomate,
        kFreezeNoiseFilterCutoffId);

    // Noise Filter Sweep (0-100%)
    parameters.addParameter(
        STR16("Freeze Noise Filter Sweep"),
        STR16("%"),
        0,
        Krate::DSP::PatternFreezeConstants::kDefaultNoiseFilterSweep,
        ParameterInfo::kCanAutomate,
        kFreezeNoiseFilterSweepId);

    // Envelope Attack (0-500ms)
    parameters.addParameter(
        STR16("Freeze Envelope Attack"),
        STR16("ms"),
        0,
        Krate::DSP::PatternFreezeConstants::kDefaultEnvelopeAttackMs /
        Krate::DSP::PatternFreezeConstants::kMaxEnvelopeAttackMs,
        ParameterInfo::kCanAutomate,
        kFreezeEnvelopeAttackId);

    // Envelope Release (0-2000ms)
    parameters.addParameter(
        STR16("Freeze Envelope Release"),
        STR16("ms"),
        0,
        Krate::DSP::PatternFreezeConstants::kDefaultEnvelopeReleaseMs /
        Krate::DSP::PatternFreezeConstants::kMaxEnvelopeReleaseMs,
        ParameterInfo::kCanAutomate,
        kFreezeEnvelopeReleaseId);

    // Envelope Shape (Linear/Exponential)
    parameters.addParameter(createDropdownParameterWithDefault(
        STR16("Freeze Envelope Shape"), kFreezeEnvelopeShapeId,
        0,  // default: Linear
        {STR16("Linear"), STR16("Exponential")}
    ));

    // ==========================================================================
    // Capture parameters (specs/iterum-freeze/design.md 3.1)
    // ==========================================================================

    // Hold: on/off toggle (automatable, so a controller mapping makes it momentary)
    parameters.addParameter(
        STR16("Freeze Hold"),
        nullptr,
        1,  // stepCount 1 = toggle
        0.0,  // default: Off
        ParameterInfo::kCanAutomate,
        kFreezeHoldId,
        0,
        STR16("Hold"));

    // Capture length: the capture cycle (1, 2, 4 or 8 beats)
    parameters.addParameter(createDropdownParameterWithDefault(
        STR16("Freeze Capture"), kFreezeCaptureLengthId,
        static_cast<Steinberg::int32>(Krate::DSP::kDefaultCaptureLength),  // default: 1/1
        {STR16("1/4"), STR16("1/2"), STR16("1/1"), STR16("2/1")}
    ));

    // Dry Mode: the mix law (Mix = crossfade, Insert = the dry is ducked only under a voice)
    parameters.addParameter(createDropdownParameterWithDefault(
        STR16("Freeze Dry Mode"), kFreezeDryModeId,
        static_cast<Steinberg::int32>(Krate::DSP::kDefaultDryMode),  // default: Insert
        {STR16("Mix"), STR16("Insert")}
    ));
}

// ==============================================================================
// Parameter Display Formatting (for Controller)
// ==============================================================================

// Every mapping below is the one handleFreezeParamChange applies (the processor's denormalisation), so a readout
// shows the value the DSP runs at. Hits and Rotation depend on the current Steps: @p stepsNormalized is the
// normalized kFreezeEuclideanStepsId the controller holds. The dropdowns (StringListParameter) return kResultFalse
// and are formatted by the base class.
inline Steinberg::tresult formatFreezeParam(
    Steinberg::Vst::ParamID id,
    Steinberg::Vst::ParamValue normalizedValue,
    Steinberg::Vst::String128 string,
    Steinberg::Vst::ParamValue stepsNormalized) {

    using namespace Steinberg;
    namespace C = Krate::DSP::PatternFreezeConstants;

    const auto linear = [normalizedValue](float lo, float hi) {
        return static_cast<float>(lo + normalizedValue * (hi - lo));
    };
    const auto steps = static_cast<int>(
        C::kMinEuclideanSteps + stepsNormalized * (C::kMaxEuclideanSteps - C::kMinEuclideanSteps) + 0.5);

    switch (id) {
        case kFreezeMixId:
        case kFreezeGranularPositionJitterId:
        case kFreezeGranularSizeJitterId:
        case kFreezeDroneDriftId:
        case kFreezeNoiseFilterSweepId: {
            float percent = static_cast<float>(normalizedValue * 100.0);
            return formatParamText(string, "%.0f%%", percent);
        }

        case kFreezeSliceLengthId: {
            float ms = linear(C::kMinSliceLengthMs, C::kMaxSliceLengthMs);
            if (ms >= 1000.0f) {
                return formatParamText(string, "%.2f s", ms / 1000.0f);
            }
            return formatParamText(string, "%.1f ms", ms);
        }

        case kFreezeEuclideanStepsId:
            return formatParamText(string, "%d", static_cast<int>(
                C::kMinEuclideanSteps + normalizedValue * (C::kMaxEuclideanSteps - C::kMinEuclideanSteps) + 0.5));

        case kFreezeEuclideanHitsId:
            return formatParamText(string, "%d", static_cast<int>(1 + normalizedValue * (steps - 1) + 0.5));

        case kFreezeEuclideanRotationId:
            return formatParamText(string, "%d", static_cast<int>(normalizedValue * (steps - 1) + 0.5));

        case kFreezeGranularDensityId:
            return formatParamText(string, "%.1f Hz", linear(C::kMinGranularDensityHz, C::kMaxGranularDensityHz));

        case kFreezeGranularGrainSizeId:
            return formatParamText(string, "%.0f ms",
                                   linear(C::kMinGranularGrainSizeMs, C::kMaxGranularGrainSizeMs));

        case kFreezeDroneVoiceCountId:
            return formatParamText(string, "%d", static_cast<int>(
                C::kMinDroneVoices + normalizedValue * (C::kMaxDroneVoices - C::kMinDroneVoices) + 0.5));

        case kFreezeDroneDriftRateId:
            return formatParamText(string, "%.2f Hz", linear(C::kMinDroneDriftRateHz, C::kMaxDroneDriftRateHz));

        case kFreezeNoiseFilterCutoffId: {
            float hz = static_cast<float>(20.0 * std::pow(1000.0, normalizedValue));
            if (hz >= 1000.0f) {
                return formatParamText(string, "%.2f kHz", hz / 1000.0f);
            }
            return formatParamText(string, "%.0f Hz", hz);
        }

        case kFreezeEnvelopeAttackId:
            return formatParamText(string, "%.0f ms", linear(C::kMinEnvelopeAttackMs, C::kMaxEnvelopeAttackMs));

        case kFreezeEnvelopeReleaseId:
            return formatParamText(string, "%.0f ms", linear(C::kMinEnvelopeReleaseMs, C::kMaxEnvelopeReleaseMs));

        case kFreezeHoldId:
            UString(string, 128).fromAscii(normalizedValue >= 0.5 ? "On" : "Off");
            return kResultTrue;

        default:
            break;
    }

    return Steinberg::kResultFalse;
}

// ==============================================================================
// State Persistence
// ==============================================================================

inline void writeFreezeState(const FreezeState& state, Steinberg::IBStreamer& streamer) {
    // Pattern Freeze state format (spec 069)
    // All parameters saved for full preset support

    // Core parameters
    streamer.writeFloat(state.dryWet);
    streamer.writeInt32(state.patternType);
    streamer.writeFloat(state.sliceLengthMs);
    streamer.writeInt32(state.sliceMode);

    // Euclidean parameters
    streamer.writeInt32(state.euclideanSteps);
    streamer.writeInt32(state.euclideanHits);
    streamer.writeInt32(state.euclideanRotation);
    streamer.writeInt32(state.patternRate);

    // Granular parameters
    streamer.writeFloat(state.granularDensity);
    streamer.writeFloat(state.granularPositionJitter);
    streamer.writeFloat(state.granularSizeJitter);
    streamer.writeFloat(state.granularGrainSize);

    // Drone parameters
    streamer.writeInt32(state.droneVoiceCount);
    streamer.writeInt32(state.droneInterval);
    streamer.writeFloat(state.droneDrift);
    streamer.writeFloat(state.droneDriftRate);

    // Noise parameters
    streamer.writeInt32(state.noiseColor);
    streamer.writeInt32(state.noiseBurstRate);
    streamer.writeInt32(state.noiseFilterType);
    streamer.writeFloat(state.noiseFilterCutoff);
    streamer.writeFloat(state.noiseFilterSweep);

    // Envelope parameters
    streamer.writeFloat(state.envelopeAttackMs);
    streamer.writeFloat(state.envelopeReleaseMs);
    streamer.writeInt32(state.envelopeShape);
}

inline void readFreezeState(FreezeState& state, Steinberg::IBStreamer& streamer) {
    Steinberg::int32 intVal = 0;
    float floatVal = 0.0f;

    // Core parameters
    if (streamer.readFloat(floatVal))
        state.dryWet = floatVal;
    if (streamer.readInt32(intVal))
        state.patternType = intVal;
    if (streamer.readFloat(floatVal))
        state.sliceLengthMs = floatVal;
    if (streamer.readInt32(intVal))
        state.sliceMode = intVal;

    // Euclidean parameters
    if (streamer.readInt32(intVal))
        state.euclideanSteps = intVal;
    if (streamer.readInt32(intVal))
        state.euclideanHits = intVal;
    if (streamer.readInt32(intVal))
        state.euclideanRotation = intVal;
    if (streamer.readInt32(intVal))
        state.patternRate = intVal;

    // Granular parameters
    if (streamer.readFloat(floatVal))
        state.granularDensity = floatVal;
    if (streamer.readFloat(floatVal))
        state.granularPositionJitter = floatVal;
    if (streamer.readFloat(floatVal))
        state.granularSizeJitter = floatVal;
    if (streamer.readFloat(floatVal))
        state.granularGrainSize = floatVal;

    // Drone parameters
    if (streamer.readInt32(intVal))
        state.droneVoiceCount = intVal;
    if (streamer.readInt32(intVal))
        state.droneInterval = intVal;
    if (streamer.readFloat(floatVal))
        state.droneDrift = floatVal;
    if (streamer.readFloat(floatVal))
        state.droneDriftRate = floatVal;

    // Noise parameters
    if (streamer.readInt32(intVal))
        state.noiseColor = intVal;
    if (streamer.readInt32(intVal))
        state.noiseBurstRate = intVal;
    if (streamer.readInt32(intVal))
        state.noiseFilterType = intVal;
    if (streamer.readFloat(floatVal))
        state.noiseFilterCutoff = floatVal;
    if (streamer.readFloat(floatVal))
        state.noiseFilterSweep = floatVal;

    // Envelope parameters
    if (streamer.readFloat(floatVal))
        state.envelopeAttackMs = floatVal;
    if (streamer.readFloat(floatVal))
        state.envelopeReleaseMs = floatVal;
    if (streamer.readInt32(intVal))
        state.envelopeShape = intVal;
}

// ==============================================================================
// State Synchronization (Controller -> Processor state sync)
// ==============================================================================


// ==============================================================================
// Controller State Sync (from the saved fields) - Template Version
// ==============================================================================

template <typename SetParamFunc>
inline void freezeStateToController(const FreezeState& state, SetParamFunc setParam)
{
    using namespace Steinberg;

    int32 intVal = 0;
    float floatVal = 0.0f;

    // Core parameters - dryWet (0-1)
    floatVal = state.dryWet;
    setParam(kFreezeMixId, static_cast<double>(floatVal));

    // Pattern type (0-3 -> normalize to 0-1)
    intVal = state.patternType;
    setParam(kFreezePatternTypeId, intVal / 3.0);

    // Slice length (10-2000ms)
    floatVal = state.sliceLengthMs;
    setParam(kFreezeSliceLengthId,
        (floatVal - Krate::DSP::PatternFreezeConstants::kMinSliceLengthMs) /
        (Krate::DSP::PatternFreezeConstants::kMaxSliceLengthMs -
         Krate::DSP::PatternFreezeConstants::kMinSliceLengthMs));

    // Slice mode (0 or 1)
    intVal = state.sliceMode;
    setParam(kFreezeSliceModeId, intVal >= 1 ? 1.0 : 0.0);

    // Euclidean steps (2-32)
    int steps = Krate::DSP::PatternFreezeConstants::kDefaultEuclideanSteps;
    intVal = state.euclideanSteps;
    steps = intVal;
    setParam(kFreezeEuclideanStepsId,
        static_cast<double>(intVal - Krate::DSP::PatternFreezeConstants::kMinEuclideanSteps) /
        static_cast<double>(Krate::DSP::PatternFreezeConstants::kMaxEuclideanSteps -
                            Krate::DSP::PatternFreezeConstants::kMinEuclideanSteps));

    // Euclidean hits (1-steps)
    intVal = state.euclideanHits;
    setParam(kFreezeEuclideanHitsId,
        static_cast<double>(intVal - 1) / static_cast<double>(steps - 1));

    // Euclidean rotation (0 to steps-1)
    intVal = state.euclideanRotation;
    setParam(kFreezeEuclideanRotationId,
        static_cast<double>(intVal) / static_cast<double>(steps - 1));

    // Pattern rate (note value index)
    intVal = state.patternRate;
    setParam(kFreezePatternRateId,
        intVal / static_cast<double>(Parameters::kNoteValueDropdownCount - 1));

    // Granular density (1-50 Hz)
    floatVal = state.granularDensity;
    setParam(kFreezeGranularDensityId,
        (floatVal - Krate::DSP::PatternFreezeConstants::kMinGranularDensityHz) /
        (Krate::DSP::PatternFreezeConstants::kMaxGranularDensityHz -
         Krate::DSP::PatternFreezeConstants::kMinGranularDensityHz));

    // Granular position jitter (0-1)
    floatVal = state.granularPositionJitter;
    setParam(kFreezeGranularPositionJitterId, static_cast<double>(floatVal));

    // Granular size jitter (0-1)
    floatVal = state.granularSizeJitter;
    setParam(kFreezeGranularSizeJitterId, static_cast<double>(floatVal));

    // Granular grain size (10-500ms)
    floatVal = state.granularGrainSize;
    setParam(kFreezeGranularGrainSizeId,
        (floatVal - Krate::DSP::PatternFreezeConstants::kMinGranularGrainSizeMs) /
        (Krate::DSP::PatternFreezeConstants::kMaxGranularGrainSizeMs -
         Krate::DSP::PatternFreezeConstants::kMinGranularGrainSizeMs));

    // Drone voice count (1-4)
    intVal = state.droneVoiceCount;
    setParam(kFreezeDroneVoiceCountId,
        static_cast<double>(intVal - Krate::DSP::PatternFreezeConstants::kMinDroneVoices) /
        static_cast<double>(Krate::DSP::PatternFreezeConstants::kMaxDroneVoices -
                            Krate::DSP::PatternFreezeConstants::kMinDroneVoices));

    // Drone interval (0-5)
    intVal = state.droneInterval;
    setParam(kFreezeDroneIntervalId, intVal / 5.0);

    // Drone drift (0-1)
    floatVal = state.droneDrift;
    setParam(kFreezeDroneDriftId, static_cast<double>(floatVal));

    // Drone drift rate (0.1-2.0 Hz)
    floatVal = state.droneDriftRate;
    setParam(kFreezeDroneDriftRateId,
        (floatVal - Krate::DSP::PatternFreezeConstants::kMinDroneDriftRateHz) /
        (Krate::DSP::PatternFreezeConstants::kMaxDroneDriftRateHz -
         Krate::DSP::PatternFreezeConstants::kMinDroneDriftRateHz));

    // Noise color (0-7)
    intVal = state.noiseColor;
    setParam(kFreezeNoiseColorId, intVal / 7.0);

    // Noise burst rate (note value index)
    intVal = state.noiseBurstRate;
    setParam(kFreezeNoiseBurstRateId,
        intVal / static_cast<double>(Parameters::kNoteValueDropdownCount - 1));

    // Noise filter type (0-2)
    intVal = state.noiseFilterType;
    setParam(kFreezeNoiseFilterTypeId, intVal / 2.0);

    // Noise filter cutoff (20-20000 Hz, log scale)
    floatVal = state.noiseFilterCutoff;
    setParam(kFreezeNoiseFilterCutoffId,
        std::log(floatVal / 20.0f) / std::log(1000.0f));

    // Noise filter sweep (0-1)
    floatVal = state.noiseFilterSweep;
    setParam(kFreezeNoiseFilterSweepId, static_cast<double>(floatVal));

    // Envelope attack (0-500ms)
    floatVal = state.envelopeAttackMs;
    setParam(kFreezeEnvelopeAttackId,
        (floatVal - Krate::DSP::PatternFreezeConstants::kMinEnvelopeAttackMs) /
        (Krate::DSP::PatternFreezeConstants::kMaxEnvelopeAttackMs -
         Krate::DSP::PatternFreezeConstants::kMinEnvelopeAttackMs));

    // Envelope release (0-2000ms)
    floatVal = state.envelopeReleaseMs;
    setParam(kFreezeEnvelopeReleaseId,
        (floatVal - Krate::DSP::PatternFreezeConstants::kMinEnvelopeReleaseMs) /
        (Krate::DSP::PatternFreezeConstants::kMaxEnvelopeReleaseMs -
         Krate::DSP::PatternFreezeConstants::kMinEnvelopeReleaseMs));

    // Envelope shape (0 or 1)
    intVal = state.envelopeShape;
    setParam(kFreezeEnvelopeShapeId, intVal >= 1 ? 1.0 : 0.0);
}

// ==============================================================================
// Capture tail: the LAST fields of the state (specs/iterum-freeze/design.md 5.1)
// ==============================================================================
// Appended after writeMultiTapLengthState (multitap_params.h), at the very end of Processor::getState, never inside
// the Freeze block: int32 hold (0-1), int32 captureLength (0-3), int32 dryMode (0-1). A state without it was saved
// before the Freeze redesign: it loads as Hold off, Capture 1/1, Dry = Mix, which keeps the saved Mix value's
// crossfade meaning. Any later feature appends AFTER these three fields.

inline constexpr int kFreezeLegacyCaptureLength = static_cast<int>(Krate::DSP::CaptureLength::Whole);
inline constexpr int kFreezeLegacyDryMode = static_cast<int>(Krate::DSP::DryMode::Mix);

inline void writeFreezeCaptureState(const FreezeState& state, Steinberg::IBStreamer& streamer) {
    streamer.writeInt32(state.hold);
    streamer.writeInt32(state.captureLength);
    streamer.writeInt32(state.dryMode);
}

inline void readFreezeCaptureState(FreezeState& state, Steinberg::IBStreamer& streamer) {
    Steinberg::int32 hold = 0;
    Steinberg::int32 capture = kFreezeLegacyCaptureLength;
    Steinberg::int32 dry = kFreezeLegacyDryMode;
    if (!streamer.readInt32(hold) || !streamer.readInt32(capture) || !streamer.readInt32(dry)) {
        // saved before the Freeze redesign: Hold off, Capture 1/1, Dry = Mix
        hold = 0;
        capture = kFreezeLegacyCaptureLength;
        dry = kFreezeLegacyDryMode;
    }
    state.hold = std::clamp(static_cast<int>(hold), 0, 1);
    state.captureLength = std::clamp(static_cast<int>(capture), 0, Krate::DSP::kCaptureLengthCount - 1);
    state.dryMode = std::clamp(static_cast<int>(dry), 0, Krate::DSP::kDryModeCount - 1);
}

template <typename SetParamFunc>
inline void freezeCaptureStateToController(const FreezeState& state, SetParamFunc setParam)
{
    // readFreezeCaptureState clamps these, and loads a state saved before the Freeze redesign as
    // Hold off, Capture 1/1, Dry = Mix.
    setParam(kFreezeHoldId, state.hold == 1 ? 1.0 : 0.0);
    setParam(kFreezeCaptureLengthId,
             static_cast<double>(state.captureLength) / static_cast<double>(Krate::DSP::kCaptureLengthCount - 1));
    setParam(kFreezeDryModeId, state.dryMode == 1 ? 1.0 : 0.0);
}

} // namespace Iterum
