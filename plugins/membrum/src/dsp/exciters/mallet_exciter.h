#pragma once

// ==============================================================================
// MalletExciter -- Phase 2 (data-model.md §2.2, FR-011)
// ==============================================================================
// Same ImpactExciter backend as ImpulseExciter, but with a softer mallet
// character: lower hardness + brightness → lower spectral centroid at every
// velocity. This satisfies acceptance scenario US1-2 ("softer, rounded hit").
//
// Velocity mapping (FR-011 mapped to ImpactExciter's [0,1] hardness range):
//   hardness   = lerp(0.1, 0.6, velocity)     -- softer than Impulse (0.3..0.8)
//   brightness = lerp(-0.5, -0.2, velocity)   -- darker than Impulse (0.15..0.4)
//   mass       = 0.3 * min(size / 0.5, 1)^3   -- body-size hint (D4), no
//                                                velocity term
//   position   = 0.0
//   f0         = 0.0 (comb disabled)
//
// Rationale:
//   ImpactExciter::trigger, with ImpactContactModel::Hertz (audit T4.12,
//   MB-225 / MB-248 / MB-250), derives:
//     - contact time T from mass (T ~ m^0.4), stiffness (T ~ k^-0.4, k from
//       hardness) and impact speed (T ~ u^-0.2, u = 0.1 + 0.9 v): Hertz's
//       exponents (K. L. Johnson, Contact Mechanics, CUP 1985, ch. 11; A. He &
//       J. S. Wettlaufer, "Hertz beyond belief", Soft Matter 10, 2014, eq. 1a).
//       Nominal contact at size >= 0.5: about 7.9 ms (v 0.1) to 4.2 ms (v 1),
//       inside the drumhead range (A. Wagner, KTH MSc thesis 2006, Fig. 4.7:
//       3-7.5 ms; S. Dahl, Acoust. Sci. & Tech. 32(5), 2011: 5-8 ms at mf);
//     - the pulse area (impulse to the low modes) proportional to velocity
//       (impulse = m v (1 + e), Johnson 1985 ch. 11);
//     - SVF cutoff from hardness and brightness
//       → lower hardness + brightness → lower cutoff → lower centroid
//   The ImpactExciter class does not expose a raw mallet alpha exponent;
//   its internal pulse sharpness (gamma = 1 + 3·hardness) combined with the
//   SVF cutoff gives us an equivalent hardness knob within the [0,1] range,
//   which is sufficient to produce a perceptibly softer mallet character
//   at the same velocity as the Impulse exciter.
// ==============================================================================

#include <krate/dsp/processors/impact_exciter.h>

#include <algorithm>
#include <cstdint>

namespace Membrum {

struct MalletExciter
{
    Krate::DSP::ImpactExciter core_;

    /// Effective hardness of a full-velocity hit, written as trigger() and
    /// ImpactExciter form it: lerp(0.1, 0.6, 1) plus FR-018's 0.1 x velocity
    /// (T4.38).
    static constexpr float kFullVelocityHardness = (0.1f + (0.6f - 0.1f) * 1.0f) + 1.0f * 0.1f;

    void prepare(double sampleRate, std::uint32_t voiceId) noexcept
    {
        core_.prepare(sampleRate, voiceId);
        core_.setContactModel(Krate::DSP::ImpactContactModel::Hertz);
        // Fix plan T4.38 (Q1): the contact noise is a fixed fraction of the
        // pulse, FR-011's level at this exciter's full-velocity effective
        // hardness, so a full-velocity hit keeps it.
        core_.setContactNoiseHardness(kFullVelocityHardness);
        core_.reset();
    }

    void reset() noexcept { core_.reset(); }

    /// Re-arm to the post-prepare state when ExciterBank selects this type
    /// again (audio thread); see ImpulseExciter::restart. The body-size hint
    /// is a host parameter and is kept.
    void restart(std::uint32_t voiceId) noexcept
    {
        core_.restart(voiceId);
    }

