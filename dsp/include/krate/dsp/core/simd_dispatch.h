// ==============================================================================
// Layer 0: Core Utility - SIMD dispatch pinning for test executables
// ==============================================================================
// KrateDSP's Highway kernels (spectral_simd.cpp, harmonic_oscillator_bank_simd.cpp, modal_resonator_bank_simd.cpp,
// ...) pick their instruction set at run time from the CPU. Two CPUs therefore round differently (AVX-512 vs AVX2
// vs SSE4: the AVX2 / FMA bank render differs from SSE4 in the 7th digit), and a feedback scenario grows that into
// a different verdict. CI runners are a lottery of CPUs, so a block-rate baseline row passed on one run and failed on
// the next with no code change (Membrum exciter-feedback 48k attack_ms, 2026-12-13).
//
// pinSimdDispatchForTests() restricts dispatch to the one target every runner of an architecture has: AVX2 on x86
// (AVX-512 runners then compute what AVX2 machines compute), NEON on ARM. Every test executable's main() calls it
// first; production plugins keep the full run-time dispatch. A CPU without the target keeps its own detection.
// ==============================================================================

#pragma once

namespace Krate::DSP {

/// Restricts Highway dispatch to AVX2 (x86) / NEON (ARM) for the whole process. Call once at the top of a test
/// executable's main(); a test that mocks other targets restores this pin when it is done.
void pinSimdDispatchForTests() noexcept;

} // namespace Krate::DSP
