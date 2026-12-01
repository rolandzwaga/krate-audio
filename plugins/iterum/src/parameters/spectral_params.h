#pragma once

// ==============================================================================
// Spectral Delay Parameters
// ==============================================================================
// Mode-specific parameter pack for Spectral Delay (spec 033)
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

#include <algorithm>
#include <atomic>
#include <cstdio>

namespace Iterum {

/// Spread Curve entries: Linear, Logarithmic, Exponential, Steps, Scatter, Random
/// (Krate::DSP::SpreadCurve order; saved as the index, so new curves go last)
inline constexpr int kSpectralSpreadCurveCount = 6;
/// Spread Direction entries: Low->High, High->Low, Center Out, Edges In, Cross
/// (Krate::DSP::SpreadDirection order; saved as the index, so new directions go last)
inline constexpr int kSpectralSpreadDirectionCount = 5;

// ==============================================================================
// SpectralParams Struct
// ==============================================================================
// Atomic parameter storage for real-time thread safety.
// All values stored in denormalized (real) units.
// ==============================================================================

struct SpectralParams {
    std::atomic<int> fftSize{1024};           // 512, 1024, 2048, 4096
    std::atomic<float> baseDelay{250.0f};     // 0-2000ms
    std::atomic<float> spread{0.0f};          // 0-2000ms
    std::atomic<int> spreadDirection{0};      // 0-2 (LowToHigh, HighToLow, CenterOut)
    std::atomic<float> feedback{0.4f};        // 0-1.2
    std::atomic<float> feedbackTilt{0.0f};    // -1.0 to +1.0
    std::atomic<bool> freeze{false};          // on/off
    std::atomic<float> diffusion{0.0f};       // 0-1
    std::atomic<float> dryWet{0.5f};          // 0-1 (dry/wet mix)
    std::atomic<int> spreadCurve{0};          // 0-1 (Linear, Logarithmic)
    std::atomic<float> stereoWidth{0.0f};     // 0-1 (stereo decorrelation)