    /// D4 (06-orchestralKit-fix-plan.md): body-size contact hint. The fixed
    /// mass 0.3 gives a ~9.5 ms base Hertzian contact -- right for drums,
    /// hopeless for small metals (a ~8 ms Hann-ish pulse has a spectral null
    /// region near ~244 Hz and needs to be ~0.5-2 ms for crotales/triangle).
    /// Piecewise: size >= 0.5 keeps the legacy mass EXACTLY (toms/timpani/
    /// gran cassa untouched -- the tension-glide calibration depends on the
    /// legacy contact energy); below 0.5 the effective mass shrinks
    /// cubically, giving a crotale (0.12) a ~1.3 ms contact at v=1.
    /// (Cubic, not quadratic -- see the rationale in trigger(): the quadratic
    /// curve left a crotale at ~2 ms, still too long.)
    /// Deliberately NOT velocity-mapped: velocity-mapped mass was tried and
    /// reverted (broke the 10 ms centroid window / velocity-ratio tests,
    /// US1-2).
    void setBodySizeHint(float sizeNorm) noexcept
    {
        bodySizeHint_ = std::clamp(sizeNorm, 0.0f, 1.0f);
    }

    /// MB-249: the struck body's relative stiffness at the strike point
    /// (DrumVoice::contactStiffnessFor); shortens the contact as k^-0.4 on
    /// top of the D4 mass term above (Hertz: T ~ (m / k)^(2/5)).
    void setContactStiffness(float kRel) noexcept
    {
        core_.setContactStiffness(kRel);
    }

    /// T2.23 (MB-025): this hit's noise seed (hit_seed.h); the next trigger()
    /// re-seeds the ImpactExciter RNG from it. Without one the RNG runs on.
    void setHitSeed(std::uint32_t seed) noexcept
    {
        hitSeed_    = seed ^ 0x1A7Cu;
        hasHitSeed_ = true;
    }

    void trigger(float velocity) noexcept
    {
        // FR-011: softer mallet character = lower hardness + darker SVF
        // (brightness offset) than Impulse. Mass follows the Phase-1 default
        // (0.3) scaled by the body-size hint (D4); the VELOCITY mapping never
        // touches mass -- altering mass by velocity made low-velocity pulses
        // extend past the 10 ms centroid window and inverted the velocity
        // ratio.
        //
        // Impulse uses hardness  = lerp(0.3, 0.8, v), brightness = lerp(0.15, 0.4, v).
        // Mallet uses hardness   = lerp(0.1, 0.6, v) (0.2 lower across range)
        //       and  brightness  = lerp(-0.5, -0.2, v) (ca. -0.6 lower).
        const float hardness   = 0.1f  + (0.6f  - 0.1f ) * velocity;
        const float brightness = -0.5f + (-0.2f - (-0.5f)) * velocity;
        // D4 piecewise mass: legacy 0.3 for size >= 0.5, cubic shrink below
        // (continuous at the knee). Cubic because the measured excitation
        // envelope carries an SVF/noise tail past the Hertzian T -- the
        // quadratic curve left a crotale at ~2 ms total, still outside the
        // 0.5-2 ms small-metal class.
        const float t    = std::min(bodySizeHint_ / 0.5f, 1.0f);
        const float mass = 0.3f * t * t * t;
        if (hasHitSeed_)
            core_.reseed(hitSeed_);
        core_.trigger(velocity, hardness, mass, brightness, 0.0f, 0.0f);
    }

    /// T4.13 (MB-229): the level a strike at `velocity` delivers, relative to
    /// a full-velocity strike: the Hertz pulse area, proportional to velocity
    /// (see the header). DrumVoice scales the parallel noise layer by it.
    [[nodiscard]] static float strikeLevel(float velocity) noexcept
    {
        return velocity;
    }

    void release() noexcept
    {
        // Mallet has no sustain phase; release is a no-op.
    }

    [[nodiscard]] float process(float /*bodyFeedback*/) noexcept
    {
        return core_.process(0.0f);
    }

    [[nodiscard]] bool isActive() const noexcept
    {
        return core_.isActive();
    }

private:
    float bodySizeHint_ = 1.0f;  // D4: neutral -> legacy fixed mass 0.3
    std::uint32_t hitSeed_    = 0;      // T2.23: setHitSeed() value ^ 0x1A7C
    bool          hasHitSeed_ = false;
};

} // namespace Membrum
