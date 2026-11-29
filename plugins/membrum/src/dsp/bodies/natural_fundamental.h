#pragma once

// ==============================================================================
// naturalFundamentalHz -- body-type-aware f0 formula
// ==============================================================================
// Membrum assigns each body type its own Size->f0 curve (FR-032):
//
//   Membrane:  500 Hz * 0.1^size   (50 .. 500 Hz)
//   Plate:     800 Hz * 0.1^size   (80 .. 800 Hz)
//   Shell:    1500 Hz * 0.1^size   (150 .. 1500 Hz)
//   String:    800 Hz * 0.1^size   (80 .. 800 Hz)
//   Bell:      800 Hz * 0.1^size   (80 .. 800 Hz, nominal partial)
//              Bell's pitch reference is the nominal partial: Size, the pitch
//              envelope's Hz values and Mode Inject's fundamental all name the
//              nominal; the hum sounds two octaves below it and the prime, the
//              perceived strike note, one octave below (fix plan T4.10, MB-180).
//   NoiseBody: per pad (Noise Cloud, fix plan T4.11, MB-213):
//              Sparse 1500 Hz * 0.1^size (150 .. 1500 Hz),
//              Dense   250 Hz * 0.1^size  (25 .. 250 Hz)
//
// The mapper files (membrane_mapper.h, plate_mapper.h, etc.) are the source of
// truth for these constants; this helper mirrors them so that downstream
// consumers (ToneShaper's pitch-envelope baseline, ModeInject's harmonic
// fundamental, Phase 8E tension modulation) can ask for the f0 that
// corresponds to the body model they're actually driving without duplicating
// the formula at each call site.
// ==============================================================================

#include "dsp/body_model_type.h"

#include <algorithm>
#include <cmath>

namespace Membrum::Bodies {

/// NoiseBody's two size laws (fix plan T4.11, MB-213; user ruling 2026-11-25
/// (C)), f0 = base x 0.1^size. NoiseBodyMapper reads these, so the mapper and
/// this helper cannot drift apart. The sources and the choice of 250 Hz are
/// documented at NoiseBodyMapper::map.
inline constexpr float kNoiseBodySparseBaseHz = 1500.0f;
inline constexpr float kNoiseBodyDenseBaseHz  = 250.0f;

/// The Noise Cloud value (PadConfig::noiseCloud, float-as-bool) selects Dense.
[[nodiscard]] constexpr bool isDenseNoiseCloud(float noiseCloud) noexcept
{
    return noiseCloud >= 0.5f;
}

/// `denseNoiseCloud` selects NoiseBody's law; every other body ignores it.
[[nodiscard]] inline float naturalFundamentalHz(BodyModelType type,
                                                float          size,
                                                bool denseNoiseCloud = false) noexcept
{
    const float clamped   = std::clamp(size, 0.0f, 1.0f);
    const float sizeDecay = std::pow(0.1f, clamped);

    switch (type)
    {
        case BodyModelType::Membrane:  return  500.0f * sizeDecay;
        case BodyModelType::Plate:     return  800.0f * sizeDecay;
        case BodyModelType::Shell:     return 1500.0f * sizeDecay;
        case BodyModelType::String:
        case BodyModelType::Bell:      return  800.0f * sizeDecay;
        case BodyModelType::NoiseBody:
            return (denseNoiseCloud ? kNoiseBodyDenseBaseHz
                                    : kNoiseBodySparseBaseHz) * sizeDecay;
        case BodyModelType::kCount:    break;
    }
    // Defensive fallback -- treat unknown types as membrane.
    return 500.0f * sizeDecay;
}

} // namespace Membrum::Bodies
