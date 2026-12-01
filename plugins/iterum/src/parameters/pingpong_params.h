#pragma once

// ==============================================================================
// PingPong Delay Parameters
// ==============================================================================
// Parameter pack for PingPong Delay (spec 027)
// ID Range: 700-799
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

struct PingPongParams {
    std::atomic<float> delayTime{500.0f};       // 1-10000ms
    std::atomic<int> timeMode{1};               // 0=Free, 1=Synced (default: Synced)
    std::atomic<int> noteValue{Parameters::kNoteValueDefaultIndex};  // 0-19 (note values)
    std::atomic<int> lrRatio{0};                // 0-6 (ratio presets)
    std::atomic<float> feedback{0.5f};          // 0-1.2
    std::atomic<float> crossFeedback{1.0f};     // 0-1 (0=dual mono, 1=full ping-pong)
    std::atomic<float> width{100.0f};           // 0-200%
    std::atomic<float> modulationDepth{0.0f};   // 0-1
    std::atomic<float> modulationRate{1.0f};    // 0.1-10Hz
    std::atomic<float> mix{0.5f};               // 0-1
};

// ==============================================================================
// PingPongState: the saved fields, plain (state-path Phase 5)
// ==============================================================================
// What the component state holds for this mode, in PingPongParams' units. The one
// writer and reader (parameters/component_state.h) go through it.
struct PingPongState {
    float delayTime{500.0f};
    int timeMode{1};
    int noteValue{Parameters::kNoteValueDefaultIndex};
    int lrRatio{0};
    float feedback{0.5f};
    float crossFeedback{1.0f};
    float width{100.0f};
    float modulationDepth{0.0f};
    float modulationRate{1.0f};
    float mix{0.5f};
};

/// The saved fields of @p params.
inline PingPongState toPingPongState(const PingPongParams& params) {
    PingPongState s;
    s.delayTime = params.delayTime.load(std::memory_order_relaxed);
    s.timeMode = params.timeMode.load(std::memory_order_relaxed);
    s.noteValue = params.noteValue.load(std::memory_order_relaxed);
    s.lrRatio = params.lrRatio.load(std::memory_order_relaxed);
    s.feedback = params.feedback.load(std::memory_order_relaxed);
    s.crossFeedback = params.crossFeedback.load(std::memory_order_relaxed);
    s.width = params.width.load(std::memory_order_relaxed);
    s.modulationDepth = params.modulationDepth.load(std::memory_order_relaxed);
    s.modulationRate = params.modulationRate.load(std::memory_order_relaxed);
    s.mix = params.mix.load(std::memory_order_relaxed);
    return s;
}

/// Stores @p s into @p params.
inline void applyPingPongState(const PingPongState& s, PingPongParams& params) {
    params.delayTime.store(s.delayTime, std::memory_order_relaxed);
    params.timeMode.store(s.timeMode, std::memory_order_relaxed);
    params.noteValue.store(s.noteValue, std::memory_order_relaxed);
    params.lrRatio.store(s.lrRatio, std::memory_order_relaxed);
    params.feedback.store(s.feedback, std::memory_order_relaxed);
    params.crossFeedback.store(s.crossFeedback, std::memory_order_relaxed);
    params.width.store(s.width, std::memory_order_relaxed);
    params.modulationDepth.store(s.modulationDepth, std::memory_order_relaxed);
    params.modulationRate.store(s.modulationRate, std::memory_order_relaxed);
    params.mix.store(s.mix, std::memory_order_relaxed);
}

// ==============================================================================
// Parameter Change Handler
// ==============================================================================

inline void handlePingPongParamChange(
    PingPongParams& params,
    Steinberg::Vst::ParamID id,
    Steinberg::Vst::ParamValue normalizedValue) {

    using namespace Steinberg;

    switch (id) {
        case kPingPongDelayTimeId:
            // 1-10000ms
            params.delayTime.store(
                static_cast<float>(1.0 + normalizedValue * 9999.0),
                std::memory_order_relaxed);
            break;
        case kPingPongTimeModeId:
            // 0-1
            params.timeMode.store(
                normalizedValue >= 0.5 ? 1 : 0,
                std::memory_order_relaxed);
            break;
        case kPingPongNoteValueId:
            // 0-19 (note values)
            params.noteValue.store(
                static_cast<int>(normalizedValue * (Parameters::kNoteValueDropdownCount - 1) + 0.5),
                std::memory_order_relaxed);
            break;
        case kPingPongLRRatioId:
            // 0-6
            params.lrRatio.store(
                static_cast<int>(normalizedValue * 6.0 + 0.5),
                std::memory_order_relaxed);
            break;
        case kPingPongFeedbackId:
            // 0-1.2
            params.feedback.store(
                static_cast<float>(normalizedValue * 1.2),
                std::memory_order_relaxed);
            break;
        case kPingPongCrossFeedbackId:
            // 0-1
            params.crossFeedback.store(
                static_cast<float>(normalizedValue),
                std::memory_order_relaxed);
            break;
        case kPingPongWidthId:
            // 0-200%
            params.width.store(
                static_cast<float>(normalizedValue * 200.0),
                std::memory_order_relaxed);
            break;
        case kPingPongModDepthId:
            // 0-1
            params.modulationDepth.store(
                static_cast<float>(normalizedValue),
                std::memory_order_relaxed);
            break;
        case kPingPongModRateId:
            // 0.1-10Hz
            params.modulationRate.store(
                static_cast<float>(0.1 + normalizedValue * 9.9),
                std::memory_order_relaxed);
            break;
        case kPingPongMixId:
            // 0-1
            params.mix.store(
                static_cast<float>(normalizedValue),
                std::memory_order_relaxed);
            break;
        default:
            break;
    }
}

