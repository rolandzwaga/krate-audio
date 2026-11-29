#pragma once

// ==============================================================================
// StringMapper -- WaveguideString body mapping helper (data-model.md §4)
// ==============================================================================
// Unlike modal bodies, StringMapper does NOT target ModalResonatorBank.
// Instead it produces a small struct consumed by WaveguideString setters in
// StringBody::configureForNoteOn.
//
//   Size          -> frequency (FR-032):  f0 = 800 * 0.1^size
//   Strike pos    -> pickPosition (forwarded directly, FR-023)
//   Material      -> HF decay (seconds at 4 kHz) / decay (FR-033)
//   Decay         -> decayTime multiplier
// ==============================================================================

#include "../voice_common_params.h"

#include <algorithm>
#include <cmath>

namespace Membrum::Bodies {

struct StringMapperResult
{
    float frequencyHz = 440.0f;
    float decayTime   = 1.0f;
    float hfDecayTime = 1.0f;   // T60 at StringMapper::kHfRefHz, seconds
    float pickPosition = 0.3f;
};

struct StringMapper
{
    [[nodiscard]] static StringMapperResult map(
        const VoiceCommonParams& params,
        float /*pitchHz*/) noexcept
    {
        StringMapperResult r{};

        // Size -> fundamental (FR-032).
        r.frequencyHz = 800.0f * std::pow(0.1f, params.size);
        r.frequencyHz = std::clamp(r.frequencyHz, 20.0f, 8000.0f);

        // Decay -> waveguide decay time (seconds). Strings sustain.
        const float base = lerp(0.5f, 4.0f, params.material);
        r.decayTime = base *
            std::exp(lerp(std::log(0.3f), std::log(3.0f), params.decay));

        // Material -> high-frequency decay, in seconds at 4 kHz (T4.4,
        // MB-209). FR-033: high modes decay faster at low Material, evenly at
        // Material 1. The T60 at kHfRefHz adds hfExtraDecayRateDbPerSecond to
        // the DC decay rate: hfDecayTime = 60 / (60 / decayTime + Dhf).
        // WaveguideString::setHighFrequencyDecay designs its loop filter per
        // note from it, so the HF decay no longer scales with f0 (Size) and
        // the sample rate, as the fixed-S one-zero it replaces did (the 4 kHz
        // partial of a 200 Hz String rang 0.445 / 0.491 / 1.443 s at 44.1 /
        // 48 / 96 kHz). Damping set as a rate in physical frequency follows
        // Chaigne & Askenfelt, "Numerical simulations of piano strings I",
        // JASA 95(2), 1994 (sigma = b1 + b3 w^2, independent of the grid).
        r.hfDecayTime = 60.0f / (60.0f / std::max(r.decayTime, 0.001f)
                                 + hfExtraDecayRateDbPerSecond(params.material));

        // Strike Position -> pick position, directly (FR-034 for strings).
        r.pickPosition = std::clamp(params.strikePos, 0.02f, 0.98f);

        return r;
    }

    /// Reference frequency of hfDecayTime.
    static constexpr float kHfRefHz = 4000.0f;

    /// Extra decay rate at kHfRefHz over the DC rate, in dB per second:
    ///   Dhf(m) = -2000 log10(1 - 4 S (1 - S) sin^2(pi / 12)), S = 0.5 (1 - m).
    /// Anchor: the loop filter this replaces, the one-zero (1 - S) + S z^-1
    /// with S = 0.5 (1 - material), has |H|^2 = 1 - 4 S (1 - S) sin^2(w / 2)
    /// per period; at 4 kHz / 48 kHz w / 2 = pi / 12, and a 200 Hz String
    /// applies it 200 times a second. So a 200 Hz String at 48 kHz decays at
    /// 4 kHz exactly as before, and every other f0 and rate now matches it.
    /// Values: 60.2249 / 56.3360 / 44.7727 / 25.8362 / 0 dB/s at Material
    /// 0 / 0.25 / 0.5 / 0.75 / 1 (test "StringMapper: HF decay law reproduces
    /// the 48 kHz / 200 Hz anchor").
    [[nodiscard]] static float hfExtraDecayRateDbPerSecond(float material) noexcept
    {
        const float s = 0.5f * (1.0f - std::clamp(material, 0.0f, 1.0f));
        if (!(s > 0.0f))
            return 0.0f;  // Material 1: flat loop gain, exactly no extra loss
        const float sin2 = 0.066987298f;  // sin^2(pi / 12) = (2 - sqrt(3)) / 4
        return -2000.0f * std::log10(1.0f - 4.0f * s * (1.0f - s) * sin2);
    }

private:
    static float lerp(float a, float b, float t) noexcept
    {
        return a + (b - a) * t;
    }
};

} // namespace Membrum::Bodies
