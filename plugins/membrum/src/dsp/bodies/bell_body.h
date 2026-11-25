#pragma once

// ==============================================================================
// BellBody -- Phase 2 (data-model.md §3.5)
// ==============================================================================
// Stateless wrapper: configures the shared bank from BellMapper. 16 modes
// (FR-024). Metallic defaults produce long-ringing partials.
// ==============================================================================

#include "../voice_common_params.h"
#include "bell_mapper.h"

#include <krate/dsp/processors/modal_resonator_bank.h>

#include <cstdint>

namespace Membrum {

struct BellBody
{
    void prepare(double /*sampleRate*/, std::uint32_t /*voiceId*/) noexcept {}

    static void reset(Krate::DSP::ModalResonatorBank& sharedBank) noexcept
    {
        sharedBank.reset();
    }

    static void configureForNoteOn(Krate::DSP::ModalResonatorBank& sharedBank,
                            const VoiceCommonParams& params,
                            float pitchHz) noexcept
    {
        const auto r = Bodies::BellMapper::map(params, pitchHz);
        sharedBank.setModes(r.frequencies,
                            r.amplitudes,
                            r.numPartials,
                            r.damping,
                            r.stretch,
                            r.scatter,
                            r.extraDecayRateOrNull(),
                            r.decayRateScaleOrNull());
    }

    [[nodiscard]] static float processSample(Krate::DSP::ModalResonatorBank& sharedBank,
                                      float excitation) noexcept
    {
        return sharedBank.processSample(excitation);
    }

    [[nodiscard]] static float processSampleNoSmooth(Krate::DSP::ModalResonatorBank& sharedBank,
                                              float excitation) noexcept
    {
        return sharedBank.processSampleNoSmooth(excitation);
    }

    // Block-rate fast path (Phase 9 SIMD emergency fallback / plan.md §SIMD).
    static void processBlock(Krate::DSP::ModalResonatorBank& sharedBank,
                      const float* excitation,
                      float* out,
                      int numSamples) noexcept
    {
        sharedBank.processBlock(excitation, out, numSamples);
    }
};

} // namespace Membrum
