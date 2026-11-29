#pragma once

// ==============================================================================
// Mode Stretch for the table bodies (Plate, Shell, Bell, NoiseBody)
// ==============================================================================
// Fix plan T4.5 (MB-031, MB-214, MB-205). These four bodies take their mode
// frequencies from published tables whose eigenvalue series already contain
// the body's bending dispersion: the free-free bar roots of
// cos(bL) cosh(bL) = 1 (Fletcher & Rossing, The Physics of Musical
// Instruments, 2nd ed., 1998, ch. 2), the plate / cymbal Chladni law
// f = C (m + 2n)^p (F&R 1998, sec. 3.6 and 20.2) and the tuned church-bell
// partials (F&R 1998, ch. 21, Table 21.1; Hibbert et al., "Partial Frequencies
// and Chladni's Law in Church Bells", Open Journal of Acoustics 4, 2014). The
// shared bank's stiff-string law f_n *= sqrt(1 + B n^2) on top of them has no
// physical basis, so Mode Stretch 1.0 ("physical") must feed the bank a
// stretch of exactly 0 and leave the partials on their table.
//
// The old mapping, clamp((m - 0.5) / 1.5, 0, 1), gave 0.333 at 1.0 (bell
// nominal/hum 4.053 instead of 4, shell mode 6 +33 cents, plate top mode
// x1.89). This one keeps the old slope above 1.0, so it equals the old value
// minus 1/3 there and Mode Stretch 2.0 reaches 0.667, the same top of range as
// the Membrane mapper's (m - 0.5) / 1.5 - 1/3 delta.
//
// User ruling (2026-11-25): make 1.0 neutral on these four bodies, reversing
// the 2026-06 acceptance (AUDIT-signal-path-2026-06-07.md:64); Membrane keeps
// its material * 0.3 baseline (since fix plan T4.16 that stiffness is applied
// in the Membrane mapper through the membrane wavenumber law and the bank
// stretch is 0 at 1.0 there too); below 1.0 the four bodies get no stretch
// (the bank clamps stretch at 0), accepted.
//
// The neutral value comes from a branch, not from (m - 1) cancelling, so it
// is an exact 0 under -ffast-math as well.
// ==============================================================================

#include <algorithm>

namespace Membrum::Bodies {

/// Bank stretch [0, 1] for a table body from Mode Stretch [0.5, 2.0]: exactly
/// 0 at and below 1.0, then (m - 1) / 1.5.
[[nodiscard]] inline float stretchAboveUnity(float modeStretch) noexcept
{
    if (modeStretch <= 1.0f)
        return 0.0f;
    return std::clamp((modeStretch - 1.0f) * (1.0f / 1.5f), 0.0f, 1.0f);
}

} // namespace Membrum::Bodies
