#pragma once

// ==============================================================================
// ExciterBank -- Phase 2 swap-in exciter dispatcher (data-model.md §2.7)
// ==============================================================================
// Holds one resident instance of each of the 7 exciter alternatives, all
// prepared in prepare() (setup thread), and dispatches to the current one with
// a single switch per call. Deferred-swap pattern: setExciterType writes
// pendingType_ only; the swap happens inside trigger() if pendingType_ differs
// from currentType_. A swap only re-arms the selected instance to its
// post-prepare state, so it never allocates, frees or builds a wavetable on
// the audio thread (MB-002 / MB-020).
// ==============================================================================

#include "exciter_type.h"
#include "exciters/clap_exciter.h"
#include "exciters/feedback_exciter.h"
#include "exciters/fm_impulse_exciter.h"
#include "exciters/friction_exciter.h"
#include "exciters/impulse_exciter.h"
#include "exciters/mallet_exciter.h"
#include "exciters/noise_burst_exciter.h"

#include <cstdint>
#include <memory>
#include <tuple>
#include <utility>

namespace Membrum {

class ExciterBank
{
    // Declared ahead of the public members: a function with a deduced return
    // type must be defined before it is used, also inside the class.
    using Alternatives = std::tuple<
        ImpulseExciter,
        MalletExciter,
        NoiseBurstExciter,
        FrictionExciter,
        FMImpulseExciter,
        FeedbackExciter,
        ClapExciter>;

    // One switch on currentType_ per call; currentType_ is never kCount
    // (applyPendingSwap maps it to Impulse).
    template <typename Self, typename Fn>
    static decltype(auto) dispatchOn(Self& self, Fn&& fn) noexcept
    {
        auto& a = self.alternatives_;
        switch (self.currentType_)
        {
        case ExciterType::Mallet:     return std::forward<Fn>(fn)(std::get<MalletExciter>(a));
        case ExciterType::NoiseBurst: return std::forward<Fn>(fn)(std::get<NoiseBurstExciter>(a));
        case ExciterType::Friction:   return std::forward<Fn>(fn)(std::get<FrictionExciter>(a));
        case ExciterType::FMImpulse:  return std::forward<Fn>(fn)(std::get<FMImpulseExciter>(a));
        case ExciterType::Feedback:   return std::forward<Fn>(fn)(std::get<FeedbackExciter>(a));
        case ExciterType::Clap:       return std::forward<Fn>(fn)(std::get<ClapExciter>(a));
        case ExciterType::Impulse:
        case ExciterType::kCount:     break;
        }
        return std::forward<Fn>(fn)(std::get<ImpulseExciter>(a));
    }

    template <typename Fn>
    decltype(auto) dispatch(Fn&& fn) noexcept { return dispatchOn(*this, std::forward<Fn>(fn)); }

    template <typename Fn>
    decltype(auto) dispatch(Fn&& fn) const noexcept { return dispatchOn(*this, std::forward<Fn>(fn)); }

public:
    ExciterBank() noexcept = default;

    /// Setup thread only: prepares every alternative (FMImpulse builds its
    /// operator wavetables here, Impulse / Mallet size their comb delay).
    void prepare(double sampleRate, std::uint32_t voiceId) noexcept
    {
        voiceId_    = voiceId;
        // Start every alternative from its constructed state, so each is
        // prepared exactly once, as a freshly swapped-in alternative used to
        // be. A second prepare() is not idempotent for every alternative
        // (Krate::DSP::SVF keeps the mix targets of the mode it had at its
        // previous prepare()), and the host prepares at least twice
        // (initialize, setupProcessing, setActive). The fresh tuple lives on
        // the heap: at ~186 KB it is too large for a host thread's stack.
        const auto fresh = std::make_unique<Alternatives>();
        alternatives_ = std::move(*fresh);
        std::apply([sampleRate, voiceId](auto&... e) noexcept {
            (e.prepare(sampleRate, voiceId), ...);
        }, alternatives_);
        replaySecondaryParams();
    }

