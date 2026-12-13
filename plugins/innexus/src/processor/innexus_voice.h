#pragma once

// ==============================================================================
// InnexusVoice - Per-voice state for polyphonic rendering
// ==============================================================================
// Phase 1: Single-voice struct extracted from Processor.
// Phase 2: Array of voices with VoiceAllocator.
//
// Contains all state that must be independent per voice:
// - Oscillator bank & residual synthesizer (DSP engines)
// - ADSR envelope & amount smoother
// - Note identity, velocity, pitch bend
// - Frame tracking & sustain loop region
// - Release envelope, anti-click crossfade
// - Confidence-gated freeze & spectral decay
// - Per-voice copies of morphed frames
// ==============================================================================

#include "dsp/spectral_decay_envelope.h"

#include <krate/dsp/processors/harmonic_oscillator_bank.h>
#include <krate/dsp/processors/harmonic_types.h>
#include <krate/dsp/processors/modal_resonator_bank.h>
#include <krate/dsp/processors/waveguide_string.h>
#include <krate/dsp/processors/impact_exciter.h>
#include <krate/dsp/processors/body_resonance.h>
#include <krate/dsp/processors/bow_exciter.h>
#include <krate/dsp/processors/residual_synthesizer.h>
#include <krate/dsp/processors/residual_types.h>
#include <krate/dsp/primitives/adsr_envelope.h>
#include <krate/dsp/primitives/smoother.h>
#include <krate/dsp/core/rate_reference.h>

#include <cmath>
#include <cstdint>

namespace Innexus {

struct InnexusVoice
{
    // =========================================================================
    // Identity (Phase 2: MPE noteId routing)
    // =========================================================================
    int32_t noteId = -1;       ///< VST3 noteId for NoteExpression routing

    // =========================================================================
    // DSP Engines
    // =========================================================================
    Krate::DSP::HarmonicOscillatorBank oscillatorBank;
    Krate::DSP::ResidualSynthesizer residualSynth;
    Krate::DSP::ModalResonatorBank modalResonator;
    Krate::DSP::WaveguideString waveguideString;
    Krate::DSP::ImpactExciter impactExciter;
    Krate::DSP::BowExciter bowExciter;
    Krate::DSP::BodyResonance bodyResonance;

    // Spec 129: Resonance type switching
    int activeResonanceType_ = 0;  // 0=Modal, 1=Waveguide

    // Crossfade state for resonance type switching (FR-029)
    bool crossfadeActive = false;
    int crossfadeSamplesRemaining = 0;
    int crossfadeTotalSamples = 0;
    int crossfadeFromType = 0;
    int crossfadeToType = 0;

    // Mallet choke state (Spec 128 FR-035)
    float chokeDecayScale_ = 1.0f;     ///< current decay scale (1.0 = normal)
    float chokeEnvelope_ = 1.0f;       ///< 0.0 = full choke, 1.0 = no choke
    float chokeEnvelopeCoeff_ = 0.0f;  ///< per-sample decay toward 1.0 (~10ms)
    float chokeMaxScale_ = 1.0f;       ///< velocity-dependent max choke value

    // ADSR Envelope (Spec 124)
    Krate::DSP::ADSREnvelope adsr;
    Krate::DSP::OnePoleSmoother adsrAmountSmoother;

    // =========================================================================
    // Voice State
    // =========================================================================
    bool active = false;
    int midiNote = -1;
    float velocityGain = 1.0f;
    float pitchBendSemitones = 0.0f;

    // =========================================================================
    // Frame Advancement (FR-047)
    // =========================================================================
    size_t currentFrameIndex = 0;
    size_t frameSampleCounter = 0;

    // Sustain loop region (Spec 124)
    int sustainLoopStart = 0;
    int sustainLoopEnd = 0;

    // =========================================================================
    // Per-voice Morphed Frame Copies
    // =========================================================================
    Krate::DSP::HarmonicFrame morphedFrame{};
    Krate::DSP::ResidualFrame morphedResidualFrame{};

    // =========================================================================
    // Release Envelope (FR-049, FR-057)
    // =========================================================================
    float releaseGain = 1.0f;
    bool inRelease = false;
    bool inAdsrRelease = false;
    float releaseDecayCoeff = 0.0f;

    // =========================================================================
    // Anti-Click Voice Steal Crossfade (FR-054)
    // =========================================================================
    int antiClickSamplesRemaining = 0;
    int antiClickLengthSamples = 0;