// ==============================================================================
// Parameter Registration (for Controller)
// ==============================================================================

inline void registerPingPongParams(Steinberg::Vst::ParameterContainer& parameters) {
    using namespace Steinberg;
    using namespace Steinberg::Vst;

    // Delay Time (1-10000ms)
    parameters.addParameter(
        STR16("PingPong Delay Time"),
        STR16("ms"),
        0,
        0.050,  // default: 500ms
        ParameterInfo::kCanAutomate,
        kPingPongDelayTimeId);

    // Time Mode (Free/Synced) - MUST use StringListParameter
    parameters.addParameter(createDropdownParameterWithDefault(
        STR16("PingPong Time Mode"), kPingPongTimeModeId,
        1,  // default: Synced (index 1)
        {STR16("Free"), STR16("Synced")}
    ));

    // Note Value - uses centralized dropdown strings
    parameters.addParameter(createNoteValueDropdown(
        STR16("PingPong Note Value"), kPingPongNoteValueId,
        Parameters::kNoteValueDropdownStrings,
        Parameters::kNoteValueDropdownCount,
        Parameters::kNoteValueDefaultIndex
    ));

    // L/R Ratio - MUST use StringListParameter
    parameters.addParameter(createDropdownParameter(
        STR16("PingPong L/R Ratio"), kPingPongLRRatioId,
        {STR16("1:1"), STR16("2:1"), STR16("3:2"), STR16("4:3"), STR16("1:2"), STR16("2:3"), STR16("3:4")}
    ));

    // Feedback (0-120%)
    parameters.addParameter(
        STR16("PingPong Feedback"),
        STR16("%"),
        0,
        0.417,  // default: 50%
        ParameterInfo::kCanAutomate,
        kPingPongFeedbackId);

    // Cross-Feedback (0-100%)
    parameters.addParameter(
        STR16("PingPong Cross-Feedback"),
        STR16("%"),
        0,
        1.0,  // default: 100% (full ping-pong)
        ParameterInfo::kCanAutomate,
        kPingPongCrossFeedbackId);

    // Width (0-200%)
    parameters.addParameter(
        STR16("PingPong Width"),
        STR16("%"),
        0,
        0.5,  // default: 100%
        ParameterInfo::kCanAutomate,
        kPingPongWidthId);

    // Modulation Depth (0-100%)
    parameters.addParameter(
        STR16("PingPong Mod Depth"),
        STR16("%"),
        0,
        0,  // default: 0%
        ParameterInfo::kCanAutomate,
        kPingPongModDepthId);

    // Modulation Rate (0.1-10Hz)
    parameters.addParameter(
        STR16("PingPong Mod Rate"),
        STR16("Hz"),
        0,
        0.091,  // default: 1Hz
        ParameterInfo::kCanAutomate,
        kPingPongModRateId);

    // Mix (0-100%)
    parameters.addParameter(
        STR16("PingPong Mix"),
        STR16("%"),
        0,
        0.5,  // default: 50%
        ParameterInfo::kCanAutomate,
        kPingPongMixId);
}

// ==============================================================================
// Parameter Display Formatting (for Controller)
// ==============================================================================

inline Steinberg::tresult formatPingPongParam(
    Steinberg::Vst::ParamID id,
    Steinberg::Vst::ParamValue normalizedValue,
    Steinberg::Vst::String128 string) {

    using namespace Steinberg;

    switch (id) {
        case kPingPongDelayTimeId: {
            float ms = static_cast<float>(1.0 + normalizedValue * 9999.0);
            if (ms >= 1000.0f) {
                return formatParamText(string, "%.2f s", ms / 1000.0f);
            }
            return formatParamText(string, "%.1f ms", ms);
        }

        // kPingPongTimeModeId: handled by StringListParameter::toString() automatically
        // kPingPongNoteValueId: handled by StringListParameter::toString() automatically
        // kPingPongLRRatioId: handled by StringListParameter::toString() automatically

        case kPingPongFeedbackId: {
            float percent = static_cast<float>(normalizedValue * 120.0);
            return formatParamText(string, "%.0f%%", percent);
        }

        case kPingPongCrossFeedbackId: {
            float percent = static_cast<float>(normalizedValue * 100.0);
            return formatParamText(string, "%.0f%%", percent);
        }

        case kPingPongWidthId: {
            float percent = static_cast<float>(normalizedValue * 200.0);
            return formatParamText(string, "%.0f%%", percent);
        }

        case kPingPongModDepthId: {
            float percent = static_cast<float>(normalizedValue * 100.0);
            return formatParamText(string, "%.0f%%", percent);
        }

        case kPingPongModRateId: {
            float hz = static_cast<float>(0.1 + normalizedValue * 9.9);
            return formatParamText(string, "%.2f Hz", hz);
        }

        case kPingPongMixId: {
            float percent = static_cast<float>(normalizedValue * 100.0);
            return formatParamText(string, "%.0f%%", percent);
        }
        default:
            break;
    }

    return Steinberg::kResultFalse;
}