    // Tempo Sync (spec 041)
    std::atomic<int> timeMode{1};             // 0=Free, 1=Synced
    std::atomic<int> noteValue{Parameters::kNoteValueDefaultIndex};  // 0-19 dropdown index
};

// ==============================================================================
// SpectralState: the saved fields, plain (state-path Phase 5)
// ==============================================================================
// What the component state holds for this mode, in SpectralParams' units. The one
// writer and reader (parameters/component_state.h) go through it.
struct SpectralState {
    int fftSize{1024};
    float baseDelay{250.0f};
    float spread{0.0f};
    int spreadDirection{0};
    float feedback{0.4f};
    float feedbackTilt{0.0f};
    bool freeze{false};
    float diffusion{0.0f};
    float dryWet{0.5f};
    int spreadCurve{0};
    float stereoWidth{0.0f};
    int timeMode{1};
    int noteValue{Parameters::kNoteValueDefaultIndex};
};

/// The saved fields of @p params.
inline SpectralState toSpectralState(const SpectralParams& params) {
    SpectralState s;
    s.fftSize = params.fftSize.load(std::memory_order_relaxed);
    s.baseDelay = params.baseDelay.load(std::memory_order_relaxed);
    s.spread = params.spread.load(std::memory_order_relaxed);
    s.spreadDirection = params.spreadDirection.load(std::memory_order_relaxed);
    s.feedback = params.feedback.load(std::memory_order_relaxed);
    s.feedbackTilt = params.feedbackTilt.load(std::memory_order_relaxed);
    s.freeze = params.freeze.load(std::memory_order_relaxed);
    s.diffusion = params.diffusion.load(std::memory_order_relaxed);
    s.dryWet = params.dryWet.load(std::memory_order_relaxed);
    s.spreadCurve = params.spreadCurve.load(std::memory_order_relaxed);
    s.stereoWidth = params.stereoWidth.load(std::memory_order_relaxed);
    s.timeMode = params.timeMode.load(std::memory_order_relaxed);
    s.noteValue = params.noteValue.load(std::memory_order_relaxed);
    return s;
}

/// Stores @p s into @p params.
inline void applySpectralState(const SpectralState& s, SpectralParams& params) {
    params.fftSize.store(s.fftSize, std::memory_order_relaxed);
    params.baseDelay.store(s.baseDelay, std::memory_order_relaxed);
    params.spread.store(s.spread, std::memory_order_relaxed);
    params.spreadDirection.store(s.spreadDirection, std::memory_order_relaxed);
    params.feedback.store(s.feedback, std::memory_order_relaxed);
    params.feedbackTilt.store(s.feedbackTilt, std::memory_order_relaxed);
    params.freeze.store(s.freeze, std::memory_order_relaxed);
    params.diffusion.store(s.diffusion, std::memory_order_relaxed);
    params.dryWet.store(s.dryWet, std::memory_order_relaxed);
    params.spreadCurve.store(s.spreadCurve, std::memory_order_relaxed);
    params.stereoWidth.store(s.stereoWidth, std::memory_order_relaxed);
    params.timeMode.store(s.timeMode, std::memory_order_relaxed);
    params.noteValue.store(s.noteValue, std::memory_order_relaxed);
}

// ==============================================================================
// Parameter Change Handler
// ==============================================================================
// Called from Processor::processParameterChanges() when a spectral param changes.
// Denormalizes the value and stores in the atomic.
// ==============================================================================

inline void handleSpectralParamChange(
    SpectralParams& params,
    Steinberg::Vst::ParamID id,
    Steinberg::Vst::ParamValue normalizedValue) noexcept
{
    switch (id) {
        case kSpectralFFTSizeId:
            // 0-3 -> 512, 1024, 2048, 4096
            {
                int index = static_cast<int>(normalizedValue * 3.0 + 0.5);
                int sizes[] = {512, 1024, 2048, 4096};
                params.fftSize.store(sizes[std::clamp(index, 0, 3)],
                    std::memory_order_relaxed);
            }
            break;

        case kSpectralBaseDelayId:
            // 0-2000ms
            params.baseDelay.store(
                static_cast<float>(normalizedValue * 2000.0),
                std::memory_order_relaxed);
            break;

        case kSpectralSpreadId:
            // 0-2000ms
            params.spread.store(
                static_cast<float>(normalizedValue * 2000.0),
                std::memory_order_relaxed);
            break;

        case kSpectralSpreadDirectionId:
            // 0-4 (LowToHigh, HighToLow, CenterOut, EdgesIn, Cross)
            params.spreadDirection.store(
                std::clamp(static_cast<int>(normalizedValue * (kSpectralSpreadDirectionCount - 1) + 0.5),
                           0, kSpectralSpreadDirectionCount - 1),
                std::memory_order_relaxed);
            break;

        case kSpectralFeedbackId:
            // 0-1.2
            params.feedback.store(
                static_cast<float>(normalizedValue * 1.2),
                std::memory_order_relaxed);
            break;

        case kSpectralFeedbackTiltId:
            // -1.0 to +1.0
            params.feedbackTilt.store(
                static_cast<float>(-1.0 + normalizedValue * 2.0),
                std::memory_order_relaxed);
            break;

        case kSpectralFreezeId:
            // Boolean switch
            params.freeze.store(normalizedValue >= 0.5, std::memory_order_relaxed);
            break;

        case kSpectralDiffusionId:
            // 0-1
            params.diffusion.store(
                static_cast<float>(normalizedValue),
                std::memory_order_relaxed);
            break;

        case kSpectralMixId:
            // 0-1 (passthrough)
            params.dryWet.store(
                static_cast<float>(normalizedValue),
                std::memory_order_relaxed);
            break;

        case kSpectralSpreadCurveId:
            // 0-5 (Linear, Logarithmic, Exponential, Steps, Scatter, Random)
            params.spreadCurve.store(
                std::clamp(static_cast<int>(normalizedValue * (kSpectralSpreadCurveCount - 1) + 0.5),
                           0, kSpectralSpreadCurveCount - 1),
                std::memory_order_relaxed);
            break;

        case kSpectralStereoWidthId:
            // 0-1 (stereo decorrelation)
            params.stereoWidth.store(
                static_cast<float>(normalizedValue),
                std::memory_order_relaxed);
            break;

        // Tempo Sync (spec 041)
        case kSpectralTimeModeId:
            // 0=Free, 1=Synced
            params.timeMode.store(
                normalizedValue >= 0.5 ? 1 : 0,
                std::memory_order_relaxed);
            break;

        case kSpectralNoteValueId:
            // 0-19 dropdown index
            params.noteValue.store(
                static_cast<int>(normalizedValue * (Parameters::kNoteValueDropdownCount - 1) + 0.5),
                std::memory_order_relaxed);
            break;

        default:
            break;
    }
}

// ==============================================================================
// Parameter Registration
// ==============================================================================
// Called from Controller::initialize() to register all spectral parameters.
// ==============================================================================

inline void registerSpectralParams(Steinberg::Vst::ParameterContainer& parameters) {
    using namespace Steinberg;
    using namespace Steinberg::Vst;

    // FFT Size: 512, 1024, 2048, 4096 - MUST use StringListParameter
    parameters.addParameter(createDropdownParameterWithDefault(
        STR16("FFT Size"), kSpectralFFTSizeId,
        1,  // default: 1024 (index 1)
        {STR16("512"), STR16("1024"), STR16("2048"), STR16("4096")}
    ));

    // Base Delay: 0-2000ms
    parameters.addParameter(
        STR16("Base Delay"),
        STR16("ms"),
        0,
        0.125,  // 250/2000 = 0.125 (250ms default)
        ParameterInfo::kCanAutomate,
        kSpectralBaseDelayId,
        0,
        STR16("Delay")
    );

    // Spread: 0-2000ms
    parameters.addParameter(
        STR16("Spread"),
        STR16("ms"),
        0,
        0.0,  // 0ms default
        ParameterInfo::kCanAutomate,
        kSpectralSpreadId,
        0,
        STR16("Spread")
    );

    // Spread Direction - MUST use StringListParameter (kSpectralSpreadDirectionCount entries)
    parameters.addParameter(createDropdownParameter(
        STR16("Spread Dir"), kSpectralSpreadDirectionId,
        {STR16("Low->High"), STR16("High->Low"), STR16("Center Out"), STR16("Edges In"),
         STR16("Cross")}
    ));

    // Feedback: 0-120%
    parameters.addParameter(
        STR16("Feedback"),
        STR16("%"),
        0,
        0.4 / 1.2,  // 40% default
        ParameterInfo::kCanAutomate,
        kSpectralFeedbackId,
        0,
        STR16("Fdbk")
    );

    // Feedback Tilt: -100% to +100%
    parameters.addParameter(
        STR16("Feedback Tilt"),
        STR16("%"),
        0,
        0.5,  // 0% default (center)
        ParameterInfo::kCanAutomate,
        kSpectralFeedbackTiltId,
        0,
        STR16("Tilt")
    );

    // Freeze: on/off toggle
    parameters.addParameter(
        STR16("Freeze"),
        nullptr,
        1,  // stepCount 1 = toggle
        0.0,  // off default
        ParameterInfo::kCanAutomate,
        kSpectralFreezeId,
        0,
        STR16("Freeze")
    );

    // Diffusion: 0-100%
    parameters.addParameter(
        STR16("Diffusion"),
        STR16("%"),
        0,
        0.0,  // 0% default
        ParameterInfo::kCanAutomate,
        kSpectralDiffusionId,
        0,
        STR16("Diff")
    );

    // Dry/Wet: 0-100%
    parameters.addParameter(
        STR16("Dry/Wet"),
        STR16("%"),
        0,
        0.5,  // 50% default
        ParameterInfo::kCanAutomate,
        kSpectralMixId,
        0,
        STR16("Mix")
    );

    // Spread Curve - MUST use StringListParameter (kSpectralSpreadCurveCount entries)
    parameters.addParameter(createDropdownParameter(
        STR16("Spread Curve"), kSpectralSpreadCurveId,
        {STR16("Linear"), STR16("Logarithmic"), STR16("Exponential"), STR16("Steps"),
         STR16("Scatter"), STR16("Random")}
    ));

    // Stereo Width: 0-100%
    parameters.addParameter(
        STR16("Stereo Width"),
        STR16("%"),
        0,
        0.0,  // 0% default (mono-like)
        ParameterInfo::kCanAutomate,
        kSpectralStereoWidthId,
        0,
        STR16("Width")
    );

    // Tempo Sync (spec 041)
    // Time Mode: Free, Synced - MUST use StringListParameter
    parameters.addParameter(createDropdownParameterWithDefault(
        STR16("Time Mode"), kSpectralTimeModeId,
        1,  // default: Synced (index 1)
        {STR16("Free"), STR16("Synced")}
    ));

    // Note Value: uses centralized dropdown strings
    parameters.addParameter(createNoteValueDropdown(
        STR16("Note Value"), kSpectralNoteValueId,
        Parameters::kNoteValueDropdownStrings,
        Parameters::kNoteValueDropdownCount,
        Parameters::kNoteValueDefaultIndex
    ));
}

// ==============================================================================
// Parameter Display Formatting
// ==============================================================================
// Called from Controller::getParamStringByValue() to format parameter values.
// ==============================================================================

inline Steinberg::tresult formatSpectralParam(
    Steinberg::Vst::ParamID id,
    Steinberg::Vst::ParamValue valueNormalized,
    Steinberg::Vst::String128 string)
{
    using namespace Steinberg;

    switch (id) {
        // kSpectralFFTSizeId: handled by StringListParameter::toString() automatically

        case kSpectralBaseDelayId: {
            // 0-2000ms, the core time format
            double ms = valueNormalized * 2000.0;
            if (ms >= 1000.0) {
                return formatParamText(string, "%.2f s", ms / 1000.0);
            }
            return formatParamText(string, "%.1f ms", ms);
        }

        case kSpectralSpreadId: {
            // 0-2000ms (a time, not a percentage)
            double ms = valueNormalized * 2000.0;
            return formatParamText(string, "%.0f ms", ms);
        }

        // kSpectralSpreadDirectionId: handled by StringListParameter::toString() automatically

        case kSpectralFeedbackId: {
            // 0-120%
            double percent = valueNormalized * 120.0;
            return formatParamText(string, "%.0f%%", percent);
        }

        case kSpectralFeedbackTiltId: {
            // -100% to +100%
            double percent = (-1.0 + valueNormalized * 2.0) * 100.0;
            return formatParamText(string, "%+.0f%%", percent);
        }

        case kSpectralFreezeId: {
            UString(string, 128).fromAscii(
                valueNormalized >= 0.5 ? "On" : "Off");
            return kResultTrue;
        }

        case kSpectralDiffusionId:
        case kSpectralMixId:
        case kSpectralStereoWidthId: {
            // 0-100%
            double percent = valueNormalized * 100.0;
            return formatParamText(string, "%.0f%%", percent);
        }

        // kSpectralSpreadCurveId: handled by StringListParameter::toString() automatically

        default:
            return Steinberg::kResultFalse;
    }
}

// ==============================================================================
// State Persistence
// ==============================================================================
// Save/load spectral parameters to/from stream.
// ==============================================================================

inline void writeSpectralState(const SpectralState& state,
    Steinberg::IBStreamer& streamer)
{
    streamer.writeInt32(state.fftSize);
    streamer.writeFloat(state.baseDelay);
    streamer.writeFloat(state.spread);
    streamer.writeInt32(state.spreadDirection);
    streamer.writeFloat(state.feedback);
    streamer.writeFloat(state.feedbackTilt);
    Steinberg::int32 freeze = state.freeze ? 1 : 0;
    streamer.writeInt32(freeze);
    streamer.writeFloat(state.diffusion);
    streamer.writeFloat(state.dryWet);
    streamer.writeInt32(state.spreadCurve);
    streamer.writeFloat(state.stereoWidth);

    // Tempo Sync (spec 041)
    streamer.writeInt32(state.timeMode);
    streamer.writeInt32(state.noteValue);
}

inline void readSpectralState(SpectralState& state,
    Steinberg::IBStreamer& streamer)
{
    Steinberg::int32 intVal = 0;
    float floatVal = 0.0f;

    if (streamer.readInt32(intVal)) {
        state.fftSize = intVal;
    }
    if (streamer.readFloat(floatVal)) {
        state.baseDelay = floatVal;
    }
    if (streamer.readFloat(floatVal)) {
        state.spread = floatVal;
    }
    if (streamer.readInt32(intVal)) {
        state.spreadDirection = intVal;
    }
    if (streamer.readFloat(floatVal)) {
        state.feedback = floatVal;
    }
    if (streamer.readFloat(floatVal)) {
        state.feedbackTilt = floatVal;
    }
    if (streamer.readInt32(intVal)) {
        state.freeze = intVal != 0;
    }
    if (streamer.readFloat(floatVal)) {
        state.diffusion = floatVal;
    }
    if (streamer.readFloat(floatVal)) {
        state.dryWet = floatVal;
    }
    if (streamer.readInt32(intVal)) {
        state.spreadCurve = intVal;
    }
    if (streamer.readFloat(floatVal)) {
        state.stereoWidth = floatVal;
    }

    // Tempo Sync (spec 041)
    if (streamer.readInt32(intVal)) {
        state.timeMode = intVal;
    }
    if (streamer.readInt32(intVal)) {
        state.noteValue = intVal;
    }
}

// ==============================================================================
// Controller State Sync
// ==============================================================================
// Called from Controller::setComponentState() to sync processor state to UI.
// ==============================================================================

// Template function that maps the saved spectral fields to normalized values through setParam
// SetParamFunc signature: void(Steinberg::Vst::ParamID paramId, double normalizedValue)
template <typename SetParamFunc>
inline void spectralStateToController(const SpectralState& state, SetParamFunc setParam)
{
    using namespace Steinberg;

    int32 intVal = 0;
    float floatVal = 0.0f;

    // FFT Size: 512=0, 1024=1, 2048=2, 4096=3 -> normalized = index/3
    intVal = state.fftSize;
    int index = 0;
    if (intVal <= 512) index = 0;
    else if (intVal <= 1024) index = 1;
    else if (intVal <= 2048) index = 2;
    else index = 3;
    setParam(kSpectralFFTSizeId, static_cast<double>(index) / 3.0);

    // Base Delay: 0-2000ms -> normalized = val/2000
    floatVal = state.baseDelay;
    setParam(kSpectralBaseDelayId, static_cast<double>(floatVal / 2000.0f));

    // Spread: 0-2000ms -> normalized = val/2000
    floatVal = state.spread;
    setParam(kSpectralSpreadId, static_cast<double>(floatVal / 2000.0f));

    // Spread Direction: 0-4 -> normalized = val / 4
    intVal = state.spreadDirection;
    setParam(kSpectralSpreadDirectionId,
             static_cast<double>(std::clamp(intVal, 0, kSpectralSpreadDirectionCount - 1))
                 / (kSpectralSpreadDirectionCount - 1));

    // Feedback: 0-1.2 -> normalized = val/1.2
    floatVal = state.feedback;
    setParam(kSpectralFeedbackId, static_cast<double>(floatVal / 1.2f));

    // Feedback Tilt: -1.0 to +1.0 -> normalized = (val+1)/2
    floatVal = state.feedbackTilt;
    setParam(kSpectralFeedbackTiltId, static_cast<double>((floatVal + 1.0f) / 2.0f));

    // Freeze: boolean
    intVal = state.freeze ? 1 : 0;
    setParam(kSpectralFreezeId, intVal ? 1.0 : 0.0);

    // Diffusion: 0-1 (already normalized)
    floatVal = state.diffusion;
    setParam(kSpectralDiffusionId, static_cast<double>(floatVal));

    // Dry/Wet: 0-1 (already normalized)
    floatVal = state.dryWet;
    setParam(kSpectralMixId, static_cast<double>(floatVal));

    // Spread Curve: 0-5 -> normalized = val / 5
    intVal = state.spreadCurve;
    setParam(kSpectralSpreadCurveId,
             static_cast<double>(std::clamp(intVal, 0, kSpectralSpreadCurveCount - 1))
                 / (kSpectralSpreadCurveCount - 1));

    // Stereo Width: 0-1 (already normalized)
    floatVal = state.stereoWidth;
    setParam(kSpectralStereoWidthId, static_cast<double>(floatVal));

    // Tempo Sync (spec 041)
    // Time Mode: 0=Free, 1=Synced -> normalized = val (already 0 or 1)
    intVal = state.timeMode;
    setParam(kSpectralTimeModeId, static_cast<double>(intVal));

    // Note Value: 0-19 -> normalized = val/19
    intVal = state.noteValue;
    setParam(kSpectralNoteValueId, static_cast<double>(intVal) / (Parameters::kNoteValueDropdownCount - 1));
}

// Convenience wrapper for EditControllerEx1

} // namespace Iterum
