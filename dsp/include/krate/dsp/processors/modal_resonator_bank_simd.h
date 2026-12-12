#pragma once

// ==============================================================================
// Layer 2: SIMD-Accelerated Modal Resonator Bank Kernel
// ==============================================================================
// Vectorized coupled-form resonator processing across modes using Google Highway.
// Called from ModalResonatorBank::processBlock() for the main resonator loop.
//
// The coupled-form recurrence has an intra-mode dependency (c_new uses s_new),
// so we cannot vectorize along time. Instead we vectorize across modes:
// process 4 (SSE) or 8 (AVX2) modes simultaneously per iteration.
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept, no allocation)
// - Principle IV: SIMD & DSP Optimization (Highway runtime dispatch)
// - Principle IX: Layer 2 (depends on Layer 0)
// ==============================================================================


namespace Krate::DSP {

/// @brief SIMD-accelerated coupled-form resonator batch processing for one sample.
///
/// Processes `numModes` resonators for a single excitation sample:
/// 1. Coupled-form advance with R = 1 - d: s_new = (s + eps*c) + gain*excitation - d*(s + eps*c);
///    c_new = (c - eps*s_new) - d*(c - eps*s_new)
/// 2. Accumulate output: sum += s_new (across all modes)
///
/// @param sinState      In/out sin state array (aligned, kMaxModes)
/// @param cosState      In/out cos state array (aligned, kMaxModes)
/// @param epsilon       Frequency coefficients (aligned)
/// @param decay         1 - R per mode (aligned): near R = 1 a float holds 1 - R only in
///                      steps of 6e-8, so the kernel takes d, not R (block-rate audit T5.82)
/// @param inputGain     Input gain per mode (aligned)
/// @param excitation    The excitation sample (after transient emphasis)
/// @param decayDither   Added to every mode's decay this sample: a dither that
///                      takes the rounding bias out of x - d*x (T5.82)
/// @param numModes      Number of modes to process
/// @return              Sum of all mode outputs (s_new values)
float processModalBankSampleSIMD(
    float* sinState,
    float* cosState,
    const float* epsilon,
    const float* decay,
    const float* inputGain,
    float excitation,
    float decayDither,
    int numModes) noexcept;

} // namespace Krate::DSP

