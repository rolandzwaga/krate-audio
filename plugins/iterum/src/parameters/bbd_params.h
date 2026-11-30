#pragma once

// ==============================================================================
// BBD Delay Parameters
// ==============================================================================
// Parameter pack for BBD Delay (spec 025)
// ID Range: 500-599
// ==============================================================================

#include "plugin_ids.h"
#include "controller/parameter_helpers.h"
#include "parameters/note_value_ui.h"
#include "parameters/param_display.h"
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

struct BBDParams {
    std::atomic<float> delayTime{300.0f};      // 20-1000ms
    std::atomic<int> timeMode{1};              // 0=Free, 1=Synced (spec 043)
    std::atomic<int> noteValue{Parameters::kNoteValueDefaultIndex};  // 0-19 (note values)
    std::atomic<float> feedback{0.4f};         // 0-1.2
    std::atomic<float> modulationDepth{0.0f};  // 0-1
    std::atomic<float> modulationRate{0.5f};   // 0.1-10Hz
    std::atomic<float> age{0.2f};              // 0-1
    std::atomic<int> era{0};                   // 0-3 (MN3005, MN3007, MN3205, SAD1024)
    std::atomic<float> mix{0.5f};              // 0-1
};

// ==============================================================================
// BBDState: the saved fields, plain (state-path Phase 5)
// ==============================================================================
// What the component state holds for this mode, in BBDParams' units. The one
// writer and reader (parameters/component_state.h) go through it.
struct BBDState {
    float delayTime{300.0f};
    int timeMode{1};
    int noteValue{Parameters::kNoteValueDefaultIndex};
    float feedback{0.4f};
    float modulationDepth{0.0f};
    float modulationRate{0.5f};
    float age{0.2f};
    int era{0};
    float mix{0.5f};
};

/// The saved fields of @p params.
inline BBDState toBBDState(const BBDParams& params) {
    BBDState s;
    s.delayTime = params.delayTime.load(std::memory_order_relaxed);
    s.timeMode = params.timeMode.load(std::memory_order_relaxed);
    s.noteValue = params.noteValue.load(std::memory_order_relaxed);
    s.feedback = params.feedback.load(std::memory_order_relaxed);
    s.modulationDepth = params.modulationDepth.load(std::memory_order_relaxed);
    s.modulationRate = params.modulationRate.load(std::memory_order_relaxed);
    s.age = params.age.load(std::memory_order_relaxed);
    s.era = params.era.load(std::memory_order_relaxed);
    s.mix = params.mix.load(std::memory_order_relaxed);
    return s;
}

/// Stores @p s into @p params.
inline void applyBBDState(const BBDState& s, BBDParams& params) {
    params.delayTime.store(s.delayTime, std::memory_order_relaxed);
    params.timeMode.store(s.timeMode, std::memory_order_relaxed);
    params.noteValue.store(s.noteValue, std::memory_order_relaxed);
    params.feedback.store(s.feedback, std::memory_order_relaxed);
    params.modulationDepth.store(s.modulationDepth, std::memory_order_relaxed);
    params.modulationRate.store(s.modulationRate, std::memory_order_relaxed);
    params.age.store(s.age, std::memory_order_relaxed);
    params.era.store(s.era, std::memory_order_relaxed);
    params.mix.store(s.mix, std::memory_order_relaxed);
}

// ==============================================================================
// Parameter Change Handler
// ==============================================================================