    void reset() noexcept
    {
        dispatch([](auto& e) noexcept { e.reset(); });
    }

    /// Re-arm EVERY alternative to its post-prepare state, allocation-free
    /// (the same re-arm a type swap performs; reset() alone keeps the
    /// Impulse / Mallet RNG position). The strike-norm probe voice calls it
    /// before each measurement, so a config always measures the same value
    /// whatever the probe measured before (T1.6).
    void restartAll() noexcept
    {
        const std::uint32_t vid = voiceId_;
        std::apply([vid](auto&... e) noexcept { (rearm(e, vid), ...); },
                   alternatives_);
        replaySecondaryParams();
    }

    // Deferred: stores pendingType_ only. Swap happens at next trigger().
    void setExciterType(ExciterType type) noexcept
    {
        pendingType_ = type;
    }

    /// T2.23 (MB-025): this hit's noise seed (hit_seed.h). Every later
    /// trigger() hands it to the selected exciter, after the type swap, so an
    /// exciter the swap selects gets it too. FMImpulse has no noise source.
    void setHitSeed(std::uint32_t seed) noexcept
    {
        hitSeed_    = seed;
        hasHitSeed_ = true;
    }

    void trigger(float velocity) noexcept
    {
        if (pendingType_ != currentType_)
            applyPendingSwap();
        if (hasHitSeed_)
        {
            const std::uint32_t seed = hitSeed_;
            dispatch([seed](auto& e) noexcept {
                if constexpr (requires { e.setHitSeed(seed); })
                    e.setHitSeed(seed);
            });
        }
        dispatch([velocity](auto& e) noexcept { e.trigger(velocity); });
    }

    /// T4.13 (MB-229): the active exciter's strike level at `velocity`
    /// relative to a full-velocity strike (each exciter's own level law: the
    /// pulse area for Impulse / Mallet / FMImpulse, the burst amplitude for
    /// NoiseBurst / Clap, 1 for the sustained Friction and Feedback drives).
    /// Read after trigger(), which applies the deferred type swap.
    [[nodiscard]] float strikeLevel(float velocity) const noexcept
    {
        return dispatch([velocity](const auto& e) noexcept { return e.strikeLevel(velocity); });
    }

    void release() noexcept
    {
        dispatch([](auto& e) noexcept { e.release(); });
    }

    [[nodiscard]] float process(float bodyFeedback) noexcept
    {
        return dispatch(
            [bodyFeedback](auto& e) noexcept { return e.process(bodyFeedback); });
    }

    // Block-level entry point (research.md §1 / T043 / FR-001, FR-002):
    // performs exactly ONE dispatch per block, with the inner sample loop
    // running inside the visitor lambda. This is the hot path the audio
    // thread must use; the per-sample process() above is preserved for unit
    // tests that drive exciters sample-by-sample.
    //
    //   out            : pointer to numSamples floats to overwrite
    //   bodyFeedback   : pointer to numSamples floats (one feedback sample per
    //                    output sample); may be nullptr, in which case 0 is
    //                    used for all samples
    //   numSamples     : block size
    void processBlock(float* out,
                      const float* bodyFeedback,
                      int numSamples) noexcept
    {
        dispatch([out, bodyFeedback, numSamples](auto& e) noexcept {
            if (bodyFeedback != nullptr)
            {
                for (int i = 0; i < numSamples; ++i)
                    out[i] = e.process(bodyFeedback[i]);
            }
            else
            {
                for (int i = 0; i < numSamples; ++i)
                    out[i] = e.process(0.0f);
            }
        });
    }

    // Single-dispatch helper: invokes `fn` with a reference to the currently
    // active exciter alternative. Callers can then process an entire block
    // (or any other multi-sample operation) using direct typed calls, so the
    // type dispatch happens exactly ONCE per block per voice (research.md §1 /
    // T043 / FR-001, FR-002). Used by DrumVoice::processBlock to run the
    // exciter×body inner sample loop without a per-sample dispatch.
    template <typename Fn>
    void withActive(Fn&& fn) noexcept
    {
        dispatch([&fn](auto& e) noexcept { std::forward<Fn>(fn)(e); });
    }

