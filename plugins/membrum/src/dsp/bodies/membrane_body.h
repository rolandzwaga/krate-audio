#pragma once

// ==============================================================================
// MembraneBody -- Phase 2 (data-model.md §3.2)
// ==============================================================================
// Thin stateless wrapper that configures the shared ModalResonatorBank using
// Phase 1's Bessel membrane mapping (see MembraneMapper) and delegates per-
// sample processing to the bank.
// ==============================================================================

#include "../voice_common_params.h"
#include "membrane_mapper.h"

#include <krate/dsp/processors/modal_resonator_bank.h>

#include <cstdint>

namespace Membrum {

struct MembraneBody
{
    void prepare(double /*sampleRate*/, std::uint32_t /*voiceId*/) noexcept
    {
        // sharedBank_ is owned by BodyBank and prepared separately.
    }

    static void reset(Krate::DSP::ModalResonatorBank& sharedBank) noexcept
    {
        sharedBank.reset();
    }

    static void configureForNoteOn(Krate::DSP::ModalResonatorBank& sharedBank,
                            const VoiceCommonParams& params,
                            float pitchHz) noexcept
    {
        const auto result = Bodies::MembraneMapper::map(params, pitchHz);
        sharedBank.setModes(result.frequencies,
                            result.amplitudes,
                            result.numPartials,
                            result.damping,
                            result.stretch,
                            result.scatter,
                            result.extraDecayRateOrNull(),
                            result.decayRateScaleOrNull());
    }

    [[nodiscard]] static float processSample(Krate::DSP::ModalResonatorBank& sharedBank,
                                      float excitation) noexcept
    {
        return sharedBank.processSample(excitation);
    }

    /// Slow-path companion: SIMD per-sample with block-rate smoothing.
    /// DrumVoice's FeedbackExciter loop calls this after a single
    /// `sharedBank.prepareBlockSmoothing()` at block start.
    [[nodiscard]] static float processSampleNoSmooth(Krate::DSP::ModalResonatorBank& sharedBank,
                                              float excitation) noexcept
    {
        return sharedBank.processSampleNoSmooth(excitation);
    }

    // Block-rate fast path (Phase 9 SIMD emergency fallback / plan.md §SIMD).
    // Delegates to ModalResonatorBank::processBlock, which uses the Highway
    // SIMD kernel (processModalBankSampleSIMD) for the per-mode inner loop.
    static void processBlock(Krate::DSP::ModalResonatorBank& sharedBank,
                      const float* excitation,
                      float* out,
                      int numSamples) noexcept
    {
        sharedBank.processBlock(excitation, out, numSamples);
    }
};

} // namespace Membrum
