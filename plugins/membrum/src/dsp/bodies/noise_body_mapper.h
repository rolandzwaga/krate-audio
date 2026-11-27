#pragma once

// ==============================================================================
// NoiseBodyMapper -- Hybrid modal + noise body helper (data-model.md §4)
// ==============================================================================
// Produces:
//   - A MapperResult configured with plate ratios (extended table) at
//     kNoiseBodyModeCount entries. This drives the shared ModalResonatorBank
//     inside NoiseBody.
//   - Noise-layer parameters (SVF cutoff, resonance, envelope times, mix).
//
//   Size          -> fundamental (FR-032): f0 = base * 0.1^size, base per the
//                    pad's Noise Cloud (fix plan T4.11): Sparse 1500 Hz,
//                    Dense 250 Hz (natural_fundamental.h)
//   Strike pos    -> per-mode amplitude via computePlateAmplitude (free plate)
//   Material      -> metallic bright damping, noise filter cutoff bias
//   Decay         -> decayTime multiplier + noise envelope scale
//   modeStretch   -> forwarded to bank (0 at 1.0, mode_stretch.h)
//   decaySkew    -> per-mode decay-rate scale (applyDecaySkew)
// ==============================================================================

#include "../voice_common_params.h"
#include "membrane_mapper.h"  // for MapperResult
#include "mode_stretch.h"
#include "natural_fundamental.h"
#include "plate_modes.h"

#include <krate/dsp/processors/modal_resonator_bank.h>

#include <algorithm>
#include <cmath>

namespace Membrum::Bodies {

struct NoiseBodyMapper
{
    // FR-062 / Phase 9 T128: 32 modes (AVX2-aligned, post-Phase 9 tuning).
    //
    // History:
    //   1. Initial research.md §4.6 target: 40 modes.
    //   2. Pre-SIMD Phase 9 measurement @ 40 modes: ~8.7% CPU for
    //      Impulse + NoiseBody + TS + UN on the scalar per-sample path.
    //   3. plan.md §SIMD Emergency Fallback landed: DrumVoice block hot path
    //      routes through BodyBank::processBlock → NoiseBody::processBlock →
    //      ModalResonatorBank::processBlock (SIMD via Highway kernel).
    //      40 modes on the SIMD fast path measured under budget for all
    //      five non-Feedback exciters.
    //   4. BUT: FeedbackExciter requires strict per-sample body-feedback
    //      semantics (research.md §3) and uses DrumVoice's SLOW path —
    //      NoiseBody::processSample → sharedBank.processSample per sample.
    //      At 40 modes the slow path pays `smoothCoefficients()` every
    //      sample (~3 FLOPs × 40 modes = 120 FLOPs/sample overhead) on
    //      top of the core resonator math. Feedback+NoiseBody+TS+UN
    //      measured 1.43% — 14% over the 1.25% budget.
    //   5. Interim attempt: 30 modes. REGRESSED to ~5% CPU because
    //      `processModalBankSampleSIMD` (Highway kernel) runs 3 full AVX2
    //      SIMD iters (24 modes) + a SCALAR TAIL of 6 modes per sample,
    //      and the 6-mode scalar tail dominated the per-sample cost on
    //      the FAST path for the other 5 exciters. Lesson: mode count must
    //      be a multiple of the widest SIMD lane on the target ISA (AVX2=8).
    //   6. Post-Phase-9: 32 modes = 4 clean AVX2 SIMD iters, zero scalar tail.
    //   7. Crash redesign (CRASH-REDESIGN-PLAN.md Phase 5): 64 modes. A crash's
    //      identity is a DENSE inharmonic cloud that fuses into wash; 64 = 8
    //      clean AVX2 iters (zero scalar tail) and stays within the bank's
    //      kMaxModes (96).
    //   8. Fix plan T4.11 (MB-213): with f0 = 1500 * 0.1^size the table ran to
    //      39 x f0, so most of it sat above Nyquist and the bank culled it:
    //      the default Hat (size 0.15) kept 26 of 64 modes at 44.1 kHz with a
    //      median 2-10 kHz gap of 785 Hz, the Cymbal (size 0.3) 26 at 497 Hz,
    //      and the set grew with the rate (42 / 39 at 96 kHz, 62 / 57 at
    //      192 kHz, all extra modes ultrasonic), so the crash itself changed
    //      with the rate. The mapper now installs only the modes whose
    //      worst-case warped frequency stays under kNoiseBodyCeilingHz, so the
    //      installed set is the same at every rate from 44.1 kHz up, and each
    //      pad picks its cloud (Noise Cloud; user ruling 2026-11-25 (C)):
    //        Sparse, f0 = 1500 * 0.1^size: the old cloud, band-limited (the
    //          default Clap keeps 22 modes); claps and the other NoiseBody
    //          pads, and every state saved before the field existed.
    //        Dense, f0 = 250 * 0.1^size: the default Hat keeps 64 modes and
    //          the Cymbal 62, both with a median 2-10 kHz gap under 300 Hz;
    //          hats and cymbals.
    //      At full Stretch (bank stretch 0.667 since fix plan T4.5) and full
    //      Scatter a size-0 Dense pad fits 40 modes: the invariant is the same
    //      installed set at every rate.
    //      FeedbackExciter forces the per-sample SLOW path (smoothCoefficients
    //      every sample); to keep that path affordable, DrumVoice caps NoiseBody
    //      at kFeedbackModeCap (32) modes via VoiceCommonParams::maxModes when
    //      the Feedback exciter is active (a drone/FX combo where wash density
    //      matters least).
    //
    // Note: `smoothCoefficients()` is called ONCE per block on the SIMD
    // fast path (fine) but ONCE PER SAMPLE on the slow path (expensive).
    // The slow path is only hit when FeedbackExciter is active.
    static constexpr int kNoiseBodyModeCount = 64;

