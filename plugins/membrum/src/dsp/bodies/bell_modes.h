#pragma once

// ==============================================================================
// Bell Mode Constants -- Church-bell partials with 2-D (m,n) mode shapes
// ==============================================================================
// Sources:
//   - Rossing, T.D. (2000): "Science of Percussion Instruments", Chapter 5
//     "Bells", World Scientific.
//   - Perrin, R., Charnley, T. & DePont, J. (1983): "Normal modes of the
//     modern English church bell", Journal of Sound and Vibration 90(1).
//   - Fletcher & Rossing (1991/1998): "The Physics of Musical Instruments",
//     Chapter 21 "Bells".
//   - Hibberts, B. (2014): "The Five Main Partials of a Church Bell".
//   - Spec 135 "Bell" body reference.
//
// A traditional church bell is tuned around the 5 lowest partials:
//   hum, prime (fundamental), tierce, quint, nominal
// with ratios (relative to nominal = 1.0):
//   0.250, 0.500, 0.600, 0.750, 1.000
// Higher partials extend via Hibberts' "big bell" Chladni fit.
//
// STRIKE POSITION IS A STRIKE HEIGHT (fix plan T4.10, MB-206 / MB-247):
// bell modes are 2-D, labelled (m, n): m = half the number of nodal meridian
// lines, n = nodal circles. On an axisymmetric bell every m > 0 partial is a
// degenerate (cos m*theta, sin m*theta) pair at one frequency, so a strike at
// any azimuth excites the pair with the same strength: the mode pattern orients
// itself to the strike point. Azimuth only matters when an asymmetry splits the
// pair, and then it redistributes energy between the two members (warble), it
// never deletes the partial (B. Hibberts, "Doublets or warble in bells",
// hibberts.co.uk; S. Cha, J. Buschert & D. King, "Pseudo-Degeneracy in Handbell
// Modes", arXiv:1004.0491, 2010 -- the audit read that paper's abstract only).
// What changes the partial balance is the strike HEIGHT relative to each
// partial's nodal circles. Strike Position is therefore that height, as a
// fraction of the lip-to-shoulder distance: 0 = lip / soundbow, 1 = shoulder.
// A partial struck on one of its nodal circles is not excited.
//
// Labels and nodal-circle heights: B. Hibberts, "Identifying bell partials"
// (hibberts.co.uk), a nodal census of the bell measured by R. Perrin,
// T. Charnley & J. DePont, "Normal modes of the modern English church bell",
// J. Sound Vib. 90(1), 1983 (the audit could not read that paper: its PDF is a
// scanned image), cross-checked against Fletcher & Rossing's labels as quoted
// in Wikipedia "Strike tone": (2,0) hum, (2,1#) prime, (3,1) tierce, (3,1#)
// quint, (4,1) nominal, (5,1) superquint / twelfth, (6,1) octave nominal,
// (7,1), (8,1), (9,1). "#" marks a partial whose nodal circle lies in the waist
// (prime 0.30, quint 0.19). Entries k = 0..9 are labelled from those sources;
// nodal heights are published for k = 1..6 only (k = 0, the hum, has no nodal
// circle). Entries k = 10..15 have no published (m, n) census in the sources
// the audit read: they are marked unlabelled (m = n = 0) and are excited
// equally at every height.
//
// Phase 8B: bell mode count stays at 16 (documented limit -- extending needs
// empirical tuning against real bell recordings).
// ==============================================================================

#include <algorithm>
#include <cmath>

