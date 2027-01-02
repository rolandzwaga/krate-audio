// ==============================================================================
// Layer 3: System Component - Oscillator Adapters
// ==============================================================================
// Thin adapter wrappers that adapt each oscillator type's unique API to the
// common OscillatorSlot virtual interface. Each adapter uses if-constexpr
// compile-time dispatch to handle API differences.
//
// Feature: 041-ruinae-voice-architecture
// Layer: 3 (Systems)
// Dependencies:
//   - Layer 0: core/math_constants.h, core/phase_utils.h
//   - Layer 1: primitives/polyblep_oscillator.h, primitives/wavetable_oscillator.h,
//              primitives/noise_oscillator.h, primitives/wavetable_generator.h,
//              primitives/minblep_table.h
//   - Layer 2: processors/phase_distortion_oscillator.h, processors/sync_oscillator.h,
//              processors/additive_oscillator.h, processors/chaos_oscillator.h,
//              processors/particle_oscillator.h, processors/formant_oscillator.h,
//              processors/spectral_freeze_oscillator.h
//   - Layer 3: systems/oscillator_slot.h
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept, no allocations in processBlock)
// - Principle III: Modern C++ (C++20, if constexpr, type traits)
// - Principle IX: Layer 3 (depends on Layers 0, 1, 2, 3)
// - Principle XIV: ODR Prevention (unique class names verified)
//
// Reference: specs/041-ruinae-voice-architecture/spec.md
// ==============================================================================

#pragma once

#include <krate/dsp/systems/oscillator_slot.h>

// Layer 0
#include <krate/dsp/core/math_constants.h>
#include <krate/dsp/core/phase_utils.h>
#include <krate/dsp/core/pitch_utils.h>
#include <krate/dsp/core/rate_reference.h>

// Layer 1 oscillators
#include <krate/dsp/primitives/polyblep_oscillator.h>
#include <krate/dsp/primitives/wavetable_oscillator.h>
#include <krate/dsp/primitives/wavetable_generator.h>
#include <krate/dsp/primitives/minblep_table.h>
#include <krate/dsp/primitives/noise_oscillator.h>

// Layer 2 oscillators
#include <krate/dsp/processors/phase_distortion_oscillator.h>
#include <krate/dsp/processors/sync_oscillator.h>
#include <krate/dsp/processors/additive_oscillator.h>
#include <krate/dsp/processors/chaos_oscillator.h>
#include <krate/dsp/processors/particle_oscillator.h>
#include <krate/dsp/processors/formant_oscillator.h>
#include <krate/dsp/processors/spectral_freeze_oscillator.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <type_traits>
#include <vector>

namespace Krate::DSP {

// =============================================================================
// Shared Oscillator Resources (FR-002)
// =============================================================================

/// @brief Shared resources for oscillator adapters.
///
/// WavetableData and MinBlepTable are shared across all oscillator slots
/// within a voice to avoid per-slot duplication.
struct OscillatorResources {
    WavetableData* wavetable{nullptr};
    const MinBlepTable* minBlepTable{nullptr};
};

// =============================================================================
// OscillatorAdapter Template (FR-002, FR-003, FR-004)
// =============================================================================

/// @brief Adapter wrapping a concrete oscillator type to the OscillatorSlot
///        virtual interface.
///
/// Uses if-constexpr to handle API differences between oscillator types:
/// - Frequency control: setFrequency vs setFundamental vs dual-freq vs no-op
/// - Prepare signature: (double) vs (double, size_t)
/// - Latency reporting: 0 vs FFT size
///
/// @tparam OscT The concrete oscillator type to wrap
template <typename OscT>
class OscillatorAdapter final : public OscillatorSlot {
public:
    /// Additive only (see "Additive level normalisation" below): the RMS of the
    /// normalised partial sum inside the oscillator, relative to one full-amplitude
    /// partial (RMS 0.707, peak 1.0). -6.2 dB, so the worst crest factor measured
    /// (5.40) peaks at 5.40 * 0.707 * 0.49 = 1.87, 6 % under the oscillator's +-2
    /// clamp. processBlock multiplies the output back up by 1 / kAdditiveLevel.
    static constexpr float kAdditiveLevel = 0.49f;