inline void handleBBDParamChange(
    BBDParams& params,
    Steinberg::Vst::ParamID id,
    Steinberg::Vst::ParamValue normalizedValue) {

    using namespace Steinberg;

    switch (id) {
        case kBBDDelayTimeId:
            // 20-1000ms
            params.delayTime.store(
                static_cast<float>(20.0 + normalizedValue * 980.0),
                std::memory_order_relaxed);
            break;
        case kBBDTimeModeId:
            // 0=Free, 1=Synced
            params.timeMode.store(
                normalizedValue >= 0.5 ? 1 : 0,
                std::memory_order_relaxed);
            break;
        case kBBDNoteValueId:
            // 0-19 (note values)
            params.noteValue.store(
                static_cast<int>(normalizedValue * (Parameters::kNoteValueDropdownCount - 1) + 0.5),
                std::memory_order_relaxed);
            break;
        case kBBDFeedbackId:
            // 0-1.2
            params.feedback.store(
                static_cast<float>(normalizedValue * 1.2),
                std::memory_order_relaxed);
            break;
        case kBBDModDepthId:
            // 0-1
            params.modulationDepth.store(
                static_cast<float>(normalizedValue),
                std::memory_order_relaxed);
            break;
        case kBBDModRateId:
            // 0.1-10Hz
            params.modulationRate.store(
                static_cast<float>(0.1 + normalizedValue * 9.9),
                std::memory_order_relaxed);
            break;
        case kBBDAgeId:
            // 0-1
            params.age.store(
                static_cast<float>(normalizedValue),
                std::memory_order_relaxed);
            break;
        case kBBDEraId:
            // 0-3
            params.era.store(
                static_cast<int>(normalizedValue * 3.0 + 0.5),
                std::memory_order_relaxed);
            break;
        case kBBDMixId:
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

inline void registerBBDParams(Steinberg::Vst::ParameterContainer& parameters) {
    using namespace Steinberg;
    using namespace Steinberg::Vst;

    // Delay Time (20-1000ms)
    parameters.addParameter(
        STR16("BBD Delay Time"),
        STR16("ms"),
        0,
        0.286,  // default: 300ms normalized = (300-20)/980
        ParameterInfo::kCanAutomate,
        kBBDDelayTimeId);

    // Time Mode (Free/Synced) - spec 043
    parameters.addParameter(createDropdownParameterWithDefault(
        STR16("BBD Time Mode"), kBBDTimeModeId,
        1,  // default: Synced (index 1)
        {STR16("Free"), STR16("Synced")}
    ));

    // Note Value - uses centralized dropdown strings (spec 043)
    parameters.addParameter(createNoteValueDropdown(
        STR16("BBD Note Value"), kBBDNoteValueId,
        Parameters::kNoteValueDropdownStrings,
        Parameters::kNoteValueDropdownCount,
        Parameters::kNoteValueDefaultIndex
    ));

    // Feedback (0-120%)
    parameters.addParameter(
        STR16("BBD Feedback"),
        STR16("%"),
        0,
        0.333,  // default: 40% normalized = 0.4/1.2
        ParameterInfo::kCanAutomate,
        kBBDFeedbackId);

    // Modulation Depth (0-100%)
    parameters.addParameter(
        STR16("BBD Mod Depth"),
        STR16("%"),
        0,
        0,  // default: 0%
        ParameterInfo::kCanAutomate,
        kBBDModDepthId);

    // Modulation Rate (0.1-10Hz)
    parameters.addParameter(
        STR16("BBD Mod Rate"),
        STR16("Hz"),
        0,
        0.040,  // default: 0.5Hz normalized = (0.5-0.1)/9.9
        ParameterInfo::kCanAutomate,
        kBBDModRateId);

    // Age (0-100%)
    parameters.addParameter(
        STR16("BBD Age"),
        STR16("%"),
        0,
        0.2,  // default: 20%
        ParameterInfo::kCanAutomate,
        kBBDAgeId);

    // Era (4 chip models) - MUST use StringListParameter for correct toPlain()
    // DIAGNOSTIC: Using explicit calls like Mode selector to test if helper is the issue
    {
        auto* eraParam = new Steinberg::Vst::StringListParameter(
            STR16("BBD Era"),
            kBBDEraId,
            nullptr,
            ParameterInfo::kCanAutomate | ParameterInfo::kIsList
        );
        eraParam->appendString(STR16("MN3005"));
        eraParam->appendString(STR16("MN3007"));
        eraParam->appendString(STR16("MN3205"));
        eraParam->appendString(STR16("SAD1024"));
        parameters.addParameter(eraParam);
    }

    // Mix (0-100%)
    parameters.addParameter(
        STR16("BBD Mix"),
        STR16("%"),
        0,
        0.5,  // default: 50%
        ParameterInfo::kCanAutomate,
        kBBDMixId);
}

// ==============================================================================
// Parameter Display Formatting (for Controller)
// ==============================================================================

inline Steinberg::tresult formatBBDParam(
    Steinberg::Vst::ParamID id,
    Steinberg::Vst::ParamValue normalizedValue,
    Steinberg::Vst::String128 string) {

    using namespace Steinberg;

    switch (id) {
        case kBBDDelayTimeId: {
            float ms = static_cast<float>(20.0 + normalizedValue * 980.0);
            if (ms >= 1000.0f) {
                return formatParamText(string, "%.2f s", ms / 1000.0f);
            }
            return formatParamText(string, "%.1f ms", ms);
        }

        case kBBDFeedbackId: {
            float percent = static_cast<float>(normalizedValue * 120.0);
            return formatParamText(string, "%.0f%%", percent);
        }

        case kBBDModDepthId: {
            float percent = static_cast<float>(normalizedValue * 100.0);
            return formatParamText(string, "%.0f%%", percent);
        }

        case kBBDModRateId: {
            float hz = static_cast<float>(0.1 + normalizedValue * 9.9);
            return formatParamText(string, "%.2f Hz", hz);
        }

        case kBBDAgeId: {
            float percent = static_cast<float>(normalizedValue * 100.0);
            return formatParamText(string, "%.0f%%", percent);
        }

        // kBBDEraId: handled by StringListParameter::toString() automatically

        case kBBDMixId: {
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

inline void writeBBDState(const BBDState& state, Steinberg::IBStreamer& streamer) {
    streamer.writeFloat(state.delayTime);
    streamer.writeInt32(state.timeMode);
    streamer.writeInt32(state.noteValue);
    streamer.writeFloat(state.feedback);
    streamer.writeFloat(state.modulationDepth);
    streamer.writeFloat(state.modulationRate);
    streamer.writeFloat(state.age);
    streamer.writeInt32(state.era);
    streamer.writeFloat(state.mix);
}

inline void readBBDState(BBDState& state, Steinberg::IBStreamer& streamer) {
    float delayTime = 300.0f;
    streamer.readFloat(delayTime);
    state.delayTime = delayTime;

    Steinberg::int32 timeMode = 0;
    streamer.readInt32(timeMode);
    state.timeMode = timeMode;

    Steinberg::int32 noteValue = 4;
    streamer.readInt32(noteValue);
    state.noteValue = noteValue;

    float feedback = 0.4f;
    streamer.readFloat(feedback);
    state.feedback = feedback;

    float modulationDepth = 0.0f;
    streamer.readFloat(modulationDepth);
    state.modulationDepth = modulationDepth;

    float modulationRate = 0.5f;
    streamer.readFloat(modulationRate);
    state.modulationRate = modulationRate;

    float age = 0.2f;
    streamer.readFloat(age);
    state.age = age;

    Steinberg::int32 era = 0;
    streamer.readInt32(era);
    state.era = era;

    float mix = 0.5f;
    streamer.readFloat(mix);
    state.mix = mix;
}

// ==============================================================================
// Controller State Sync (from the saved fields)
// ==============================================================================
// Template function that maps the saved fields to normalized values through a callback with
// (paramId, normalizedValue). componentStateToController uses it (from setComponentState,
// which a preset-browser load also runs).
// ==============================================================================

template<typename SetParamFunc>
inline void bbdStateToController(const BBDState& state, SetParamFunc setParam)
{
    using namespace Steinberg;

    int32 intVal = 0;
    float floatVal = 0.0f;

    // Delay Time: 20-1000ms -> normalized = (val-20)/980
    floatVal = state.delayTime;
    setParam(kBBDDelayTimeId, static_cast<double>((floatVal - 20.0f) / 980.0f));

    // Time Mode: 0-1 -> normalized = val
    intVal = state.timeMode;
    setParam(kBBDTimeModeId, intVal != 0 ? 1.0 : 0.0);

    // Note Value: 0-19 -> normalized = val/19
    intVal = state.noteValue;
    setParam(kBBDNoteValueId, static_cast<double>(intVal) / (Parameters::kNoteValueDropdownCount - 1));

    // Feedback: 0-1.2 -> normalized = val/1.2
    floatVal = state.feedback;
    setParam(kBBDFeedbackId, static_cast<double>(floatVal / 1.2f));

    // Modulation Depth: 0-1 -> normalized = val
    floatVal = state.modulationDepth;
    setParam(kBBDModDepthId, static_cast<double>(floatVal));

    // Modulation Rate: 0.1-10Hz -> normalized = (val-0.1)/9.9
    floatVal = state.modulationRate;
    setParam(kBBDModRateId, static_cast<double>((floatVal - 0.1f) / 9.9f));

    // Age: 0-1 -> normalized = val
    floatVal = state.age;
    setParam(kBBDAgeId, static_cast<double>(floatVal));

    // Era: 0-3 -> normalized = val/3
    intVal = state.era;
    setParam(kBBDEraId, static_cast<double>(intVal) / 3.0);

    // Mix: 0-1 -> normalized = val
    floatVal = state.mix;
    setParam(kBBDMixId, static_cast<double>(floatVal));
}

// Convenience wrapper for setComponentState path

} // namespace Iterum
