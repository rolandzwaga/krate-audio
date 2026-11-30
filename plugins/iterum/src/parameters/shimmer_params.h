#pragma once

// ==============================================================================
// Shimmer Delay Parameters
// ==============================================================================
// Mode-specific parameter pack for Shimmer Delay (spec 029)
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
// ShimmerParams Struct
// ==============================================================================
// Atomic parameter storage for real-time thread safety.
// All values stored in denormalized (real) units.
// ==============================================================================

struct ShimmerParams {
    std::atomic<float> delayTime{500.0f};        // 10-5000ms
    std::atomic<int> timeMode{1};                // 0=Free, 1=Synced (spec 043)
    std::atomic<int> noteValue{Parameters::kNoteValueDefaultIndex};  // 0-19 (note values)
    std::atomic<float> pitchSemitones{12.0f};    // -24 to +24 semitones
    std::atomic<float> pitchCents{0.0f};         // -100 to +100 cents
    std::atomic<float> shimmerMix{1.0f};         // 0-1 (shimmer blend)
    std::atomic<float> feedback{0.4f};           // 0-1.2 (0-120%)
    // Note: diffusionAmount removed - diffusion is always 100%
    std::atomic<float> diffusionSize{50.0f};     // 0-100%
    std::atomic<bool> filterEnabled{false};      // on/off
    std::atomic<float> filterCutoff{4000.0f};    // 20-20000Hz
    std::atomic<float> dryWet{0.5f};             // 0-1 (dry/wet mix)
};

// ==============================================================================
// ShimmerState: the saved fields, plain (state-path Phase 5)
// ==============================================================================
// What the component state holds for this mode, in ShimmerParams' units. The one
// writer and reader (parameters/component_state.h) go through it.
struct ShimmerState {
    float delayTime{500.0f};
    int timeMode{1};
    int noteValue{Parameters::kNoteValueDefaultIndex};
    float pitchSemitones{12.0f};
    float pitchCents{0.0f};
    float shimmerMix{1.0f};
    float feedback{0.4f};
    float diffusionSize{50.0f};
    bool filterEnabled{false};
    float filterCutoff{4000.0f};
    float dryWet{0.5f};
};

/// The saved fields of @p params.
inline ShimmerState toShimmerState(const ShimmerParams& params) {
    ShimmerState s;
    s.delayTime = params.delayTime.load(std::memory_order_relaxed);
    s.timeMode = params.timeMode.load(std::memory_order_relaxed);
    s.noteValue = params.noteValue.load(std::memory_order_relaxed);
    s.pitchSemitones = params.pitchSemitones.load(std::memory_order_relaxed);
    s.pitchCents = params.pitchCents.load(std::memory_order_relaxed);
    s.shimmerMix = params.shimmerMix.load(std::memory_order_relaxed);
    s.feedback = params.feedback.load(std::memory_order_relaxed);
    s.diffusionSize = params.diffusionSize.load(std::memory_order_relaxed);
    s.filterEnabled = params.filterEnabled.load(std::memory_order_relaxed);
    s.filterCutoff = params.filterCutoff.load(std::memory_order_relaxed);
    s.dryWet = params.dryWet.load(std::memory_order_relaxed);
    return s;
}

/// Stores @p s into @p params.
inline void applyShimmerState(const ShimmerState& s, ShimmerParams& params) {
    params.delayTime.store(s.delayTime, std::memory_order_relaxed);
    params.timeMode.store(s.timeMode, std::memory_order_relaxed);
    params.noteValue.store(s.noteValue, std::memory_order_relaxed);
    params.pitchSemitones.store(s.pitchSemitones, std::memory_order_relaxed);
    params.pitchCents.store(s.pitchCents, std::memory_order_relaxed);
    params.shimmerMix.store(s.shimmerMix, std::memory_order_relaxed);
    params.feedback.store(s.feedback, std::memory_order_relaxed);
    params.diffusionSize.store(s.diffusionSize, std::memory_order_relaxed);
    params.filterEnabled.store(s.filterEnabled, std::memory_order_relaxed);
    params.filterCutoff.store(s.filterCutoff, std::memory_order_relaxed);
    params.dryWet.store(s.dryWet, std::memory_order_relaxed);
}

// ==============================================================================
// Parameter Change Handler
// ==============================================================================
// Called from Processor::processParameterChanges() when a shimmer param changes.
// Denormalizes the value and stores in the atomic.
// ==============================================================================