    OscillatorAdapter() noexcept = default;

    /// @brief Construct with shared resources.
    ///
    /// For SyncOscillator, re-initializes with the MinBlepTable pointer.
    /// For WavetableOscillator, stores the wavetable pointer for prepare().
    /// For other types, resources are ignored.
    explicit OscillatorAdapter(const OscillatorResources& resources) noexcept {
        if constexpr (std::is_same_v<OscT, SyncOscillator>) {
            if (resources.minBlepTable) {
                osc_ = SyncOscillator(resources.minBlepTable);
            }
        }
        if constexpr (std::is_same_v<OscT, WavetableOscillator>) {
            wavetable_ = resources.wavetable;
        }
    }

    ~OscillatorAdapter() noexcept override = default;

    // Non-copyable (some oscillator types are non-copyable)
    OscillatorAdapter(const OscillatorAdapter&) = delete;
    OscillatorAdapter& operator=(const OscillatorAdapter&) = delete;
    OscillatorAdapter(OscillatorAdapter&&) noexcept = default;
    OscillatorAdapter& operator=(OscillatorAdapter&&) noexcept = default;

    // =========================================================================
    // OscillatorSlot Interface Implementation
    // =========================================================================

    void prepare(double sampleRate, size_t /*maxBlockSize*/) noexcept override {
        sampleRate_ = sampleRate;

        // Types with FFT-based processing use a reduced FFT per voice: 1024 points at
        // 44.1 / 48 kHz, scaled to the rate's octave (2048 at 88.2 / 96 kHz, 4096 at
        // 176.4 / 192 kHz), so frame length and bin width keep their 44.1 kHz values
        // in ms and Hz (BR-042, BR-046).
        if constexpr (std::is_same_v<OscT, AdditiveOscillator>) {
            osc_.prepare(sampleRate, rateScaledPow2(1024, sampleRate));
            prepareAdditiveLevel();
        } else if constexpr (std::is_same_v<OscT, SpectralFreezeOscillator>) {
            spectralFreeze_.fftSize = rateScaledPow2(kSpectralFreezeFftSize, sampleRate);
            spectralFreeze_.sine.assign(spectralFreeze_.fftSize, 0.0f);  // reset() builds the sine here
            osc_.prepare(sampleRate, spectralFreeze_.fftSize);
            osc_.setPartialResynthesis(true);  // in tune at any note (R-148)
            initSpectralFreeze();
        } else {
            // PolyBLEP edges band-limited as at 44.1 kHz at every rate (BR-181).
            if constexpr (std::is_same_v<OscT, PolyBlepOscillator>) {
                osc_.setReferenceRate(kVoicingReferenceRateHz);
            }
            osc_.prepare(sampleRate);
            // Noise colours voiced at 44.1 kHz at every rate (BR-043, BR-180).
            if constexpr (std::is_same_v<OscT, NoiseOscillator>) {
                osc_.setReferenceRate(kVoicingReferenceRateHz);
            }
        }

        // Post-prepare setup for types with external resources
        if constexpr (std::is_same_v<OscT, WavetableOscillator>) {
            if (wavetable_) {
                osc_.setWavetable(wavetable_);
            }
        }
        if constexpr (std::is_same_v<OscT, SyncOscillator>) {
            osc_.setSlaveWaveform(OscWaveform::Sawtooth);
        }
    }

    void reset() noexcept override {
        osc_.reset();
        // SpectralFreezeOscillator::reset() drops the frozen spectrum, and
        // nothing else re-captures it, so the slot would stay silent after
        // every voice reset (setActive, preset load). Freeze the reference
        // again; it re-applies the current pitch and does not allocate (R-016).
        if constexpr (std::is_same_v<OscT, SpectralFreezeOscillator>) {
            if (osc_.isPrepared()) {
                initSpectralFreeze();
            }
        }
        // Chosen under a held note, the type gets no note start: its bursts begin here.
        if constexpr (std::is_same_v<OscT, ParticleOscillator>) {
            osc_.startBurstCycle();
        }
    }