    /// Cap applied on the FeedbackExciter slow path (per-sample smoothing).
    static constexpr int kFeedbackModeCap = 32;

    /// Highest frequency an installed mode may reach after the bank's stretch
    /// and scatter warps (fix plan T4.11, MB-213). Below 0.45 x 44100 =
    /// 19845 Hz, so the installed set is the same at every rate from 44.1 kHz
    /// up. Between 22.05 and 44.1 kHz (VoicePool clamps the rate to
    /// [22050, 192000]) the bank's own Nyquist cull still removes modes.
    static constexpr float kNoiseBodyCeilingHz = 19000.0f;

    /// The bank's warps (modal_resonator_bank.h, setModes: B = stretch^2 x
    /// kStretchBMax, f_w = f sqrt(1 + B n^2) (1 + scatter x kScatterMax x
    /// sin(k kScatterD)), n = k + 1), mirrored here for the worst case
    /// sin = 1. NoiseBody test "NoiseBodyMapper: no installed mode exceeds the
    /// audible ceiling" pins them against the bank.
    static constexpr float kStretchBMax = 0.01f;
    static constexpr float kScatterMax  = 0.10f;

    struct Result
    {
        MapperResult modal{};                 // fed to sharedBank.setModes
        float noiseFilterCutoffHz  = 2000.0f;
        float noiseFilterResonance = 0.7f;
        float noiseAttackMs        = 1.0f;
        float noiseDecayMs         = 120.0f;
        float modalMix             = 0.6f;
        float noiseMix             = 0.4f;
    };