inline void handleShimmerParamChange(
    ShimmerParams& params,
    Steinberg::Vst::ParamID id,
    Steinberg::Vst::ParamValue normalizedValue) noexcept
{
    switch (id) {
        case kShimmerDelayTimeId:
            // 10-5000ms
            params.delayTime.store(
                static_cast<float>(10.0 + normalizedValue * 4990.0),
                std::memory_order_relaxed);
            break;

        case kShimmerTimeModeId:
            // 0=Free, 1=Synced
            params.timeMode.store(
                normalizedValue >= 0.5 ? 1 : 0,
                std::memory_order_relaxed);
            break;

        case kShimmerNoteValueId:
            // 0-19 (note values)
            params.noteValue.store(
                static_cast<int>(normalizedValue * (Parameters::kNoteValueDropdownCount - 1) + 0.5),
                std::memory_order_relaxed);
            break;

        case kShimmerPitchSemitonesId:
            // -24 to +24 semitones
            params.pitchSemitones.store(
                static_cast<float>(-24.0 + normalizedValue * 48.0),
                std::memory_order_relaxed);
            break;

        case kShimmerPitchCentsId:
            // -100 to +100 cents
            params.pitchCents.store(
                static_cast<float>(-100.0 + normalizedValue * 200.0),
                std::memory_order_relaxed);
            break;

        case kShimmerPitchBlendId:
            // 0-1 (passthrough)
            params.shimmerMix.store(
                static_cast<float>(normalizedValue),
                std::memory_order_relaxed);
            break;

        case kShimmerFeedbackId:
            // 0-1.2 (0-120%)
            params.feedback.store(
                static_cast<float>(normalizedValue * 1.2),
                std::memory_order_relaxed);
            break;

        // Note: kShimmerDiffusionAmountId removed - diffusion is always 100%

        case kShimmerDiffusionSizeId:
            // 0-100%
            params.diffusionSize.store(
                static_cast<float>(normalizedValue * 100.0),
                std::memory_order_relaxed);
            break;

        case kShimmerFilterEnabledId:
            params.filterEnabled.store(normalizedValue >= 0.5, std::memory_order_relaxed);
            break;

        case kShimmerFilterCutoffId:
            // 20-20000Hz (logarithmic might be better but linear for simplicity)
            params.filterCutoff.store(
                static_cast<float>(20.0 + normalizedValue * 19980.0),
                std::memory_order_relaxed);
            break;

        case kShimmerMixId:
            // 0-1 (passthrough)
            params.dryWet.store(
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
// Called from Controller::initialize() to register all shimmer parameters.
// ==============================================================================

inline void registerShimmerParams(Steinberg::Vst::ParameterContainer& parameters) {
    using namespace Steinberg;
    using namespace Steinberg::Vst;

    // Delay Time: 10-5000ms
    parameters.addParameter(
        STR16("Delay Time"),
        STR16("ms"),
        0,
        0.098,  // ~500ms default = (500-10)/4990
        ParameterInfo::kCanAutomate,
        kShimmerDelayTimeId,
        0,
        STR16("Dly")
    );

    // Time Mode (Free/Synced) - spec 043
    parameters.addParameter(createDropdownParameterWithDefault(
        STR16("Shimmer Time Mode"), kShimmerTimeModeId,
        1,  // default: Synced (index 1)
        {STR16("Free"), STR16("Synced")}
    ));

    // Note Value - uses centralized dropdown strings (spec 043)
    parameters.addParameter(createNoteValueDropdown(
        STR16("Shimmer Note Value"), kShimmerNoteValueId,
        Parameters::kNoteValueDropdownStrings,
        Parameters::kNoteValueDropdownCount,
        Parameters::kNoteValueDefaultIndex
    ));

    // Pitch Semitones: -24 to +24
    parameters.addParameter(
        STR16("Pitch"),
        STR16("st"),
        0,
        0.75,  // +12 semitones default = (12+24)/48 = 0.75
        ParameterInfo::kCanAutomate,
        kShimmerPitchSemitonesId,
        0,
        STR16("Pitch")
    );

    // Pitch Cents: -100 to +100
    parameters.addParameter(
        STR16("Fine Tune"),
        STR16("ct"),
        0,
        0.5,  // 0 cents default
        ParameterInfo::kCanAutomate,
        kShimmerPitchCentsId,
        0,
        STR16("Fine")
    );

    // Shimmer Mix: 0-100%
    parameters.addParameter(
        STR16("Shimmer Mix"),
        STR16("%"),
        0,
        1.0,  // 100% default (full shimmer)
        ParameterInfo::kCanAutomate,
        kShimmerPitchBlendId,
        0,
        STR16("Shim")
    );

    // Feedback: 0-120%
    parameters.addParameter(
        STR16("Feedback"),
        STR16("%"),
        0,
        0.4 / 1.2,  // 40% default
        ParameterInfo::kCanAutomate,
        kShimmerFeedbackId,
        0,
        STR16("Fdbk")
    );

    // Note: Diffusion Amount removed - diffusion is always 100%

    // Diffusion Size: 0-100%
    parameters.addParameter(
        STR16("Diff Size"),
        STR16("%"),
        0,
        0.5,  // 50% default
        ParameterInfo::kCanAutomate,
        kShimmerDiffusionSizeId,
        0,
        STR16("Size")
    );

    // Filter Enabled: on/off toggle
    parameters.addParameter(
        STR16("Filter"),
        nullptr,
        1,  // stepCount 1 = toggle
        0.0,  // off default
        ParameterInfo::kCanAutomate,
        kShimmerFilterEnabledId,
        0,
        STR16("Flt")
    );

    // Filter Cutoff: 20-20000Hz
    parameters.addParameter(
        STR16("Filter Cutoff"),
        STR16("Hz"),
        0,
        0.199,  // ~4000Hz default = (4000-20)/19980
        ParameterInfo::kCanAutomate,
        kShimmerFilterCutoffId,
        0,
        STR16("Cutoff")
    );

    // Dry/Wet: 0-100%
    parameters.addParameter(
        STR16("Dry/Wet"),
        STR16("%"),
        0,
        0.5,  // 50% default
        ParameterInfo::kCanAutomate,
        kShimmerMixId,
        0,
        STR16("Mix")
    );
}

// ==============================================================================
// Parameter Display Formatting
// ==============================================================================
// Called from Controller::getParamStringByValue() to format parameter values.
// ==============================================================================

inline Steinberg::tresult formatShimmerParam(
    Steinberg::Vst::ParamID id,
    Steinberg::Vst::ParamValue valueNormalized,
    Steinberg::Vst::String128 string)
{
    using namespace Steinberg;

    switch (id) {
        case kShimmerDelayTimeId: {
            // 10-5000ms
            double ms = 10.0 + valueNormalized * 4990.0;
            if (ms >= 1000.0) {
                return formatParamText(string, "%.2f s", ms / 1000.0);
            }
            return formatParamText(string, "%.1f ms", ms);
        }

        case kShimmerPitchSemitonesId: {
            // -24 to +24 semitones
            double st = -24.0 + valueNormalized * 48.0;
            return formatParamText(string, "%+.1f st", st);
        }

        case kShimmerPitchCentsId: {
            // -100 to +100 cents
            double ct = -100.0 + valueNormalized * 200.0;
            return formatParamText(string, "%+.0f ct", ct);
        }

        case kShimmerPitchBlendId:
        case kShimmerDiffusionSizeId:
        case kShimmerMixId: {
            // 0-100%
            double percent = valueNormalized * 100.0;
            return formatParamText(string, "%.0f%%", percent);
        }

        case kShimmerFeedbackId: {
            // 0-120%
            double percent = valueNormalized * 120.0;
            return formatParamText(string, "%.0f%%", percent);
        }

        case kShimmerFilterEnabledId: {
            UString(string, 128).fromAscii(
                valueNormalized >= 0.5 ? "On" : "Off");
            return kResultTrue;
        }

        case kShimmerFilterCutoffId: {
            // 20-20000Hz
            double hz = 20.0 + valueNormalized * 19980.0;
            if (hz >= 1000.0) {
                return formatParamText(string, "%.2f kHz", hz / 1000.0);
            }
            return formatParamText(string, "%.0f Hz", hz);
        }

        default:
            return Steinberg::kResultFalse;
    }
}

// ==============================================================================
// State Persistence
// ==============================================================================
// Save/load shimmer parameters to/from stream.
// ==============================================================================

inline void writeShimmerState(const ShimmerState& state,
    Steinberg::IBStreamer& streamer)
{
    streamer.writeFloat(state.delayTime);
    streamer.writeInt32(state.timeMode);
    streamer.writeInt32(state.noteValue);
    streamer.writeFloat(state.pitchSemitones);
    streamer.writeFloat(state.pitchCents);
    streamer.writeFloat(state.shimmerMix);
    streamer.writeFloat(state.feedback);
    // Note: diffusionAmount parameter removed - always write 1.0 for stream compatibility
    streamer.writeFloat(1.0f);  // Legacy diffusionAmount slot (always 100%)
    streamer.writeFloat(state.diffusionSize);
    Steinberg::int32 filterEnabled = state.filterEnabled ? 1 : 0;
    streamer.writeInt32(filterEnabled);
    streamer.writeFloat(state.filterCutoff);
    streamer.writeFloat(state.dryWet);
}

inline void readShimmerState(ShimmerState& state,
    Steinberg::IBStreamer& streamer)
{
    Steinberg::int32 intVal = 0;
    float floatVal = 0.0f;

    if (streamer.readFloat(floatVal)) {
        state.delayTime = floatVal;
    }
    if (streamer.readInt32(intVal)) {
        state.timeMode = intVal;
    }
    if (streamer.readInt32(intVal)) {
        state.noteValue = intVal;
    }
    if (streamer.readFloat(floatVal)) {
        state.pitchSemitones = floatVal;
    }
    if (streamer.readFloat(floatVal)) {
        state.pitchCents = floatVal;
    }
    if (streamer.readFloat(floatVal)) {
        state.shimmerMix = floatVal;
    }
    if (streamer.readFloat(floatVal)) {
        state.feedback = floatVal;
    }
    // Legacy diffusionAmount slot - read and discard for stream compatibility
    streamer.readFloat(floatVal);  // Discard (diffusion is always 100%)
    if (streamer.readFloat(floatVal)) {
        state.diffusionSize = floatVal;
    }
    if (streamer.readInt32(intVal)) {
        state.filterEnabled = intVal != 0;
    }
    if (streamer.readFloat(floatVal)) {
        state.filterCutoff = floatVal;
    }
    if (streamer.readFloat(floatVal)) {
        state.dryWet = floatVal;
    }
}

// ==============================================================================
// Controller State Sync
// ==============================================================================
// Called from Controller::setComponentState() to sync processor state to UI.
// Template version allows custom parameter setting callback for flexibility.
// ==============================================================================

template<typename SetParamFunc>
inline void shimmerStateToController(const ShimmerState& state, SetParamFunc setParam)
{
    using namespace Steinberg;

    int32 intVal = 0;
    float floatVal = 0.0f;

    // Delay Time: 10-5000ms -> normalized = (val-10)/4990
    floatVal = state.delayTime;
    setParam(kShimmerDelayTimeId,
        static_cast<double>((floatVal - 10.0f) / 4990.0f));

    // Time Mode: 0-1 -> normalized = val
    intVal = state.timeMode;
    setParam(kShimmerTimeModeId, intVal != 0 ? 1.0 : 0.0);

    // Note Value: 0-19 -> normalized = val/19
    intVal = state.noteValue;
    setParam(kShimmerNoteValueId,
        static_cast<double>(intVal) / (Parameters::kNoteValueDropdownCount - 1));

    // Pitch Semitones: -24 to +24 -> normalized = (val+24)/48
    floatVal = state.pitchSemitones;
    setParam(kShimmerPitchSemitonesId,
        static_cast<double>((floatVal + 24.0f) / 48.0f));

    // Pitch Cents: -100 to +100 -> normalized = (val+100)/200
    floatVal = state.pitchCents;
    setParam(kShimmerPitchCentsId,
        static_cast<double>((floatVal + 100.0f) / 200.0f));

    // Shimmer Mix: 0-1 (already normalized)
    floatVal = state.shimmerMix;
    setParam(kShimmerPitchBlendId,
        static_cast<double>(floatVal));

    // Feedback: 0-1.2 -> normalized = val/1.2
    floatVal = state.feedback;
    setParam(kShimmerFeedbackId,
        static_cast<double>(floatVal / 1.2f));

    // (The legacy diffusionAmount slot is not state: readShimmerState discards it.)

    // Diffusion Size: 0-100% -> normalized = val/100
    floatVal = state.diffusionSize;
    setParam(kShimmerDiffusionSizeId,
        static_cast<double>(floatVal / 100.0f));

    // Filter Enabled
    intVal = state.filterEnabled ? 1 : 0;
    setParam(kShimmerFilterEnabledId, intVal ? 1.0 : 0.0);

    // Filter Cutoff: 20-20000Hz -> normalized = (val-20)/19980
    floatVal = state.filterCutoff;
    setParam(kShimmerFilterCutoffId,
        static_cast<double>((floatVal - 20.0f) / 19980.0f));

    // Dry/Wet: 0-1 (already normalized)
    floatVal = state.dryWet;
    setParam(kShimmerMixId,
        static_cast<double>(floatVal));
}

} // namespace Iterum
