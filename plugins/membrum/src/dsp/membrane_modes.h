#pragma once

// ==============================================================================
// Membrane Mode Constants -- Bessel function zeros for circular membrane
// ==============================================================================
// Provides:
//   - kMembraneRatios: 48 mode frequency ratios (j_mn / j_01)
//   - kMembraneBesselOrder: Bessel order m for each mode
//   - kMembraneBesselZeros: Actual j_mn values
//   - evaluateBesselJ(): J_m(x) for m=0..14, power series summed to convergence
//
// Phase 8B: mode count 16 -> 48 (first 48 j_mn zeros sorted by magnitude).
// Max Bessel order m = 14. Max j_mn ~ 19.6.
//
// Source for j_mn values: Abramowitz & Stegun, Handbook of Mathematical
// Functions, Table 9.5 (Zeros of Bessel functions). Accurate to 4 decimal
// places.
//
// FR-031: Bessel ratios for circular membrane
// FR-035: Strike position amplitude calculation via J_m
// ==============================================================================

#include <algorithm>
#include <array>
#include <cmath>

namespace Membrum {

// 48 circular membrane modes -- Bessel zero ratios (j_mn / j_01) sorted
// ascending. j_01 = 2.4048.
constexpr std::array<float, 48> kMembraneRatios = {
    1.0000f, 1.5933f, 2.1357f, 2.2954f, 2.6528f, 2.9173f, 3.1554f, 3.5001f,
    3.5984f, 3.6475f, 4.0589f, 4.1316f, 4.2304f, 4.6009f, 4.6099f, 4.8320f,
    4.9033f, 5.0838f, 5.1309f, 5.4124f, 5.5408f, 5.5535f, 5.6509f, 5.9765f,
    6.0194f, 6.1528f, 6.1633f, 6.2097f, 6.4826f, 6.5282f, 6.6683f, 6.7453f,
    6.8479f, 6.9428f, 7.0710f, 7.1712f, 7.3281f, 7.4063f, 7.4725f, 7.5193f,
    7.6101f, 7.6655f, 7.8592f, 7.8925f, 8.0710f, 8.1350f, 8.1607f, 8.1611f
};

// Bessel order (m) for each mode -- determines strike position response.
constexpr std::array<int, 48> kMembraneBesselOrder = {
    0, 1, 2, 0, 3, 1, 4, 2,
    0, 5, 3, 6, 1, 4, 7, 2,
    0, 8, 5, 3, 1, 9, 6, 4,
    10, 2, 7, 0, 11, 5, 8, 3,
    1, 12, 6, 9, 4, 13, 2, 0,
    7, 10, 14, 5, 3, 8, 1, 11
};

// Radial index (n) for each mode -- the nth positive zero of J_m.
// Derived from kMembraneBesselOrder above (count how many times m has
// appeared at or before index k). Needed to identify which modes are the
// (m,1) radial fundamentals that Rossing's air-loading data applies to.
constexpr std::array<int, 48> kMembraneBesselRadial = {
    1, 1, 1, 2, 1, 2, 1, 2,   // indices 0-7
    3, 1, 2, 1, 3, 2, 1, 3,   // 8-15
    4, 1, 2, 3, 4, 1, 2, 3,   // 16-23
    1, 4, 2, 5, 1, 3, 2, 4,   // 24-31
    5, 1, 3, 2, 4, 1, 5, 6,   // 32-39
    3, 2, 1, 4, 5, 3, 6, 2    // 40-47
};

// Air Loading: a ratio-space morph with (0,1) and (1,1) anchored (fix plan
// T4.6, MB-244 / MB-198 / MB-199 / MB-245).
//
// The knob morphs every mode's ratio from its pure Bessel value (airLoading 0)
// toward the kettledrum ratios measured or calculated with the air of the
// kettle (airLoading 1), linearly in between (membrane_mapper.h):
//
//   f_k = f0 * kMembraneRatios[k] * (1 + airLoading * (kAirLoadingTargetScale[k] - 1))
//
// with kAirLoadingTargetScale[k] = target(m,n) * 1.5933 / kMembraneRatios[k],
// target(m,n) the mode's ratio to (1,1) at airLoading 1 and 1.5933 the (1,1)
// Bessel ratio.
//
// Anchors: (0,1) at index 0 and (1,1) at index 1 keep scale 1.0, so Size -> f0
// means what it always meant. Physically, air loading LOWERS the low modes in
// absolute terms (Fletcher & Rossing 1998, §18.1, Table 18.1: (1,1) 228 Hz in
// vacuum -> 150 Hz with air and kettle); with the fundamental anchored, the
// knob therefore RAISES the overtones relative to it: the drum gets brighter
// and more pitched, not deeper.
//
// Targets at airLoading 1 (ratio to (1,1)):
//   - (2,1) 1.50, (3,1) 2.00, (4,1) 2.44, (5,1) 2.90: Rossing, "Acoustics of
//     Drums", Physics Today 45(3):40-47, 1992 (after Rossing & Kvistad 1976).
//     Indices 2 / 4 / 6 / 9, scales 1.1192 / 1.2012 / 1.2321 / 1.2668 (unchanged
//     since Phase 8C).
//   - Measured with kettle, Fletcher & Rossing, The Physics of Musical
//     Instruments, 2nd ed., 1998, Table 18.2 (after Christian et al. 1984):
//     (1,2) 2.00 -> 1.0923, (2,2) 2.86 -> 1.3019, (0,3) 2.71 -> 1.1999.
//     (1,2) and (3,1) both land on 2.00: that is the measured near-degeneracy
//     (344 Hz and 340 Hz in Table 18.2, Rayleigh's octave overtone), not a
//     defect.
//   - Calculated with kettle, Fletcher & Rossing 1998, Table 18.1 (where Table
//     18.2 has no measured value): (3,2) 3.28 -> 1.2875, (6,1) 3.38 -> 1.3035,
//     (1,3) 3.38 -> 1.2730, (4,2) 3.80 -> 1.3159.
//   - Every other mode takes the scale of the nearest tabulated mode in its n
//     family with a smaller m ((m >= 7, 1) -> (6,1); (m >= 5, 2) -> (4,2);
//     (m >= 2, 3) -> (1,3)); a mode whose n family has none takes the scale of
//     the tabulated mode with the same m and the highest n below it, or the
//     nearest n when none is below ((0,2) and (0, n >= 4) -> (0,3);
//     (1, n >= 4) -> (1,3); (2, n >= 4) -> (2,2); (3, n >= 4) -> (3,2);
//     (4, n >= 4) -> (4,2); (5, n >= 4) -> (5,1)). The anchors are never a
//     source. So (0,2) and (0,3) rise per Table 18.2, (0,1) stays anchored.
//
// Every (m,n) family stays strictly monotonic in m and in n at airLoading 0 and
// 1, hence at every value in between (each f_k is linear in airLoading).
// Generated and checked by tools/gen-membrane-air-loading.js; edit the script,
// never a value here. Pinned against the published ratios by
// tests/unit/bodies/test_membrane_air_loading.cpp.
//
// Also cited by earlier versions of this comment, not opened by the audit:
// Rossing, "The Physics of Kettledrums", Scientific American 1982.
constexpr std::array<float, 48> kAirLoadingTargetScale = {
    1.0000f, 1.0000f, 1.1192f, 1.1999f, 1.2012f, 1.0923f, 1.2321f, 1.3019f,
    1.1999f, 1.2668f, 1.2875f, 1.3035f, 1.2730f, 1.3159f, 1.3035f, 1.2730f,
    1.1999f, 1.3035f, 1.3159f, 1.2730f, 1.2730f, 1.3035f, 1.3159f, 1.2730f,
    1.3035f, 1.3019f, 1.3159f, 1.1999f, 1.3035f, 1.2730f, 1.3159f, 1.2875f,
    1.2730f, 1.3035f, 1.2730f, 1.3159f, 1.3159f, 1.3035f, 1.3019f, 1.1999f,
    1.2730f, 1.3159f, 1.3035f, 1.2668f, 1.2875f, 1.2730f, 1.2730f, 1.3159f
};

// Radiation damping keyed by mode order (fix plan T4.7, MB-252 / MB-217).
//
// The b1 + b3*f^2 law makes T60 fall monotonically with frequency, so the
// (0,1) mode always rang longest. Measured drums do the opposite on the (m,1)
// family: radiation is a major part of membrane damping and the monopole-like
// (0,n) modes radiate, and damp, fastest (Fletcher & Rossing, The Physics of
// Musical Instruments, 2nd ed., 1998, §18.7 and Table 18.4: 26-in timpani with
// kettle, (01) 0.4 s, (11) 2.3 s, (21) 3.7 s, (31) 4.6 s, (02) 0.3 s, (03) 0.5 s).
// The Membrane mapper adds a per-mode rate on top of the law, scaled by the
// per-pad Kettle amount (PadConfig::kettle, 0..1, default 0 = no term):
//
//   e_k = kettle * kMembraneRadiationRate11 * kMembraneRadiationWeight[k]   (s^-1)
//
// kMembraneRadiationWeight[k] = g(m,n) = T60(1,1) / T60(m,n) of the
// radiation-only calculation of Christian, Davis, Tubis, Anderson, Mills &
// Rossing, JASA 76(5), 1984, as reproduced in T. A. Packer, "Acoustics of the
// orchestral kettledrum", MSc thesis, Durham University 1993, Table 6.1 (64-cm
// drum, 5360 N/m): T60 (0,1) 0.06, (1,1) 0.8, (2,1) 1.8, (3,1) 4.6, (4,1) 10.5,
// (5,1) 16.2, (0,2) 0.2, (0,3) 0.1, (1,2) 0.2, (2,2) 0.8 s, so
//   (0,1) 13.333, (1,1) 1.0, (2,1) 0.4444, (3,1) 0.1739, (4,1) 0.07619,
//   (5,1) 0.04938, (0,2) 4.0, (0,3) 8.0, (1,2) 4.0, (2,2) 1.0.
// Untabulated modes (the extension rule is this plan's, not the source's):
//   (m >= 6, 1) -> 0.04938 (the (5,1) value); (0, n >= 4) -> 8.0 (the (0,3)
//   value); (1, n >= 3) -> 4.0 (the (1,2) value); (m >= 2, n >= 2) -> 1.0 (the
//   (2,2) value).
// Indexed like kMembraneRatios (order: kMembraneBesselOrder / kMembraneBesselRadial).
constexpr std::array<float, 48> kMembraneRadiationWeight = {
    13.333f, 1.0f, 0.4444f, 4.0f, 0.1739f, 4.0f, 0.07619f, 1.0f,
    8.0f, 0.04938f, 1.0f, 0.04938f, 4.0f, 1.0f, 0.04938f, 1.0f,
    8.0f, 0.04938f, 1.0f, 1.0f, 4.0f, 0.04938f, 1.0f, 1.0f,
    0.04938f, 1.0f, 1.0f, 8.0f, 0.04938f, 1.0f, 1.0f, 1.0f,
    4.0f, 0.04938f, 1.0f, 1.0f, 1.0f, 0.04938f, 1.0f, 8.0f,
    1.0f, 1.0f, 0.04938f, 1.0f, 1.0f, 1.0f, 4.0f, 1.0f
};

// The (1,1) radiation rate R at Kettle 1 (s^-1). FITTED, not published:
// it is the R that makes T60(1,1) / T60(0,1) = 2.3 s / 0.4 s = 5.75 (Fletcher &
// Rossing 1998, Table 18.4) for a Membrane with Material 1 (legacy b3 = 0),
// Decay 1, Size 0.74 ((1,1) = 145 Hz at airLoading 1, the table's drum) and
// Kettle 1. That
// config's legacy law has b1 = 1 / decayTime = 1 / 2.578 s = 0.388 s^-1
// (membrane_mapper.h: decayTime = 0.8 * (1 + 0.1 * 0.74) * 3), and
//   (b1 + 13.333 R) / (b1 + R) = 5.75  ->  R = b1 * (5.75 - 1) / (13.333 - 5.75)
//                                         = 0.388 * 4.75 / 7.583 = 0.243 s^-1.
// Design choice: R is not rescaled with Size or tension (the measured drum's
// radiation rates change with both; the knob stays one per-pad amount).
inline constexpr float kMembraneRadiationRate11 = 0.243f;

// Membrane bending stiffness (fix plan T4.16, MB-201). A stiff membrane
// (tension plus bending) obeys omega^2 = c^2 k^2 + kappa^2 k^4, so
// f_mn = f_mn,ideal * sqrt(1 + beta * j_mn^2): the correction grows with the
// mode's own wavenumber j_mn, not with a sorted mode count (S. Bilbao,
// Numerical Sound Synthesis, Wiley 2009, ch. 11-12, the stiff membrane
// u_tt = c^2 Lap u - kappa^2 Lap^2 u). Normalised so (0,1) keeps the Size
// pitch, f_k = f0 * ratio_k * sqrt(1 + Bm * (ratio_k^2 - 1)) with
// Bm = beta / (1 + beta) (membrane_mapper.h), Bm = kMembraneStiffnessMax *
// material^2 at neutral Mode Stretch.
//
// Rossing ("Acoustics of drums", Physics Today 45(3):40-47, 1992) describes the
// effect only qualitatively: bending stiffness, like a piano string's, raises
// the higher overtones and only fine-tunes the spectrum; air loading sets the
// near-harmonic relationship. The audit found no published numeric value for a
// drumhead's bending stiffness, so this is a DESIGN VALUE, not a measured one:
// sized so Material 1 raises (5,1) (index 9, ratio 3.6475) by +3 %,
// sqrt(1 + 0.005 * (3.6475^2 - 1)) = sqrt(1 + 0.005 * 12.30) = 1.030, a
// fine-tuning effect. Top mode (index 47): x1.015 / x1.040 / x1.152 at
// Material 0.3 / 0.5 / 1.0.
inline constexpr float kMembraneStiffnessMax = 0.0050f;

// j_mn values (actual Bessel zeros, for amplitude calculation).
constexpr std::array<float, 48> kMembraneBesselZeros = {
    2.4048f,  3.8317f,  5.1356f,  5.5201f,  6.3802f,  7.0156f,  7.5883f,  8.4172f,
    8.6537f,  8.7715f,  9.7610f,  9.9361f,  10.1735f, 11.0647f, 11.0864f, 11.6198f,
    11.7915f, 12.2251f, 12.3386f, 13.0152f, 13.3237f, 13.3543f, 13.5893f, 14.3725f,
    14.4755f, 14.7960f, 14.8213f, 14.9309f, 15.5898f, 15.7002f, 16.0378f, 16.2235f,
    16.4706f, 16.6983f, 17.0038f, 17.2412f, 17.6160f, 17.8014f, 17.9598f, 18.0711f,
    18.2876f, 18.4335f, 18.9000f, 18.9801f, 19.4094f, 19.5545f, 19.6159f, 19.6160f
};

// ==============================================================================
// Bessel function evaluation -- ascending power series, summed to convergence
// ==============================================================================
// J_m(x) = sum_{k>=0} (-1)^k / (k! * (m+k)!) * (x/2)^(2k+m)
// (Abramowitz & Stegun, Handbook of Mathematical Functions, 1964, eq. 9.1.10).
//
// The series converges for every x, but its terms grow until k ~ x/2 before
// they fall: at the mapper's largest argument (j_mn * 0.9 ~ 17.66 at Strike
// Position 1.0) they peak near 1e6, so a fixed 21-term sum was truncated, not
// merely imprecise (fix plan T4.18, MB-011 / MB-037: mode 46 read 0.53 against
// the true 0.176 and became the loudest mode). The sum is therefore taken in
// double and stopped only past the peak (k > x/2) once the last term is below
// 1e-12 of the running sum (floored at 1e-3, so a sum near a zero of J_m still
// stops). kMaxTerms = 80 is a hard bound for real-time safety; the worst case,
// x <= 17.66, stops by k ~ 35.
//
// Accuracy: within 1e-3 absolute of the integral representation
// J_m(x) = (1/pi) * integral_0^pi cos(m*tau - x*sin(tau)) dtau (A&S eq. 9.1.21,
// 20000-point midpoint rule in double) at every one of the 48 modes and Strike
// Position 0.3 to 1.0 (test_membrane_body.cpp, "evaluateBesselJ converges over
// the whole strike range"; the measured worst error is about 1.5e-8, the float
// rounding of the result).
// ==============================================================================

inline float evaluateBesselJ(int m, float x) noexcept
{
    // Computed iteratively to avoid factorial overflow.
    const double halfX = static_cast<double>(x) * 0.5;

    // (x/2)^m for the leading power
    double xPowM = 1.0;
    for (int i = 0; i < m; ++i)
        xPowM *= halfX;

    // 1/m! for the leading factorial
    double invMFactorial = 1.0;
    for (int i = 2; i <= m; ++i)
        invMFactorial /= static_cast<double>(i);

    double result = xPowM * invMFactorial; // k=0 term

    // Subsequent terms: multiply by (-1) * (x/2)^2 / (k * (m+k))
    const double halfXSq = halfX * halfX;
    double       term    = result;

    constexpr int kMaxTerms = 80;
    for (int k = 1; k <= kMaxTerms; ++k)
    {
        term *= -halfXSq / (static_cast<double>(k) * static_cast<double>(m + k));
        result += term;
        if (static_cast<double>(k) > halfX &&
            std::abs(term) < 1.0e-12 * std::max(std::abs(result), 1.0e-3))
            break;
    }

    return static_cast<float>(result);
}

} // namespace Membrum
