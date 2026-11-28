#pragma once

// ==============================================================================
// NoiseBody -- Phase 2 (data-model.md §3.7), refactored in Phase 7 to delegate
// the noise path to the shared `NoiseLayer` component.
// ==============================================================================
// Two-layer hybrid: modal layer (shared ModalResonatorBank configured with
// plate_modes.h extended to kModeCount entries) + noise layer (delegated to
// Membrum::NoiseLayer using the raw Hz/ms values produced by NoiseBodyMapper).
// The two layers are mixed at the mapper-produced modal/noise ratio
// (FR-025 / FR-062).
//
// The Phase 7 refactor removes the previous duplicated NoiseOscillator + SVF +
// ADSR plumbing that also lived inline in DrumVoice. Behaviour is byte-
// identical to the pre-refactor inline implementation because NoiseLayer
// calls the same underlying Krate primitives with the same raw values.
//
// Mode count history (FR-062 / Phase 9 T128):
//   - Research proposal (research.md §4.6):            40 modes
//   - Phase 9 final setting:                           40 modes (restored)
// ==============================================================================

#include "../noise_layer.h"
#include "../voice_common_params.h"
#include "noise_body_mapper.h"

#include <krate/dsp/core/noise_color.h>
#include <krate/dsp/processors/modal_resonator_bank.h>

#include <cstdint>

namespace Membrum {

struct NoiseBody
{
    // FR-062: start at 40 modes; reduce only if Phase 9 benchmark exceeds
    // the 1.25% single-voice CPU budget.
    static constexpr int kModeCount = Bodies::NoiseBodyMapper::kNoiseBodyModeCount;

    NoiseLayer noiseLayer_;
    float      modalMix_ = 0.6f;

    void prepare(double sampleRate, std::uint32_t voiceId) noexcept
    {
        noiseLayer_.prepare(sampleRate, voiceId);
        // NoiseBody is historically white noise through its bandpass; keep
        // that explicit since configureRaw() does not touch the color.
        noiseLayer_.oscillator().setColor(Krate::DSP::NoiseColor::White);
    }

    void reset(Krate::DSP::ModalResonatorBank& sharedBank) noexcept
    {
        sharedBank.reset();
        noiseLayer_.reset();
    }

    void configureForNoteOn(Krate::DSP::ModalResonatorBank& sharedBank,
                            const VoiceCommonParams& params,
                            float pitchHz) noexcept
    {
        const auto r = Bodies::NoiseBodyMapper::map(params, pitchHz);

        // Modal layer
        sharedBank.setModes(r.modal.frequencies,
                            r.modal.amplitudes,
                            r.modal.numPartials,
                            r.modal.damping,
                            r.modal.stretch,
                            r.modal.scatter,
                            r.modal.extraDecayRateOrNull(),
                            r.modal.decayRateScaleOrNull());

        // Noise layer: route the mapper's raw Hz/ms/mix values into the shared
        // NoiseLayer primitive. The layer's internal gain is the noise mix;
        // the process paths scale it by the layer's rateGain(), which holds
        // its 48 kHz level at every sample rate (T2.13, ruling (c)).
        noiseLayer_.configureRaw(r.noiseFilterCutoffHz,
                                 r.noiseFilterResonance,
                                 r.noiseAttackMs,
                                 r.noiseDecayMs,
                                 r.noiseMix);
        noiseLayer_.trigger(/*velocity*/ 1.0f);

        modalMix_ = r.modalMix;
    }

    /// Fix plan T4.39: this hit's noise seed (hit_seed.h) for the wash, as
    /// T2.23 (MB-025) gives every other noise source of the voice. Without it
    /// every trigger restarted the wash from the voice's prepare-time seed,
    /// so every hit on a voice played one noise realisation, and a render at
    /// another sample rate played another one: a hat's wash, which carries
    /// most of its band energy, read up to 14 dB apart per octave band at
    /// 96 kHz against 48 kHz. Salted so the wash never plays the noise of the
    /// voice's parallel noise layer (NoiseLayer::setHitSeed salts with 1).
    static constexpr std::uint32_t kWashSeedSalt = 0x9E3779B9u;
    void setHitSeed(std::uint32_t seed) noexcept
    {
        noiseLayer_.setHitSeed(seed ^ kWashSeedSalt);
    }