    /// Particle starts its burst cycle (Spawn Mode Burst, RUI-023) and runs on in the other modes, as Noise, Chaos,
    /// Formant and SpectralFreeze do: they have no phase.
    void setStartPhase(double cycles) noexcept override {
        if constexpr (std::is_same_v<OscT, PolyBlepOscillator> ||
                      std::is_same_v<OscT, WavetableOscillator> ||
                      std::is_same_v<OscT, PhaseDistortionOscillator>) {
            osc_.reset();
            osc_.resetPhase(cycles);
        } else if constexpr (std::is_same_v<OscT, SyncOscillator>) {
            // The slave where a hard sync at master phase 0 would have it. Wrapped first: after
            // a whole cycle the slave is back at 0, whatever the ratio.
            const double start = wrapPhase(cycles);
            osc_.reset();
            osc_.resetPhase(start, start * static_cast<double>(slaveRatio_));
        } else if constexpr (std::is_same_v<OscT, AdditiveOscillator>) {
            osc_.startNote(cycles);
        } else if constexpr (std::is_same_v<OscT, ParticleOscillator>) {
            osc_.startBurstCycle();
        } else {
            (void)cycles;
        }
    }

    void setFrequency(float hz) noexcept override {
        currentFrequency_ = hz;

        // Group A: Standard setFrequency
        if constexpr (std::is_same_v<OscT, PolyBlepOscillator> ||
                      std::is_same_v<OscT, WavetableOscillator> ||
                      std::is_same_v<OscT, PhaseDistortionOscillator> ||
                      std::is_same_v<OscT, ChaosOscillator> ||
                      std::is_same_v<OscT, ParticleOscillator>) {
            osc_.setFrequency(hz);
        }
        // Group B: setFundamental
        else if constexpr (std::is_same_v<OscT, AdditiveOscillator> ||
                           std::is_same_v<OscT, FormantOscillator>) {
            osc_.setFundamental(hz);
            if constexpr (std::is_same_v<OscT, AdditiveOscillator>) {
                updateAdditiveLevel();  // the partials below Nyquist follow the pitch
            }
        }
        // Group C: Dual frequency (sync) -- use stored ratio instead of hardcoded 2x
        else if constexpr (std::is_same_v<OscT, SyncOscillator>) {
            osc_.setMasterFrequency(hz);
            osc_.setSlaveFrequency(hz * slaveRatio_);
        }
        // Group D: Frozen spectrum, pitched by shifting rather than by phase rate.
        // The frozen content is a fixed reference sine, so the played note is
        // expressed as a pitch shift away from that reference.
        else if constexpr (std::is_same_v<OscT, SpectralFreezeOscillator>) {
            applySpectralFreezePitch();
        }
        // Group E: No frequency control (Noise)
        else {
            (void)hz;
        }
    }

    /// @brief T9.33 test seam (Noise only): another realisation of the noise
    /// for the block-rate probe's N-seed means (NoiseOscillator::setSeed; a
    /// reset() restarts from it). Every other type ignores it.
    void setNoiseSeedForTest(uint32_t seed) noexcept {
        if constexpr (std::is_same_v<OscT, NoiseOscillator>) {
            osc_.setSeed(seed);
        } else {
            (void)seed;
        }
    }