    [[nodiscard]] bool isActive() const noexcept
    {
        return dispatch([](const auto& e) noexcept { return e.isActive(); });
    }

    [[nodiscard]] ExciterType getCurrentType() const noexcept { return currentType_; }
    [[nodiscard]] ExciterType getPendingType() const noexcept { return pendingType_; }

    /// Cached normalized NoiseBurst contact-time. Exposed so the DrumVoice
    /// strike-normalisation probe can build a local exciter whose burst length
    /// matches the note that will actually play.
    [[nodiscard]] float getPendingNoiseBurstContactNorm() const noexcept
    {
        return pendingNoiseBurstContactNorm_;
    }

    /// Cached secondary exciter params, read by DrumVoice's strike-norm cache
    /// key (MB-021: each one changes the probed strike peak).
    [[nodiscard]] float getPendingFMRatioNorm() const noexcept { return pendingFMRatioNorm_; }
    [[nodiscard]] float getPendingFrictionNorm() const noexcept { return pendingFrictionNorm_; }
    [[nodiscard]] float getPendingFeedbackNorm() const noexcept { return pendingFeedbackNorm_; }

    /// Phase 7: forward the normalized noise-burst contact-time parameter to
    /// the NoiseBurst exciter. Cached so a later swap re-applies it.
    void setNoiseBurstContactMs(float normalized) noexcept
    {
        pendingNoiseBurstContactNorm_ = normalized;
        std::get<NoiseBurstExciter>(alternatives_).setContactMs(normalized);
    }

    /// Phase 4 (audit finding 3): forward the normalized FM Ratio parameter to
    /// the FMImpulse exciter. Cached so a later swap re-applies the host's value.
    void setFMRatio(float normalized) noexcept
    {
        pendingFMRatioNorm_ = normalized;
        std::get<FMImpulseExciter>(alternatives_).setModulatorRatio(normalized);
    }

    /// Phase 4 (audit finding 4): forward the normalized Feedback Amount
    /// parameter to the Feedback exciter.
    void setFeedbackAmount(float normalized) noexcept
    {
        pendingFeedbackNorm_ = normalized;
        std::get<FeedbackExciter>(alternatives_).setFeedbackAmount(normalized);
    }

    /// T4.30 (MB-278): the body the Feedback exciter's loop closes over, read
    /// from the configured bank at note-on (selectMode = true) and on every
    /// mode push during the note (FeedbackExciter::setLoopBody). Kept across a
    /// type swap (reset() leaves it).
    void setFeedbackLoopBody(const float* epsilon, const float* radius, const float* inputGain,
                             int numModes, float outputGain, bool selectMode) noexcept
    {
        std::get<FeedbackExciter>(alternatives_).setLoopBody(epsilon, radius, inputGain,
                                                             numModes, outputGain, selectMode);
    }

    /// Phase 4 (audit finding 5): forward the normalized Friction Pressure
    /// parameter to the Friction exciter.
    void setFrictionPressure(float normalized) noexcept
    {
        pendingFrictionNorm_ = normalized;
        std::get<FrictionExciter>(alternatives_).setPressure(normalized);
    }

    /// Fix plan T6.11: the resident Friction exciter, so the voice can arm
    /// its held bow for a note and route the body's velocity to it while it
    /// holds. Read it only while getCurrentType() is Friction.
    [[nodiscard]] FrictionExciter& frictionExciter() noexcept
    {
        return std::get<FrictionExciter>(alternatives_);
    }

    /// D4 (06-orchestralKit-fix-plan.md): forward the body-size contact hint
    /// to the Mallet exciter. Cached so a later swap re-applies it.
    void setMalletBodySizeHint(float sizeNorm) noexcept
    {
        pendingMalletSizeHint_ = sizeNorm;
        std::get<MalletExciter>(alternatives_).setBodySizeHint(sizeNorm);
    }

