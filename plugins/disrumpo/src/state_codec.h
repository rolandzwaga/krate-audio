#pragma once

// ==============================================================================
// Disrumpo state codec: the normalized <-> plain mappings shared by the
// processor (processParameterChanges, getState/setState) and the controller
// (parseComponentState, createComponentStateStream, parameter registration).
// ==============================================================================
// One copy of every range, so the session writer, the preset writer and both
// readers cannot drift apart again (audit D-052, D-086, D-091).
//
// Only constexpr / inline helpers live here: no processor or controller types.
// The processor is built with -ffast-math on macOS, so the range ends are exact
// by branch (never by arithmetic that has to cancel), log/exp arguments are kept
// inside their domain, and non-finite input is classified with
// Krate::DSP::detail::isFinite.
// ==============================================================================

#include "plugin_ids.h"

#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/core/note_value.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

namespace Disrumpo {

static_assert(kNoteValueCount == Krate::DSP::kNoteValueDropdownCount,
              "kNoteValueCount must alias the shared note-value dropdown size");

// ==============================================================================
// Crossover frequency: log10 over [20, 20000] Hz
// ==============================================================================

inline constexpr float kMinCrossoverHz = 20.0f;
inline constexpr float kMaxCrossoverHz = 20000.0f;

[[nodiscard]] inline float crossoverNormToHz(float norm) noexcept {
    if (!Krate::DSP::detail::isFinite(norm) || norm <= 0.0f) return kMinCrossoverHz;
    if (norm >= 1.0f) return kMaxCrossoverHz;
    const float logMin = std::log10(kMinCrossoverHz);
    const float logMax = std::log10(kMaxCrossoverHz);
    return std::pow(10.0f, logMin + norm * (logMax - logMin));
}

[[nodiscard]] inline float crossoverHzToNorm(float hz) noexcept {
    if (!Krate::DSP::detail::isFinite(hz) || hz <= kMinCrossoverHz) return 0.0f;
    if (hz >= kMaxCrossoverHz) return 1.0f;
    const float logMin = std::log10(kMinCrossoverHz);
    const float logMax = std::log10(kMaxCrossoverHz);
    return std::clamp((std::log10(hz) - logMin) / (logMax - logMin), 0.0f, 1.0f);
}

// The state stores crossover frequencies in Hz. A load through the parameters (the
// controller's state load, a preset replayed parameter by parameter) goes Hz -> normalized ->
// Hz; computed in double both ways, the float Hz comes back bit-exact, as setState reads it
// (D-160, follow-up 87). The float pair above is for display and the parameter's text.

[[nodiscard]] inline double crossoverHzToNormExact(float hz) noexcept {
    if (!Krate::DSP::detail::isFinite(hz) || hz <= kMinCrossoverHz) return 0.0;
    if (hz >= kMaxCrossoverHz) return 1.0;
    const double logMin = std::log10(static_cast<double>(kMinCrossoverHz));
    const double logMax = std::log10(static_cast<double>(kMaxCrossoverHz));
    return std::clamp((std::log10(static_cast<double>(hz)) - logMin) / (logMax - logMin), 0.0, 1.0);
}

[[nodiscard]] inline float crossoverNormToHzExact(double norm) noexcept {
    if (!Krate::DSP::detail::isFinite(norm) || norm <= 0.0) return kMinCrossoverHz;
    if (norm >= 1.0) return kMaxCrossoverHz;
    const double logMin = std::log10(static_cast<double>(kMinCrossoverHz));
    const double logMax = std::log10(static_cast<double>(kMaxCrossoverHz));
    return static_cast<float>(std::pow(10.0, logMin + norm * (logMax - logMin)));
}

// ==============================================================================
// Sweep center frequency: log2 over [20, 20000] Hz
// ==============================================================================

inline constexpr float kNormMinFreqHz = 20.0f;
inline constexpr float kNormMaxFreqHz = 20000.0f;
inline constexpr float kLog2MinFreq = 4.321928f;    // log2(20)
inline constexpr float kLog2MaxFreq = 14.287712f;   // log2(20000)
inline constexpr float kLog2FreqRange = kLog2MaxFreq - kLog2MinFreq;

[[nodiscard]] inline float sweepFreqNormToHz(float norm) noexcept {
    if (!Krate::DSP::detail::isFinite(norm) || norm <= 0.0f) return kNormMinFreqHz;
    if (norm >= 1.0f) return kNormMaxFreqHz;
    return std::pow(2.0f, kLog2MinFreq + norm * kLog2FreqRange);
}

[[nodiscard]] inline float sweepFreqHzToNorm(float hz) noexcept {
    if (!Krate::DSP::detail::isFinite(hz) || hz <= kNormMinFreqHz) return 0.0f;
    if (hz >= kNormMaxFreqHz) return 1.0f;
    return std::clamp((std::log2(hz) - kLog2MinFreq) / kLog2FreqRange, 0.0f, 1.0f);
}

// ==============================================================================
// LFO rate (sweep LFO, LFO 1, LFO 2): ln over [0.01, 20] Hz
// ==============================================================================

inline constexpr float kMinLfoRateHz = 0.01f;
inline constexpr float kMaxLfoRateHz = 20.0f;

[[nodiscard]] inline float lfoRateNormToHz(float norm) noexcept {
    if (!Krate::DSP::detail::isFinite(norm) || norm <= 0.0f) return kMinLfoRateHz;
    if (norm >= 1.0f) return kMaxLfoRateHz;
    const float logMin = std::log(kMinLfoRateHz);
    const float logMax = std::log(kMaxLfoRateHz);
    return std::exp(logMin + norm * (logMax - logMin));
}

[[nodiscard]] inline float lfoRateHzToNorm(float hz) noexcept {
    if (!Krate::DSP::detail::isFinite(hz) || hz <= kMinLfoRateHz) return 0.0f;
    if (hz >= kMaxLfoRateHz) return 1.0f;
    const float logMin = std::log(kMinLfoRateHz);
    const float logMax = std::log(kMaxLfoRateHz);
    return std::clamp((std::log(hz) - logMin) / (logMax - logMin), 0.0f, 1.0f);
}

// ==============================================================================
// List parameters: index k of `count` entries <-> k / (count - 1)
// ==============================================================================

[[nodiscard]] inline double listIndexToNorm(int index, int count) noexcept {
    if (count <= 1) return 0.0;
    return static_cast<double>(std::clamp(index, 0, count - 1)) / static_cast<double>(count - 1);
}

[[nodiscard]] inline int normToListIndex(double norm, int count) noexcept {
    if (count <= 1 || !Krate::DSP::detail::isFinite(norm)) return 0;
    return std::clamp(static_cast<int>(std::lround(norm * static_cast<double>(count - 1))), 0, count - 1);
}

/// Entry counts of the list parameters the state stream stores as int8 indices.
inline constexpr int kLfoShapeCount = 6;           ///< 6 waveforms (sweep LFO, LFO 1, LFO 2)
inline constexpr int kEnvFollowerSourceCount = 5;  ///< Input L/R/Sum/Mid/Side
inline constexpr int kChaosModelCount = 4;         ///< Lorenz, Rossler, Chua, Henon
inline constexpr int kSampleHoldSourceCount = 4;   ///< Random, LFO1, LFO2, External
inline constexpr int kRunglerBitsCount = 13;       ///< 4..16 bits (stored as the bit count)

// ==============================================================================
// Routing source (D-055): 05a3ddb7 inserted ModSource::Rungler = 10 and moved
// SampleHold / PitchFollower / Transient from 10 / 11 / 12 up by one, without a
// version bump. v8 and older streams all predate it. v9 is ambiguous (v0.9.0 /
// v0.9.1 old numbering, v0.9.4 to v0.9.6 new, same layout) and is read with the
// new numbering; see the version history in plugin_ids.h.
// ==============================================================================

inline constexpr int kFirstRenumberedModSource = 10;  ///< old SampleHold, now Rungler

/// A stored LFO note index -> the note value and modifier setState applies. Version 9 and older stored the old
/// 15-entry encoding (kOldNoteIdxToNewDropdown), newer streams the shared dropdown index; both are clamped.
[[nodiscard]] constexpr Krate::DSP::NoteValueMapping noteFromStreamIndex(std::int8_t stored, int32_t version) noexcept {
    const int raw = static_cast<int>(static_cast<unsigned char>(stored));
    const int idx = (version <= 9) ? kOldNoteIdxToNewDropdown[std::clamp(raw, 0, 14)]
                                   : std::clamp(raw, 0, kNoteValueCount - 1);
    return Krate::DSP::getNoteValueFromDropdown(idx);
}

/// A note value and modifier -> its shared dropdown index, as the state stores it and the note parameters list it
/// (the default index when the pair is not in the dropdown).
[[nodiscard]] constexpr int noteToStreamIndex(Krate::DSP::NoteValue note, Krate::DSP::NoteModifier modifier) noexcept {
    for (int i = 0; i < Krate::DSP::kNoteValueDropdownCount; ++i) {
        if (Krate::DSP::kNoteValueDropdownMapping[i].note == note &&
            Krate::DSP::kNoteValueDropdownMapping[i].modifier == modifier) {
            return i;
        }
    }
    return Krate::DSP::kNoteValueDefaultIndex;
}

[[nodiscard]] constexpr int migrateModSourceIndex(int stored, int32_t version) noexcept {
    return (version <= 8 && stored >= kFirstRenumberedModSource) ? stored + 1 : stored;
}

// ==============================================================================
// Stored normalized values that reload exactly (state-path audit T4)
// ==============================================================================
// The state stores some plain values normalized: the writer maps plain -> norm, the reader norm -> plain. In float
// the two need not be inverse, so such a value moved by an ulp on every save and reload. The writer therefore stores
// a norm whose reader conversion gives the plain value back exactly: the direct inverse, or the nearest float next to
// it that does. The reader is unchanged (existing states load as before) and a saved state is a fixed point.

template <typename ToPlain>
[[nodiscard]] inline float storedNormFor(float plain, float direct, ToPlain toPlain) noexcept {
    if (toPlain(direct) == plain) return direct;
    float down = direct;
    float up = direct;
    for (int i = 0; i < 16; ++i) {
        down = std::nextafter(down, std::numeric_limits<float>::lowest());
        if (toPlain(down) == plain) return down;
        up = std::nextafter(up, std::numeric_limits<float>::max());
        if (toPlain(up) == plain) return up;
    }
    return direct;  // no stored value reloads to `plain` (it is no reader output): the direct inverse
}

[[nodiscard]] inline float lfoRateHzToStoredNorm(float hz) noexcept {
    return storedNormFor(hz, lfoRateHzToNorm(hz), [](float norm) { return lfoRateNormToHz(norm); });
}

// ==============================================================================
// Linear ranges: plain = min + norm * span
// ==============================================================================

struct LinearRange {
    float min;
    float span;
    [[nodiscard]] constexpr float toPlain(float norm) const noexcept { return min + norm * span; }
    [[nodiscard]] constexpr float toNorm(float plain) const noexcept { return (plain - min) / span; }
    /// For a value the state stores normalized: the norm toPlain turns back into @p plain exactly (storedNormFor).
    [[nodiscard]] float toStoredNorm(float plain) const noexcept {
        return storedNormFor(plain, toNorm(plain), [this](float norm) { return toPlain(norm); });
    }
    /// For a value the state stores plain: the parameter path's normalized value back to the
    /// plain float in double, so plain -> normalized (double) -> plain is bit-exact (D-160).
    [[nodiscard]] constexpr float toPlainExact(double norm) const noexcept {
        return static_cast<float>(static_cast<double>(min) + norm * static_cast<double>(span));
    }
};

inline constexpr LinearRange kSweepWidthOctRange{.min = 0.5f, .span = 3.5f};       ///< 0.5..4 octaves
/// Sweep Width's default, normalized: 1.5 octaves, (1.5 - 0.5) / 3.5 = 2/7. The one value for a fresh processor
/// (ComponentState, the processor's atomic) and the controller's registered default, so a state without a sweep
/// section leaves the two equal (state-path audit Phase 5). Written as the float nearest 2/7 (0.2857142984867096),
/// not as 2.0f / 7.0f: under /fp:fast MSVC folded static_cast<double>(2.0f / 7.0f) in double precision
/// (0.2857142857142857), so the controller's default and the processor's float differed in the last bits.
inline constexpr float kSweepWidthDefaultNorm = 0x1.24924ap-2f;
inline constexpr LinearRange kSweepIntensityRange{.min = 0.0f, .span = 2.0f};      ///< 0..200 %
inline constexpr LinearRange kLfoPhaseDegRange{.min = 0.0f, .span = 360.0f};
inline constexpr LinearRange kEnvFollowerAttackMsRange{.min = 1.0f, .span = 99.0f};
inline constexpr LinearRange kEnvFollowerReleaseMsRange{.min = 10.0f, .span = 490.0f};
inline constexpr LinearRange kRandomRateHzRange{.min = 0.1f, .span = 49.9f};
inline constexpr LinearRange kChaosSpeedRange{.min = 0.05f, .span = 19.95f};
inline constexpr LinearRange kSampleHoldRateHzRange{.min = 0.1f, .span = 49.9f};
inline constexpr LinearRange kSampleHoldSlewMsRange{.min = 0.0f, .span = 500.0f};
inline constexpr LinearRange kPitchFollowerMinHzRange{.min = 20.0f, .span = 480.0f};
inline constexpr LinearRange kPitchFollowerMaxHzRange{.min = 200.0f, .span = 4800.0f};
inline constexpr LinearRange kPitchFollowerTrackingMsRange{.min = 10.0f, .span = 290.0f};
inline constexpr LinearRange kTransientAttackMsRange{.min = 0.5f, .span = 9.5f};
inline constexpr LinearRange kTransientDecayMsRange{.min = 20.0f, .span = 180.0f};
inline constexpr LinearRange kRunglerRateHzRange{.min = 0.1f, .span = 49.9f};
inline constexpr LinearRange kMorphSmoothingMsRange{.min = 0.0f, .span = 500.0f};  ///< band Morph Smoothing
/// Input / Output Gain: normalized 0..1 <-> -24..+24 dB (the processor's gain stage; the factory presets' level trims)
inline constexpr LinearRange kGainDbRange{.min = -24.0f, .span = 48.0f};
/// Sweep envelope attack / release, stored normalized (the ends are dsp/sweep_envelope.h's kMin/kMaxSweepEnv*;
/// processor_state.cpp asserts they agree).
inline constexpr LinearRange kSweepEnvAttackMsRange{.min = 1.0f, .span = 99.0f};
inline constexpr LinearRange kSweepEnvReleaseMsRange{.min = 10.0f, .span = 490.0f};

/// Rungler Rate's registered default (normalized): a fresh processor starts there too (T1.38).
inline constexpr float kRunglerRateDefaultNorm = 0.08f;

// ==============================================================================
// Node Folds [1, 12] and Bit Depth [4, 24]: stepped parameters (11 and 20 steps)
// ==============================================================================
// The processor rounds the normalized value onto the step; the state stores the
// plain float. A load through the parameters (a preset-browser load's edits)
// goes plain -> normalized -> stepped plain, so setState steps the stored value
// the same way and both loads agree (T1.38).

[[nodiscard]] inline double nodeFoldsToNorm(float folds) noexcept {
    return std::clamp(static_cast<double>(folds - 1.0f) / 11.0, 0.0, 1.0);
}

[[nodiscard]] inline float nodeFoldsFromNorm(double norm) noexcept {
    return 1.0f + std::round(static_cast<float>(norm) * 11.0f);
}

[[nodiscard]] inline double nodeBitDepthToNorm(float bitDepth) noexcept {
    return std::clamp(static_cast<double>(bitDepth - 4.0f) / 20.0, 0.0, 1.0);
}

[[nodiscard]] inline float nodeBitDepthFromNorm(double norm) noexcept {
    return 4.0f + std::round(static_cast<float>(norm) * 20.0f);
}

}  // namespace Disrumpo
