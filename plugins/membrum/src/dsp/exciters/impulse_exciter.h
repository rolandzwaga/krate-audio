#pragma once

// ==============================================================================
// ImpulseExciter -- Phase 1 carry-over (data-model.md §2.1)
// ==============================================================================
// Wraps Krate::DSP::ImpactExciter with Phase 1's default parameter mapping:
//   hardness    = lerp(0.3, 0.8, velocity)
//   mass        = 0.3
//   brightness  = lerp(0.15, 0.4, velocity)
//   position    = 0.0
//   f0          = 0.0 (comb disabled)
//
// Contact laws: ImpactContactModel::Hertz (audit T4.12, MB-225 / MB-248):
//   - contact time T ~ k^-0.4 u^-0.2 with impact speed u = 0.1 + 0.9 v (K. L.
//     Johnson, Contact Mechanics, CUP 1985, ch. 11; A. He & J. S. Wettlaufer,
//     "Hertz beyond belief", Soft Matter 10, 2014, eq. 1a): nominal contact
//     about 7.1 ms (v 0.1), 5.0 ms (v 0.5) and 3.77 ms (v 1.0);
//   - pulse area (the impulse delivered to the body's low modes) proportional
//     to velocity (impulse = m v (1 + e), Johnson 1985 ch. 11);
//   - Kellet pink contact noise, a fixed fraction of the pulse amplitude (a
//     fraction of the contact force; v = 1 keeps its level): FR-011's level at
//     the full-velocity effective hardness 0.9, the ImpactExciter default
//     (fix plan T4.38, Q1: the hardness-driven level gave a soft hit up to
//     5 dB more noise per unit of pulse and a small head's soft hit read
//     brighter than the hard one).
// ==============================================================================

#include <krate/dsp/processors/impact_exciter.h>

#include <cstdint>

namespace Membrum {

struct ImpulseExciter
{
    Krate::DSP::ImpactExciter core_;

    void prepare(double sampleRate, std::uint32_t voiceId) noexcept
    {
        core_.prepare(sampleRate, voiceId);
        core_.setContactModel(Krate::DSP::ImpactContactModel::Hertz);
        core_.reset();
    }

    void reset() noexcept
    {
        core_.reset();
    }

    /// Re-arm to the post-prepare state when ExciterBank selects this type
    /// again (audio thread): ImpactExciter::restart re-seeds the RNG that
    /// reset() keeps, and allocates nothing.
    void restart(std::uint32_t voiceId) noexcept
    {
        core_.restart(voiceId);
    }

    /// MB-249: the struck body's relative stiffness at the strike point
    /// (DrumVoice::contactStiffnessFor); shortens the contact as k^-0.4.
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
        if (hasHitSeed_)
            core_.reseed(hitSeed_);
        const float hardness   = 0.3f + (0.8f - 0.3f) * velocity;
        const float brightness = 0.15f + (0.4f - 0.15f) * velocity;
        core_.trigger(velocity, hardness, 0.3f, brightness, 0.0f, 0.0f);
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
        // Impulse has no sustain phase; release is a no-op.
    }

    [[nodiscard]] float process(float /*bodyFeedback*/) noexcept
    {
        // FR-010 bit-identical-to-Phase-1: do NOT clamp here. Phase 1 ran the
        // raw ImpactExciter output straight into ModalResonatorBank, which
        // attenuates the transient. Clamping here would break the Phase 1
        // regression golden. The contract's ≤0 dBFS peak is enforced at the
        // voice level after the body + amp envelope stages.
        return core_.process(0.0f);
    }

    [[nodiscard]] bool isActive() const noexcept
    {
        return core_.isActive();
    }

private:
    std::uint32_t hitSeed_    = 0;      // T2.23: setHitSeed() value ^ 0x1A7C
    bool          hasHitSeed_ = false;
};

} // namespace Membrum