    void setParam(OscParam param, float value) noexcept override {
        // PolyBLEP
        if constexpr (std::is_same_v<OscT, PolyBlepOscillator>) {
            switch (param) {
                case OscParam::Waveform:
                    osc_.setWaveform(static_cast<OscWaveform>(static_cast<int>(value)));
                    break;
                case OscParam::PulseWidth:
                    osc_.setPulseWidth(value);
                    break;
                // Static offsets: the oscillator's PM/FM setters are one-shot
                // (cleared after each sample), so processBlock re-arms them per sample.
                case OscParam::PhaseModulation:
                    staticPm_ = value;
                    break;
                case OscParam::FrequencyModulation:
                    staticFm_ = value;
                    break;
                default: break;
            }
        }
        // Wavetable (shared PM/FM with PolyBLEP)
        else if constexpr (std::is_same_v<OscT, WavetableOscillator>) {
            switch (param) {
                case OscParam::PhaseModulation:
                    staticPm_ = value;
                    break;
                case OscParam::FrequencyModulation:
                    staticFm_ = value;
                    break;
                default: break;
            }
        }
        // Phase Distortion
        else if constexpr (std::is_same_v<OscT, PhaseDistortionOscillator>) {
            switch (param) {
                case OscParam::PDWaveform:
                    osc_.setWaveform(static_cast<PDWaveform>(static_cast<int>(value)));
                    break;
                case OscParam::PDDistortion:
                    osc_.setDistortion(value);
                    break;
                default: break;
            }
        }
        // Sync
        else if constexpr (std::is_same_v<OscT, SyncOscillator>) {
            switch (param) {
                case OscParam::SyncSlaveRatio:
                    slaveRatio_ = value;
                    osc_.setSlaveFrequency(currentFrequency_ * value);
                    break;
                case OscParam::SyncSlaveWaveform:
                    osc_.setSlaveWaveform(static_cast<OscWaveform>(static_cast<int>(value)));
                    break;
                case OscParam::SyncMode:
                    osc_.setSyncMode(static_cast<SyncMode>(static_cast<int>(value)));
                    break;
                case OscParam::SyncAmount:
                    osc_.setSyncAmount(value);
                    break;
                case OscParam::SyncSlavePulseWidth:
                    osc_.setSlavePulseWidth(value);
                    break;
                default: break;
            }
        }
        // Additive
        else if constexpr (std::is_same_v<OscT, AdditiveOscillator>) {
            switch (param) {
                case OscParam::AdditiveNumPartials:
                    osc_.setNumPartials(static_cast<size_t>(value));
                    updateAdditiveLevel();
                    break;
                case OscParam::AdditiveSpectralTilt:
                    osc_.setSpectralTilt(value);
                    if (!detail::isNaN(value) && !detail::isInf(value)) {
                        additive_.tilt = std::clamp(value, kAdditiveMinTilt, kAdditiveMaxTilt);
                    }
                    updateAdditiveLevel();
                    break;
                case OscParam::AdditiveInharmonicity:
                    osc_.setInharmonicity(value);
                    if (!detail::isNaN(value) && !detail::isInf(value)) {
                        additive_.inharm = std::clamp(value, 0.0f, kAdditiveMaxInharm);
                    }
                    updateAdditiveLevel();
                    break;
                default: break;
            }
        }
        // Chaos
        else if constexpr (std::is_same_v<OscT, ChaosOscillator>) {
            switch (param) {
                case OscParam::ChaosAttractor:
                    osc_.setAttractor(static_cast<ChaosAttractor>(static_cast<int>(value)));
                    break;
                case OscParam::ChaosAmount:
                    osc_.setChaos(value);
                    break;
                case OscParam::ChaosCoupling:
                    osc_.setCoupling(value);
                    break;
                case OscParam::ChaosOutput:
                    osc_.setOutput(static_cast<size_t>(value));
                    break;
                default: break;
            }
        }
        // Particle
        else if constexpr (std::is_same_v<OscT, ParticleOscillator>) {
            switch (param) {
                case OscParam::ParticleScatter:
                    osc_.setFrequencyScatter(value);
                    break;
                case OscParam::ParticleDensity:
                    osc_.setDensity(value);
                    break;
                case OscParam::ParticleLifetime:
                    osc_.setLifetime(value);
                    break;
                case OscParam::ParticleSpawnMode:
                    osc_.setSpawnMode(static_cast<SpawnMode>(static_cast<int>(value)));
                    break;
                case OscParam::ParticleEnvType:
                    osc_.setEnvelopeType(static_cast<GrainEnvelopeType>(static_cast<int>(value)));
                    break;
                case OscParam::ParticleDrift:
                    osc_.setDriftAmount(value);
                    break;
                default: break;
            }
        }
        // Formant: Morph is an offset from the selected Vowel (R-022). Hosts
        // re-send both every block, and FormantOscillator::setMorphPosition()
        // replaces whatever setVowel() selected, so forwarding them one by one
        // left the vowel unheard. Both feed one morph position instead.
        else if constexpr (std::is_same_v<OscT, FormantOscillator>) {
            if (detail::isNaN(value) || detail::isInf(value)) return;
            switch (param) {
                case OscParam::FormantVowel:
                    formant_.vowel = static_cast<float>(
                        std::clamp(static_cast<int>(value), 0, static_cast<int>(kNumVowels) - 1));
                    applyFormantPosition();
                    break;
                case OscParam::FormantMorph:
                    formant_.morph = value;
                    applyFormantPosition();
                    break;
                default: break;
            }
        }
        // Spectral Freeze
        else if constexpr (std::is_same_v<OscT, SpectralFreezeOscillator>) {
            switch (param) {
                case OscParam::SpectralPitchShift:
                    // An offset on top of note tracking, not a replacement for
                    // it -- applySpectralFreezePitch() sums the two.
                    spectralPitchOffsetSemitones_ = value;
                    applySpectralFreezePitch();
                    break;
                case OscParam::SpectralTilt:
                    osc_.setSpectralTilt(value);
                    break;
                case OscParam::SpectralFormantShift:
                    osc_.setFormantShift(value);
                    break;
                default: break;
            }
        }
        // Noise
        else if constexpr (std::is_same_v<OscT, NoiseOscillator>) {
            switch (param) {
                case OscParam::NoiseColor: {
                    // setColor() resets the colouring filters on every call, and
                    // hosts re-send parameters every block: forwarding an
                    // unchanged colour restarted brown noise from zero each
                    // block, so its level followed the block size.
                    const auto color = static_cast<NoiseColor>(static_cast<int>(value));
                    if (color != osc_.color()) {
                        osc_.setColor(color);
                    }
                    break;
                }
                default: break;
            }
        }
        // Other types: silent no-op (base class default)
    }