    /// MB-249: forward the struck body's relative contact stiffness
    /// (DrumVoice::contactStiffnessFor) to both impact exciters (Impulse and
    /// Mallet). Cached so a later swap re-applies it.
    void setContactStiffness(float kRel) noexcept
    {
        pendingContactStiffness_ = kRel;
        std::get<ImpulseExciter>(alternatives_).setContactStiffness(kRel);
        std::get<MalletExciter>(alternatives_).setContactStiffness(kRel);
    }

    /// T1.18 (MB-261): forward the body's natural fundamental to the
    /// FMImpulse exciter's carrier sweep. Cached so a later swap re-applies it.
    void setFMReferenceFrequencyHz(float hz) noexcept
    {
        pendingFMReferenceHz_ = hz;
        std::get<FMImpulseExciter>(alternatives_).setReferenceFrequencyHz(hz);
    }

private:
    // Re-arm one alternative to its post-prepare state without allocating: an
    // alternative with restart() re-seeds what its reset() keeps (Impulse /
    // Mallet: the ImpactExciter RNG); every other alternative's reset()
    // already restores its full post-prepare state.
    template <typename E>
    static void rearm(E& e, std::uint32_t vid) noexcept
    {
        if constexpr (requires { e.restart(vid); })
            e.restart(vid);
        else
            e.reset();
    }

    void replaySecondaryParams() noexcept
    {
        std::get<NoiseBurstExciter>(alternatives_).setContactMs(pendingNoiseBurstContactNorm_);
        std::get<FMImpulseExciter>(alternatives_).setModulatorRatio(pendingFMRatioNorm_);
        std::get<FMImpulseExciter>(alternatives_).setReferenceFrequencyHz(pendingFMReferenceHz_);
        std::get<FeedbackExciter>(alternatives_).setFeedbackAmount(pendingFeedbackNorm_);
        std::get<FrictionExciter>(alternatives_).setPressure(pendingFrictionNorm_);
        std::get<MalletExciter>(alternatives_).setBodySizeHint(pendingMalletSizeHint_);
        std::get<ImpulseExciter>(alternatives_).setContactStiffness(pendingContactStiffness_);
        std::get<MalletExciter>(alternatives_).setContactStiffness(pendingContactStiffness_);
    }

    void applyPendingSwap() noexcept
    {
        if (pendingType_ == ExciterType::kCount)
            pendingType_ = ExciterType::Impulse;  // Invalid -- clamp back to Impulse.
        currentType_ = pendingType_;

        // Re-arm the resident alternative to its post-prepare state without
        // allocating (see rearm()).
        const std::uint32_t vid = voiceId_;
        dispatch([vid](auto& e) noexcept { rearm(e, vid); });

        // Replay the secondary exciter parameters so their host automation
        // values survive a type swap.
        replaySecondaryParams();
    }

    Alternatives alternatives_{};
    ExciterType  currentType_ = ExciterType::Impulse;
    ExciterType  pendingType_ = ExciterType::Impulse;
    float        pendingNoiseBurstContactNorm_ = 0.5f;  // Phase 7: cached across swaps.
    // Secondary exciter params, cached across swaps. Defaults reproduce the
    // historical hardcoded values: FM ratio 1.4 (norm 0.13333), feedback and
    // friction default to legacy velocity-only behaviour (norm 0).
    float        pendingFMRatioNorm_  = (1.4f - 1.0f) / 3.0f;
    float        pendingFeedbackNorm_ = 0.0f;
    float        pendingFrictionNorm_ = 0.0f;
    float        pendingMalletSizeHint_ = 1.0f;  // D4: neutral = legacy mass
    float        pendingContactStiffness_ = 1.0f;  // MB-249: neutral = unscaled contact
    float        pendingFMReferenceHz_  = 400.0f;  // T1.18: FMImpulse carrier reference
    std::uint32_t voiceId_    = 0;
    std::uint32_t hitSeed_    = 0;      // T2.23: per-hit noise seed
    bool          hasHitSeed_ = false;
};

} // namespace Membrum
