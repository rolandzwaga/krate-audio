#pragma once

// ==============================================================================
// Tape Delay Parameters
// ==============================================================================
// Parameter pack for Tape Delay (spec 024)
// ID Range: 400-499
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

#include <krate/dsp/core/note_value.h>

#include <algorithm>
#include <atomic>
#include <cmath>

namespace Iterum {

// ==============================================================================
// Parameter Storage
// ==============================================================================

struct TapeParams {
    // Main parameters
    std::atomic<float> motorSpeed{500.0f};      // 20-2000ms (delay time)
    std::atomic<int> timeMode{1};               // 0=Free, 1=Synced
    std::atomic<int> noteValue{Parameters::kNoteValueDefaultIndex};  // 0-19 (note values)
    std::atomic<float> motorInertia{300.0f};    // 100-1000ms
    std::atomic<float> wear{0.3f};              // 0-1
    std::atomic<float> saturation{0.5f};        // 0-1
    std::atomic<float> age{0.3f};               // 0-1
    std::atomic<bool> spliceEnabled{false};
    std::atomic<float> spliceIntensity{0.5f};   // 0-1
    std::atomic<float> feedback{0.4f};          // 0-1.2
    std::atomic<float> mix{0.5f};               // 0-1

    // Head parameters (3 heads like RE-201 Space Echo)
    std::atomic<bool> head1Enabled{true};
    std::atomic<bool> head2Enabled{false};
    std::atomic<bool> head3Enabled{false};
    std::atomic<float> head1Level{1.0f};        // linear gain (-30 to +6 dB)
    std::atomic<float> head2Level{1.0f};
    std::atomic<float> head3Level{1.0f};
    std::atomic<float> head1Pan{0.0f};          // -1 to +1
    std::atomic<float> head2Pan{0.0f};
    std::atomic<float> head3Pan{0.0f};
};

// ==============================================================================
// TapeState: the saved fields, plain (state-path Phase 5)
// ==============================================================================
// What the component state holds for this mode, in TapeParams' units. The one
// writer and reader (parameters/component_state.h) go through it.
struct TapeState {
    float motorSpeed{500.0f};
    int timeMode{1};
    int noteValue{Parameters::kNoteValueDefaultIndex};
    float motorInertia{300.0f};
    float wear{0.3f};
    float saturation{0.5f};
    float age{0.3f};
    bool spliceEnabled{false};
    float spliceIntensity{0.5f};
    float feedback{0.4f};
    float mix{0.5f};
    bool head1Enabled{true};
    bool head2Enabled{false};
    bool head3Enabled{false};
    float head1Level{1.0f};
    float head2Level{1.0f};
    float head3Level{1.0f};
    float head1Pan{0.0f};
    float head2Pan{0.0f};
    float head3Pan{0.0f};
};

/// The saved fields of @p params.
inline TapeState toTapeState(const TapeParams& params) {
    TapeState s;
    s.motorSpeed = params.motorSpeed.load(std::memory_order_relaxed);
    s.timeMode = params.timeMode.load(std::memory_order_relaxed);
    s.noteValue = params.noteValue.load(std::memory_order_relaxed);
    s.motorInertia = params.motorInertia.load(std::memory_order_relaxed);
    s.wear = params.wear.load(std::memory_order_relaxed);
    s.saturation = params.saturation.load(std::memory_order_relaxed);
    s.age = params.age.load(std::memory_order_relaxed);
    s.spliceEnabled = params.spliceEnabled.load(std::memory_order_relaxed);
    s.spliceIntensity = params.spliceIntensity.load(std::memory_order_relaxed);
    s.feedback = params.feedback.load(std::memory_order_relaxed);
    s.mix = params.mix.load(std::memory_order_relaxed);
    s.head1Enabled = params.head1Enabled.load(std::memory_order_relaxed);
    s.head2Enabled = params.head2Enabled.load(std::memory_order_relaxed);
    s.head3Enabled = params.head3Enabled.load(std::memory_order_relaxed);
    s.head1Level = params.head1Level.load(std::memory_order_relaxed);
    s.head2Level = params.head2Level.load(std::memory_order_relaxed);
    s.head3Level = params.head3Level.load(std::memory_order_relaxed);
    s.head1Pan = params.head1Pan.load(std::memory_order_relaxed);
    s.head2Pan = params.head2Pan.load(std::memory_order_relaxed);
    s.head3Pan = params.head3Pan.load(std::memory_order_relaxed);
    return s;
}

/// Stores @p s into @p params.
inline void applyTapeState(const TapeState& s, TapeParams& params) {
    params.motorSpeed.store(s.motorSpeed, std::memory_order_relaxed);
    params.timeMode.store(s.timeMode, std::memory_order_relaxed);
    params.noteValue.store(s.noteValue, std::memory_order_relaxed);
    params.motorInertia.store(s.motorInertia, std::memory_order_relaxed);
    params.wear.store(s.wear, std::memory_order_relaxed);
    params.saturation.store(s.saturation, std::memory_order_relaxed);
    params.age.store(s.age, std::memory_order_relaxed);
    params.spliceEnabled.store(s.spliceEnabled, std::memory_order_relaxed);
    params.spliceIntensity.store(s.spliceIntensity, std::memory_order_relaxed);
    params.feedback.store(s.feedback, std::memory_order_relaxed);
    params.mix.store(s.mix, std::memory_order_relaxed);
    params.head1Enabled.store(s.head1Enabled, std::memory_order_relaxed);
    params.head2Enabled.store(s.head2Enabled, std::memory_order_relaxed);
    params.head3Enabled.store(s.head3Enabled, std::memory_order_relaxed);
    params.head1Level.store(s.head1Level, std::memory_order_relaxed);
    params.head2Level.store(s.head2Level, std::memory_order_relaxed);
    params.head3Level.store(s.head3Level, std::memory_order_relaxed);
    params.head1Pan.store(s.head1Pan, std::memory_order_relaxed);
    params.head2Pan.store(s.head2Pan, std::memory_order_relaxed);
    params.head3Pan.store(s.head3Pan, std::memory_order_relaxed);
}

// ==============================================================================
// Parameter Change Handler
// ==============================================================================

inline void handleTapeParamChange(
    TapeParams& params,
    Steinberg::Vst::ParamID id,
    Steinberg::Vst::ParamValue normalizedValue) {

    using namespace Steinberg;

    switch (id) {
        case kTapeMotorSpeedId:
            // 20-2000ms
            params.motorSpeed.store(
                static_cast<float>(20.0 + normalizedValue * 1980.0),
                std::memory_order_relaxed);
            break;
        case kTapeTimeModeId:
            // 0=Free, 1=Synced
            params.timeMode.store(
                normalizedValue >= 0.5 ? 1 : 0,
                std::memory_order_relaxed);
            break;
        case kTapeNoteValueId:
            // 0-19 (note values)
            params.noteValue.store(
                static_cast<int>(normalizedValue * (Parameters::kNoteValueDropdownCount - 1) + 0.5),
                std::memory_order_relaxed);
            break;
        case kTapeMotorInertiaId:
            // 100-1000ms
            params.motorInertia.store(
                static_cast<float>(100.0 + normalizedValue * 900.0),
                std::memory_order_relaxed);
            break;
        case kTapeWearId:
            // 0-1
            params.wear.store(
                static_cast<float>(normalizedValue),
                std::memory_order_relaxed);
            break;
        case kTapeSaturationId:
            // 0-1
            params.saturation.store(
                static_cast<float>(normalizedValue),
                std::memory_order_relaxed);
            break;
        case kTapeAgeId:
            // 0-1
            params.age.store(
                static_cast<float>(normalizedValue),
                std::memory_order_relaxed);
            break;
        case kTapeSpliceEnabledId:
            params.spliceEnabled.store(normalizedValue >= 0.5, std::memory_order_relaxed);
            break;
        case kTapeSpliceIntensityId:
            // 0-1
            params.spliceIntensity.store(
                static_cast<float>(normalizedValue),
                std::memory_order_relaxed);
            break;
        case kTapeFeedbackId:
            // 0-1.2
            params.feedback.store(
                static_cast<float>(normalizedValue * 1.2),
                std::memory_order_relaxed);
            break;
        case kTapeMixId:
            // 0-1
            params.mix.store(
                static_cast<float>(normalizedValue),
                std::memory_order_relaxed);
            break;
        case kTapeHead1EnabledId:
            params.head1Enabled.store(normalizedValue >= 0.5, std::memory_order_relaxed);
            break;
        case kTapeHead2EnabledId:
            params.head2Enabled.store(normalizedValue >= 0.5, std::memory_order_relaxed);
            break;
        case kTapeHead3EnabledId:
            params.head3Enabled.store(normalizedValue >= 0.5, std::memory_order_relaxed);
            break;
        case kTapeHead1LevelId:
            // -30 to +6 dB -> linear (36dB range for usable control)
            {
                double dB = -30.0 + normalizedValue * 36.0;
                double linear = std::pow(10.0, dB / 20.0);
                params.head1Level.store(static_cast<float>(linear), std::memory_order_relaxed);
            }
            break;
        case kTapeHead2LevelId:
            {
                double dB = -30.0 + normalizedValue * 36.0;
                double linear = std::pow(10.0, dB / 20.0);
                params.head2Level.store(static_cast<float>(linear), std::memory_order_relaxed);
            }
            break;
        case kTapeHead3LevelId:
            {
                double dB = -30.0 + normalizedValue * 36.0;
                double linear = std::pow(10.0, dB / 20.0);
                params.head3Level.store(static_cast<float>(linear), std::memory_order_relaxed);
            }
            break;
        case kTapeHead1PanId:
            // -1 to +1
            params.head1Pan.store(
                static_cast<float>(normalizedValue * 2.0 - 1.0),
                std::memory_order_relaxed);
            break;
        case kTapeHead2PanId:
            params.head2Pan.store(
                static_cast<float>(normalizedValue * 2.0 - 1.0),
                std::memory_order_relaxed);
            break;
        case kTapeHead3PanId:
            params.head3Pan.store(
                static_cast<float>(normalizedValue * 2.0 - 1.0),
                std::memory_order_relaxed);
            break;
        default:
            break;
    }
}

// ==============================================================================
// Delay Time
// ==============================================================================

/// Delay the tape runs at: Motor Speed, or the note value at the host tempo when
/// synced, kept within the motor's 20-2000 ms. Motor Inertia glides between them.
inline float tapeDelayTimeMs(const TapeParams& params, double tempoBPM) noexcept {
    if (params.timeMode.load(std::memory_order_relaxed) == 0) {
        return params.motorSpeed.load(std::memory_order_relaxed);
    }
    const double tempo = (tempoBPM > 0.0) ? tempoBPM : 120.0;
    const float syncedMs = Krate::DSP::dropdownToDelayMs(
        params.noteValue.load(std::memory_order_relaxed), tempo);
    return std::clamp(syncedMs, 20.0f, 2000.0f);
}

// ==============================================================================
// Parameter Registration (for Controller)
// ==============================================================================

/// 0 dB on the head Level mapping -30 + n * 36 dB (the processor's starting gain; 0.941, a leftover of the old
/// -96..+6 dB range, read +3.9 dB)
inline constexpr double kTapeHeadLevelDefaultNorm = 30.0 / 36.0;

inline void registerTapeParams(Steinberg::Vst::ParameterContainer& parameters) {
    using namespace Steinberg;
    using namespace Steinberg::Vst;

    // Motor Speed (20-2000ms)
    parameters.addParameter(
        STR16("Tape Motor Speed"),
        STR16("ms"),
        0,
        0.242,  // default: ~500ms
        ParameterInfo::kCanAutomate,
        kTapeMotorSpeedId);

    // Time Mode (Free/Synced)
    parameters.addParameter(createDropdownParameterWithDefault(
        STR16("Tape Time Mode"), kTapeTimeModeId,
        1,  // default: Synced (index 1)
        {STR16("Free"), STR16("Synced")}
    ));

    // Note Value - uses centralized dropdown strings
    parameters.addParameter(createNoteValueDropdown(
        STR16("Tape Note Value"), kTapeNoteValueId,
        Parameters::kNoteValueDropdownStrings,
        Parameters::kNoteValueDropdownCount,
        Parameters::kNoteValueDefaultIndex
    ));

    // Motor Inertia (100-1000ms)
    parameters.addParameter(
        STR16("Tape Motor Inertia"),
        STR16("ms"),
        0,
        0.222,  // default: ~300ms
        ParameterInfo::kCanAutomate,
        kTapeMotorInertiaId);

    // Wear (0-100%)
    parameters.addParameter(
        STR16("Tape Wear"),
        STR16("%"),
        0,
        0.3,  // default: 30%
        ParameterInfo::kCanAutomate,
        kTapeWearId);

    // Saturation (0-100%)
    parameters.addParameter(
        STR16("Tape Saturation"),
        STR16("%"),
        0,
        0.5,  // default: 50%
        ParameterInfo::kCanAutomate,
        kTapeSaturationId);

    // Age (0-100%)
    parameters.addParameter(
        STR16("Tape Age"),
        STR16("%"),
        0,
        0.3,  // default: 30%
        ParameterInfo::kCanAutomate,
        kTapeAgeId);

    // Splice Enabled (on/off)
    parameters.addParameter(
        STR16("Tape Splice Enable"),
        nullptr,
        1,
        0,  // default: off
        ParameterInfo::kCanAutomate,
        kTapeSpliceEnabledId);

    // Splice Intensity (0-100%)
    parameters.addParameter(
        STR16("Tape Splice Intensity"),
        STR16("%"),
        0,
        0.5,  // default: 50%
        ParameterInfo::kCanAutomate,
        kTapeSpliceIntensityId);

    // Feedback (0-120%)
    parameters.addParameter(
        STR16("Tape Feedback"),
        STR16("%"),
        0,
        0.333,  // default: ~40%
        ParameterInfo::kCanAutomate,
        kTapeFeedbackId);

    // Mix (0-100%)
    parameters.addParameter(
        STR16("Tape Mix"),
        STR16("%"),
        0,
        0.5,  // default: 50%
        ParameterInfo::kCanAutomate,
        kTapeMixId);

    // Head 1 Enabled
    parameters.addParameter(
        STR16("Tape Head 1 Enable"),
        nullptr,
        1,
        1,  // default: on
        ParameterInfo::kCanAutomate,
        kTapeHead1EnabledId);

    // Head 2 Enabled
    parameters.addParameter(
        STR16("Tape Head 2 Enable"),
        nullptr,
        1,
        0,  // default: off
        ParameterInfo::kCanAutomate,
        kTapeHead2EnabledId);

    // Head 3 Enabled
    parameters.addParameter(
        STR16("Tape Head 3 Enable"),
        nullptr,
        1,
        0,  // default: off
        ParameterInfo::kCanAutomate,
        kTapeHead3EnabledId);

    // Head 1 Level (-30 to +6 dB, handleTapeParamChange)
    parameters.addParameter(
        STR16("Tape Head 1 Level"),
        STR16("dB"),
        0,
        kTapeHeadLevelDefaultNorm,  // 0 dB
        ParameterInfo::kCanAutomate,
        kTapeHead1LevelId);

    // Head 2 Level
    parameters.addParameter(
        STR16("Tape Head 2 Level"),
        STR16("dB"),
        0,
        kTapeHeadLevelDefaultNorm,
        ParameterInfo::kCanAutomate,
        kTapeHead2LevelId);

    // Head 3 Level
    parameters.addParameter(
        STR16("Tape Head 3 Level"),
        STR16("dB"),
        0,
        kTapeHeadLevelDefaultNorm,
        ParameterInfo::kCanAutomate,
        kTapeHead3LevelId);

    // Head 1 Pan (-100 to +100)
    parameters.addParameter(
        STR16("Tape Head 1 Pan"),
        nullptr,
        0,
        0.5,  // default: center
        ParameterInfo::kCanAutomate,
        kTapeHead1PanId);

    // Head 2 Pan
    parameters.addParameter(
        STR16("Tape Head 2 Pan"),
        nullptr,
        0,
        0.5,
        ParameterInfo::kCanAutomate,
        kTapeHead2PanId);

    // Head 3 Pan
    parameters.addParameter(
        STR16("Tape Head 3 Pan"),
        nullptr,
        0,
        0.5,
        ParameterInfo::kCanAutomate,
        kTapeHead3PanId);
}

// ==============================================================================
// Parameter Display Formatting (for Controller)
// ==============================================================================

inline Steinberg::tresult formatTapeParam(
    Steinberg::Vst::ParamID id,
    Steinberg::Vst::ParamValue normalizedValue,
    Steinberg::Vst::String128 string) {

    using namespace Steinberg;

    switch (id) {
        case kTapeMotorSpeedId: {
            float ms = static_cast<float>(20.0 + normalizedValue * 1980.0);
            if (ms >= 1000.0f) {
                return formatParamText(string, "%.2f s", ms / 1000.0f);
            }
            return formatParamText(string, "%.1f ms", ms);
        }

        case kTapeMotorInertiaId: {
            float ms = static_cast<float>(100.0 + normalizedValue * 900.0);
            return formatParamText(string, "%.0f ms", ms);
        }

        case kTapeWearId:
        case kTapeSaturationId:
        case kTapeAgeId:
        case kTapeSpliceIntensityId:
        case kTapeMixId: {
            float percent = static_cast<float>(normalizedValue * 100.0);
            return formatParamText(string, "%.0f%%", percent);
        }

        case kTapeFeedbackId: {
            float percent = static_cast<float>(normalizedValue * 120.0);
            return formatParamText(string, "%.0f%%", percent);
        }

        case kTapeSpliceEnabledId:
        case kTapeHead1EnabledId:
        case kTapeHead2EnabledId:
        case kTapeHead3EnabledId:
            Steinberg::UString(string, 128).assign(
                normalizedValue >= 0.5 ? STR16("On") : STR16("Off"));
            return kResultOk;

        case kTapeHead1LevelId:
        case kTapeHead2LevelId:
        case kTapeHead3LevelId: {
            // Same mapping as handleTapeParamChange: -30 to +6 dB (never silent at 0).
            double dB = -30.0 + normalizedValue * 36.0;
            if (dB > -0.05 && dB < 0.05) {
                dB = 0.0; // avoid "-0.0 dB"
            }
            return formatParamText(string, "%.1f dB", dB);
        }

        case kTapeHead1PanId:
        case kTapeHead2PanId:
        case kTapeHead3PanId: {
            float pan = static_cast<float>(normalizedValue * 200.0 - 100.0);
            if (pan < -1.0f) {
                return formatParamText(string, "L%.0f", -pan);
            }
            if (pan > 1.0f) {
                return formatParamText(string, "R%.0f", pan);
            }
            return formatParamText(string, "C");
        }
        default:
            break;
    }

    return Steinberg::kResultFalse;
}

// ==============================================================================
// State Persistence
// ==============================================================================

inline void writeTapeState(const TapeState& state, Steinberg::IBStreamer& streamer) {
    streamer.writeFloat(state.motorSpeed);
    streamer.writeFloat(state.motorInertia);
    streamer.writeFloat(state.wear);
    streamer.writeFloat(state.saturation);
    streamer.writeFloat(state.age);
    streamer.writeInt32(state.spliceEnabled ? 1 : 0);
    streamer.writeFloat(state.spliceIntensity);
    streamer.writeFloat(state.feedback);
    streamer.writeFloat(state.mix);
    streamer.writeInt32(state.head1Enabled ? 1 : 0);
    streamer.writeInt32(state.head2Enabled ? 1 : 0);
    streamer.writeInt32(state.head3Enabled ? 1 : 0);
    streamer.writeFloat(state.head1Level);
    streamer.writeFloat(state.head2Level);
    streamer.writeFloat(state.head3Level);
    streamer.writeFloat(state.head1Pan);
    streamer.writeFloat(state.head2Pan);
    streamer.writeFloat(state.head3Pan);
}

inline void readTapeState(TapeState& state, Steinberg::IBStreamer& streamer) {
    float floatVal = 0.0f;
    Steinberg::int32 intVal = 0;

    if (streamer.readFloat(floatVal)) state.motorSpeed = floatVal;
    if (streamer.readFloat(floatVal)) state.motorInertia = floatVal;
    if (streamer.readFloat(floatVal)) state.wear = floatVal;
    if (streamer.readFloat(floatVal)) state.saturation = floatVal;
    if (streamer.readFloat(floatVal)) state.age = floatVal;
    if (streamer.readInt32(intVal)) state.spliceEnabled = intVal != 0;
    if (streamer.readFloat(floatVal)) state.spliceIntensity = floatVal;
    if (streamer.readFloat(floatVal)) state.feedback = floatVal;
    if (streamer.readFloat(floatVal)) state.mix = floatVal;
    if (streamer.readInt32(intVal)) state.head1Enabled = intVal != 0;
    if (streamer.readInt32(intVal)) state.head2Enabled = intVal != 0;
    if (streamer.readInt32(intVal)) state.head3Enabled = intVal != 0;
    if (streamer.readFloat(floatVal)) state.head1Level = floatVal;
    if (streamer.readFloat(floatVal)) state.head2Level = floatVal;
    if (streamer.readFloat(floatVal)) state.head3Level = floatVal;
    if (streamer.readFloat(floatVal)) state.head1Pan = floatVal;
    if (streamer.readFloat(floatVal)) state.head2Pan = floatVal;
    if (streamer.readFloat(floatVal)) state.head3Pan = floatVal;
}

// Tempo sync came after the state layout was fixed, so its two fields go at the very
// end of the state, after every mode's block: states saved before it still load
// field for field. A state that ends before them comes from a Tape delay that ran
// on Motor Speed, so it loads as Free.

inline void writeTapeSyncState(const TapeState& state, Steinberg::IBStreamer& streamer) {
    streamer.writeInt32(state.timeMode);
    streamer.writeInt32(state.noteValue);
}

inline void readTapeSyncState(TapeState& state, Steinberg::IBStreamer& streamer) {
    Steinberg::int32 intVal = 0;
    if (!streamer.readInt32(intVal)) {
        state.timeMode = 0;
        return;
    }
    state.timeMode = intVal != 0 ? 1 : 0;
    if (streamer.readInt32(intVal)) state.noteValue = intVal;
}

// ==============================================================================
// Controller State Sync (from the saved fields)
// ==============================================================================

// Template function that maps the saved tape fields to normalized values through setParam
// SetParamFunc signature: void(Steinberg::Vst::ParamID, double normalizedValue)
template <typename SetParamFunc>
inline void tapeStateToController(const TapeState& state, SetParamFunc setParam)
{
    using namespace Steinberg;

    int32 intVal = 0;
    float floatVal = 0.0f;

    // Motor Speed: 20-2000ms -> normalized = (val-20)/1980
    floatVal = state.motorSpeed;
    setParam(kTapeMotorSpeedId, static_cast<double>((floatVal - 20.0f) / 1980.0f));

    // Motor Inertia: 100-1000ms -> normalized = (val-100)/900
    floatVal = state.motorInertia;
    setParam(kTapeMotorInertiaId, static_cast<double>((floatVal - 100.0f) / 900.0f));

    // Wear: 0-1 -> normalized = val
    floatVal = state.wear;
    setParam(kTapeWearId, static_cast<double>(floatVal));

    // Saturation: 0-1 -> normalized = val
    floatVal = state.saturation;
    setParam(kTapeSaturationId, static_cast<double>(floatVal));

    // Age: 0-1 -> normalized = val
    floatVal = state.age;
    setParam(kTapeAgeId, static_cast<double>(floatVal));

    // Splice Enabled
    intVal = state.spliceEnabled ? 1 : 0;
    setParam(kTapeSpliceEnabledId, intVal != 0 ? 1.0 : 0.0);

    // Splice Intensity: 0-1 -> normalized = val
    floatVal = state.spliceIntensity;
    setParam(kTapeSpliceIntensityId, static_cast<double>(floatVal));

    // Feedback: 0-1.2 -> normalized = val/1.2
    floatVal = state.feedback;
    setParam(kTapeFeedbackId, static_cast<double>(floatVal / 1.2f));

    // Mix: 0-1 -> normalized = val
    floatVal = state.mix;
    setParam(kTapeMixId, static_cast<double>(floatVal));

    // Head enables
    intVal = state.head1Enabled ? 1 : 0;
    setParam(kTapeHead1EnabledId, intVal != 0 ? 1.0 : 0.0);
    intVal = state.head2Enabled ? 1 : 0;
    setParam(kTapeHead2EnabledId, intVal != 0 ? 1.0 : 0.0);
    intVal = state.head3Enabled ? 1 : 0;
    setParam(kTapeHead3EnabledId, intVal != 0 ? 1.0 : 0.0);

    // Head levels: linear -> dB -> normalized, inverting handleTapeParamChange (-30 to +6 dB)
    const auto levelNormalized = [](float linear) {
        const double dB = (linear <= 0.0f) ? -30.0 : 20.0 * std::log10(linear);
        return std::clamp((dB + 30.0) / 36.0, 0.0, 1.0);
    };
    setParam(kTapeHead1LevelId, levelNormalized(state.head1Level));
    setParam(kTapeHead2LevelId, levelNormalized(state.head2Level));
    setParam(kTapeHead3LevelId, levelNormalized(state.head3Level));

    // Head pans: -1 to +1 -> normalized = (val+1)/2
    floatVal = state.head1Pan;
    setParam(kTapeHead1PanId, static_cast<double>((floatVal + 1.0f) / 2.0f));
    floatVal = state.head2Pan;
    setParam(kTapeHead2PanId, static_cast<double>((floatVal + 1.0f) / 2.0f));
    floatVal = state.head3Pan;
    setParam(kTapeHead3PanId, static_cast<double>((floatVal + 1.0f) / 2.0f));
}

// Reads the tempo-sync fields at the end of the state (see writeTapeSyncState)
template <typename SetParamFunc>
inline void tapeSyncStateToController(const TapeState& state, SetParamFunc setParam)
{
    // readTapeSyncState loads a state saved before Tape sync as Free time.
    setParam(kTapeTimeModeId, state.timeMode != 0 ? 1.0 : 0.0);
    setParam(kTapeNoteValueId, static_cast<double>(state.noteValue) / (Parameters::kNoteValueDropdownCount - 1));
}

} // namespace Iterum