    void processBlock(float* output, size_t numSamples) noexcept override {
        if constexpr (std::is_same_v<OscT, PolyBlepOscillator> ||
                      std::is_same_v<OscT, WavetableOscillator>) {
            if (staticPm_ != 0.0f || staticFm_ != 0.0f) {
                for (size_t i = 0; i < numSamples; ++i) {
                    osc_.setPhaseModulation(staticPm_);
                    osc_.setFrequencyModulation(staticFm_);
                    output[i] = osc_.process();
                }
            } else {
                osc_.processBlock(output, numSamples);
            }
        } else {
            osc_.processBlock(output, numSamples);
        }

        // Per-type gain compensation to equalize perceived loudness across
        // all oscillator types. Reference: PolyBLEP sawtooth at 440 Hz.
        // Measured RMS deltas and computed linear gain = 10^(deltaDb/20).
        // See selectable_oscillator_test.cpp "RMS levels" test for verification.
        constexpr float kGain = []() constexpr {
            if constexpr (std::is_same_v<OscT, ChaosOscillator>)
                return 2.0f;    // recalibrated: chaos now produces audio-rate output
            else if constexpr (std::is_same_v<OscT, FormantOscillator>)
                return 2.7f;    // delta was -8.6 dB → +8.6 dB compensation
            else if constexpr (std::is_same_v<OscT, ParticleOscillator>)
                return 1.63f;   // delta was -4.3 dB → +4.3 dB compensation
            else if constexpr (std::is_same_v<OscT, WavetableOscillator>)
                return 1.47f;   // delta was -3.4 dB → +3.4 dB compensation
            else if constexpr (std::is_same_v<OscT, AdditiveOscillator>)
                return 1.0f / kAdditiveLevel;  // undoes the in-oscillator headroom (see kAdditiveLevel):
                                               // one partial plays as before, any count at its RMS
            else
                return 1.0f;    // no compensation needed
        }();

        if constexpr (kGain != 1.0f) {
            for (size_t i = 0; i < numSamples; ++i) {
                output[i] *= kGain;
            }
        }
    }

    [[nodiscard]] size_t getLatencySamples() const noexcept override {
        if constexpr (std::is_same_v<OscT, AdditiveOscillator>) {
            return osc_.latency();
        } else if constexpr (std::is_same_v<OscT, SpectralFreezeOscillator>) {
            return osc_.getLatencySamples();
        } else {
            return 0;
        }
    }