namespace Membrum::Bodies {

inline constexpr int kBellModeCount = 16;

// Chladni partial ratios normalized to nominal = 1.000. First 5 entries are
// the classical hum/prime/tierce/quint/nominal series; entries 5..15 extend
// the upper partials via Hibberts' big-bell Chladni formula.
inline constexpr float kBellRatios[kBellModeCount] = {
    0.250f, 0.500f, 0.600f, 0.750f, 1.000f,
    1.500f, 2.000f, 2.600f, 3.200f, 4.000f,
    5.333f, 6.400f, 7.333f, 8.667f, 10.000f, 12.000f
};

struct BellModeIndices
{
    int   m;               // nodal meridian lines / 2 (0 when unlabelled)
    int   n;               // nodal circles in the (m, n) label (0 when unlabelled)
    bool  waistCircle;     // "#" partial: its nodal circle lies in the waist
    bool  labelled;        // (m, n) published in the sources above
    int   numNodalCircles; // nodal-circle heights listed in nodalHeight
    float nodalHeight[2];  // fraction of lip -> shoulder (0 = lip, 1 = shoulder)
};

// Per partial, in kBellRatios order. Labels and heights: Hibberts, "Identifying
// bell partials" (after Perrin, Charnley & DePont 1983), see the header. k7..k9
// are labelled from Hibberts' meridian counts (14, 16 lines) and the "Strike
// tone" table, with no nodal heights in those sources; k10..k15 are unlabelled.
inline constexpr BellModeIndices kBellIndices[kBellModeCount] = {
    {.m = 2, .n = 0, .waistCircle = false, .labelled = true,  .numNodalCircles = 0, .nodalHeight = {0.0f,  0.0f}},  // hum (2,0)
    {.m = 2, .n = 1, .waistCircle = true,  .labelled = true,  .numNodalCircles = 1, .nodalHeight = {0.30f, 0.0f}},  // prime (2,1#)
    {.m = 3, .n = 1, .waistCircle = false, .labelled = true,  .numNodalCircles = 1, .nodalHeight = {0.54f, 0.0f}},  // tierce (3,1)
    {.m = 3, .n = 1, .waistCircle = true,  .labelled = true,  .numNodalCircles = 1, .nodalHeight = {0.19f, 0.0f}},  // quint (3,1#)
    {.m = 4, .n = 1, .waistCircle = false, .labelled = true,  .numNodalCircles = 1, .nodalHeight = {0.54f, 0.0f}},  // nominal (4,1)
    {.m = 5, .n = 1, .waistCircle = false, .labelled = true,  .numNodalCircles = 2, .nodalHeight = {0.54f, 1.00f}}, // superquint / twelfth (5,1)
    {.m = 6, .n = 1, .waistCircle = false, .labelled = true,  .numNodalCircles = 2, .nodalHeight = {0.28f, 0.98f}}, // octave nominal (6,1)
    {.m = 7, .n = 1, .waistCircle = false, .labelled = true,  .numNodalCircles = 0, .nodalHeight = {0.0f,  0.0f}},  // (7,1)
    {.m = 8, .n = 1, .waistCircle = false, .labelled = true,  .numNodalCircles = 0, .nodalHeight = {0.0f,  0.0f}},  // (8,1)
    {.m = 9, .n = 1, .waistCircle = false, .labelled = true,  .numNodalCircles = 0, .nodalHeight = {0.0f,  0.0f}},  // (9,1)
    {.m = 0, .n = 0, .waistCircle = false, .labelled = false, .numNodalCircles = 0, .nodalHeight = {0.0f,  0.0f}},
    {.m = 0, .n = 0, .waistCircle = false, .labelled = false, .numNodalCircles = 0, .nodalHeight = {0.0f,  0.0f}},
    {.m = 0, .n = 0, .waistCircle = false, .labelled = false, .numNodalCircles = 0, .nodalHeight = {0.0f,  0.0f}},
    {.m = 0, .n = 0, .waistCircle = false, .labelled = false, .numNodalCircles = 0, .nodalHeight = {0.0f,  0.0f}},
    {.m = 0, .n = 0, .waistCircle = false, .labelled = false, .numNodalCircles = 0, .nodalHeight = {0.0f,  0.0f}},
    {.m = 0, .n = 0, .waistCircle = false, .labelled = false, .numNodalCircles = 0, .nodalHeight = {0.0f,  0.0f}},
};

/// Strike-height amplitude for bell partial `modeIdx`.
///
/// strikePos is the strike HEIGHT h in [0, 1] (0 = lip / soundbow,
/// 1 = shoulder); azimuth does not select partials on an axisymmetric bell (see
/// the header). The weight is the product, over the partial's listed nodal
/// circles h_c, of |h - h_c| / max(h_c, 1 - h_c): zero on each nodal circle,
/// 1 at the far end of the profile; 1.0 for a partial that lists no circle.
/// The zeros at the published heights are sourced; the linear profile between
/// them is a design choice (no mode-shape profile along the bell's height is
/// published in the sources the audit read).
[[nodiscard]] inline float computeBellAmplitude(int modeIdx,
                                                float strikePos) noexcept
{
    if (modeIdx < 0 || modeIdx >= kBellModeCount)
        return 0.0f;
    const BellModeIndices& idx = kBellIndices[modeIdx];
    const float h = std::clamp(strikePos, 0.0f, 1.0f);
    float weight = 1.0f;
    for (int c = 0; c < idx.numNodalCircles; ++c)
    {
        const float hc = idx.nodalHeight[c];
        weight *= std::abs(h - hc) / std::max(hc, 1.0f - hc);
    }
    return weight;
}

} // namespace Membrum::Bodies