// ==============================================================================
// State Persistence
// ==============================================================================

inline void writePingPongState(const PingPongState& state, Steinberg::IBStreamer& streamer) {
    streamer.writeFloat(state.delayTime);
    streamer.writeInt32(state.timeMode);
    streamer.writeInt32(state.noteValue);
    streamer.writeInt32(state.lrRatio);
    streamer.writeFloat(state.feedback);
    streamer.writeFloat(state.crossFeedback);
    streamer.writeFloat(state.width);
    streamer.writeFloat(state.modulationDepth);
    streamer.writeFloat(state.modulationRate);
    streamer.writeFloat(state.mix);
}

inline void readPingPongState(PingPongState& state, Steinberg::IBStreamer& streamer) {
    float floatVal = 0.0f;
    Steinberg::int32 intVal = 0;

    streamer.readFloat(floatVal);
    state.delayTime = floatVal;

    streamer.readInt32(intVal);
    state.timeMode = intVal;

    streamer.readInt32(intVal);
    state.noteValue = intVal;

    streamer.readInt32(intVal);
    state.lrRatio = intVal;

    streamer.readFloat(floatVal);
    state.feedback = floatVal;

    streamer.readFloat(floatVal);
    state.crossFeedback = floatVal;

    streamer.readFloat(floatVal);
    state.width = floatVal;

    streamer.readFloat(floatVal);
    state.modulationDepth = floatVal;

    streamer.readFloat(floatVal);
    state.modulationRate = floatVal;

    streamer.readFloat(floatVal);
    state.mix = floatVal;
}

// ==============================================================================
// Controller State Sync (from the saved fields)
// ==============================================================================
// Template function that maps the saved fields to normalized values through a callback with
// (paramId, normalizedValue). componentStateToController uses it (from setComponentState,
// which a preset-browser load also runs).
// ==============================================================================

template<typename SetParamFunc>
inline void pingPongStateToController(const PingPongState& state, SetParamFunc setParam)
{
    using namespace Steinberg;

    int32 intVal = 0;
    float floatVal = 0.0f;

    // Delay Time: 1-10000ms -> normalized = (val-1)/9999
    floatVal = state.delayTime;
    setParam(kPingPongDelayTimeId, static_cast<double>((floatVal - 1.0f) / 9999.0f));

    // Time Mode
    intVal = state.timeMode;
    setParam(kPingPongTimeModeId, intVal != 0 ? 1.0 : 0.0);

    // Note Value: 0-19 -> normalized = val/19
    intVal = state.noteValue;
    setParam(kPingPongNoteValueId, static_cast<double>(intVal) / (Parameters::kNoteValueDropdownCount - 1));

    // L/R Ratio: 0-6 -> normalized = val/6
    intVal = state.lrRatio;
    setParam(kPingPongLRRatioId, static_cast<double>(intVal) / 6.0);

    // Feedback: 0-1.2 -> normalized = val/1.2
    floatVal = state.feedback;
    setParam(kPingPongFeedbackId, static_cast<double>(floatVal / 1.2f));

    // Cross-Feedback: 0-1 -> normalized = val
    floatVal = state.crossFeedback;
    setParam(kPingPongCrossFeedbackId, static_cast<double>(floatVal));

    // Width: 0-200 -> normalized = val/200
    floatVal = state.width;
    setParam(kPingPongWidthId, static_cast<double>(floatVal / 200.0f));

    // Mod Depth: 0-1 -> normalized = val
    floatVal = state.modulationDepth;
    setParam(kPingPongModDepthId, static_cast<double>(floatVal));

    // Mod Rate: 0.1-10Hz -> normalized = (val-0.1)/9.9
    floatVal = state.modulationRate;
    setParam(kPingPongModRateId, static_cast<double>((floatVal - 0.1f) / 9.9f));

    // Mix: 0-1 -> normalized = val
    floatVal = state.mix;
    setParam(kPingPongMixId, static_cast<double>(floatVal));
}

// Convenience wrapper for setComponentState path

} // namespace Iterum