    /// @brief Access the underlying oscillator for type-specific configuration.
    OscT& getOscillator() noexcept { return osc_; }
    const OscT& getOscillator() const noexcept { return osc_; }

private:
    // =========================================================================
    // SpectralFreeze Initialization Helper
    // =========================================================================

    /// @brief Per-voice FFT size of the SpectralFreeze slot at 44.1 / 48 kHz; the
    ///        active size (spectralFreeze_.fftSize) is rateScaledPow2 of it.
    static constexpr size_t kSpectralFreezeFftSize = 1024;

    /// @brief FFT bin of the synthetic sine frozen at prepare time.
    ///
    /// The reference sits exactly on a bin centre, so the oscillator's partial
    /// resynthesis knows its true frequency and plays every note in tune (R-148);
    /// a reference between bins (the old 440 Hz) played on the nearest bin.
    static constexpr size_t kSpectralFreezeReferenceBin = 9;

    /// @brief Pitch of the frozen reference: bin 9 of the active FFT size, which
    ///        follows the rate's octave, so 387.6 Hz at 44.1 / 88.2 / 176.4 kHz and
    ///        421.9 Hz at 48 / 96 / 192 kHz. Note tracking is relative to it, and
    ///        the +-48-semitone shift clamp reaches the same notes at every rate.
    [[nodiscard]] float spectralFreezeReferenceHz() const noexcept {
        return static_cast<float>(static_cast<double>(kSpectralFreezeReferenceBin)
                                  * sampleRate_
                                  / static_cast<double>(spectralFreeze_.fftSize));
    }

    /// @brief Feed a synthetic bin-centred sine and freeze it for immediate output.
    ///
    /// The sine is built in the scratch prepare() sized (up to 4096 points; a stack
    /// array of that size would put 16 KiB on the audio thread, where reset() runs).
    void initSpectralFreeze() noexcept {
        if constexpr (std::is_same_v<OscT, SpectralFreezeOscillator>) {
            const size_t fftSize = spectralFreeze_.sine.size();
            for (size_t i = 0; i < fftSize; ++i) {
                // Exactly kSpectralFreezeReferenceBin cycles in the FFT frame.
                const size_t cyclePos = (i * kSpectralFreezeReferenceBin) % fftSize;
                spectralFreeze_.sine[i] = static_cast<float>(std::sin(
                    2.0 * std::numbers::pi * static_cast<double>(cyclePos)
                    / static_cast<double>(fftSize)));
            }
            osc_.freeze(spectralFreeze_.sine.data(), fftSize);
            applySpectralFreezePitch();
        }
    }

    /// @brief Drive the frozen spectrum to the played note, plus any offset.
    ///
    /// The frozen content cannot be re-captured per note: freeze() restarts the
    /// overlap-add pipeline, and setFrequency() is called every block for glide
    /// and pitch modulation, so re-freezing would click and cost an FFT per
    /// block. Shifting the existing spectrum is both cheap and continuous.
    void applySpectralFreezePitch() noexcept {
        if constexpr (std::is_same_v<OscT, SpectralFreezeOscillator>) {
            // Guard the logarithm; a voice can be left at 0 Hz between notes.
            const float noteSemitones =
                (currentFrequency_ > 0.0f)
                    ? ratioToSemitones(currentFrequency_ / spectralFreezeReferenceHz())
                    : 0.0f;
            // setPitchShift clamps, so an extreme sum flattens out rather than
            // producing a nonsense ratio.
            osc_.setPitchShift(noteSemitones + spectralPitchOffsetSemitones_);
        }
    }

    /// @brief Play the morph position vowel + morph, clamped to [A, U].
    ///
    /// Only a changed position reaches the oscillator, so the per-block
    /// re-send of unchanged values costs nothing.
    void applyFormantPosition() noexcept {
        if constexpr (std::is_same_v<OscT, FormantOscillator>) {
            const float position = std::clamp(formant_.vowel + formant_.morph, 0.0f, 4.0f);
            if (position != formant_.appliedPosition) {
                osc_.setMorphPosition(position);
                formant_.appliedPosition = position;
            }
        }
    }

