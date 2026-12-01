#pragma once

// ==============================================================================
// Reverse Delay Parameters
// ==============================================================================
// Parameter pack for Reverse Delay (spec 030)
// ID Range: 800-899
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
#include <cmath>

namespace Iterum {

// ==============================================================================
// Parameter Storage
// ==============================================================================

struct ReverseParams {
    std::atomic<float> chunkSize{500.0f};       // 10-2000ms
    std::atomic<int> timeMode{1};               // 0=Free, 1=Synced (spec 043)
    std::atomic<int> noteValue{Parameters::kNoteValueDefaultIndex};  // 0-19 (note values)
    std::atomic<float> crossfade{0.5f};         // 0-1 (crossfade amount)
    std::atomic<int> playbackMode{0};           // 0=FullReverse, 1=Alternating, 2=Random
    std::atomic<float> feedback{0.4f};          // 0-1.2
    std::atomic<bool> filterEnabled{false};
    std::atomic<float> filterCutoff{4000.0f};   // 20-20000Hz
    std::atomic<int> filterType{0};             // 0=LowPass, 1=HighPass, 2=BandPass
    std::atomic<float> dryWet{0.5f};            // 0-1
};

// ==============================================================================
// ReverseState: the saved fields, plain (state-path Phase 5)
// ==============================================================================
// What the component state holds for this mode, in ReverseParams' units. The one
// writer and reader (parameters/component_state.h) go through it.
struct ReverseState {
    float chunkSize{500.0f};
    int timeMode{1};
    int noteValue{Parameters::kNoteValueDefaultIndex};
    float crossfade{0.5f};
    int playbackMode{0};
    float feedback{0.4f};
    bool filterEnabled{false};
    float filterCutoff{4000.0f};
    int filterType{0};
    float dryWet{0.5f};
};

/// The saved fields of @p params.
inline ReverseState toReverseState(const ReverseParams& params) {
    ReverseState s;
    s.chunkSize = params.chunkSize.load(std::memory_order_relaxed);
    s.timeMode = params.timeMode.load(std::memory_order_relaxed);
    s.noteValue = params.noteValue.load(std::memory_order_relaxed);
    s.crossfade = params.crossfade.load(std::memory_order_relaxed);
    s.playbackMode = params.playbackMode.load(std::memory_order_relaxed);
    s.feedback = params.feedback.load(std::memory_order_relaxed);
    s.filterEnabled = params.filterEnabled.load(std::memory_order_relaxed);
    s.filterCutoff = params.filterCutoff.load(std::memory_order_relaxed);
    s.filterType = params.filterType.load(std::memory_order_relaxed);
    s.dryWet = params.dryWet.load(std::memory_order_relaxed);
    return s;
}

/// Stores @p s into @p params.
inline void applyReverseState(const ReverseState& s, ReverseParams& params) {
    params.chunkSize.store(s.chunkSize, std::memory_order_relaxed);
    params.timeMode.store(s.timeMode, std::memory_order_relaxed);
    params.noteValue.store(s.noteValue, std::memory_order_relaxed);
    params.crossfade.store(s.crossfade, std::memory_order_relaxed);
    params.playbackMode.store(s.playbackMode, std::memory_order_relaxed);
    params.feedback.store(s.feedback, std::memory_order_relaxed);
    params.filterEnabled.store(s.filterEnabled, std::memory_order_relaxed);
    params.filterCutoff.store(s.filterCutoff, std::memory_order_relaxed);
    params.filterType.store(s.filterType, std::memory_order_relaxed);
    params.dryWet.store(s.dryWet, std::memory_order_relaxed);
}

// ==============================================================================
// Parameter Change Handler
// ==============================================================================

inline void handleReverseParamChange(
    ReverseParams& params,
    Steinberg::Vst::ParamID id,
    Steinberg::Vst::ParamValue normalizedValue) {

    using namespace Steinberg;

    switch (id) {
        case kReverseChunkSizeId:
            // 10-2000ms
            params.chunkSize.store(
                static_cast<float>(10.0 + normalizedValue * 1990.0),
                std::memory_order_relaxed);
            break;
        case kReverseTimeModeId:
            // 0=Free, 1=Synced
            params.timeMode.store(
                normalizedValue >= 0.5 ? 1 : 0,
                std::memory_order_relaxed);
            break;
        case kReverseNoteValueId:
            // 0-19 (note values)
            params.noteValue.store(
                static_cast<int>(normalizedValue * (Parameters::kNoteValueDropdownCount - 1) + 0.5),
                std::memory_order_relaxed);
            break;
        case kReverseCrossfadeId:
            // 0-1 (passthrough)
            params.crossfade.store(
                static_cast<float>(normalizedValue),
                std::memory_order_relaxed);
            break;
        case kReversePlaybackModeId:
            // 0-2 (FullReverse, Alternating, Random)
            params.playbackMode.store(
                static_cast<int>(normalizedValue * 2.0 + 0.5),
                std::memory_order_relaxed);
            break;
        case kReverseFeedbackId:
            // 0-1.2
            params.feedback.store(
                static_cast<float>(normalizedValue * 1.2),
                std::memory_order_relaxed);
            break;
        case kReverseFilterEnabledId:
            params.filterEnabled.store(normalizedValue >= 0.5, std::memory_order_relaxed);
            break;
        case kReverseFilterCutoffId:
            // 20-20000Hz (logarithmic)
            params.filterCutoff.store(
                static_cast<float>(20.0 * std::pow(1000.0, normalizedValue)),
                std::memory_order_relaxed);
            break;
        case kReverseFilterTypeId:
            // 0-2 (LowPass, HighPass, BandPass)
            params.filterType.store(
                static_cast<int>(normalizedValue * 2.0 + 0.5),
                std::memory_order_relaxed);
            break;
        case kReverseMixId:
            // 0-1
            params.dryWet.store(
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

/// 4000 Hz on the cutoff mapping 20 * 1000^n Hz: log(200) / log(1000) (the processor's starting cutoff; 0.434 read
/// 401 Hz)
inline const double kReverseFilterCutoffDefaultNorm = std::log(200.0) / std::log(1000.0);

inline void registerReverseParams(Steinberg::Vst::ParameterContainer& parameters) {
    using namespace Steinberg;
    using namespace Steinberg::Vst;

    // Chunk Size (10-2000ms)
    parameters.addParameter(
        STR16("Reverse Chunk Size"),
        STR16("ms"),
        0,
        0.246,  // default: 500ms normalized
        ParameterInfo::kCanAutomate,
        kReverseChunkSizeId);

    // Time Mode (Free/Synced) - spec 043
    parameters.addParameter(createDropdownParameterWithDefault(
        STR16("Reverse Time Mode"), kReverseTimeModeId,
        1,  // default: Synced (index 1)
        {STR16("Free"), STR16("Synced")}
    ));

    // Note Value - uses centralized dropdown strings (spec 043)
    parameters.addParameter(createNoteValueDropdown(
        STR16("Reverse Note Value"), kReverseNoteValueId,
        Parameters::kNoteValueDropdownStrings,
        Parameters::kNoteValueDropdownCount,
        Parameters::kNoteValueDefaultIndex
    ));

    // Crossfade (0-100%)
    parameters.addParameter(
        STR16("Reverse Crossfade"),
        STR16("%"),
        0,
        0.5,  // default: 50%
        ParameterInfo::kCanAutomate,
        kReverseCrossfadeId);

    // Playback Mode (FullReverse, Alternating, Random) - MUST use StringListParameter
    parameters.addParameter(createDropdownParameter(
        STR16("Reverse Playback Mode"), kReversePlaybackModeId,
        {STR16("Full Reverse"), STR16("Alternating"), STR16("Random")}
    ));

    // Feedback (0-120%)
    parameters.addParameter(
        STR16("Reverse Feedback"),
        STR16("%"),
        0,
        0.4 / 1.2,  // default: 40%
        ParameterInfo::kCanAutomate,
        kReverseFeedbackId);

    // Filter Enabled (on/off)
    parameters.addParameter(
        STR16("Reverse Filter Enable"),
        nullptr,
        1,
        0,  // default: off
        ParameterInfo::kCanAutomate,
        kReverseFilterEnabledId);

    // Filter Cutoff (20-20000Hz)
    parameters.addParameter(
        STR16("Reverse Filter Cutoff"),
        STR16("Hz"),
        0,
        kReverseFilterCutoffDefaultNorm,  // 4000 Hz (log scale)
        ParameterInfo::kCanAutomate,
        kReverseFilterCutoffId);

    // Filter Type (LowPass, HighPass, BandPass) - MUST use StringListParameter
    parameters.addParameter(createDropdownParameter(
        STR16("Reverse Filter Type"), kReverseFilterTypeId,
        {STR16("LowPass"), STR16("HighPass"), STR16("BandPass")}
    ));

    // Dry/Wet Mix (0-100%)
    parameters.addParameter(
        STR16("Reverse Dry/Wet"),
        STR16("%"),
        0,
        0.5,  // default: 50%
        ParameterInfo::kCanAutomate,
        kReverseMixId);
}

// ==============================================================================
// Parameter Display Formatting (for Controller)
// ==============================================================================

inline Steinberg::tresult formatReverseParam(
    Steinberg::Vst::ParamID id,
    Steinberg::Vst::ParamValue normalizedValue,
    Steinberg::Vst::String128 string) {

    using namespace Steinberg;

    switch (id) {
        case kReverseChunkSizeId: {
            float ms = static_cast<float>(10.0 + normalizedValue * 1990.0);
            if (ms >= 1000.0f) {
                return formatParamText(string, "%.2f s", ms / 1000.0f);
            }
            return formatParamText(string, "%.1f ms", ms);
        }

        case kReverseCrossfadeId: {
            float percent = static_cast<float>(normalizedValue * 100.0);
            return formatParamText(string, "%.0f%%", percent);
        }

        // kReversePlaybackModeId: handled by StringListParameter::toString() automatically

        case kReverseFeedbackId: {
            float percent = static_cast<float>(normalizedValue * 120.0);
            return formatParamText(string, "%.0f%%", percent);
        }

        case kReverseFilterEnabledId:
            Steinberg::UString(string, 128).assign(
                normalizedValue >= 0.5 ? STR16("On") : STR16("Off"));
            return kResultOk;

        case kReverseFilterCutoffId: {
            float hz = static_cast<float>(20.0 * std::pow(1000.0, normalizedValue));
            if (hz >= 1000.0f) {
                return formatParamText(string, "%.2f kHz", hz / 1000.0f);
            }
            return formatParamText(string, "%.0f Hz", hz);
        }

        // kReverseFilterTypeId: handled by StringListParameter::toString() automatically

        case kReverseMixId: {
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

inline void writeReverseState(const ReverseState& state, Steinberg::IBStreamer& streamer) {
    streamer.writeFloat(state.chunkSize);
    streamer.writeInt32(state.timeMode);
    streamer.writeInt32(state.noteValue);
    streamer.writeFloat(state.crossfade);
    streamer.writeInt32(state.playbackMode);
    streamer.writeFloat(state.feedback);
    streamer.writeInt32(state.filterEnabled ? 1 : 0);
    streamer.writeFloat(state.filterCutoff);
    streamer.writeInt32(state.filterType);
    streamer.writeFloat(state.dryWet);
}

inline void readReverseState(ReverseState& state, Steinberg::IBStreamer& streamer) {
    float chunkSize = 500.0f;
    streamer.readFloat(chunkSize);
    state.chunkSize = chunkSize;

    Steinberg::int32 timeMode = 0;
    streamer.readInt32(timeMode);
    state.timeMode = timeMode;

    Steinberg::int32 noteValue = 4;
    streamer.readInt32(noteValue);
    state.noteValue = noteValue;

    float crossfade = 50.0f;
    streamer.readFloat(crossfade);
    state.crossfade = crossfade;

    Steinberg::int32 playbackMode = 0;
    streamer.readInt32(playbackMode);
    state.playbackMode = playbackMode;

    float feedback = 0.0f;
    streamer.readFloat(feedback);
    state.feedback = feedback;

    Steinberg::int32 filterEnabled = 0;
    streamer.readInt32(filterEnabled);
    state.filterEnabled = filterEnabled != 0;

    float filterCutoff = 4000.0f;
    streamer.readFloat(filterCutoff);
    state.filterCutoff = filterCutoff;

    Steinberg::int32 filterType = 0;
    streamer.readInt32(filterType);
    state.filterType = filterType;

    float dryWet = 0.5f;
    streamer.readFloat(dryWet);
    state.dryWet = dryWet;
}

// ==============================================================================
// Controller State Sync (from the saved fields)
// ==============================================================================

template<typename SetParamFunc>
inline void reverseStateToController(const ReverseState& state, SetParamFunc setParam)
{
    using namespace Steinberg;

    int32 intVal = 0;
    float floatVal = 0.0f;

    // Chunk Size: 10-2000ms -> normalized = (val-10)/1990
    floatVal = state.chunkSize;
    setParam(kReverseChunkSizeId,
        static_cast<double>((floatVal - 10.0f) / 1990.0f));

    // Time Mode: 0-1 -> normalized = val
    intVal = state.timeMode;
    setParam(kReverseTimeModeId, intVal != 0 ? 1.0 : 0.0);

    // Note Value: 0-19 -> normalized = val/19
    intVal = state.noteValue;
    setParam(kReverseNoteValueId,
        static_cast<double>(intVal) / (Parameters::kNoteValueDropdownCount - 1));

    // Crossfade: 0-1 (already normalized)
    floatVal = state.crossfade;
    setParam(kReverseCrossfadeId,
        static_cast<double>(floatVal));

    // Playback Mode: 0-2 -> normalized = val/2
    intVal = state.playbackMode;
    setParam(kReversePlaybackModeId,
        static_cast<double>(intVal) / 2.0);

    // Feedback: 0-1.2 -> normalized = val/1.2
    floatVal = state.feedback;
    setParam(kReverseFeedbackId,
        static_cast<double>(floatVal / 1.2f));

    // Filter Enabled
    intVal = state.filterEnabled ? 1 : 0;
    setParam(kReverseFilterEnabledId, intVal != 0 ? 1.0 : 0.0);

    // Filter Cutoff: 20-20000Hz (log scale) -> normalized = log(val/20)/log(1000)
    floatVal = state.filterCutoff;
    setParam(kReverseFilterCutoffId,
        std::log(floatVal / 20.0f) / std::log(1000.0f));

    // Filter Type: 0-2 -> normalized = val/2
    intVal = state.filterType;
    setParam(kReverseFilterTypeId,
        static_cast<double>(intVal) / 2.0);

    // Dry/Wet: 0-1 -> normalized = val
    floatVal = state.dryWet;
    setParam(kReverseMixId,
        static_cast<double>(floatVal));
}

} // namespace Iterum