    /// Fix plan T4.33 (MB-281): re-trigger this note's noise wash at
    /// `levelGain` (configureForNoteOn triggers it at 1). DrumVoice calls it
    /// for the Clap exciter, whose bursts follow its strike level: a wash
    /// left at 1 grew against them on soft hits and masked the flam.
    void retriggerNoise(float levelGain) noexcept
    {
        noiseLayer_.trigger(levelGain);
    }

    [[nodiscard]] float processSample(Krate::DSP::ModalResonatorBank& sharedBank,
                                      float excitation) noexcept
    {
        const float modalOut = sharedBank.processSample(excitation);
        const float noiseOut = noiseLayer_.processSample() * noiseLayer_.rateGain();
        return modalMix_ * modalOut + noiseOut;
    }

    [[nodiscard]] float processSampleNoSmooth(Krate::DSP::ModalResonatorBank& sharedBank,
                                              float excitation) noexcept
    {
        const float modalOut = sharedBank.processSampleNoSmooth(excitation);
        const float noiseOut = noiseLayer_.processSample() * noiseLayer_.rateGain();
        return modalMix_ * modalOut + noiseOut;
    }

    /// Fix plan T6.11 cost round 2: the wash of the next `numSamples` samples,
    /// scaled by the layer's rateGain(): exactly the noiseOut term each
    /// processSampleNoSmooth() call computes (NoiseLayer::processBlock is
    /// processSample() per sample), so the slow path can render it ahead of
    /// its per-sample loop; the wash does not depend on the excitation.
    void renderWash(float* out, int numSamples) noexcept
    {
        noiseLayer_.processBlock(out, numSamples);
        const float rateGain = noiseLayer_.rateGain();
        for (int i = 0; i < numSamples; ++i)
            out[i] = out[i] * rateGain;
    }

    /// processSampleNoSmooth() with this sample's wash from renderWash().
    [[nodiscard]] float processSampleNoSmoothWithWash(Krate::DSP::ModalResonatorBank& sharedBank,
                                                      float excitation, float wash) const noexcept
    {
        const float modalOut = sharedBank.processSampleNoSmooth(excitation);
        return modalMix_ * modalOut + wash;
    }

    // Block-rate fast path (Phase 9 SIMD emergency fallback / plan.md §SIMD).
    // Modal layer runs through the SIMD-accelerated ModalResonatorBank::processBlock
    // into a stack scratch buffer, then the noise layer is mixed per-sample.
    void processBlock(Krate::DSP::ModalResonatorBank& sharedBank,
                      const float* excitation,
                      float* out,
                      int numSamples) noexcept
    {
        // Stack scratch for the modal layer. The DrumVoice caps block size
        // at kMaxBlockSize so this is always large enough.
        static constexpr int kMaxBlockSize = 2048;
        float modalScratch[kMaxBlockSize];
        const float rateGain = noiseLayer_.rateGain();

        int remaining = numSamples;
        int offset    = 0;
        while (remaining > 0)
        {
            const int chunk = remaining < kMaxBlockSize ? remaining : kMaxBlockSize;
            sharedBank.processBlock(excitation + offset, modalScratch, chunk);
            // Fix plan T6.11 cost follow-up: the layer's block pass (the same
            // samples as processSample() per sample, NoiseLayer::processBlock),
            // then the mix.
            noiseLayer_.processBlock(out + offset, chunk);
            for (int i = 0; i < chunk; ++i)
                out[offset + i] = modalMix_ * modalScratch[i] + out[offset + i] * rateGain;
            offset    += chunk;
            remaining -= chunk;
        }
    }
};

} // namespace Membrum