    // =========================================================================
    // Confidence-Gated Freeze (FR-052, FR-053)
    // =========================================================================
    Krate::DSP::HarmonicFrame lastGoodFrame{};
    bool isFrozen = false;
    int freezeRecoverySamplesRemaining = 0;
    int freezeRecoveryLengthSamples = 0;
    SpectralDecayEnvelope spectralDecay;

    // =========================================================================
    // NoteExpression values (Phase 3: MPE per-voice expression)
    // =========================================================================
    float expressionTuning = 0.0f;      ///< semitones offset (kTuningTypeID)
    float expressionVolume = 1.0f;       ///< gain multiplier (kVolumeTypeID)
    float expressionPan = 0.5f;          ///< stereo position (kPanTypeID)
    float expressionBrightness = 0.5f;   ///< timbral blend (kBrightnessTypeID)

    // =========================================================================
    // Harmonic transition (block-rate audit BR-191, ruling R19 (a))
    // =========================================================================
    // Freeze release, memory recall, source switch, confidence recovery and
    // steal / retrigger crossfade two signals: the outgoing bank (a copy of
    // the live bank taken at the trigger) and the live bank, linear gains.
    Krate::DSP::HarmonicOscillatorBank transitionBank;
    int transitionSamplesRemaining = 0;
    int transitionLengthSamples = 0;

    // =========================================================================
    // Methods
    // =========================================================================

    /// Block-rate audit ruling R22 (b): the physical model's modal bank is
    /// prepared for the host RATE only (its modes ring at their Hz at every
    /// rate), while its 2 ms coefficient smoothing, 5 ms envelope attack,
    /// 5 / 30 ms energy followers and the voice's 10 ms mallet choke stay at
    /// the values the factory presets were voiced with (0: off). Option (a),
    /// the full dynamics, is this constant set to true.
    static constexpr bool kPhysicalModelDynamics = false;

    /// The harmonic banks keep each partial's level and phase across a frame's
    /// frequency change (HarmonicOscillatorBank::setContinuousFrequencyUpdates).
    static constexpr bool kContinuousFrequencyUpdates = true;

    /// Prepare voice for processing at the given sample rate: every member that
    /// needs only the rate and the voice index (the residual synthesizer also
    /// needs the analysis FFT and hop sizes; its owner prepares it).
    void prepare(double sampleRate, uint32_t voiceIndex = 0)
    {
        oscillatorBank.prepare(sampleRate);
        transitionBank.prepare(sampleRate);
        // RULE-1207-INNEXUS-HARMONIC-PEAK (block-rate audit T5.56): detuned
        // partials run at the frequencies they run at at 44.1 kHz, Innexus's
        // voicing reference (ruling B3); a branch at 44.1 kHz.
        oscillatorBank.setDetuneReferenceRate(Krate::DSP::kVoicingReferenceRateHz);
        transitionBank.setDetuneReferenceRate(Krate::DSP::kVoicingReferenceRateHz);
        // A frame's frequency change keeps each partial's level and phase
        // (user ruling 2026-12-13): without it the change re-rolled the level
        // by a factor that depends on the phase, the rate and the last bits of
        // the arithmetic, so a chaotic analysis (sc-feedback) played at another
        // level per toolchain. It replaces the reference-rate retune (T9.65),
        // which the bank ignores while this is on.
        oscillatorBank.setContinuousFrequencyUpdates(kContinuousFrequencyUpdates);
        transitionBank.setContinuousFrequencyUpdates(kContinuousFrequencyUpdates);
        // RULE-1211-T929-INNEXUS-SIDECHAIN-RELEASE-LEVEL (block-rate audit T9.66):
        // the bandwidth noise plays the 44.1 kHz realisation, so a noisy frame
        // has the 44.1 kHz level at every instant (the sidechain release
        // reference); a branch at 44.1 kHz.
        oscillatorBank.setNoiseReferenceRate(Krate::DSP::kVoicingReferenceRateHz);
        transitionBank.setNoiseReferenceRate(Krate::DSP::kVoicingReferenceRateHz);
        modalResonator.prepare(sampleRate);
        modalResonator.setDynamicsEnabled(kPhysicalModelDynamics);
        // BR-189 (block-rate audit T5.20): each mode's energy per unit
        // excitation and its pole as at 44.1 kHz, Innexus's voicing reference
        // (ruling B3); skipped by a branch at 44.1 kHz. Applied at the note's
        // setModes.
        modalResonator.setRateInvariantExcitation(true, Krate::DSP::kVoicingReferenceRateHz);
        // Spec 128: Prepare impact exciter per voice
        impactExciter.prepare(sampleRate, voiceIndex);
        waveguideString.prepare(sampleRate);
        waveguideString.prepareVoice(voiceIndex);
        adsr.prepare(static_cast<float>(sampleRate));
        adsr.reset();
        adsr.setRetriggerMode(Krate::DSP::RetriggerMode::Hard);

        // Spec 130: Prepare bow exciter per voice
        bowExciter.prepare(sampleRate);

        // Spec 131: Prepare body resonance per voice
        bodyResonance.prepare(sampleRate);

        // Spec 128: Compute choke envelope coefficient (~10ms decay to 1.0);
        // 0 (the choke recovers in one sample) under ruling R22 (b)
        constexpr float kChokeTimeMs = 10.0f;
        float chokeSamples = kChokeTimeMs * 0.001f * static_cast<float>(sampleRate);
        chokeEnvelopeCoeff_ = kPhysicalModelDynamics ? std::exp(-1.0f / chokeSamples) : 0.0f;
    }

