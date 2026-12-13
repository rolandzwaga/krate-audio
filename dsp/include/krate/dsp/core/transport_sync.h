// ==============================================================================
// Layer 0: Core Utility - Transport Sync
// ==============================================================================
// Shared step-position calculation from host PPQ (projectTimeMusic).
// Used by TranceGate, ArpeggiatorCore, and any future tempo-synced
// step-sequenced components.
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept, no allocation)
// - Principle III: Modern C++ (constexpr, header-only)
// - Principle IX: Layer 0 (depends only on note_value.h and db_utils.h, Layer 0)
// ==============================================================================

#pragma once

#include "db_utils.h"
#include "note_value.h"

#include <cmath>
#include <cstdint>


namespace Krate::DSP {

// =============================================================================
// MusicalStepPosition
// =============================================================================

/// @brief Result of calculating step position from host PPQ.
struct MusicalStepPosition {
    int step = 0;              ///< Which step we're on [0, numSteps)
    double stepFraction = 0.0; ///< Progress within step [0.0, 1.0)
};

// =============================================================================
// calculateMusicalStepPosition
// =============================================================================

/// @brief Calculate step position from host PPQ (projectTimeMusic).
///
/// Given the host's musical position in quarter notes, determines which step
/// of a repeating pattern we're on and how far through that step we are.
/// Handles negative PPQ (pre-count) and wraps around the pattern length.
///
/// @param ppq           Host musical position in quarter notes
/// @param noteValue     Step rate note value
/// @param noteModifier  Step rate note modifier
/// @param numSteps      Total steps in pattern (must be >= 1)
/// @return Step index and fractional position within step
///
/// @example
/// @code
/// // At PPQ 2.0 with 1/4 note steps and 4 steps:
/// // beatsPerStep = 1.0, patternLength = 4.0 beats
/// // posInPattern = fmod(2.0, 4.0) = 2.0
/// // step = floor(2.0 / 1.0) % 4 = 2
/// // stepFraction = fmod(2.0, 1.0) / 1.0 = 0.0
/// auto pos = calculateMusicalStepPosition(2.0, NoteValue::Quarter, NoteModifier::None, 4);
/// // pos.step == 2, pos.stepFraction == 0.0
/// @endcode
[[nodiscard]] inline MusicalStepPosition calculateMusicalStepPosition(
    double ppq,
    NoteValue noteValue,
    NoteModifier noteModifier,
    int numSteps) noexcept
{
    const double beatsPerStep = static_cast<double>(
        getBeatsForNote(noteValue, noteModifier));
    if (beatsPerStep <= 0.0 || numSteps < 1) {
        return {};
    }

    const double patternLengthBeats = beatsPerStep * numSteps;
    double posInPattern = std::fmod(ppq, patternLengthBeats);
    if (posInPattern < 0.0) posInPattern += patternLengthBeats;

    // musical-time-truncation-ok: a step INDEX, not a sample count; the fraction within it is computed below
    const int step = static_cast<int>(posInPattern / beatsPerStep) % numSteps;
    const double stepFraction = std::fmod(posInPattern, beatsPerStep) / beatsPerStep;

    return {.step = step, .stepFraction = stepFraction};
}

/// @brief Host PPQ position as a sample position at a constant tempo, rounded to the nearest sample.
/// A host PPQ usually sits on an integer sample, and the double product lands an ulp either side of it: truncation
/// returned the sample before at a large share of positions (tools/lint-musical-time-truncation.js).
[[nodiscard]] inline int64_t ppqToSamples(double ppq, double tempoBPM, double sampleRate) noexcept
{
    if (tempoBPM <= 0.0) return 0;
    return static_cast<int64_t>(std::llround(ppq * (60.0 / tempoBPM) * sampleRate));
}

/// @brief Samples from the block that starts at `ppq` to the first musical boundary at or after it.
///
/// Boundaries sit at k x quartersPerUnit quarters (a bar: numerator x 4 / denominator; a 1/16 step: 0.25). Both
/// ends are llround of their exact position from ppq 0 at this tempo: the block start through ppqToSamples, boundary
/// k at llround(k x quartersPerUnit x 60 / tempo x fs). So 0 means the block starts on a boundary (a PPQ an ulp
/// either side of it gives 0 too), and a boundary that falls on a half sample lands on the same sample however the
/// host cuts its blocks (BR-077 / BR-138: bar lines from a truncated samplesPerBar drifted ~3.5 samples per bar).
/// MusicalStepClock rounds its step edges by the same rule.
///
/// @return The offset in samples (>= 0), or -1 ("no boundary") when tempo or fs is not finite or <= 0,
///         quartersPerUnit is not finite or <= 0, or ppq is not finite.
[[nodiscard]] inline std::int64_t samplesToNextBoundary(double ppq, double quartersPerUnit, double tempoBpm,
                                                        double fs) noexcept
{
    if (!detail::isFinite(ppq) || !detail::isFinite(quartersPerUnit) || !detail::isFinite(tempoBpm) ||
        !detail::isFinite(fs) || quartersPerUnit <= 0.0 || tempoBpm <= 0.0 || fs <= 0.0) {
        return -1;
    }
    const std::int64_t start = ppqToSamples(ppq, tempoBpm, fs);
    const double unitSamples = quartersPerUnit * (60.0 / tempoBpm) * fs;
    const double unitIndex = std::floor(ppq / quartersPerUnit);
    for (int i = -1; i <= 2; ++i) {
        const auto edge = static_cast<std::int64_t>(std::llround((unitIndex + static_cast<double>(i)) * unitSamples));
        if (edge >= start) return edge - start;
    }
    return -1;  // not reached: boundary unitIndex + 1 lies after the block start
}

} // namespace Krate::DSP

