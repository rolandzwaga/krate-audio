#pragma once

// ==============================================================================
// Membrane Mode Constants -- Bessel function zeros for circular membrane
// ==============================================================================
// Provides:
//   - kMembraneRatios: 48 mode frequency ratios (j_mn / j_01)
//   - kMembraneBesselOrder: Bessel order m for each mode
//   - kMembraneBesselZeros: Actual j_mn values
//   - evaluateBesselJ(): Polynomial approximation of J_m(x) for m=0..14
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
// Bessel function evaluation -- polynomial approximation
// ==============================================================================
// Approximation of J_m(x) using the truncated power series:
//   J_m(x) = sum_{k=0}^{N} (-1)^k / (k! * (m+k)!) * (x/2)^(2k+m)
//
// Phase 8B: term count raised 12 -> 20 to keep accuracy under 1% for the
// new m=0..14 range at strike arguments up to j_mn * 0.9 ~ 17.6. For a
// typical strike at r/a = 0.3 the argument reduces to ~5.9 which is well
// inside the convergence radius at all relevant m, so the existing
// polynomial remains appropriate.
// ==============================================================================

inline float evaluateBesselJ(int m, float x) noexcept
{
    // J_m(x) = sum_{k=0}^{N} (-1)^k / (k! * (m+k)!) * (x/2)^(2k+m)
    // We compute iteratively to avoid factorial overflow.
    float halfX = x * 0.5f;

    // (x/2)^m for the leading power
    float xPowM = 1.0f;
    for (int i = 0; i < m; ++i)
        xPowM *= halfX;

    // 1/m! for the leading factorial
    float invMFactorial = 1.0f;
    for (int i = 2; i <= m; ++i)
        invMFactorial /= static_cast<float>(i);

    float result = xPowM * invMFactorial; // k=0 term

    // Subsequent terms: multiply by (-1) * (x/2)^2 / (k * (m+k))
    float halfXSq = halfX * halfX;
    float term = result;

    constexpr int kMaxTerms = 20;
    for (int k = 1; k <= kMaxTerms; ++k)
    {
        term *= -halfXSq / (static_cast<float>(k) * static_cast<float>(m + k));
        result += term;
    }

    return result;
}

} // namespace Membrum