    // =========================================================================
    // Additive level normalisation
    // =========================================================================
    //
    // AdditiveOscillator gives every partial amplitude 1 (times the tilt) and
    // hard-clamps the sum at +-2, so above one partial the raw oscillator clips
    // (128 partials at +4 dB/oct: 96 % of samples on the clamp). The adapter
    // scales every partial by g = kAdditiveLevel / sqrt(sum of t_n^2) over the
    // partials that sound (t_n = the tilt factor; partials at or above Nyquist
    // are skipped by the oscillator). Partials at distinct frequencies add in
    // power, so the sum has the same RMS at any count and tilt: kAdditiveLevel
    // times that of one full-amplitude partial.
    //
    // The partials start at quadratic phases (phi_n = frac(n^2 * golden / 2)),
    // which spread their peaks instead of lining them up at the start of each
    // cycle as zero phases do. Over 1-128 partials, tilt -24..+12 dB/oct and
    // 65-1047 Hz, the worst crest factor measured over 2 s was 5.40, with
    // inharmonicity at 65 Hz (drifting phases tend to random ones); harmonic
    // partials at 65 Hz reached 3.05. (Before partials were placed at their exact
    // frequency (R-158) the hop-rate modulation blurred the peaks: 3.5 and 4.52;
    // with zero phases it was 6.9.)

    /// Tilt clamp of AdditiveOscillator::setSpectralTilt / setInharmonicity.
    static constexpr float kAdditiveMinTilt = -24.0f;
    static constexpr float kAdditiveMaxTilt = 12.0f;
    static constexpr float kAdditiveMaxInharm = 0.1f;


    void prepareAdditiveLevel() noexcept {
        if constexpr (std::is_same_v<OscT, AdditiveOscillator>) {
            constexpr auto kMax = AdditiveOscillator::kMaxPartials;
            constexpr double kHalfGolden = 0.5 * 0.6180339887498949;
            for (size_t n = 1; n <= kMax; ++n) {
                const double phase = static_cast<double>(n * n) * kHalfGolden;
                osc_.setPartialPhase(n, static_cast<float>(phase - std::floor(phase)));
            }
            osc_.reset();  // initial phases take effect at reset()
            additive_.tiltForSums = std::numeric_limits<float>::lowest();  // force a rebuild
            additive_.appliedGain = -1.0f;
            additive_.countedF0 = -1.0f;  // the limit follows the rate: recount
            updateAdditiveLevel();
        }
    }

    void updateAdditiveLevel() noexcept {
        if constexpr (std::is_same_v<OscT, AdditiveOscillator>) {
            auto& a = additive_;
            constexpr auto kMax = AdditiveOscillator::kMaxPartials;
            if (a.tilt != a.tiltForSums) {
                // Prefix sums of t_n^2, t_n = 10^(tilt * log2(n) / 20) as the oscillator applies it.
                a.tiltSqPrefix[0] = 0.0f;
                for (size_t n = 1; n <= kMax; ++n) {
                    const float t = (a.tilt == 0.0f || n == 1)
                        ? 1.0f
                        : std::pow(10.0f, a.tilt * std::log2(static_cast<float>(n)) / 20.0f);
                    a.tiltSqPrefix[n] = a.tiltSqPrefix[n - 1] + t * t;
                }
                a.tiltForSums = a.tilt;
            }

            // Partials that sound: the first numPartials whose (stretched)
            // frequency is below min(Nyquist, 22050 Hz), the set the 44.1 kHz voicing
            // plays (BR-041); frequency rises with n, so stop at the first one above.
            // At 44.1 kHz both bounds are exactly 22050.0f.
            const float f0 = osc_.fundamental();
            const size_t count = std::min(osc_.numPartials(), kMax);
            if (f0 != a.countedF0 || count != a.countedLimit || a.inharm != a.countedInharm) {
                const float limit = std::min(static_cast<float>(sampleRate_ * 0.5),
                                             static_cast<float>(kVoicingReferenceNyquistHz));
                size_t sounding = 0;
                while (sounding < count) {
                    const auto n = static_cast<float>(sounding + 1);
                    if (n * f0 * std::sqrt(1.0f + a.inharm * n * n) >= limit) break;
                    ++sounding;
                }
                a.sounding = sounding;
                a.countedF0 = f0;
                a.countedLimit = count;
                a.countedInharm = a.inharm;
            }
            const size_t sounding = a.sounding;

            const float gain = (sounding > 0) ? kAdditiveLevel / std::sqrt(a.tiltSqPrefix[sounding])
                                              : kAdditiveLevel;
            // The partials above the limit are not rendered (amplitude 0), so the
            // higher rates play exactly the 44.1 kHz set and nothing ultrasonic. At
            // 44.1 kHz they lie at or above Nyquist, which the oscillator skips anyway.
            if (gain != a.appliedGain || sounding != a.appliedSounding) {
                for (size_t n = 1; n <= kMax; ++n) {
                    osc_.setPartialAmplitude(n, n <= sounding ? gain : 0.0f);
                }
                a.appliedGain = gain;
                a.appliedSounding = sounding;
            }
        }
    }

