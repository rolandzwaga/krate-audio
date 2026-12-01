#pragma once

// ==============================================================================
// Digital Delay Parameters
// ==============================================================================
// Parameter pack for Digital Delay (spec 026)
// ID Range: 600-699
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

#include <atomic>

namespace Iterum {

// ==============================================================================
// Parameter Storage
// ==============================================================================

struct DigitalParams {
    std::atomic<float> delayTime{500.0f};       // 1-10000ms
    std::atomic<int> timeMode{1};               // 0=Free, 1=Synced (default: Synced)
    std::atomic<int> noteValue{Parameters::kNoteValueDefaultIndex};  // 0-19 (note values)
    std::atomic<float> feedback{0.4f};          // 0-1.2
    std::atomic<int> limiterCharacter{0};       // 0=Soft, 1=Medium, 2=Hard
    std::atomic<int> era{0};                    // 0=Pristine, 1=80s, 2=LoFi
    std::atomic<float> age{0.0f};               // 0-1
    std::atomic<float> modulationDepth{0.0f};   // 0-1
    std::atomic<float> modulationRate{1.0f};    // 0.1-10Hz
    std::atomic<int> modulationWaveform{0};     // 0-5 (waveforms)
    std::atomic<float> mix{0.5f};               // 0-1
    std::atomic<float> wavefoldAmount{0.0f};    // 0-100% (0 = disabled)
    std::atomic<float> width{100.0f};           // 0-200% (spec 036)
    std::atomic<int> wavefoldType{0};           // 0-3 (Simple, Serge, Buchla, Lockhart)
    std::atomic<float> wavefoldSymmetry{0.0f};  // -1 to +1
};

// ==============================================================================
// DigitalState: the saved fields, plain (state-path Phase 5)
// ==============================================================================
// What the component state holds for this mode, in DigitalParams' units. The one
// writer and reader (parameters/component_state.h) go through it.
struct DigitalState {
    float delayTime{500.0f};
    int timeMode{1};
    int noteValue{Parameters::kNoteValueDefaultIndex};
    float feedback{0.4f};
    int limiterCharacter{0};
    int era{0};
    float age{0.0f};
    float modulationDepth{0.0f};
    float modulationRate{1.0f};
    int modulationWaveform{0};
    float mix{0.5f};
    float wavefoldAmount{0.0f};
    float width{100.0f};
    int wavefoldType{0};
    float wavefoldSymmetry{0.0f};
};

/// The saved fields of @p params.
inline DigitalState toDigitalState(const DigitalParams& params) {
    DigitalState s;
    s.delayTime = params.delayTime.load(std::memory_order_relaxed);
    s.timeMode = params.timeMode.load(std::memory_order_relaxed);
    s.noteValue = params.noteValue.load(std::memory_order_relaxed);
    s.feedback = params.feedback.load(std::memory_order_relaxed);
    s.limiterCharacter = params.limiterCharacter.load(std::memory_order_relaxed);
    s.era = params.era.load(std::memory_order_relaxed);
    s.age = params.age.load(std::memory_order_relaxed);
    s.modulationDepth = params.modulationDepth.load(std::memory_order_relaxed);
    s.modulationRate = params.modulationRate.load(std::memory_order_relaxed);
    s.modulationWaveform = params.modulationWaveform.load(std::memory_order_relaxed);
    s.mix = params.mix.load(std::memory_order_relaxed);
    s.wavefoldAmount = params.wavefoldAmount.load(std::memory_order_relaxed);
    s.width = params.width.load(std::memory_order_relaxed);
    s.wavefoldType = params.wavefoldType.load(std::memory_order_relaxed);
    s.wavefoldSymmetry = params.wavefoldSymmetry.load(std::memory_order_relaxed);
    return s;
}

/// Stores @p s into @p params.
inline void applyDigitalState(const DigitalState& s, DigitalParams& params) {
    params.delayTime.store(s.delayTime, std::memory_order_relaxed);
    params.timeMode.store(s.timeMode, std::memory_order_relaxed);
    params.noteValue.store(s.noteValue, std::memory_order_relaxed);
    params.feedback.store(s.feedback, std::memory_order_relaxed);
    params.limiterCharacter.store(s.limiterCharacter, std::memory_order_relaxed);
    params.era.store(s.era, std::memory_order_relaxed);
    params.age.store(s.age, std::memory_order_relaxed);
    params.modulationDepth.store(s.modulationDepth, std::memory_order_relaxed);
    params.modulationRate.store(s.modulationRate, std::memory_order_relaxed);
    params.modulationWaveform.store(s.modulationWaveform, std::memory_order_relaxed);
    params.mix.store(s.mix, std::memory_order_relaxed);
    params.wavefoldAmount.store(s.wavefoldAmount, std::memory_order_relaxed);
    params.width.store(s.width, std::memory_order_relaxed);
    params.wavefoldType.store(s.wavefoldType, std::memory_order_relaxed);
    params.wavefoldSymmetry.store(s.wavefoldSymmetry, std::memory_order_relaxed);
}

// ==============================================================================
// Parameter Change Handler
// ==============================================================================

inline void handleDigitalParamChange(
    DigitalParams& params,
    Steinberg::Vst::ParamID id,
    Steinberg::Vst::ParamValue normalizedValue) {

    using namespace Steinberg;

    switch (id) {
        case kDigitalDelayTimeId:
            // 1-10000ms
            params.delayTime.store(
                static_cast<float>(1.0 + normalizedValue * 9999.0),
                std::memory_order_relaxed);
            break;
        case kDigitalTimeModeId:
            // 0-1
            params.timeMode.store(
                normalizedValue >= 0.5 ? 1 : 0,
                std::memory_order_relaxed);
            break;
        case kDigitalNoteValueId:
            // 0-19 (note values)
            params.noteValue.store(
                static_cast<int>(normalizedValue * (Parameters::kNoteValueDropdownCount - 1) + 0.5),
                std::memory_order_relaxed);
            break;
        case kDigitalFeedbackId:
            // 0-1.2
            params.feedback.store(
                static_cast<float>(normalizedValue * 1.2),
                std::memory_order_relaxed);
            break;
        case kDigitalLimiterCharacterId:
            // 0-2
            params.limiterCharacter.store(
                static_cast<int>(normalizedValue * 2.0 + 0.5),
                std::memory_order_relaxed);
            break;
        case kDigitalEraId:
            // 0-2
            params.era.store(
                static_cast<int>(normalizedValue * 2.0 + 0.5),
                std::memory_order_relaxed);
            break;
        case kDigitalAgeId:
            // 0-1
            params.age.store(
                static_cast<float>(normalizedValue),
                std::memory_order_relaxed);
            break;
        case kDigitalModDepthId:
            // 0-1
            params.modulationDepth.store(
                static_cast<float>(normalizedValue),
                std::memory_order_relaxed);
            break;
        case kDigitalModRateId:
            // 0.1-10Hz
            params.modulationRate.store(
                static_cast<float>(0.1 + normalizedValue * 9.9),
                std::memory_order_relaxed);
            break;
        case kDigitalModWaveformId:
            // 0-5
            params.modulationWaveform.store(
                static_cast<int>(normalizedValue * 5.0 + 0.5),
                std::memory_order_relaxed);
            break;
        case kDigitalMixId:
            // 0-1
            params.mix.store(
                static_cast<float>(normalizedValue),
                std::memory_order_relaxed);
            break;
        case kDigitalWidthId:
            // 0-200%
            params.width.store(
                static_cast<float>(normalizedValue * 200.0),
                std::memory_order_relaxed);
            break;
        case kDigitalWavefoldAmountId:
            // 0-100%
            params.wavefoldAmount.store(
                static_cast<float>(normalizedValue * 100.0),
                std::memory_order_relaxed);
            break;
        case kDigitalWavefoldTypeId:
            // 0-3
            params.wavefoldType.store(
                static_cast<int>(normalizedValue * 3.0 + 0.5),
                std::memory_order_relaxed);
            break;
        case kDigitalWavefoldSymmetryId:
            // -1 to +1 (normalized 0-1 maps to -1 to +1)
            params.wavefoldSymmetry.store(
                static_cast<float>(normalizedValue * 2.0 - 1.0),
                std::memory_order_relaxed);
            break;
        default:
            break;
    }
}

// ==============================================================================
// Parameter Registration (for Controller)
// ==============================================================================

inline void registerDigitalParams(Steinberg::Vst::ParameterContainer& parameters) {
    using namespace Steinberg;
    using namespace Steinberg::Vst;

    // Delay Time (1-10000ms)
    parameters.addParameter(
        STR16("Digital Delay Time"),
        STR16("ms"),
        0,
        0.050,  // default: 500ms normalized = (500-1)/9999
        ParameterInfo::kCanAutomate,
        kDigitalDelayTimeId);

    // Time Mode (Free/Synced) - MUST use StringListParameter
    parameters.addParameter(createDropdownParameterWithDefault(
        STR16("Digital Time Mode"), kDigitalTimeModeId,
        1,  // default: Synced (index 1)
        {STR16("Free"), STR16("Synced")}
    ));

    // Note Value - uses centralized dropdown strings
    parameters.addParameter(createNoteValueDropdown(
        STR16("Digital Note Value"), kDigitalNoteValueId,
        Parameters::kNoteValueDropdownStrings,
        Parameters::kNoteValueDropdownCount,
        Parameters::kNoteValueDefaultIndex
    ));

    // Feedback (0-120%)
    parameters.addParameter(
        STR16("Digital Feedback"),
        STR16("%"),
        0,
        0.333,  // default: 40%
        ParameterInfo::kCanAutomate,
        kDigitalFeedbackId);

    // Limiter Character - MUST use StringListParameter
    parameters.addParameter(createDropdownParameter(
        STR16("Digital Limiter"), kDigitalLimiterCharacterId,
        {STR16("Soft"), STR16("Medium"), STR16("Hard")}
    ));

    // Era - MUST use StringListParameter
    parameters.addParameter(createDropdownParameter(
        STR16("Digital Era"), kDigitalEraId,
        {STR16("Pristine"), STR16("80s Digital"), STR16("Lo-Fi")}
    ));

    // Age (0-100%)
    parameters.addParameter(
        STR16("Digital Age"),
        STR16("%"),
        0,
        0,  // default: 0%
        ParameterInfo::kCanAutomate,
        kDigitalAgeId);

    // Modulation Depth (0-100%)
    parameters.addParameter(
        STR16("Digital Mod Depth"),
        STR16("%"),
        0,
        0,  // default: 0%
        ParameterInfo::kCanAutomate,
        kDigitalModDepthId);

    // Modulation Rate (0.1-10Hz)
    parameters.addParameter(
        STR16("Digital Mod Rate"),
        STR16("Hz"),
        0,
        0.091,  // default: 1Hz normalized = (1-0.1)/9.9
        ParameterInfo::kCanAutomate,
        kDigitalModRateId);

    // Modulation Waveform - MUST use StringListParameter
    parameters.addParameter(createDropdownParameter(
        STR16("Digital Mod Waveform"), kDigitalModWaveformId,
        {STR16("Sine"), STR16("Triangle"), STR16("Saw Up"), STR16("Saw Down"), STR16("Square"), STR16("Random")}
    ));

    // Mix (0-100%)
    parameters.addParameter(
        STR16("Digital Mix"),
        STR16("%"),
        0,
        0.5,  // default: 50%
        ParameterInfo::kCanAutomate,
        kDigitalMixId);

    // Width (0-200%)
    parameters.addParameter(
        STR16("Digital Width"),
        STR16("%"),
        0,
        0.5,  // default: 100%
        ParameterInfo::kCanAutomate,
        kDigitalWidthId);

    // Wavefold Amount (0-100%)
    parameters.addParameter(
        STR16("Digital Wavefold"),
        STR16("%"),
        0,
        0.0,  // default: 0% (disabled)
        ParameterInfo::kCanAutomate,
        kDigitalWavefoldAmountId);

    // Wavefold Type - MUST use StringListParameter
    parameters.addParameter(createDropdownParameter(
        STR16("Digital Wavefold Type"), kDigitalWavefoldTypeId,
        {STR16("Simple"), STR16("Serge"), STR16("Buchla"), STR16("Lockhart")}
    ));

    // Wavefold Symmetry (-100% to +100%)
    parameters.addParameter(
        STR16("Digital Wavefold Sym"),
        STR16("%"),
        0,
        0.5,  // default: 0% (centered)
        ParameterInfo::kCanAutomate,
        kDigitalWavefoldSymmetryId);
}

// ==============================================================================
// Parameter Display Formatting (for Controller)
// ==============================================================================

inline Steinberg::tresult formatDigitalParam(
    Steinberg::Vst::ParamID id,
    Steinberg::Vst::ParamValue normalizedValue,
    Steinberg::Vst::String128 string) {

    using namespace Steinberg;

    switch (id) {
        case kDigitalDelayTimeId: {
            float ms = static_cast<float>(1.0 + normalizedValue * 9999.0);
            if (ms >= 1000.0f) {
                return formatParamText(string, "%.2f s", ms / 1000.0f);
            }
            return formatParamText(string, "%.1f ms", ms);
        }

        // kDigitalTimeModeId: handled by StringListParameter::toString() automatically
        // kDigitalNoteValueId: handled by StringListParameter::toString() automatically

        case kDigitalFeedbackId: {
            float percent = static_cast<float>(normalizedValue * 120.0);
            return formatParamText(string, "%.0f%%", percent);
        }

        // kDigitalLimiterCharacterId: handled by StringListParameter::toString() automatically
        // kDigitalEraId: handled by StringListParameter::toString() automatically

        case kDigitalAgeId: {
            float percent = static_cast<float>(normalizedValue * 100.0);
            return formatParamText(string, "%.0f%%", percent);
        }

        case kDigitalModDepthId: {
            float percent = static_cast<float>(normalizedValue * 100.0);
            return formatParamText(string, "%.0f%%", percent);
        }

        case kDigitalModRateId: {
            float hz = static_cast<float>(0.1 + normalizedValue * 9.9);
            return formatParamText(string, "%.2f Hz", hz);
        }

        // kDigitalModWaveformId: handled by StringListParameter::toString() automatically

        case kDigitalMixId: {
            float percent = static_cast<float>(normalizedValue * 100.0);
            return formatParamText(string, "%.0f%%", percent);
        }

        case kDigitalWidthId: {
            float percent = static_cast<float>(normalizedValue * 200.0);
            return formatParamText(string, "%.0f%%", percent);
        }

        case kDigitalWavefoldAmountId: {
            float percent = static_cast<float>(normalizedValue * 100.0);
            return formatParamText(string, "%.0f%%", percent);
        }

        // kDigitalWavefoldTypeId: handled by StringListParameter::toString() automatically

        case kDigitalWavefoldSymmetryId: {
            float percent = static_cast<float>((normalizedValue - 0.5) * 200.0);  // -100 to +100
            return formatParamText(string, "%+.0f%%", percent);
        }
        default:
            break;
    }

    return Steinberg::kResultFalse;
}

// ==============================================================================
// State Persistence
// ==============================================================================

inline void writeDigitalState(const DigitalState& state, Steinberg::IBStreamer& streamer) {
    streamer.writeFloat(state.delayTime);
    streamer.writeInt32(state.timeMode);
    streamer.writeInt32(state.noteValue);
    streamer.writeFloat(state.feedback);
    streamer.writeInt32(state.limiterCharacter);
    streamer.writeInt32(state.era);
    streamer.writeFloat(state.age);
    streamer.writeFloat(state.modulationDepth);
    streamer.writeFloat(state.modulationRate);
    streamer.writeInt32(state.modulationWaveform);
    streamer.writeFloat(state.mix);
    streamer.writeFloat(state.width);
    streamer.writeFloat(state.wavefoldAmount);
    streamer.writeInt32(state.wavefoldType);
    streamer.writeFloat(state.wavefoldSymmetry);
}

inline void readDigitalState(DigitalState& state, Steinberg::IBStreamer& streamer) {
    float floatVal = 0.0f;
    Steinberg::int32 intVal = 0;

    streamer.readFloat(floatVal);
    state.delayTime = floatVal;

    streamer.readInt32(intVal);
    state.timeMode = intVal;

    streamer.readInt32(intVal);
    state.noteValue = intVal;

    streamer.readFloat(floatVal);
    state.feedback = floatVal;

    streamer.readInt32(intVal);
    state.limiterCharacter = intVal;

    streamer.readInt32(intVal);
    state.era = intVal;

    streamer.readFloat(floatVal);
    state.age = floatVal;

    streamer.readFloat(floatVal);
    state.modulationDepth = floatVal;

    streamer.readFloat(floatVal);
    state.modulationRate = floatVal;

    streamer.readInt32(intVal);
    state.modulationWaveform = intVal;

    streamer.readFloat(floatVal);
    state.mix = floatVal;

    streamer.readFloat(floatVal);
    state.width = floatVal;

    streamer.readFloat(floatVal);
    state.wavefoldAmount = floatVal;

    streamer.readInt32(intVal);
    state.wavefoldType = intVal;

    streamer.readFloat(floatVal);
    state.wavefoldSymmetry = floatVal;
}

// ==============================================================================
// Controller State Sync (from the saved fields)
// ==============================================================================
// Template function that maps the saved fields to normalized values through a callback with
// (paramId, normalizedValue). componentStateToController uses it (from setComponentState,
// which a preset-browser load also runs).
// ==============================================================================

template<typename SetParamFunc>
inline void digitalStateToController(const DigitalState& state, SetParamFunc setParam)
{
    using namespace Steinberg;

    int32 intVal = 0;
    float floatVal = 0.0f;

    // Delay Time: 1-10000ms -> normalized = (val-1)/9999
    floatVal = state.delayTime;
    setParam(kDigitalDelayTimeId, static_cast<double>((floatVal - 1.0f) / 9999.0f));

    // Time Mode
    intVal = state.timeMode;
    setParam(kDigitalTimeModeId, intVal != 0 ? 1.0 : 0.0);

    // Note Value: 0-19 -> normalized = val/19
    intVal = state.noteValue;
    setParam(kDigitalNoteValueId, static_cast<double>(intVal) / (Parameters::kNoteValueDropdownCount - 1));

    // Feedback: 0-1.2 -> normalized = val/1.2
    floatVal = state.feedback;
    setParam(kDigitalFeedbackId, static_cast<double>(floatVal / 1.2f));

    // Limiter Character: 0-2 -> normalized = val/2
    intVal = state.limiterCharacter;
    setParam(kDigitalLimiterCharacterId, static_cast<double>(intVal) / 2.0);

    // Era: 0-2 -> normalized = val/2
    intVal = state.era;
    setParam(kDigitalEraId, static_cast<double>(intVal) / 2.0);

    // Age: 0-1 -> normalized = val
    floatVal = state.age;
    setParam(kDigitalAgeId, static_cast<double>(floatVal));

    // Mod Depth: 0-1 -> normalized = val
    floatVal = state.modulationDepth;
    setParam(kDigitalModDepthId, static_cast<double>(floatVal));

    // Mod Rate: 0.1-10Hz -> normalized = (val-0.1)/9.9
    floatVal = state.modulationRate;
    setParam(kDigitalModRateId, static_cast<double>((floatVal - 0.1f) / 9.9f));

    // Mod Waveform: 0-5 -> normalized = val/5
    intVal = state.modulationWaveform;
    setParam(kDigitalModWaveformId, static_cast<double>(intVal) / 5.0);

    // Mix: 0-1 -> normalized = val
    floatVal = state.mix;
    setParam(kDigitalMixId, static_cast<double>(floatVal));

    // Width: 0-200% -> normalized = val/200
    floatVal = state.width;
    setParam(kDigitalWidthId, static_cast<double>(floatVal / 200.0f));

    // Wavefold Amount: 0-100% -> normalized = val/100
    floatVal = state.wavefoldAmount;
    setParam(kDigitalWavefoldAmountId, static_cast<double>(floatVal / 100.0f));

    // Wavefold Type: 0-3 -> normalized = val/3
    intVal = state.wavefoldType;
    setParam(kDigitalWavefoldTypeId, static_cast<double>(intVal) / 3.0);

    // Wavefold Symmetry: -1 to +1 -> normalized = (val+1)/2
    floatVal = state.wavefoldSymmetry;
    setParam(kDigitalWavefoldSymmetryId, static_cast<double>((floatVal + 1.0f) / 2.0f));
}

// Convenience wrapper for setComponentState path

} // namespace Iterum
