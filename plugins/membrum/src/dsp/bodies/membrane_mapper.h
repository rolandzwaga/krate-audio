#pragma once

// ==============================================================================
// MembraneMapper -- Phase 1 Bessel membrane mapping (data-model.md §4)
// ==============================================================================
// Extracts Phase 1's inline DrumVoice::noteOn mapping verbatim into a stateless
// helper. FR-031: bit-identical output to Phase 1's inline code for the same
// input (material, size, decay, strikePos). pitchHz is accepted for API
// uniformity but ignored here — Phase 1's f0 is derived from `size` alone.
// ==============================================================================

#include "../membrane_modes.h"
#include "../voice_common_params.h"

#include <krate/dsp/processors/modal_resonator_bank.h>

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace Membrum::Bodies {

struct MapperResult
{
    static constexpr int kMaxModes = Krate::DSP::ModalResonatorBank::kMaxModes;

    float frequencies[kMaxModes]{};
    float amplitudes[kMaxModes]{};
    int   numPartials = 0;
    float decayTime   = 0.0f;
    float brightness  = 0.0f;
    float stretch     = 0.0f;
    float scatter     = 0.0f;

    // Phase 8A: per-mode damping law, always populated by the mapper through
    // dampingLawFromParams: the law derived from decayTime/brightness, scaled
    // and offset by VoiceCommonParams.bodyDampingB1/B3 (0.5 = the derived law
    // exactly). Drives ModalResonatorBank::setModes.
    Krate::DSP::ModalResonatorBank::DampingLaw damping{};

    // Fix plan T4.7 (MB-252): optional per-mode extra decay rate (s^-1) added
    // to the damping law (ModalResonatorBank::setModes / updateModes). Only
    // the Membrane mapper sets it, and only at Kettle > 0; a consumer passes
    // `extraDecayRateOrNull()` so every other body, and a Membrane at Kettle 0,
    // reaches the bank with the plain damping law, as before.
    float extraDecayRate[kMaxModes]{};
    bool  hasExtraDecayRate = false;

    [[nodiscard]] const float* extraDecayRateOrNull() const noexcept
    {
        return hasExtraDecayRate ? extraDecayRate : nullptr;
    }

    // Fix plan T4.8 (MB-236): optional per-mode decay-rate scale s_k, which
    // the bank multiplies onto mode k's whole decay rate (setModes /
    // updateModes). Every modal mapper sets it for a nonzero Decay Skew
    // (applyDecaySkew); at skew 0 nothing is set and a consumer passing
    // `decayRateScaleOrNull()` reaches the bank with the plain law.
    float decayRateScale[kMaxModes]{};
    bool  hasDecayRateScale = false;

    [[nodiscard]] const float* decayRateScaleOrNull() const noexcept
    {
        return hasDecayRateScale ? decayRateScale : nullptr;
    }
};

/// Upper bound (and reciprocal lower bound) on the per-mode Decay-Skew
/// decay-rate multiplier s_k (applyDecaySkew): a mode's decay rate is scaled by
/// at most 8x either way, so its T60 by at most 8x. Without a bound, bodies
/// whose frequency-ratio tables span a wide range (Shell reaches ~466, Plate
/// ~65, NoiseBody ~52) would, at |decaySkew| = 1, stretch their top modes to
/// the bank's longest T60 (34.5 s) or kill them within a few milliseconds,
/// turning Decay Skew into a mode selector. 8.0 is about the Membrane body's
/// own frequency span over its low modes (max ratio ~8.16).
inline constexpr float kDecaySkewMaxModeTilt = 8.0f;

/// Exponent of the Decay-Skew law s_k = (f_k / f_0)^(kDecaySkewRateExponent *
/// decaySkew) (fix plan T4.8, MB-236). Spec 137 research.md §9 writes the
/// decay-time multiplier (f_k / f_1)^(-decaySkew), exponent 1, but that cannot
/// satisfy its own acceptance test (unnatural_zone_contract.md:165, US6-2:
/// T60(mode 7) > T60(mode 0) at skew -1): once b3 dominates, the natural
/// rate b1 + b3 f^2 grows as f^2. On the contract patch (Membrane, material
/// 0.5, size 0.5, decay 0.8, airLoading 0) b1 = 1.059 s^-1 and b3 = 2.0e-5 s,
/// so mode 0 (158.1 Hz) decays at 1.559 s^-1 and mode 7 (557 Hz) at
/// 7.273 s^-1; dividing by (f_7/f_0)^1 = 3.50 leaves 2.078 s^-1, still faster
/// than mode 0. The square, (f_7/f_0)^2 = 12.25 clamped to 8, gives
/// 0.909 s^-1: T60 7.6 s against 4.4 s. A design choice, not a physical law
/// (Decay Skew is an Unnatural Zone control that inverts the Chaigne &
/// Lambourg 2001 trend of decay rising with frequency).
inline constexpr float kDecaySkewRateExponent = 2.0f;

/// Decay Skew (FR-051, unnatural_zone_contract.md "Decay Skew"): fills
/// `r.decayRateScale` for the first `r.numPartials` modes with
/// s_k = clamp((f_k / f_0)^(kDecaySkewRateExponent * decaySkew), 1/8, 8),
/// f_0 = r.frequencies[0] (the body's lowest mode: the hum on Bell). Negative
/// skew slows the high modes (the fundamental dies first, the shimmer
/// sustains); positive skew speeds them up (a darker tail). At decaySkew == 0
/// nothing is set (bit-identical default-off path, FR-055).
inline void applyDecaySkew(MapperResult& r, float decaySkew) noexcept
{
    if (decaySkew == 0.0f || r.numPartials <= 0)
        return;
    const float f0 = r.frequencies[0];
    if (!(f0 > 0.0f))
        return;
    const float exponent = kDecaySkewRateExponent * decaySkew;
    for (int k = 0; k < r.numPartials; ++k)
    {
        // Clamp the base at its domain edge (pow of a non-positive base).
        const float ratio = std::max(r.frequencies[k] / f0, 1.0e-6f);
        r.decayRateScale[k] = std::clamp(std::pow(ratio, exponent),
                                         1.0f / kDecaySkewMaxModeTilt,
                                         kDecaySkewMaxModeTilt);
    }
    r.hasDecayRateScale = true;
}

// ==============================================================================
// Body damping B1 / B3 encoding (fix plan T1.23, MB-074 / MB-029 / MB-109 /
// MB-216). The ONE definition of the per-pad Body Damping b1 / b3 values:
// PadConfig, VoiceCommonParams, DrumVoice, the controller (registration and
// display), DefaultKit, the state codec and tools/membrum_preset_generator.cpp
// refer here instead of restating it.
//
// Units are the bank's (ModalResonatorBank::DampingLaw): the decay rate of a
// mode at f Hz is b1 + b3 * f^2 in s^-1, so b1 is in s^-1 and b3 in s with f in
// Hz (not rad/s; a per-rad^2 figure would be (2 pi)^2 ~= 39.5x smaller).
//
// The stored value n in [0, 1] is RELATIVE to the law the body derives from
// Decay, Material and Size (b1d = 1 / decayTime in [0.2, 100] s^-1,
// b3d = (1 - brightness) * 4e-5 s, ModalResonatorBank::dampingLawFromLegacy):
//
//   b1 = max(0.2, b1d * 2^(12 * (n1 - 0.5)))         x1/64 .. x64 of the derived b1
//   b3 = max(0, b3d + (n3 - 0.5) * 5e-3) * D          -2.5e-3 .. +2.5e-3 s around it,
//        D = b1d(Decay) / b1d(Decay 0.5)               scaled by Decay like b1
//
// D is the user's ruling (a') of 2026-11-24: Decay scales the override's whole
// b3, so it moves both damping terms the same way and stays live on a pad whose
// b3 is overridden. Every modal mapper's decayTime is k * 0.3 * 10^Decay, so
// D = b1d / b1d(decayTime * 10^(0.5 - Decay)), each b1d through
// dampingLawFromLegacy's [0.01, 5] s clamp: D = 10^(0.5 - Decay) inside it.
// D is 1 at Decay 0.5; a re-encode divides it out, so a stored law plays at
// the Decay it was stored with.
//
// n = 0.5 is the derived law EXACTLY, produced by a branch (the macOS leg builds
// with -ffast-math, so arithmetic that cancels is not exact). There is no hidden
// "derive" sentinel any more: every stored value is a parameter value the knob
// can show, and Decay, Material and the macros stay live under any override.
// The b1 floor 0.2 s^-1 is the derived law's own (decayTime <= 5 s).
// The +-6 octaves keep a 0.01 knob step at 2^0.12 = 1.087x (under 10 % on the
// ring time) and cover every absolute b1 the factory kits and DefaultKit were
// authored with. The stored b3 part is b3Abs / D - b3d, so a b3 range of
// +-2.5e-3 s holds every factory-kit and DefaultKit value (the largest needs
// 1.12e-3 s) and any former absolute b3 in [0, 1e-3] s up to Decay 0.9, and
// below b3Abs 7.9e-4 s at Decay 1 (D >= 10^-0.5). A 0.01 step is 5e-5 s x D,
// which keeps the step under 10 % of the ring time on the default kit's
// explicit-b3 pads (a range wide enough for every former value at Decay 1,
// +-3.16e-3 s, made a 0.01 step move the floor tom's decay by 10.2 %). The
// generator and the version-5 read path re-encode the absolute values through
// Bodies::encodeBodyDampingFromAbsolute (body_damping_encoding.h); the
// generator fails on a value out of range, the read path stores the nearest end.
//
// The b3 range (and the 1e-3 s top of the authored legacy form b3 = n * 1e-3 s)
// is kept as a control range, but above about 1e-5 s it is a PERCEPTUAL range,
// not a measured drum-head value (fix plan T4.7, MB-255): Bork's 32-cm tom-tom
// rings 1.1-2.7 s in the 500 Hz third-octave band against 0.8-1.05 s for its
// (01) mode (Fletcher & Rossing 1998, Table 18.8), and the heaviest f^2
// coefficient in Sterling et al., IEEE TVCG 2019 (wood, plastic) is about
// 2.6e-6 s in this Hz convention. The mode-order loss a drum head shows comes
// from the Membrane's radiation term, set by the per-pad Kettle amount
// (membrane_modes.h kMembraneRadiationWeight).
// ==============================================================================

// The stored value that plays the derived law exactly (the default) is
// Membrum::kBodyDampingDerived = 0.5 (voice_common_params.h, the lowest header
// PadConfig and VoiceCommonParams share).
/// b1 spans +-kBodyDampingB1Octaves / 2 octaves around the derived b1.
inline constexpr float kBodyDampingB1Octaves = 12.0f;
/// b3 spans +-kBodyDampingB3Span / 2 seconds around the derived b3.
inline constexpr float kBodyDampingB3Span    = 5.0e-3f;
/// b1 never goes below the derived law's own floor (1 / 5 s).
inline constexpr float kBodyDampingB1Floor   = 0.2f;

/// The factor a stored b1 value applies to the derived b1 (1 at exactly 0.5).
[[nodiscard]] inline float bodyDampingB1Factor(float n) noexcept
{
    const float c = std::clamp(n, 0.0f, 1.0f);
    if (c == kBodyDampingDerived)
        return 1.0f;
    return std::exp2(kBodyDampingB1Octaves * (c - kBodyDampingDerived));
}

/// The offset (s) a stored b3 value adds to the derived b3 (0 at exactly 0.5).
[[nodiscard]] inline float bodyDampingB3Offset(float n) noexcept
{
    const float c = std::clamp(n, 0.0f, 1.0f);
    if (c == kBodyDampingDerived)
        return 0.0f;
    return (c - kBodyDampingDerived) * kBodyDampingB3Span;
}

/// The Decay at which an overridden b3 plays its stored value unscaled (D = 1).
inline constexpr float kBodyDampingB3RefDecay = 0.5f;

/// D, Decay's factor on an overridden b3 (see the encoding above): the derived
/// b1 at `decay` over the derived b1 at kBodyDampingB3RefDecay, for a body whose
/// mapper gave `decayTime` at `decay`.
[[nodiscard]] inline float bodyDampingB3DecayScale(float decayTime, float decay) noexcept
{
    using Bank = Krate::DSP::ModalResonatorBank;
    const float refDecayTime =
        decayTime * std::pow(10.0f, kBodyDampingB3RefDecay - decay);
    return Bank::dampingLawFromLegacy(decayTime, 1.0f).b1 /
           Bank::dampingLawFromLegacy(refDecayTime, 1.0f).b1;
}

/// Apply stored b1 / b3 values to a derived law; `b3DecayScale` is D
/// (bodyDampingB3DecayScale), used only when b3 is overridden.
[[nodiscard]] inline Krate::DSP::ModalResonatorBank::DampingLaw
applyBodyDamping(Krate::DSP::ModalResonatorBank::DampingLaw derived,
                 float b1Norm, float b3Norm, float b3DecayScale) noexcept
{
    auto law = derived;
    if (std::clamp(b1Norm, 0.0f, 1.0f) != kBodyDampingDerived)
        law.b1 = std::max(kBodyDampingB1Floor, derived.b1 * bodyDampingB1Factor(b1Norm));
    if (std::clamp(b3Norm, 0.0f, 1.0f) != kBodyDampingDerived)
        law.b3 = std::max(0.0f, derived.b3 + bodyDampingB3Offset(b3Norm)) * b3DecayScale;
    return law;
}

/// Build the body's DampingLaw: the law derived from the mapper's
/// decayTime / brightness pair, scaled and offset by the stored
/// VoiceCommonParams.bodyDamping{B1,B3} values (see the encoding above).
[[nodiscard]] inline Krate::DSP::ModalResonatorBank::DampingLaw
dampingLawFromParams(const VoiceCommonParams& params,
                     float legacyDecayTime,
                     float legacyBrightness) noexcept
{
    const float b3DecayScale =
        (std::clamp(params.bodyDampingB3, 0.0f, 1.0f) != kBodyDampingDerived)
            ? bodyDampingB3DecayScale(legacyDecayTime, params.decay)
            : 1.0f;
    return applyBodyDamping(
        Krate::DSP::ModalResonatorBank::dampingLawFromLegacy(legacyDecayTime, legacyBrightness),
        params.bodyDampingB1, params.bodyDampingB3, b3DecayScale);
}

/// Mode Stretch compression below neutral (fix plan T5.3, MB-179): the ratio
/// exponent at the knob minimum (Mode Stretch 0.5) is 1 - this, so a mode at
/// ratio 9 over the (0,1) mode moves to 9^0.8 = 5.8. The exponent rises
/// linearly to 1 at Mode Stretch 1.0. Spec 135 line 177 ("Below = clustered/
/// gong-like") and FR-050 (spec 137 :235, range about 0.5 to 2.0) set the
/// direction; the amount is a design choice, not a physical law.
inline constexpr float kModeStretchMaxCompression = 0.2f;

/// Smallest mode ratio the compression raises to a power (keeps pow's base
/// positive; a real ratio is >= 1).
inline constexpr float kModeStretchCompressionFloor = 1.0e-3f;

/// Compress the first `numModes` frequencies of `r` toward r.frequencies[0]:
/// f_k = f_0 * (f_k / f_0)^e, e = 1 - kModeStretchMaxCompression *
/// (1 - modeStretch) / 0.5. Mode Stretch >= 1.0 leaves `r` untouched (a
/// branch: arithmetic that cancels to e = 1 is not exact under fast-math).
inline void applyModeStretchCompression(MapperResult& r, int numModes,
                                        float modeStretch) noexcept
{
    if (!(modeStretch < 1.0f) || numModes <= 1)
        return;
    const float f0 = r.frequencies[0];
    if (!(f0 > 0.0f))
        return;
    const float s = std::max(modeStretch, 0.5f);
    const float e = 1.0f - kModeStretchMaxCompression * (1.0f - s) / 0.5f;
    for (int k = 1; k < numModes; ++k)
    {
        const float ratio =
            std::max(r.frequencies[k] / f0, kModeStretchCompressionFloor);
        r.frequencies[k] = f0 * std::pow(ratio, e);
    }
}

// ==============================================================================
// Head pairs (fix plan T4.20, MB-231; user ruling 2026-11-27, Q1 (a) / Q2 (ii)).
// In a two-headed drum the heads couple through the enclosed air, so the lowest
// modes form pairs (Rossing, "Acoustics of drums", Physics Today 45(3), 1992).
// Fletcher and Rossing (The Physics of Musical Instruments, 2nd ed., 1998,
// sec. 18.9) model a pair as a two-mass oscillator of two equal heads: the
// normal modes sit at
//     f1 = f,   f2 = sqrt(f^2 + 2 fc^2)                      (F&R sec. 18.9)
// in phase at f1 and in anti-phase at f2. A strike on one head projects onto
// both normal modes with half its amplitude each (the equal-mass two-DOF
// normal modes), so the struck head's displacement beats at f2 - f1. The bank
// stays a sum of passive resonators, stable at any coupling (Torin, Hamilton
// and Bilbao, DAFx-14, 2014: passive coupled membranes conserve or dissipate
// energy), and costs nothing extra per sample.
//
// Head Coupling c in [0, 1] maps to fc = c x ratio x f, per pair, with the
// ratio of the F&R bass drum (equal head tensions) at c = 1:
//   (0,1): fc = 67 Hz on the 44 Hz mode, pair at 44 and 104 Hz (F&R sec. 18.9):
//          ratio 67 / 44 = 1.523.
//   (1,1): pair at 76 and 82 Hz (F&R sec. 18.9): the two-mass law needs
//          fc = sqrt((82^2 - 76^2) / 2) = 21.772 Hz, ratio 21.772 / 76 = 0.2865.
//          The air spring couples the non-axisymmetric (1,1) far more weakly
//          (it moves no net volume), so it does not take the (0,1) ratio.
// The F&R side drum (Table 18.6: (0,1) pair 182 / 330 Hz against 227 Hz for the
// batter head alone) is not a two-equal-head pair and is not fitted.
// ==============================================================================

/// fc / f of the (0,1) pair at Head Coupling 1 (F&R sec. 18.9 bass drum: 67 / 44).
inline constexpr float kHeadPairFcRatio01 = 67.0f / 44.0f;
/// fc / f of the (1,1) pair at Head Coupling 1 (F&R sec. 18.9 bass drum (1,1)
/// pair 76 / 82 Hz: fc = sqrt((82^2 - 76^2) / 2) = 21.772 Hz over 76 Hz).
inline constexpr float kHeadPairFcRatio11 = 21.772f / 76.0f;
/// Each pair member's share of the head mode's strike amplitude (the strike's
/// projection onto the two equal-mass normal modes).
inline constexpr float kHeadPairAmplitudeShare = 0.5f;
/// The mapper's (0,1) and (1,1) modes (kMembraneBesselOrder / Radial).
inline constexpr int kHeadPair01Index = 0;
inline constexpr int kHeadPair11Index = 1;
static_assert(kMembraneBesselOrder[kHeadPair01Index] == 0 &&
                  kMembraneBesselRadial[kHeadPair01Index] == 1,
              "index 0 is the (0,1) mode");
static_assert(kMembraneBesselOrder[kHeadPair11Index] == 1 &&
                  kMembraneBesselRadial[kHeadPair11Index] == 1,
              "index 1 is the (1,1) mode");

/// The upper (anti-phase) mode of a head pair whose lower mode sits at `f` Hz:
/// sqrt(f^2 + 2 fc^2), fc = c x fcRatio x f (F&R sec. 18.9).
[[nodiscard]] inline float headPairUpperHz(float f, float c, float fcRatio) noexcept
{
    const float fc = std::clamp(c, 0.0f, 1.0f) * fcRatio * f;
    return std::sqrt(f * f + 2.0f * fc * fc);
}

/// Insert the partner of head mode `head` right after it: f2 at the pair's
/// upper frequency, both members at half the head mode's amplitude, the
/// partner with the head mode's own damping terms (Kettle's extra rate, the
/// Decay Skew scale). Adjacent slots keep the bank's per-slot Mode Stretch
/// warp of the two members within one partial number of each other.
inline void insertHeadPartner(MapperResult& r, int head, float fcRatio, float c) noexcept
{
    const int at = head + 1;
    for (int k = r.numPartials; k > at; --k)
    {
        r.frequencies[k]    = r.frequencies[k - 1];
        r.amplitudes[k]     = r.amplitudes[k - 1];
        r.extraDecayRate[k] = r.extraDecayRate[k - 1];
        r.decayRateScale[k] = r.decayRateScale[k - 1];
    }
    r.frequencies[at]    = headPairUpperHz(r.frequencies[head], c, fcRatio);
    r.amplitudes[head]  *= kHeadPairAmplitudeShare;
    r.amplitudes[at]     = r.amplitudes[head];
    r.extraDecayRate[at] = r.extraDecayRate[head];
    r.decayRateScale[at] = r.decayRateScale[head];
    ++r.numPartials;
}

/// Head Coupling (fix plan T4.20): adds the (0,1) and (1,1) partners to a
/// Membrane's modes. At 0 nothing changes (a branch: the default path, every
/// stored pad, stays bit-identical).
inline void applyHeadPairs(MapperResult& r, float headCoupling) noexcept
{
    const float c = std::clamp(headCoupling, 0.0f, 1.0f);
    if (!(c > 0.0f) || r.numPartials <= kHeadPair11Index)
        return;
    // The (1,1) first, so the (0,1) insertion below shifts it and its partner.
    insertHeadPartner(r, kHeadPair11Index, kHeadPairFcRatio11, c);
    insertHeadPartner(r, kHeadPair01Index, kHeadPairFcRatio01, c);
}

struct MembraneMapper
{
    // Phase 8B: mode count 16 -> 48. Aligned to AVX2 8-lane kernel
    // (48 / 8 = 6 clean iters). Matches Chromaphone 3's "High" preset.
    static constexpr int kMembraneModeCount = 48;
    // Fix plan T4.20: room for the two head-pair partners.
    static_assert(kMembraneModeCount + 2 <= MapperResult::kMaxModes,
                  "the head pairs fit beside the Membrane's modes");

    [[nodiscard]] static MapperResult map(const VoiceCommonParams& params,
                                          float /*pitchHz*/) noexcept
    {
        MapperResult r{};

        // Mode Stretch (FR-050) offset from its neutral point: modeStretch is
        // in [0.5, 2.0] where 1.0 is physical. For an input of exactly 1.0f
        // stretchDelta is exactly 0 (0.5f * (1.0f / 1.5f) rounds to the same
        // float as kUnityStretchNorm). That holds because the PadConfig decode
        // (modeStretchFromNorm, pad_config.h) produces an exact 1.0 for the
        // stored default by a branch (MB-133); FR-055 requires identity
        // within -120 dBFS (specs/137-membrum-phase2-exciters-bodies/spec.md:240).
        const float stretchFromStretchParam =
            std::clamp((params.modeStretch - 0.5f) * (1.0f / 1.5f), 0.0f, 1.0f);
        constexpr float kUnityStretchNorm = (1.0f - 0.5f) / 1.5f;
        const float stretchDelta = stretchFromStretchParam - kUnityStretchNorm;

        // Membrane bending stiffness (fix plan T4.16, MB-201;
        // kMembraneStiffnessMax in membrane_modes.h): the stiff-membrane law
        // f = f_ideal * sqrt((1 + beta r^2) / (1 + beta)), r = j_mn / j_01,
        // written as sqrt(1 + Bm (r^2 - 1)) with Bm = beta / (1 + beta), so the
        // dispersion follows the mode's own wavenumber (Bilbao 2009, ch. 11-12)
        // and (0,1) keeps the Size pitch exactly (r = 1). Bm grows as
        // material^2, as the old material * 0.3 bank stretch did (B ~ stretch^2).
        // Mode Stretch below neutral used to act only by cancelling that
        // material term; it keeps its travel by lowering the stiffness, to 0 at
        // the knob minimum (stiffScale; exactly 1 at and above neutral).
        const float stiffScale = std::clamp(
            1.0f + std::min(stretchDelta, 0.0f) / kUnityStretchNorm, 0.0f, 1.0f);
        const float material  = std::clamp(params.material, 0.0f, 1.0f);
        const float stiffnessBm =
            kMembraneStiffnessMax * material * material * stiffScale;

        // (1) Mode frequencies from size_ (FR-033)
        //     Verbatim Phase 1: f0 = 500 * pow(0.1, size)
        //     Phase 8C: interpolate each mode's frequency from its pure
        //     Bessel ratio (airLoading = 0) toward the Rossing target
        //     (airLoading = 1). See kAirLoadingTargetScale in
        //     membrane_modes.h for the full derivation. airLoading = 0
        //     recovers Phase-1 ratios exactly (scale = 1.0 for every k).
        //     T4.16: times the stiffness factor above (1.0 exactly at
        //     Material 0 or at the Mode Stretch minimum).
        const float f0 = 500.0f * std::pow(0.1f, params.size);
        const float airLoading = std::clamp(params.airLoading, 0.0f, 1.0f);
        for (int k = 0; k < kMembraneModeCount; ++k)
        {
            const float ratio = kMembraneRatios[static_cast<std::size_t>(k)];
            const float targetScale =
                kAirLoadingTargetScale[static_cast<std::size_t>(k)];
            const float scale = 1.0f + airLoading * (targetScale - 1.0f);
            const float stiffness =
                std::sqrt(1.0f + stiffnessBm * (ratio * ratio - 1.0f));
            r.frequencies[k] = f0 * ratio * scale * stiffness;
        }

        // (1b) Mode Stretch below neutral clusters the overtones (fix plan
        //      T5.3, MB-179; user ruling 2a): spec 135 line 177 defines the
        //      lower half as "Below = clustered/gong-like" and FR-050 (spec
        //      137 :235) gives the range as about 0.5 to 2.0. Each mode's
        //      ratio to the (0,1) mode is raised to e < 1 (see
        //      applyModeStretchCompression); (0,1) keeps the Size pitch. At
        //      and above 1.0 the step is skipped by a branch, so the neutral
        //      point stays exact. Before T5.3 the lower half only lowered the
        //      stiffness below (0.2 % on mode 3 at Material 0.5).
        applyModeStretchCompression(r, kMembraneModeCount, params.modeStretch);

        // (2) Per-mode amplitudes from strike position (FR-035)
        const float r_over_a = params.strikePos * 0.9f;
        for (int k = 0; k < kMembraneModeCount; ++k)
        {
            const int   m   = kMembraneBesselOrder[static_cast<std::size_t>(k)];
            const float jmn = kMembraneBesselZeros[static_cast<std::size_t>(k)];
            r.amplitudes[k] = std::abs(evaluateBesselJ(m, jmn * r_over_a));
        }

        // (3) Material-derived parameters (FR-032, FR-033, FR-034)
        r.brightness = params.material;

        // (4) Mode Stretch (FR-050): the bank's stiff-string warp
        //     f_k *= sqrt(1 + B (k + 1)^2), B = stretch^2 * 0.01, keyed by the
        //     SORTED mode index, which on a 2-D membrane grows as j_mn^2 and so
        //     behaves as j^4: no membrane obeys it (MB-201). Material's
        //     stiffness is therefore applied above, through the membrane's own
        //     wavenumber, and the bank's warp is only Mode Stretch above
        //     neutral, an explicit unnatural extra (0 at 1.0, 0.667 at 2.0).
        //     Before T4.16 the bank got material * 0.3 + stretchDelta (top mode
        //     x1.089 / x1.232 / x1.753 at Material 0.3 / 0.5 / 1.0).
        r.stretch = std::clamp(std::max(stretchDelta, 0.0f), 0.0f, 1.0f);

        // (5) Decay time (Phase 1).
        const float baseDecayTime =
            lerp(0.15f, 0.8f, params.material) * (1.0f + 0.1f * params.size);
        r.decayTime =
            baseDecayTime * std::exp(lerp(std::log(0.3f), std::log(3.0f), params.decay));

        r.numPartials = kMembraneModeCount;
        r.scatter     = std::clamp(params.modeScatter, 0.0f, 1.0f);
        r.damping     = dampingLawFromParams(params, r.decayTime, r.brightness);

        // (6) Decay Skew (FR-051; fix plan T4.8, MB-236): a per-mode decay
        //     tilt, s_k = (f_k / f_0)^(2 * decaySkew) on each mode's decay
        //     rate (applyDecaySkew), so at skew -1 the fundamental dies first
        //     and the high modes sustain (US6-2). It no longer scales the
        //     global decay time or the mode amplitudes. decaySkew == 0 sets
        //     nothing (bit-identical to Phase 1).
        applyDecaySkew(r, params.decaySkew);

        // (7) Radiation damping keyed by mode order (fix plan T4.7, MB-252 /
        //     MB-217; membrane_modes.h kMembraneRadiationWeight): the (0,n)
        //     modes radiate and damp fastest, the (m,1) family rings longer
        //     (Fletcher & Rossing 1998, §18.7, Table 18.4). Scaled by the
        //     per-pad Kettle amount (user ruling 2026-11-25, option B: not by
        //     Air Loading, which ships at 0.5-0.8 on Membrane pads and would
        //     shorten every kick and tom fundamental); at Kettle 0 nothing is
        //     set and the bank gets the plain law.
        const float kettle = std::clamp(params.kettle, 0.0f, 1.0f);
        if (kettle > 0.0f)
        {
            const float rate = kettle * kMembraneRadiationRate11;
            for (int k = 0; k < kMembraneModeCount; ++k)
                r.extraDecayRate[k] =
                    rate * kMembraneRadiationWeight[static_cast<std::size_t>(k)];
            r.hasExtraDecayRate = true;
        }

        // (8) Head pairs (fix plan T4.20, MB-231): the (0,1) and (1,1)
        //     doublets of two heads coupled through the air (applyHeadPairs).
        //     Head Coupling 0 adds nothing.
        applyHeadPairs(r, params.headCoupling);
        return r;
    }

private:
    static float lerp(float a, float b, float t) noexcept
    {
        return a + (b - a) * t;
    }
};

} // namespace Membrum::Bodies