    // =========================================================================
    // Member Variables
    // =========================================================================

    OscT osc_;
    double sampleRate_{44100.0};
    float currentFrequency_{440.0f};

    // SyncOscillator slave-to-master frequency ratio (default 2x).
    // Used by setFrequency() and setParam(SyncSlaveRatio).
    float slaveRatio_{2.0f};

    // SpectralFreeze pitch offset from OscParam::SpectralPitchShift, summed with
    // note tracking by applySpectralFreezePitch(). Unused by other types.
    float spectralPitchOffsetSemitones_{0.0f};

    // PolyBLEP / Wavetable static Phase Mod (radians) and Freq Mod (Hz) from
    // OscParam::PhaseModulation / FrequencyModulation, applied to every sample
    // by processBlock(). Unused by other types.
    float staticPm_{0.0f};
    float staticFm_{0.0f};

    // Resource pointer for WavetableOscillator (non-owning, set at construction).
    // Unused by other oscillator types but only wastes 8 bytes per adapter.
    WavetableData* wavetable_{nullptr};

    // Additive level normalisation state (updateAdditiveLevel); an empty struct for other types.
    struct AdditiveLevel {
        float tilt{0.0f};      ///< spectral tilt in dB/oct, clamped as the oscillator clamps it
        float inharm{0.0f};    ///< inharmonicity, clamped as the oscillator clamps it
        float tiltForSums{std::numeric_limits<float>::lowest()};  ///< tilt the prefix sums hold
        std::array<float, AdditiveOscillator::kMaxPartials + 1> tiltSqPrefix{};  ///< sum of t_n^2 for n <= i
        float countedF0{-1.0f};    ///< inputs of the cached sounding count
        size_t countedLimit{0};
        float countedInharm{-1.0f};
        size_t sounding{0};        ///< partials below min(Nyquist, 22050 Hz)
        float appliedGain{-1.0f};  ///< amplitude last written to the sounding partials
        size_t appliedSounding{0}; ///< sounding count the amplitudes were last written for
    };
    struct NoAdditiveLevel {};
    std::conditional_t<std::is_same_v<OscT, AdditiveOscillator>, AdditiveLevel, NoAdditiveLevel> additive_{};

    // SpectralFreeze active FFT size and the scratch the reference sine is built in
    // (initSpectralFreeze), both set in prepare(); an empty struct for other types.
    struct SpectralFreezeFrame {
        size_t fftSize{kSpectralFreezeFftSize};
        std::vector<float> sine;
    };
    struct NoSpectralFreezeFrame {};
    std::conditional_t<std::is_same_v<OscT, SpectralFreezeOscillator>, SpectralFreezeFrame, NoSpectralFreezeFrame>
        spectralFreeze_{};

    // Formant vowel and morph offset (applyFormantPosition); an empty struct for other types.
    struct FormantPosition {
        float vowel{0.0f};              ///< selected vowel index, 0 (A) to 4 (U)
        float morph{0.0f};              ///< offset from the vowel, in vowel steps
        float appliedPosition{-1.0f};   ///< position last sent; -1 forces the first send
    };
    struct NoFormantPosition {};
    std::conditional_t<std::is_same_v<OscT, FormantOscillator>, FormantPosition, NoFormantPosition> formant_{};
};

} // namespace Krate::DSP
