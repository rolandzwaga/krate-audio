// ==============================================================================
// Layer 1: DSP Primitives - LowpassBiquadD
// ==============================================================================
// A second-order RBJ low-pass (the Biquad Lowpass design, biquad.h) evaluated in double precision:
// double coefficients and a double TDF2 state behind a float interface.
//
// Why (Profundum Phase 9 close, 2026-10-21, SC-021(a) attribution): a float32 TDF2 biquad at a very
// low normalised cutoff (500 Hz at 48 .. 192 kHz: fc / fs = 0.01 .. 0.0026) rounds its state
// coherently with the input, and a periodic input leaves a quasi-periodic error at -100 .. -118 dBFS
// (lines at the note's sample-phase beat), 25 dB above the rest of the chain's floor. ProfundumCore's
// excitation split and HarmonicFold's split use that filter at base and oversampled rate; their
// downstream stages (SHAPE 1, Character Tone 1) lift the error into the -65 .. -78 dBFS range at the
// voice sum. The same design in double returns the floor to -124 .. -132 dBFS (probe
// VoiceEngine_AliasingCoreProbe4, profundum_engine_aliasing_test.cpp).
//
// Since the block-rate audit (shared-design 2.13) it is one BiquadSectionD set by lowpassSectionD; its
// state is flushed below 1e-15 like the crossovers' sections.
//
// Real-time safe: no allocation, noexcept, no I/O. A non-finite input resets the state and returns
// 0.0f (the Biquad rule).
// ==============================================================================

#pragma once

#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/primitives/biquad_section_d.h>

namespace Krate::DSP {

class LowpassBiquadD {
public:
    /// RBJ low-pass at cutoffHz / q (lowpassSectionD, biquad_section_d.h). The state is kept. cutoffHz is
    /// clamped to (0, 0.49 fs]; a non-positive sample rate leaves the filter as an identity (b0 = 1).
    void configure(float cutoffHz, float q, double sampleRate) noexcept {
        section_.setCoefficients(lowpassSectionD(static_cast<double>(cutoffHz), static_cast<double>(q), sampleRate));
    }

    void reset() noexcept { section_.reset(); }

    [[nodiscard]] float process(float input) noexcept {
        if (!detail::isFinite(input)) {
            reset();
            return 0.0f;
        }
        return static_cast<float>(section_.process(static_cast<double>(input)));
    }

    /// The state read through the float bit test (std::isfinite is unreliable under fast-math): a
    /// finite double beyond float range reads as non-finite here, which is the conservative verdict.
    [[nodiscard]] bool stateFinite() const noexcept {
        return detail::isFinite(static_cast<float>(section_.z1)) && detail::isFinite(static_cast<float>(section_.z2));
    }

private:
    BiquadSectionD section_;
};

} // namespace Krate::DSP