    /// Start a two-signal transition of `lengthSamples`: the outgoing signal
    /// is a copy of the live bank as it stands now (the live bank is not
    /// advanced); the caller then changes the live bank. A new trigger during
    /// a running transition copies the live bank again and drops the older
    /// outgoing tail.
    void beginHarmonicTransition(int lengthSamples) noexcept
    {
        transitionBank.copyStateFrom(oscillatorBank);
        transitionLengthSamples = lengthSamples > 0 ? lengthSamples : 1;
        transitionSamplesRemaining = transitionLengthSamples;
    }

    /// While a transition runs, render the outgoing bank and crossfade it into
    /// the live bank's sample (vL, vR) with linear gains; one sample. Linear,
    /// not equal-power (ruling T4.11 (2)): the outgoing bank is a phase-coherent
    /// copy of the live one, and cos + sin gains would swell the sum by +3 dB.
    void applyHarmonicTransition(float& vL, float& vR) noexcept
    {
        if (transitionSamplesRemaining <= 0)
            return;
        float oL = 0.0f;
        float oR = 0.0f;
        transitionBank.processStereo(oL, oR);
        const float position = 1.0f - static_cast<float>(transitionSamplesRemaining) /
                                          static_cast<float>(transitionLengthSamples);
        const float gOut = 1.0f - position;
        const float gIn = position;
        vL = oL * gOut + vL * gIn;
        vR = oR * gOut + vR * gIn;
        --transitionSamplesRemaining;
    }

    /// Reset all voice state to idle defaults.
    void reset()
    {
        active = false;
        midiNote = -1;
        noteId = -1;
        velocityGain = 1.0f;
        pitchBendSemitones = 0.0f;
        currentFrameIndex = 0;
        frameSampleCounter = 0;
        releaseGain = 1.0f;
        inRelease = false;
        inAdsrRelease = false;
        antiClickSamplesRemaining = 0;
        isFrozen = false;
        freezeRecoverySamplesRemaining = 0;
        transitionSamplesRemaining = 0;
        transitionLengthSamples = 0;
        // A never-used voice has no frame (BR-192)
        morphedFrame = {};
        morphedResidualFrame = {};
        lastGoodFrame = {};
        oscillatorBank.reset();
        residualSynth.reset();
        modalResonator.reset();
        waveguideString.silence();
        impactExciter.reset();
        bowExciter.reset();
        bodyResonance.reset();

        // Reset resonance type crossfade (Spec 129)
        crossfadeActive = false;
        crossfadeSamplesRemaining = 0;

        // Reset choke state (Spec 128)
        chokeDecayScale_ = 1.0f;
        chokeEnvelope_ = 1.0f;
        chokeMaxScale_ = 1.0f;

        // Reset expression values
        expressionTuning = 0.0f;
        expressionVolume = 1.0f;
        expressionPan = 0.5f;
        expressionBrightness = 0.5f;
    }

    /// Check if the voice has finished playing (release complete).
    bool isFinished() const
    {
        if (!active)
            return true;

        // Voice finishes when release envelope fades out
        // or ADSR reaches Idle stage
        if (inRelease && releaseGain < 1e-6f)
            return true;
        if (inAdsrRelease &&
            adsr.getStage() == Krate::DSP::ADSRStage::Idle)
            return true;

        return false;
    }
};

} // namespace Innexus
