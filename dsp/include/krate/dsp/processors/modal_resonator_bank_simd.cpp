// ==============================================================================
// Layer 2: SIMD-Accelerated Modal Resonator Bank Kernel
// ==============================================================================
// Vectorized coupled-form resonator processing across modes using Google Highway.
//
// Uses Highway's self-inclusion pattern: foreach_target.h re-includes this
// file once per ISA target. The SIMD kernels compile for each target;
// HWY_EXPORT/HWY_DYNAMIC_DISPATCH select the best at runtime.
//
// Reference: harmonic_oscillator_bank_simd.cpp (pattern)
// ==============================================================================

#undef HWY_TARGET_INCLUDE
#define HWY_TARGET_INCLUDE "krate/dsp/processors/modal_resonator_bank_simd.cpp"
#include "hwy/foreach_target.h"  // NOLINT(misc-header-include-cycle) Highway self-inclusion by design
#include "hwy/highway.h"

#include <cstddef>

// =============================================================================
// Per-Target SIMD Kernels (compiled once per ISA target)
// =============================================================================

HWY_BEFORE_NAMESPACE();

// NOLINTNEXTLINE(modernize-concat-nested-namespaces) HWY_NAMESPACE is a macro
namespace Krate {
namespace DSP {
namespace HWY_NAMESPACE {

namespace hn = hwy::HWY_NAMESPACE;

// -----------------------------------------------------------------------------
// ProcessModalBankSampleSIMDImpl: Coupled-form resonator loop vectorized across modes
//
// For each group of N modes (4 SSE / 8 AVX2):
//   1. Load sin/cos state, epsilon, decay d = 1 - R, inputGain
//   2. Coupled-form advance: s_new = R*(s + eps*c) + gain*excitation
//                            c_new = R*(c - eps*s_new)
//      evaluated as x - d*x (block-rate audit T5.82): a float R near 1 holds
//      1 - R only in steps of 6e-8, which quantized a long decay's t60 (+0.6 %
//      at 10 s at 192 kHz); d keeps full precision. On an FMA target NegMulAdd
//      replaces the Mul by R; one Add puts the per-sample dither on d (see
//      ModalResonatorBank::nextDecayDither).
//   3. Accumulate output: sum += s_new
//   4. Write back sin/cos state
// -----------------------------------------------------------------------------

// NOLINTNEXTLINE(misc-use-internal-linkage) exported via HWY_EXPORT
void ProcessModalBankSampleSIMDImpl(
    float* HWY_RESTRICT sinState,
    float* HWY_RESTRICT cosState,
    const float* HWY_RESTRICT epsilon,
    const float* HWY_RESTRICT decay,
    const float* HWY_RESTRICT inputGain,
    float excitation,
    float decayDither,
    int numModes,
    float* HWY_RESTRICT outSum) {

    const hn::ScalableTag<float> d;
    const size_t N = hn::Lanes(d);
    const auto vExcitation = hn::Set(d, excitation);
    const auto vDither = hn::Set(d, decayDither);

    // Phase 9 perf: dual accumulators break the FMA-into-vSum dependency
    // chain. The Highway reduction docs explicitly recommend 2-4 split
    // accumulators to hide the ~4-5 cycle FMA latency on x86. The Membrane
    // body's 48-mode bank is 6 SIMD iters per sample (N=8 on AVX2); without
    // split accumulators every iter waits on the previous Add(vSum, vSNew)
    // to retire. Splitting halves that wait at zero algorithmic cost.
    auto vSum0 = hn::Zero(d);
    auto vSum1 = hn::Zero(d);

    size_t i = 0;
    const size_t count = static_cast<size_t>(numModes);

    // MUST be LoadU/StoreU (unaligned), like every other Highway kernel in
    // this repo. ScalableTag dispatches at runtime: on AVX-512 runners the
    // vector is 64 bytes, and aligned Load on the alignas(32) state arrays
    // faults (#GP -> SIGSEGV) whenever an array lands at 32-mod-64. GitHub's
    // ubuntu runner fleet is mixed hardware, so this surfaced as an
    // intermittent Linux-CI-only crash that never reproduced locally.
    // c2f76e50 fixed exactly this repo-wide ("Use unaligned SIMD
    // loads/stores in all Highway code"); a later perf pass reintroduced
    // aligned Load here. On post-2011 x86, LoadU on an aligned address costs
    // the same as Load -- there is no perf win to protect.
    // tools/lint-simd-aligned-loadstore.js now enforces this.

    // SIMD loop: process N modes per iteration. Even iters fold into vSum0,
    // odd into vSum1 -- the writes to sinState are independent across iters
    // so there's no in-loop hazard.
    bool useSum0 = true;
    for (; i + N <= count; i += N) {
        // Load per-mode state
        auto vSin = hn::LoadU(d, sinState + i);
        auto vCos = hn::LoadU(d, cosState + i);
        const auto vEps = hn::LoadU(d, epsilon + i);
        const auto vD = hn::Add(hn::LoadU(d, decay + i), vDither);
        const auto vGain = hn::LoadU(d, inputGain + i);

        // Coupled-form resonator (FR-003):
        // s_new = R * (s + eps * c) + gain * excitation
        // c_new = R * (c - eps * s_new)
        const auto vSPlusEpsC = hn::MulAdd(vEps, vCos, vSin);           // u = s + eps*c
        const auto vUPlusIn = hn::MulAdd(vGain, vExcitation, vSPlusEpsC); // u + gain*ex
        const auto vSNew = hn::NegMulAdd(vD, vSPlusEpsC, vUPlusIn);     // R*u + gain*ex

        const auto vCMinusEpsSNew = hn::NegMulAdd(vEps, vSNew, vCos);   // v = c - eps*s_new
        const auto vCNew = hn::NegMulAdd(vD, vCMinusEpsSNew, vCMinusEpsSNew); // R*v

        // Accumulate output into split accumulators (alternating)
        if (useSum0) {
            vSum0 = hn::Add(vSum0, vSNew);
        } else {
            vSum1 = hn::Add(vSum1, vSNew);
        }
        useSum0 = !useSum0;

        // Write back state
        hn::StoreU(vSNew, d, sinState + i);
        hn::StoreU(vCNew, d, cosState + i);
    }

    // Combine split accumulators, then horizontal-sum once.
    *outSum = hn::ReduceSum(d, hn::Add(vSum0, vSum1));

    // Scalar tail for remaining modes
    for (; i < count; ++i) {
        float s = sinState[i];
        float c = cosState[i];
        float eps = epsilon[i];
        float dk = decay[i] + decayDither;
        float gain = inputGain[i];

        const float u = s + eps * c;
        float s_new = (u + gain * excitation) - dk * u;
        const float v = c - eps * s_new;
        float c_new = v - dk * v;

        sinState[i] = s_new;
        cosState[i] = c_new;
        *outSum += s_new;
    }
}

}  // namespace HWY_NAMESPACE
}  // namespace DSP
}  // namespace Krate

HWY_AFTER_NAMESPACE();

// =============================================================================
// HWY_ONCE: Export table + public API (compiled exactly once)
// =============================================================================

#if HWY_ONCE

#include "krate/dsp/processors/modal_resonator_bank_simd.h"

// NOLINTNEXTLINE(modernize-concat-nested-namespaces) HWY_NAMESPACE dispatch section
namespace Krate {
namespace DSP {

HWY_EXPORT(ProcessModalBankSampleSIMDImpl);

float processModalBankSampleSIMD(
    float* sinState,
    float* cosState,
    const float* epsilon,
    const float* decay,
    const float* inputGain,
    float excitation,
    float decayDither,
    int numModes) noexcept {

    float outSum = 0.0f;

    HWY_DYNAMIC_DISPATCH(ProcessModalBankSampleSIMDImpl)(
        sinState, cosState, epsilon, decay, inputGain,
        excitation, decayDither, numModes, &outSum);

    return outSum;
}

}  // namespace DSP
}  // namespace Krate

#endif  // HWY_ONCE