    [[nodiscard]] static Result map(const VoiceCommonParams& params,
                                    float /*pitchHz*/) noexcept
    {
        Result out{};

        // ----- Modal layer ----- (plate-ratio extended to kNoiseBodyModeCount)
        // f0 = base * 0.1^size, the base per the pad's Noise Cloud (fix plan
        // T4.11, MB-213; natural_fundamental.h holds both bases):
        //   Dense, 250 Hz (25 .. 250 Hz). Real cymbals start in the tens of
        //     Hz: Fletcher & Rossing 1998, "The Physics of Musical
        //     Instruments" 2nd ed., Table 20.1 (n = 0 fits, c1 7.7-20.6 Hz,
        //     p about 1.5-1.86) puts the (2,0) mode at about 25-60 Hz, and
        //     Fig. 20.2 shows the first resonances of a 38-cm cymbal in the
        //     low hundreds of Hz (164 and 244 Hz among them). 250 Hz at size 0
        //     is the fix plan's choice: the highest round value that keeps the
        //     default Hat and Cymbal clouds at >= 56 modes with a median
        //     2-10 kHz spacing under 300 Hz.
        //   Sparse, 1500 Hz (150 .. 1500 Hz): the law before T4.11, kept for
        //     the clap, whose bars a 250 Hz cloud breaks (strong 141-500 Hz
        //     modes), and for every pad saved before the field existed.
        const float baseHz = isDenseNoiseCloud(params.noiseCloud)
            ? kNoiseBodyDenseBaseHz : kNoiseBodySparseBaseHz;
        const float f0 = baseHz * std::pow(0.1f, params.size);

        // Mode Stretch: exactly 0 at 1.0 (physical), so the cloud stays on
        // kPlateRatios (mode_stretch.h, fix plan T4.5).
        const float stretchNorm = stretchAboveUnity(params.modeStretch);
        const float scatter = std::clamp(params.modeScatter, 0.0f, 1.0f);

        int numModes = std::min(
            kNoiseBodyModeCount,
            Krate::DSP::ModalResonatorBank::kMaxModes);
        // Feedback slow-path cap (Phase 5): keep the per-sample smoothing path
        // affordable. 0 = no cap.
        if (params.maxModes > 0)
            numModes = std::min(numModes, params.maxModes);

        // Band limit (fix plan T4.11): stop at the first mode whose worst-case
        // warped frequency exceeds the ceiling. Truncating the tail keeps every
        // installed mode's index, so the bank's n = k + 1 stretch is unchanged.
        const float stretchB  = stretchNorm * stretchNorm * kStretchBMax;
        const float scatterUp = 1.0f + kScatterMax * scatter;
        int installed = 0;
        while (installed < numModes)
        {
            const float n = static_cast<float>(installed + 1);
            const float worstHz = f0 * kPlateRatios[installed] *
                                  std::sqrt(1.0f + stretchB * n * n) * scatterUp;
            if (worstHz > kNoiseBodyCeilingHz)
                break;
            ++installed;
        }
        numModes = installed;

        for (int k = 0; k < numModes; ++k)
            out.modal.frequencies[k] = f0 * kPlateRatios[k];

        // Strike weights: the free-plate radial shape at
        // rho = 0.05 + 0.9 * strikePos (computePlateAmplitude, fix plan T4.9,
        // MB-204; applied to NoiseBody by T4.11 per the user's T4.9 ruling),
        // floored at 0.01 as PlateMapper does so every mode stays above the
        // bank's -80 dB amplitude cull.
        for (int k = 0; k < numModes; ++k)
        {
            float a = std::abs(computePlateAmplitude(k, params.strikePos));
            a = std::max(a, 0.01f);
            out.modal.amplitudes[k] = a;
        }

        // Metallic, shimmering - cymbal/hi-hat palette
        out.modal.brightness = 0.7f + 0.3f * params.material;

        out.modal.stretch = stretchNorm;

        // Kept modest so the 10x Decay knob stays below the bank's 5 s clamp.
        const float baseDecayTime =
            lerp(0.2f, 1.0f, params.material) * (1.0f + 0.1f * params.size);
        out.modal.decayTime =
            baseDecayTime *
            std::exp(lerp(std::log(0.3f), std::log(3.0f), params.decay));

        out.modal.numPartials = numModes;
        out.modal.scatter     = scatter;
        out.modal.damping     = dampingLawFromParams(
            params, out.modal.decayTime, out.modal.brightness);

        // Decay Skew: per-mode decay tilt (fix plan T4.8, membrane_mapper.h
        // applyDecaySkew); decaySkew == 0 sets nothing. Mode 0's scale is 1,
        // so the wash below (keyed to the lowest mode's T60) needs no change.
        applyDecaySkew(out.modal, params.decaySkew);

        // ----- Noise layer -----
        // Centered around the bright metallic region so a cymbal has
        // recognizable hiss content; material shifts the cutoff up.
        out.noiseFilterCutoffHz = std::clamp(
            1500.0f + 5000.0f * params.material, 200.0f, 15000.0f);
        out.noiseFilterResonance = 0.6f + 0.4f * params.material;

        // Noise envelope. For SHORT-decay bodies (hats/toms, decay <= 0.5) this
        // is the original fixed formula (bit-identical). For LONG-decay bodies
        // (cymbals) the wash is blended toward the modal lowest-mode T60 so the
        // sizzle bed rings for the full crash tail instead of dying in ~90 ms
        // under a multi-second modal ring (CRASH-REDESIGN-PLAN.md Phase 2 / T5).
        out.noiseAttackMs = 0.5f;
        const float shortDecayMs = 60.0f *
            std::exp(lerp(std::log(0.3f), std::log(3.0f), params.decay));
        // Lowest-mode (fundamental) T60 from the damping law populated above.
        const float rateLow = out.modal.damping.b1 +
            out.modal.damping.b3 * f0 * f0;
        const float t60LowMs = 6.9078f / std::max(rateLow, 0.2f) * 1000.0f;
        const float longDecayMs = t60LowMs * 0.55f;
        // Blend gate: 0 for decay <= 0.5 (short formula wins, hat-safe), rising
        // to 1 at decay = 1.0 so only genuinely long instruments get the wash.
        const float washBlend = std::clamp((params.decay - 0.5f) * 2.0f, 0.0f, 1.0f);
        out.noiseDecayMs = std::clamp(
            lerp(shortDecayMs, longDecayMs, washBlend), 20.0f, 3000.0f);

        out.modalMix = 0.6f;
        // Brighter / more-metallic bodies carry more of their tail in the noise
        // wash (a cymbal's sizzle), darker bodies less (Phase 2 / T5). Default
        // material 0.5 gives 0.45, close to the legacy 0.4.
        out.noiseMix = lerp(0.35f, 0.55f, params.material);

        return out;
    }

private:
    static float lerp(float a, float b, float t) noexcept
    {
        return a + (b - a) * t;
    }
};

} // namespace Membrum::Bodies
