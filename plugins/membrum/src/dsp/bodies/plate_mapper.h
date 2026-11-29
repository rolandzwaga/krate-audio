#pragma once

// ==============================================================================
// PlateMapper -- Kirchhoff square-plate body mapping helper (data-model.md §4)
// ==============================================================================
// Converts VoiceCommonParams + body-specific state into the arguments for
// Krate::DSP::ModalResonatorBank::setModes(). Stateless, pure function, no
// allocation.
//
//   Size          -> fundamental frequency (FR-032):  f0 = 800 * 0.1^size
//   Strike pos    -> per-mode amplitude via computePlateAmplitude (FR-034)
//   Material      -> brightness & damping profile    (FR-033)
//   Decay         -> decayTime multiplier
//   modeStretch   -> stretch scalar (forwarded to bank; 0 at 1.0, mode_stretch.h)
//   decaySkew     -> per-mode decay-rate scale (applyDecaySkew)
// ==============================================================================

#include "../voice_common_params.h"
#include "membrane_mapper.h"  // for MapperResult
#include "mode_stretch.h"
#include "plate_modes.h"

#include <krate/dsp/processors/modal_resonator_bank.h>

#include <algorithm>
#include <cmath>

namespace Membrum::Bodies {

struct PlateMapper
{
    static constexpr int kModeCount = kPlateModeCount;  // 48

    [[nodiscard]] static MapperResult map(const VoiceCommonParams& params,
                                          float /*pitchHz*/) noexcept
    {
        MapperResult r{};

        // (1) Fundamental from Size (FR-032)
        const float f0 = 800.0f * std::pow(0.1f, params.size);

        // (2) Mode frequencies = f0 * kPlateRatios (all kModeCount modes)
        for (int k = 0; k < kModeCount; ++k)
            r.frequencies[k] = f0 * kPlateRatios[k];

        // (3) Per-mode amplitudes from Strike Position (FR-034)
        for (int k = 0; k < kModeCount; ++k)
        {
            float a = std::abs(computePlateAmplitude(k, params.strikePos));
            // Floor 0.01 (fix plan T4.9, was 0.05): the physical radial shape
            // only nulls a mode on a true nodal circle, and 0.01 keeps every
            // mode above the bank's -80 dB amplitude cull
            // (kAmplitudeThresholdLinear).
            a = std::max(a, 0.01f);
            r.amplitudes[k] = a;
        }

        // (4) Material-derived parameters (metallic, bright)
        r.brightness = 0.5f + 0.5f * params.material;  // plates are metallic

        // modeStretch routes through as the bank's 'stretch' scalar: exactly
        // 0 at 1.0 (physical), so the partials stay on kPlateRatios; above
        // 1.0 it rises to 0.667 at 2.0 (mode_stretch.h, fix plan T4.5).
        r.stretch = stretchAboveUnity(params.modeStretch);

        // (5) Decay time (plates ring long)
        const float baseDecayTime =
            lerp(0.4f, 2.0f, params.material) * (1.0f + 0.1f * params.size);

        r.decayTime =
            baseDecayTime *
            std::exp(lerp(std::log(0.3f), std::log(3.0f), params.decay));

        r.numPartials = kModeCount;
        r.scatter     = std::clamp(params.modeScatter, 0.0f, 1.0f);
        r.damping     = dampingLawFromParams(params, r.decayTime, r.brightness);

        // Decay Skew: per-mode decay tilt (fix plan T4.8, membrane_mapper.h
        // applyDecaySkew); decaySkew == 0 sets nothing.
        applyDecaySkew(r, params.decaySkew);
        return r;
    }

private:
    static float lerp(float a, float b, float t) noexcept
    {
        return a + (b - a) * t;
    }
};

} // namespace Membrum::Bodies
