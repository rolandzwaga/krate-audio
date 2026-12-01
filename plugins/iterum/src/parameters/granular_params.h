#pragma once

// ==============================================================================
// Granular Delay Parameters
// ==============================================================================
// Mode-specific parameter pack for Granular Delay (spec 034)
// Contains atomic storage, normalization helpers, and VST3 integration functions.
// ==============================================================================

#include "plugin_ids.h"
#include "controller/parameter_helpers.h"
#include "parameters/param_display.h"
#include "parameters/note_value_ui.h"
#include "public.sdk/source/vst/vstparameters.h"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ustring.h"

#include <atomic>
#include <cstdio>

namespace Iterum {

// ==============================================================================
// GranularParams Struct
// ==============================================================================
// Atomic parameter storage for real-time thread safety.
// All values stored in denormalized (real) units.
// ==============================================================================

struct GranularParams {
    std::atomic<float> grainSize{100.0f};      // 10-500ms
    std::atomic<float> density{20.0f};         // 1-100 grains/sec
    std::atomic<float> delayTime{500.0f};      // 0-2000ms
    std::atomic<float> pitch{0.0f};            // -24 to +24 semitones
    std::atomic<float> pitchSpray{0.0f};       // 0-1
    std::atomic<float> positionSpray{0.0f};    // 0-1
    std::atomic<float> panSpray{0.0f};         // 0-1
    std::atomic<float> reverseProb{0.0f};      // 0-1
    std::atomic<bool> freeze{false};
    std::atomic<float> feedback{0.4f};         // 0-1.2
    std::atomic<float> dryWet{0.5f};           // 0-1
    std::atomic<int> envelopeType{0};          // 0-3 (Hann, Trapezoid, Sine, Blackman)
    std::atomic<int> timeMode{1};              // 0=Free, 1=Synced (spec 038)
    std::atomic<int> noteValue{Parameters::kNoteValueDefaultIndex};  // 0-19 dropdown index (spec 038)
    std::atomic<float> jitter{0.5f};           // 0-1 timing randomness (Phase 2.1)
    std::atomic<int> pitchQuantMode{0};        // 0-4 (Off, Semitones, Octaves, Fifths, Scale) (Phase 2.2)
    std::atomic<float> texture{0.0f};          // 0-1 grain amplitude variation (Phase 2.3)
    std::atomic<float> stereoWidth{1.0f};      // 0-1 stereo width (0=mono, 1=stereo) (Phase 2.4)
};

// ==============================================================================
// GranularState: the saved fields, plain (state-path Phase 5)
// ==============================================================================
// What the component state holds for this mode, in GranularParams' units. The one
// writer and reader (parameters/component_state.h) go through it.
struct GranularState {
    float grainSize{100.0f};
    float density{20.0f};
    float delayTime{500.0f};
    float pitch{0.0f};
    float pitchSpray{0.0f};
    float positionSpray{0.0f};
    float panSpray{0.0f};
    float reverseProb{0.0f};
    bool freeze{false};
    float feedback{0.4f};
    float dryWet{0.5f};
    int envelopeType{0};
    int timeMode{1};
    int noteValue{Parameters::kNoteValueDefaultIndex};
    float jitter{0.5f};
    int pitchQuantMode{0};
    float texture{0.0f};
    float stereoWidth{1.0f};
};

/// The saved fields of @p params.
inline GranularState toGranularState(const GranularParams& params) {
    GranularState s;
    s.grainSize = params.grainSize.load(std::memory_order_relaxed);
    s.density = params.density.load(std::memory_order_relaxed);
    s.delayTime = params.delayTime.load(std::memory_order_relaxed);
    s.pitch = params.pitch.load(std::memory_order_relaxed);
    s.pitchSpray = params.pitchSpray.load(std::memory_order_relaxed);
    s.positionSpray = params.positionSpray.load(std::memory_order_relaxed);
    s.panSpray = params.panSpray.load(std::memory_order_relaxed);
    s.reverseProb = params.reverseProb.load(std::memory_order_relaxed);
    s.freeze = params.freeze.load(std::memory_order_relaxed);
    s.feedback = params.feedback.load(std::memory_order_relaxed);
    s.dryWet = params.dryWet.load(std::memory_order_relaxed);
    s.envelopeType = params.envelopeType.load(std::memory_order_relaxed);
    s.timeMode = params.timeMode.load(std::memory_order_relaxed);
    s.noteValue = params.noteValue.load(std::memory_order_relaxed);
    s.jitter = params.jitter.load(std::memory_order_relaxed);
    s.pitchQuantMode = params.pitchQuantMode.load(std::memory_order_relaxed);
    s.texture = params.texture.load(std::memory_order_relaxed);
    s.stereoWidth = params.stereoWidth.load(std::memory_order_relaxed);
    return s;
}

/// Stores @p s into @p params.
inline void applyGranularState(const GranularState& s, GranularParams& params) {
    params.grainSize.store(s.grainSize, std::memory_order_relaxed);
    params.density.store(s.density, std::memory_order_relaxed);
    params.delayTime.store(s.delayTime, std::memory_order_relaxed);
    params.pitch.store(s.pitch, std::memory_order_relaxed);
    params.pitchSpray.store(s.pitchSpray, std::memory_order_relaxed);
    params.positionSpray.store(s.positionSpray, std::memory_order_relaxed);
    params.panSpray.store(s.panSpray, std::memory_order_relaxed);
    params.reverseProb.store(s.reverseProb, std::memory_order_relaxed);
    params.freeze.store(s.freeze, std::memory_order_relaxed);
    params.feedback.store(s.feedback, std::memory_order_relaxed);
    params.dryWet.store(s.dryWet, std::memory_order_relaxed);
    params.envelopeType.store(s.envelopeType, std::memory_order_relaxed);
    params.timeMode.store(s.timeMode, std::memory_order_relaxed);
    params.noteValue.store(s.noteValue, std::memory_order_relaxed);
    params.jitter.store(s.jitter, std::memory_order_relaxed);
    params.pitchQuantMode.store(s.pitchQuantMode, std::memory_order_relaxed);
    params.texture.store(s.texture, std::memory_order_relaxed);
    params.stereoWidth.store(s.stereoWidth, std::memory_order_relaxed);
}

// ==============================================================================
// Parameter Change Handler
// ==============================================================================
// Called from Processor::processParameterChanges() when a granular param changes.
// Denormalizes the value and stores in the atomic.
// ==============================================================================

inline void handleGranularParamChange(
    GranularParams& params,
    Steinberg::Vst::ParamID id,
    Steinberg::Vst::ParamValue normalizedValue) noexcept
{
    switch (id) {
        case kGranularGrainSizeId:
            // 10-500ms range
            params.grainSize.store(
                static_cast<float>(10.0 + normalizedValue * 490.0),
                std::memory_order_relaxed);
            break;

        case kGranularDensityId:
            // 1-100 grains/sec
            params.density.store(
                static_cast<float>(1.0 + normalizedValue * 99.0),
                std::memory_order_relaxed);
            break;

        case kGranularDelayTimeId:
            // 0-2000ms
            params.delayTime.store(
                static_cast<float>(normalizedValue * 2000.0),
                std::memory_order_relaxed);
            break;

        case kGranularPitchId:
            // -24 to +24 semitones
            params.pitch.store(
                static_cast<float>(-24.0 + normalizedValue * 48.0),
                std::memory_order_relaxed);
            break;

        case kGranularPitchSprayId:
            // 0-1 (already normalized)
            params.pitchSpray.store(
                static_cast<float>(normalizedValue),
                std::memory_order_relaxed);
            break;

        case kGranularPositionSprayId:
            // 0-1 (already normalized)
            params.positionSpray.store(
                static_cast<float>(normalizedValue),
                std::memory_order_relaxed);
            break;

        case kGranularPanSprayId:
            // 0-1 (already normalized)
            params.panSpray.store(
                static_cast<float>(normalizedValue),
                std::memory_order_relaxed);
            break;

        case kGranularReverseProbId:
            // 0-1 (already normalized)
            params.reverseProb.store(
                static_cast<float>(normalizedValue),
                std::memory_order_relaxed);
            break;

        case kGranularFreezeId:
            // Boolean switch
            params.freeze.store(normalizedValue >= 0.5, std::memory_order_relaxed);
            break;

        case kGranularFeedbackId:
            // 0-1.2 range (allows self-oscillation)
            params.feedback.store(
                static_cast<float>(normalizedValue * 1.2),
                std::memory_order_relaxed);
            break;

        case kGranularMixId:
            // 0-1 (already normalized)
            params.dryWet.store(
                static_cast<float>(normalizedValue),
                std::memory_order_relaxed);
            break;

        case kGranularEnvelopeTypeId:
            // 0-3 (Hann, Trapezoid, Sine, Blackman)
            params.envelopeType.store(
                static_cast<int>(normalizedValue * 3.0 + 0.5),
                std::memory_order_relaxed);
            break;

        case kGranularTimeModeId:
            // 0=Free, 1=Synced (spec 038)
            params.timeMode.store(
                normalizedValue >= 0.5 ? 1 : 0,
                std::memory_order_relaxed);
            break;

        case kGranularNoteValueId:
            // 0-19 dropdown index (spec 038)
            params.noteValue.store(
                static_cast<int>(normalizedValue * (Parameters::kNoteValueDropdownCount - 1) + 0.5),
                std::memory_order_relaxed);
            break;

        case kGranularJitterId:
            // 0-1 timing randomness (Phase 2.1)
            params.jitter.store(
                static_cast<float>(normalizedValue),
                std::memory_order_relaxed);
            break;

        case kGranularPitchQuantId:
            // 0-4 (Off, Semitones, Octaves, Fifths, Scale) (Phase 2.2)
            params.pitchQuantMode.store(
                static_cast<int>(normalizedValue * 4.0 + 0.5),
                std::memory_order_relaxed);
            break;

        case kGranularTextureId:
            // 0-1 grain amplitude variation (Phase 2.3)
            params.texture.store(
                static_cast<float>(normalizedValue),
                std::memory_order_relaxed);
            break;

        case kGranularStereoWidthId:
            // 0-1 stereo width (Phase 2.4)
            params.stereoWidth.store(
                static_cast<float>(normalizedValue),
                std::memory_order_relaxed);
            break;

        default:
            break;
    }
}

// ==============================================================================
// Parameter Registration
// ==============================================================================
// Called from Controller::initialize() to register all granular parameters.
// ==============================================================================

inline void registerGranularParams(Steinberg::Vst::ParameterContainer& parameters) {
    using namespace Steinberg;
    using namespace Steinberg::Vst;

    // Grain Size: 10-500ms
    parameters.addParameter(
        STR16("Grain Size"),
        STR16("ms"),
        0,
        0.184,  // (100-10)/(500-10) = 90/490 ≈ 0.184 (100ms default)
        ParameterInfo::kCanAutomate,
        kGranularGrainSizeId,
        0,
        STR16("GrSize")
    );

    // Density: 1-100 grains/sec
    parameters.addParameter(
        STR16("Density"),
        STR16("gr/s"),
        0,
        19.0 / 99.0,  // (20-1)/(100-1) (20 grains/sec default: 100 ms grains overlap 2x)
        ParameterInfo::kCanAutomate,
        kGranularDensityId,
        0,
        STR16("Dens")
    );

    // Delay Time: 0-2000ms
    parameters.addParameter(
        STR16("Delay Time"),
        STR16("ms"),
        0,
        0.25,  // 500/2000 = 0.25 (500ms default)
        ParameterInfo::kCanAutomate,
        kGranularDelayTimeId,
        0,
        STR16("Delay")
    );

    // Pitch: -24 to +24 semitones
    parameters.addParameter(
        STR16("Pitch"),
        STR16("st"),
        0,
        0.5,  // (0+24)/(48) = 0.5 (0 semitones default)
        ParameterInfo::kCanAutomate,
        kGranularPitchId,
        0,
        STR16("Pitch")
    );

    // Pitch Spray: 0-1
    parameters.addParameter(
        STR16("Pitch Spray"),
        STR16("%"),
        0,
        0.0,  // 0% default
        ParameterInfo::kCanAutomate,
        kGranularPitchSprayId,
        0,
        STR16("PSpray")
    );

    // Position Spray: 0-1
    parameters.addParameter(
        STR16("Position Spray"),
        STR16("%"),
        0,
        0.0,  // 0% default
        ParameterInfo::kCanAutomate,
        kGranularPositionSprayId,
        0,
        STR16("Spray")
    );

    // Pan Spray: 0-1
    parameters.addParameter(
        STR16("Pan Spray"),
        STR16("%"),
        0,
        0.0,  // 0% default
        ParameterInfo::kCanAutomate,
        kGranularPanSprayId,
        0,
        STR16("Pan")
    );

    // Reverse Probability: 0-1
    parameters.addParameter(
        STR16("Reverse Prob"),
        STR16("%"),
        0,
        0.0,  // 0% default
        ParameterInfo::kCanAutomate,
        kGranularReverseProbId,
        0,
        STR16("Rev")
    );

    // Freeze: on/off toggle
    parameters.addParameter(
        STR16("Freeze"),
        nullptr,
        1,  // stepCount 1 = toggle
        0.0,  // off default
        ParameterInfo::kCanAutomate,
        kGranularFreezeId,
        0,
        STR16("Freeze")
    );

    // Feedback: 0-1.2
    parameters.addParameter(
        STR16("Feedback"),
        STR16("%"),
        0,
        0.4 / 1.2,  // 40% default
        ParameterInfo::kCanAutomate,
        kGranularFeedbackId,
        0,
        STR16("Fdbk")
    );

    // Dry/Wet: 0-1
    parameters.addParameter(
        STR16("Dry/Wet"),
        STR16("%"),
        0,
        0.5,  // 50% default
        ParameterInfo::kCanAutomate,
        kGranularMixId,
        0,
        STR16("Mix")
    );

    // Envelope Type: 0-3 (Hann, Trapezoid, Sine, Blackman) - MUST use StringListParameter
    parameters.addParameter(createDropdownParameter(
        STR16("Envelope"), kGranularEnvelopeTypeId,
        {STR16("Hann"), STR16("Trapezoid"), STR16("Sine"), STR16("Blackman")}
    ));

    // Time Mode: 0=Free, 1=Synced (spec 038)
    parameters.addParameter(createDropdownParameterWithDefault(
        STR16("Time Mode"), kGranularTimeModeId,
        1,  // default: Synced (index 1)
        {STR16("Free"), STR16("Synced")}
    ));

    // Note Value: uses centralized dropdown strings (spec 038)
    parameters.addParameter(createNoteValueDropdown(
        STR16("Note Value"), kGranularNoteValueId,
        Parameters::kNoteValueDropdownStrings,
        Parameters::kNoteValueDropdownCount,
        Parameters::kNoteValueDefaultIndex
    ));

    // Jitter: 0-1 (timing randomness - Phase 2.1)
    parameters.addParameter(
        STR16("Jitter"),
        STR16("%"),
        0,
        0.5,  // 50% default
        ParameterInfo::kCanAutomate,
        kGranularJitterId,
        0,
        STR16("Jitter")
    );

    // Pitch Quantization: 0-4 (Off, Semitones, Octaves, Fifths, Scale) - Phase 2.2
    parameters.addParameter(createDropdownParameter(
        STR16("Pitch Quant"), kGranularPitchQuantId,
        {STR16("Off"), STR16("Semitones"), STR16("Octaves"), STR16("Fifths"), STR16("Scale")}
    ));

    // Texture: 0-1 (grain amplitude variation - Phase 2.3)
    parameters.addParameter(
        STR16("Texture"),
        STR16("%"),
        0,
        0.0,  // 0% default (uniform amplitudes)
        ParameterInfo::kCanAutomate,
        kGranularTextureId,
        0,
        STR16("Texture")
    );

    // Stereo Width: 0-1 (stereo decorrelation - Phase 2.4)
    parameters.addParameter(
        STR16("Stereo Width"),
        STR16("%"),
        0,
        1.0,  // 100% default (full stereo)
        ParameterInfo::kCanAutomate,
        kGranularStereoWidthId,
        0,
        STR16("Width")
    );
}

// ==============================================================================
// Parameter Display Formatting
// ==============================================================================
// Called from Controller::getParamStringByValue() to format parameter values.
// ==============================================================================

inline Steinberg::tresult formatGranularParam(
    Steinberg::Vst::ParamID id,
    Steinberg::Vst::ParamValue valueNormalized,
    Steinberg::Vst::String128 string)
{
    using namespace Steinberg;

    switch (id) {
        case kGranularGrainSizeId: {
            // 10-500ms
            double ms = 10.0 + valueNormalized * 490.0;
            return formatParamText(string, "%.0f ms", ms);
        }

        case kGranularDensityId: {
            // 1-100 grains/sec
            double density = 1.0 + valueNormalized * 99.0;
            return formatParamText(string, "%.1f Hz", density);
        }

        case kGranularDelayTimeId: {
            // 0-2000ms
            double ms = valueNormalized * 2000.0;
            if (ms >= 1000.0) {
                return formatParamText(string, "%.2f s", ms / 1000.0);
            }
            return formatParamText(string, "%.1f ms", ms);
        }

        case kGranularPitchId: {
            // -24 to +24 semitones
            double semitones = -24.0 + valueNormalized * 48.0;
            return formatParamText(string, "%+.1f st", semitones);
        }

        case kGranularPitchSprayId:
        case kGranularPositionSprayId:
        case kGranularPanSprayId:
        case kGranularReverseProbId:
        case kGranularMixId:
        case kGranularJitterId:
        case kGranularTextureId:
        case kGranularStereoWidthId: {
            // 0-100%
            double percent = valueNormalized * 100.0;
            return formatParamText(string, "%.0f%%", percent);
        }

        case kGranularFreezeId: {
            UString(string, 128).fromAscii(
                valueNormalized >= 0.5 ? "On" : "Off");
            return kResultTrue;
        }

        case kGranularFeedbackId: {
            // 0-120%
            double percent = valueNormalized * 120.0;
            return formatParamText(string, "%.0f%%", percent);
        }

        // kGranularEnvelopeTypeId: handled by StringListParameter::toString() automatically

        default:
            return Steinberg::kResultFalse;
    }
}

// ==============================================================================
// State Persistence
// ==============================================================================
// Save/load granular parameters to/from stream.
// ==============================================================================

inline void writeGranularState(const GranularState& state,
    Steinberg::IBStreamer& streamer)
{
    streamer.writeFloat(state.grainSize);
    streamer.writeFloat(state.density);
    streamer.writeFloat(state.delayTime);
    streamer.writeFloat(state.pitch);
    streamer.writeFloat(state.pitchSpray);
    streamer.writeFloat(state.positionSpray);
    streamer.writeFloat(state.panSpray);
    streamer.writeFloat(state.reverseProb);
    Steinberg::int32 freeze = state.freeze ? 1 : 0;
    streamer.writeInt32(freeze);
    streamer.writeFloat(state.feedback);
    streamer.writeFloat(state.dryWet);
    streamer.writeInt32(state.envelopeType);
    // Tempo sync parameters (spec 038) - appended for backward compatibility
    streamer.writeInt32(state.timeMode);
    streamer.writeInt32(state.noteValue);
    // Phase 2 parameters - appended for backward compatibility
    streamer.writeFloat(state.jitter);
    streamer.writeInt32(state.pitchQuantMode);
    streamer.writeFloat(state.texture);
    streamer.writeFloat(state.stereoWidth);
}

inline void readGranularState(GranularState& state,
    Steinberg::IBStreamer& streamer)
{
    float floatVal = 0.0f;
    Steinberg::int32 intVal = 0;

    if (streamer.readFloat(floatVal)) {
        state.grainSize = floatVal;
    }
    if (streamer.readFloat(floatVal)) {
        state.density = floatVal;
    }
    if (streamer.readFloat(floatVal)) {
        state.delayTime = floatVal;
    }
    if (streamer.readFloat(floatVal)) {
        state.pitch = floatVal;
    }
    if (streamer.readFloat(floatVal)) {
        state.pitchSpray = floatVal;
    }
    if (streamer.readFloat(floatVal)) {
        state.positionSpray = floatVal;
    }
    if (streamer.readFloat(floatVal)) {
        state.panSpray = floatVal;
    }
    if (streamer.readFloat(floatVal)) {
        state.reverseProb = floatVal;
    }
    if (streamer.readInt32(intVal)) {
        state.freeze = intVal != 0;
    }
    if (streamer.readFloat(floatVal)) {
        state.feedback = floatVal;
    }
    if (streamer.readFloat(floatVal)) {
        state.dryWet = floatVal;
    }
    if (streamer.readInt32(intVal)) {
        state.envelopeType = intVal;
    }
    // Tempo sync parameters (spec 038) - optional for backward compatibility
    // If not present, defaults from struct initialization are used (Synced mode, 1/8 note)
    if (streamer.readInt32(intVal)) {
        state.timeMode = intVal;
    }
    if (streamer.readInt32(intVal)) {
        state.noteValue = intVal;
    }
    // Phase 2 parameters - optional for backward compatibility
    if (streamer.readFloat(floatVal)) {
        state.jitter = floatVal;
    }
    if (streamer.readInt32(intVal)) {
        state.pitchQuantMode = intVal;
    }
    if (streamer.readFloat(floatVal)) {
        state.texture = floatVal;
    }
    if (streamer.readFloat(floatVal)) {
        state.stereoWidth = floatVal;
    }
}

// ==============================================================================
// Controller State Sync
// ==============================================================================
// Called from Controller::setComponentState() to sync processor state to UI.
// ==============================================================================

// Template function that maps the saved granular fields to normalized values through setParam
// SetParamFunc signature: void(Steinberg::Vst::ParamID paramId, double normalizedValue)
template<typename SetParamFunc>
inline void granularStateToController(const GranularState& state, SetParamFunc setParam)
{
    using namespace Steinberg;

    float floatVal = 0.0f;
    int32 intVal = 0;

    // Grain Size: 10-500ms -> normalized = (val - 10) / 490
    floatVal = state.grainSize;
    setParam(kGranularGrainSizeId,
        static_cast<double>((floatVal - 10.0f) / 490.0f));

    // Density: 1-100 -> normalized = (val - 1) / 99
    floatVal = state.density;
    setParam(kGranularDensityId,
        static_cast<double>((floatVal - 1.0f) / 99.0f));

    // Delay Time: 0-2000ms -> normalized = val / 2000
    floatVal = state.delayTime;
    setParam(kGranularDelayTimeId,
        static_cast<double>(floatVal / 2000.0f));

    // Pitch: -24 to +24 -> normalized = (val + 24) / 48
    floatVal = state.pitch;
    setParam(kGranularPitchId,
        static_cast<double>((floatVal + 24.0f) / 48.0f));

    // Pitch Spray: 0-1 (already normalized)
    floatVal = state.pitchSpray;
    setParam(kGranularPitchSprayId, static_cast<double>(floatVal));

    // Position Spray: 0-1 (already normalized)
    floatVal = state.positionSpray;
    setParam(kGranularPositionSprayId, static_cast<double>(floatVal));

    // Pan Spray: 0-1 (already normalized)
    floatVal = state.panSpray;
    setParam(kGranularPanSprayId, static_cast<double>(floatVal));

    // Reverse Probability: 0-1 (already normalized)
    floatVal = state.reverseProb;
    setParam(kGranularReverseProbId, static_cast<double>(floatVal));

    // Freeze: boolean
    intVal = state.freeze ? 1 : 0;
    setParam(kGranularFreezeId, intVal ? 1.0 : 0.0);

    // Feedback: 0-1.2 -> normalized = val / 1.2
    floatVal = state.feedback;
    setParam(kGranularFeedbackId,
        static_cast<double>(floatVal / 1.2f));

    // Dry/Wet: 0-1 (already normalized)
    floatVal = state.dryWet;
    setParam(kGranularMixId, static_cast<double>(floatVal));

    // Envelope Type: 0-3 -> normalized = val / 3
    intVal = state.envelopeType;
    setParam(kGranularEnvelopeTypeId,
        static_cast<double>(intVal) / 3.0);

    // Time Mode: 0-1 -> normalized = val / 1 (spec 038)
    intVal = state.timeMode;
    setParam(kGranularTimeModeId,
        static_cast<double>(intVal));

    // Note Value: 0-19 -> normalized = val / 19 (spec 038)
    intVal = state.noteValue;
    setParam(kGranularNoteValueId,
        static_cast<double>(intVal) / (Parameters::kNoteValueDropdownCount - 1));

    // Jitter: 0-1 (already normalized) - Phase 2.1
    floatVal = state.jitter;
    setParam(kGranularJitterId, static_cast<double>(floatVal));

    // Pitch Quantization: 0-4 -> normalized = val / 4 - Phase 2.2
    intVal = state.pitchQuantMode;
    setParam(kGranularPitchQuantId,
        static_cast<double>(intVal) / 4.0);

    // Texture: 0-1 (already normalized) - Phase 2.3
    floatVal = state.texture;
    setParam(kGranularTextureId, static_cast<double>(floatVal));

    // Stereo Width: 0-1 (already normalized) - Phase 2.4
    floatVal = state.stereoWidth;
    setParam(kGranularStereoWidthId, static_cast<double>(floatVal));
}

} // namespace Iterum
