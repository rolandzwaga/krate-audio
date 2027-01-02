// ==============================================================================
// Ruinae Plugin - Voice Processing Unit
// ==============================================================================
// Complete per-voice processing unit for the Ruinae chaos/spectral hybrid
// synthesizer. All sub-components are pre-allocated at prepare() time;
// all type-switching methods are real-time safe (zero heap allocation).
//
// Signal flow: OSC A + OSC B -> Mixer -> Filter -> Distortion -> DC Blocker -> TranceGate -> VCA -> Output
//
// Feature: 041-ruinae-voice-architecture
// Reference: specs/041-ruinae-voice-architecture/spec.md
// ==============================================================================

#pragma once

#include "ruinae_types.h"
#include <krate/dsp/systems/selectable_oscillator.h>
#include <krate/dsp/systems/voice_mod_router.h>

// Layer 0
#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/core/pitch_utils.h>

// Layer 1
#include <krate/dsp/primitives/adsr_envelope.h>
#include <krate/dsp/primitives/svf.h>
#include <krate/dsp/primitives/ladder_filter.h>
#include <krate/dsp/primitives/comb_filter.h>
#include <krate/dsp/primitives/dc_blocker.h>
#include <krate/dsp/primitives/lfo.h>
#include <krate/dsp/primitives/smoother.h>
#include <krate/dsp/primitives/reference_latency_pad.h>

// Layer 1 (Distortion primitives)
#include <krate/dsp/primitives/chaos_waveshaper.h>
#include <krate/dsp/primitives/wavefolder.h>

// Layer 2
#include <krate/dsp/processors/formant_filter.h>
#include <krate/dsp/processors/spectral_distortion.h>
#include <krate/dsp/processors/granular_distortion.h>
#include <krate/dsp/processors/ring_modulator.h>
#include <krate/dsp/processors/tape_saturator.h>
#include <krate/dsp/processors/trance_gate.h>
#include <krate/dsp/processors/spectral_morph_filter.h>
#include <krate/dsp/processors/envelope_filter.h>
#include <krate/dsp/processors/self_oscillating_filter.h>

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <memory>
#include <vector>

namespace Krate::DSP {

/// @brief Complete per-voice processing unit for the Ruinae synthesizer.
///
/// All sub-components are pre-allocated at prepare() time. Type-switching
/// methods (setFilterType, setDistortionType, setMixMode) are fully
/// real-time safe with zero heap allocations (SC-004).
///
/// Composes:
/// - 2x SelectableOscillator (OSC A and OSC B), each with 10 pre-allocated types
/// - Dual-mode mixer: CrossfadeMix (linear) or SpectralMorph (FFT-based)
/// - Pre-allocated filters: SVF, LadderFilter, FormantFilter, FeedbackComb
/// - Pre-allocated distortions: ChaosWaveshaper, SpectralDistortion,
///   GranularDistortion, Wavefolder, TapeSaturator
/// - SpectralMorphFilter (always allocated, 1024 FFT)
/// - TranceGate (post-DC blocker, pre-VCA) (FR-016 through FR-019)
/// - DCBlocker (post-distortion)
/// - ADSREnvelope x3 (amplitude, filter, modulation)
/// - LFO for per-voice modulation
/// - VoiceModRouter for per-voice modulation routing
///
/// @par Signal Flow (FR-034)
/// OSC A + OSC B -> Mixer -> Filter -> Distortion -> DC Blocker -> TranceGate -> VCA -> Output
///
/// @par Thread Safety
/// Single-threaded model. All methods called from the audio thread.
///
/// @par Real-Time Safety
/// processBlock() and all setter methods are fully real-time safe (FR-033).
/// prepare() is NOT real-time safe (allocates all sub-components).
class RuinaeVoice {
public:
    // =========================================================================
    // Lifecycle (FR-031, FR-032)
    // =========================================================================

    RuinaeVoice() noexcept = default;
    ~RuinaeVoice() noexcept = default;

    // Non-copyable, movable (SelectableOscillator is non-copyable)
    RuinaeVoice(const RuinaeVoice&) = delete;
    RuinaeVoice& operator=(const RuinaeVoice&) = delete;
    RuinaeVoice(RuinaeVoice&&) noexcept = default;
    RuinaeVoice& operator=(RuinaeVoice&&) noexcept = default;

    /// @brief Initialize all sub-components and allocate scratch buffers (FR-031).
    ///
    /// Pre-allocates ALL oscillator, filter, and distortion types so that
    /// type switching during processing is zero-allocation (SC-004).
    /// This is the only method that may allocate memory.
    /// NOT real-time safe.
    ///
    /// @param sampleRate Sample rate in Hz
    /// @param maxBlockSize Maximum block size in samples
    void prepare(double sampleRate, size_t maxBlockSize) noexcept {
        sampleRate_ = sampleRate;
        maxBlockSize_ = maxBlockSize;

        // Allocate scratch buffers (FR-009)
        oscABuffer_.resize(maxBlockSize, 0.0f);
        oscBBuffer_.resize(maxBlockSize, 0.0f);
        mixBuffer_.resize(maxBlockSize, 0.0f);
        distortionBuffer_.resize(maxBlockSize, 0.0f);
        spectralMorphBuffer_.resize(maxBlockSize, 0.0f);

        // Create shared oscillator resources
        if (!oscResources_.wavetable) {
            oscResources_.wavetable = std::make_unique<WavetableData>();
            generateMipmappedSaw(*oscResources_.wavetable);
        }
        if (!oscResources_.minBlepTable) {
            oscResources_.minBlepTable = std::make_unique<MinBlepTable>();
            oscResources_.minBlepTable->prepare();
        }

        // Shared resource pointers for oscillator adapters
        OscillatorResources sharedRes;
        sharedRes.wavetable = oscResources_.wavetable.get();
        sharedRes.minBlepTable = oscResources_.minBlepTable.get();

        // Initialize oscillators (all 10 types pre-allocated per slot)
        oscA_.prepare(sampleRate, maxBlockSize, &sharedRes);
        oscB_.prepare(sampleRate, maxBlockSize, &sharedRes);
        // The FFT types run rateScaledPow2(1024, fs) points. Their content sits
        // at the frame centre, so the pad brings that half frame to its 44.1 kHz
        // value in ms (BR-046); 0 at 44.1 kHz.
        const size_t fftOscSize = rateScaledPow2(kFftOscSizeAt44k1, sampleRate);
        oscAPad_.prepare(sampleRate, fftOscSize / 2, kFftOscSizeAt44k1 / 2);
        oscBPad_.prepare(sampleRate, fftOscSize / 2, kFftOscSizeAt44k1 / 2);

        // Initialize ALL filter types (pre-allocation for RT safety)
        prepareAllFilters();
        filterFadeLength_ = static_cast<size_t>(
            std::lround(sampleRate * static_cast<double>(kFilterFadeMs) * 0.001));
        filterFadeRemaining_ = 0;

        // Initialize ALL distortion types (pre-allocation for RT safety)
        prepareAllDistortions();

        // Initialize DC blocker
        dcBlocker_.prepare(sampleRate);

        // SpectralMorphFilter: pre-allocated (SC-004), 1024 points at 44.1 kHz
        // scaled to the rate's octave and padded to the 44.1 kHz latency in ms
        // (BR-046).
        spectralMorph_ = std::make_unique<SpectralMorphFilter>();
        spectralMorph_->prepare(sampleRate, rateScaledPow2(kSpectralMorphFftSizeAt44k1, sampleRate));
        // Phases follow the morph like the magnitudes do: position 0 is OSC A, 1 is OSC B.
        // With the filter's default (A's phases throughout) OSC B's partials sounded at
        // OSC A's frequencies.
        spectralMorph_->setPhaseSource(PhaseSource::Blend);
        spectralMorph_->setMorphAmount(mixPosition_);
        spectralMorph_->setSpectralShift(mixShiftSemitones_);
        morphPad_.prepare(sampleRate, spectralMorph_->getLatencySamples(), kSpectralMorphFftSizeAt44k1);
        // Long enough for the VCA to follow both padded spectral stages at once.
        vcaGainDelay_.assign(morphPad_.totalLatencySamples() + distPad_.totalLatencySamples(), 0.0f);

        // Initialize TranceGate (FR-016)
        tranceGate_->prepare(sampleRate);

        // Initialize amplitude envelope (ENV 1)
        ampEnv_.prepare(static_cast<float>(sampleRate));
        ampEnv_.setAttack(10.0f);
        ampEnv_.setDecay(50.0f);
        ampEnv_.setSustain(1.0f);
        ampEnv_.setRelease(100.0f);
        velocityGain_.configure(kVelocityGainSmoothMs, static_cast<float>(sampleRate));
        velocityGain_.snapTo(1.0f);
        // Level and mix smoothers (BR-032, ruling R3), at their targets.
        oscALevelSmoother_.configure(kLevelSmoothMs, static_cast<float>(sampleRate));
        oscBLevelSmoother_.configure(kLevelSmoothMs, static_cast<float>(sampleRate));
        mixPositionSmoother_.configure(kLevelSmoothMs, static_cast<float>(sampleRate));
        snapLevelSmoothers();

        // Initialize filter envelope (ENV 2)
        filterEnv_.prepare(static_cast<float>(sampleRate));
        filterEnv_.setAttack(10.0f);
        filterEnv_.setDecay(200.0f);
        filterEnv_.setSustain(0.0f);
        filterEnv_.setRelease(100.0f);

        // Initialize modulation envelope (ENV 3)
        modEnv_.prepare(static_cast<float>(sampleRate));
        modEnv_.setAttack(10.0f);
        modEnv_.setDecay(200.0f);
        modEnv_.setSustain(0.0f);
        modEnv_.setRelease(100.0f);

        // Initialize per-voice LFO
        voiceLfo_.prepare(sampleRate);

        // Route smoothers run per sample (computeOffsets in processBlock)
        modRouter_.prepare(sampleRate);

        // Reset all state
        ampEnv_.reset();
        filterEnv_.reset();
        modEnv_.reset();
        voiceLfo_.reset();
        resetActiveFilter();
        resetActiveDistortion();
        dcBlocker_.reset();
        if (spectralMorph_) (*spectralMorph_).reset();
        morphPad_.reset();
        clearVcaGainDelay();
        (*tranceGate_).reset();

        noteFrequency_ = 0.0f;
        velocity_ = 0.0f;
        prepared_ = true;
    }

    /// @brief Clear all internal state without deallocation (FR-032).
    ///
    /// After reset(), isActive() returns false and processBlock() produces silence.
    void reset() noexcept {
        oscA_.reset();
        oscB_.reset();
        oscAPad_.reset();
        oscBPad_.reset();
        resetActiveFilter();
        resetActiveDistortion();
        dcBlocker_.reset();
        // The morph filter is left to noteOn(): a reset voice is idle, so its
        // next note resets the filter before it runs again. Its 1024-point FFT
        // state made up 36 of the 40 us 16 voices took to reset at 192 kHz,
        // inside the preset-load callback (R-004).
        clearVcaGainDelay();
        (*tranceGate_).reset();
        ampEnv_.reset();
        filterEnv_.reset();
        modEnv_.reset();
        voiceLfo_.reset();
        modRouter_.resetSmoothing();
        snapLevelSmoothers();
        noteFrequency_ = 0.0f;
        velocity_ = 0.0f;
        noteId_ = -1;
        midiNote_ = -1;
        expressionTuning_ = 0.0f;
        expressionVolume_ = 1.0f;
        expressionBrightness_ = 0.5f;
        portamentoProgress_ = 1.0f;
        portamentoSourceFreq_ = 0.0f;
        portamentoTargetFreq_ = 0.0f;
        retiringToCellTick_ = false;
        noteModulationPending_ = false;
        noteStartsSilent_ = false;
    }

    // =========================================================================
    // Note Control (FR-028, FR-029, FR-030)
    // =========================================================================

    /// @brief Start playing at the given frequency and velocity (FR-028).
    void noteOn(float frequency, float velocity) noexcept {
        // Silently ignore NaN/Inf
        if (detail::isNaN(frequency) || detail::isInf(frequency)) return;
        if (detail::isNaN(velocity) || detail::isInf(velocity)) return;

        noteFrequency_ = (frequency < 0.0f) ? 0.0f : frequency;
        velocity_ = std::clamp(velocity, 0.0f, 1.0f);

        // The new note's modulation is computed at its first rendered sample
        // (startNoteModulation()). A route with Smooth has nothing to glide from
        // when the voice is silent; a sounding voice glides on (RUI-F103).
        noteModulationPending_ = true;
        if (!isActive()) {
            noteStartsSilent_ = true;
            modRouter_.snapSmoothingOnNextCompute();
        }

        // An idle voice has nothing to stay continuous with, so it starts clean:
        // otherwise the filter, distortion, DC blocker and morph FIFO replay the
        // previous note under this note's attack (R-026, R-017). A sounding
        // voice, including a SpectralMorph voice still draining its delayed VCA
        // gain, keeps its state (see the filter snap below).
        if (!isActive()) {
            startOscillators();
            resetActiveFilter();
            // The distortion snaps its smoothers on reset, so it gets the drive
            // before it. A route to the drive adds its offset in
            // startNoteModulation().
            setActiveDistortionDrive(distortionDrive_);
            resetActiveDistortion();
            dcBlocker_.reset();
            if (spectralMorph_) (*spectralMorph_).reset();
            morphPad_.reset();
            clearVcaGainDelay();
            // Nothing to glide from: the levels and the mix start on their
            // targets (BR-032). A sounding voice keeps gliding.
            snapLevelSmoothers();
        }
        // The voice sounds again: it no longer retires at the next tick (R8).
        retiringToCellTick_ = false;

        // Velocity reaches the VCA (R-018). A voice starting from silence takes
        // the new gain at once; a sounding voice retriggers its amp envelope
        // from the current level, so its gain glides there too (no step).
        velocityGain_.setTarget(velocityGainTarget());
        if (!ampEnv_.isActive()) velocityGain_.snapToTarget();

        // Clear stale pitch modulation offsets from previous note
        oscAPitchModSemitones_ = 0.0f;
        oscBPitchModSemitones_ = 0.0f;
        routerRanSinceNoteOn_ = false;

        // Retire any glide left over from the previous note. An interrupted
        // glide (progress < 1.0) would otherwise be resumed by the first
        // processBlock with the OLD source and target, overwriting the frequency
        // just set here. Legato transitions go through glideToFrequency(), not
        // noteOn(), so this does not disturb them.
        portamentoProgress_ = 1.0f;
        portamentoSourceFreq_ = 0.0f;
        portamentoTargetFreq_ = 0.0f;

        // Reset MPE expression fields for new note
        expressionTuning_ = 0.0f;
        expressionVolume_ = 1.0f;
        expressionBrightness_ = 0.5f;

        // Update oscillator frequencies (with per-osc tuning)
        updateOscFrequencies();

        // Snap filter coefficients to new note's cutoff without zeroing state
        // (an idle voice was reset above). The amp envelope retriggers from its current level (not zero), so
        // zeroing the filter's integrators would create an output discontinuity
        // (signal → ~0) that the VCA passes straight through as a click.
        // The TPT SVF is unconditionally stable, so stale resonant energy
        // decays naturally at the new frequency — no reset needed.
        {
            const float keyTrackSemitones = (noteFrequency_ > 0.0f)
                ? filterKeyTrack_ * (frequencyToMidiNote(noteFrequency_) - 60.0f)
                : 0.0f;
            const float maxCutoff = static_cast<float>(sampleRate_) * 0.495f;
            float initialCutoff = filterCutoffHz_ * semitonesToRatio(keyTrackSemitones);
            initialCutoff = std::clamp(initialCutoff, 20.0f, maxCutoff);
            setActiveFilterCutoff(initialCutoff);
        }
        snapActiveFilterToTarget();

        // Gate all envelopes (retrigger from current level)
        ampEnv_.gate(true);
        filterEnv_.gate(true);
        modEnv_.gate(true);

        // Trigger self-oscillating filter if active
        if (filterType_ == RuinaeFilterType::SelfOscillating && filterSelfOsc_) {
            int midiNote = static_cast<int>(std::round(frequencyToMidiNote(noteFrequency_)));
            int vel = static_cast<int>(std::round(velocity_ * 127.0f));
            filterSelfOsc_->noteOn(std::clamp(midiNote, 0, 127), std::clamp(vel, 1, 127));
        }

        // Reset per-voice LFO and TranceGate on note start
        voiceLfo_.reset();
        (*tranceGate_).reset();
    }

    /// @brief Trigger release phase of all envelopes (FR-029).
    void noteOff() noexcept {
        ampEnv_.gate(false);
        filterEnv_.gate(false);
        modEnv_.gate(false);

        if (filterType_ == RuinaeFilterType::SelfOscillating && filterSelfOsc_) {
            filterSelfOsc_->noteOff();
        }
    }

    /// @brief Update oscillator frequencies without retriggering envelopes (FR-030).
    /// Sets the frequency immediately without initiating a portamento ramp.
    /// For legato transitions with glide, use glideToFrequency() instead.
    ///
    /// While a glide runs, this moves its target: the source and the pitch it
    /// stands at move by the same interval, so the pitch wheel acts on a slide
    /// as it does on a held note (RUI-041). The engine calls this before every
    /// piece; the target it already has changes nothing.
    void setFrequency(float hz) noexcept {
        if (detail::isNaN(hz) || detail::isInf(hz)) return;
        float freq = (hz < 0.0f) ? 0.0f : hz;
        if (portamentoProgress_ < 1.0f && portamentoTimeMs_ > 0.0f
            && portamentoTargetFreq_ > 0.0f && freq > 0.0f && freq != portamentoTargetFreq_) {
            const float ratio = freq / portamentoTargetFreq_;
            portamentoSourceFreq_ *= ratio;
            heldGlideFreq_ *= ratio;
            portamentoTargetFreq_ = freq;
        }
        noteFrequency_ = freq;
        updateOscFrequencies();
    }

    /// @brief Initiate a portamento glide from the current frequency to the target (FR-034).
    /// If portamentoTimeMs_ > 0 and the voice already has a frequency, starts a ramp.
    /// Otherwise falls through to an immediate setFrequency().
    /// Used by poly legato noteOn (dispatchPolyLegatoNoteOn) for arp slide steps.
    void glideToFrequency(float hz) noexcept {
        if (detail::isNaN(hz) || detail::isInf(hz)) return;
        float freq = (hz < 0.0f) ? 0.0f : hz;
        if (portamentoTimeMs_ > 0.0f && noteFrequency_ > 0.0f) {
            // Initiate portamento ramp (073-per-step-mods, FR-034)
            portamentoSourceFreq_ = noteFrequency_;
            portamentoTargetFreq_ = freq;
            portamentoProgress_ = 0.0f;
            // The voice sounds the source pitch until the next grid tick
            // advances the glide (processBlock, BR-033).
            heldGlideFreq_ = portamentoSourceFreq_;
        }
        noteFrequency_ = freq;
        updateOscFrequencies();
    }

    /// @brief Set portamento/glide time for legato pitch transitions (FR-034).
    /// @param ms Duration in milliseconds. 0 = instant (no glide).
    void setPortamentoTime(float ms) noexcept {
        portamentoTimeMs_ = std::max(0.0f, ms);
    }

    /// @brief Check if the voice is producing audio (FR-021).
    ///
    /// While the VCA follows a spectral stage (SpectralMorph mode, Spectral
    /// distortion engaged) the voice stays active after its amp envelope ends
    /// until the delayed VCA gain has played out (R-017, BR-046).
    [[nodiscard]] bool isActive() const noexcept {
        return ampEnv_.isActive() || vcaGainDelayPending_ > 0;
    }

    /// @brief Whether the voice still renders: it is active, or it ended and
    /// runs on to the engine's next mod-cell tick (BR-246, ruling R8), so the
    /// state it freezes in is a function of absolute time, not of where the
    /// host cut its blocks.
    [[nodiscard]] bool needsRender() const noexcept {
        return isActive() || retiringToCellTick_;
    }

    /// @brief The engine's mod-cell tick: a voice that ended stops rendering.
    void retireAtCellTick() noexcept { retiringToCellTick_ = false; }

    // =========================================================================
    // Processing (FR-033, FR-034)
    // =========================================================================

    /// @brief Generate a block of samples (FR-033).
    ///
    /// Signal flow (FR-034):
    /// 1. Generate OSC A -> oscABuffer_
    /// 2. Generate OSC B -> oscBBuffer_
    /// 3. Mix (crossfade or spectral morph) -> mixBuffer_
    /// 4. Filter with per-sample envelope modulation -> mixBuffer_
    /// 5. Distortion -> mixBuffer_
    /// 6. DC Blocker -> per-sample
    /// 7. TranceGate -> per-sample (if enabled)
    /// 8. VCA (amplitude envelope) -> output
    /// 9. NaN/Inf flush -> output
    ///
    /// Real-time safe: no allocation, no exceptions, no blocking.
    ///
    /// Every call is one grid interval: the voice's block-rate values update
    /// at its start. For a caller that runs no grid (the voice unit tests).
    void processBlock(float* output, size_t numSamples) noexcept {
        processBlock(output, numSamples, 0, numSamples);
    }

    /// @brief Generate a block of samples that lies inside one interval of the
    /// caller's control grid (BR-033).
    ///
    /// @p gridPhase is the phase of the call's first sample in a grid of
    /// @p gridSamples samples; a call never crosses a grid boundary. The
    /// block-rate values (OSC A/B pitch, distortion drive and trance-gate depth
    /// offsets, the Spectral Morph inputs, the Poly glide pitch) update only
    /// in a call that starts on a tick (gridPhase == 0), from the router's
    /// value at the last sample before the tick, and hold for the interval.
    /// So where the host cuts its blocks changes nothing.
    void processBlock(float* output, size_t numSamples, size_t gridPhase,
                      size_t gridSamples) noexcept {
        assert(gridPhase + numSamples <= gridSamples);
        if (!prepared_ || output == nullptr || numSamples == 0) {
            if (output != nullptr) {
                std::fill(output, output + numSamples, 0.0f);
            }
            return;
        }

        // Clamp to max block size to prevent buffer overruns
        numSamples = std::min(numSamples, maxBlockSize_);

        // Early-out when the voice is inactive and has retired (R8)
        if (!needsRender()) {
            std::fill(output, output + numSamples, 0.0f);
            return;
        }

        if (noteModulationPending_) startNoteModulation();

        const bool atTick = gridPhase == 0;
        bool oscFrequenciesStale = false;

        // A grid tick takes the block-rate values from the router: its offsets
        // are those of the last sample computed, the end of the previous
        // interval. Until the new note's first sample, OSC pitch keeps the zero
        // noteOn() set rather than the previous note's last offset.
        if (atTick) {
            if (routerRanSinceNoteOn_) {
                const float newOscAPitchMod =
                    modRouter_.getOffset(VoiceModDest::OscAPitch)
                    * modDestScales_[static_cast<size_t>(VoiceModDest::OscAPitch)];
                const float newOscBPitchMod =
                    modRouter_.getOffset(VoiceModDest::OscBPitch)
                    * modDestScales_[static_cast<size_t>(VoiceModDest::OscBPitch)];
                if (newOscAPitchMod != oscAPitchModSemitones_
                    || newOscBPitchMod != oscBPitchModSemitones_) {
                    oscAPitchModSemitones_ = newOscAPitchMod;
                    oscBPitchModSemitones_ = newOscBPitchMod;
                    oscFrequenciesStale = true;
                }
            }
            takeHeldOffsets();
            // The Spectral Morph input levels: the smoothers where they are now.
            heldSpectralOscALevelBase_ = oscALevelSmoother_.getCurrentValue();
            heldSpectralOscBLevelBase_ = oscBLevelSmoother_.getCurrentValue();
        }

        // Per-voice portamento ramp (073-per-step-mods, FR-034)
        // The glide advances by whole grid intervals: a tick advances it
        // across the interval and the interval renders at the frequency it
        // ends on. Every call of a running glide sets that held frequency, so
        // it also overrides the note's target pitch the engine sets before
        // each piece.
        if (portamentoProgress_ < 1.0f && portamentoTimeMs_ > 0.0f
            && portamentoSourceFreq_ > 0.0f && portamentoTargetFreq_ > 0.0f) {
            if (atTick) {
                const float portaIncrement = static_cast<float>(gridSamples)
                    / (portamentoTimeMs_ * 0.001f * static_cast<float>(sampleRate_));
                portamentoProgress_ = std::min(portamentoProgress_ + portaIncrement, 1.0f);
                // Exponential interpolation for perceptually linear pitch glide
                heldGlideFreq_ = portamentoSourceFreq_
                    * std::pow(portamentoTargetFreq_ / portamentoSourceFreq_,
                               portamentoProgress_);
            }
            noteFrequency_ = heldGlideFreq_;
            oscFrequenciesStale = true;
        }
        if (oscFrequenciesStale) updateOscFrequencies();

        // Step 1: Generate OSC A
        oscA_.processBlock(oscABuffer_.data(), numSamples);
        if (isFftOscType(oscA_.getActiveType())) oscAPad_.processMono(oscABuffer_.data(), numSamples);

        // Step 2: Generate OSC B
        oscB_.processBlock(oscBBuffer_.data(), numSamples);
        if (isFftOscType(oscB_.getActiveType())) oscBPad_.processMono(oscBBuffer_.data(), numSamples);

        // Step 3: Mix oscillators (FR-006, FR-007)
        bool crossfadePerSample = false;
        if (mixMode_ == MixMode::SpectralMorph && spectralMorph_) {
            // Apply the OSC levels to the morph INPUTS. The per-sample loop below
            // that normally does this is gated to CrossfadeMix, so without this
            // the level knobs and the OscALevel/OscBLevel modulation
            // destinations had no effect in this mode. Scaling the morphed
            // output instead would be a single gain and could not express the
            // A-vs-B balance.
            //
            // spectralMorph_ is block-based, so OscLevel modulation is block-rate
            // in this mode: the offset is the one the last grid tick took.
            // The level bases are the smoothed levels the grid tick took (BR-032).
            const float blockOscALevel = std::clamp(
                heldSpectralOscALevelBase_ + heldSpectralOscALevel_, 0.0f, 1.0f);
            const float blockOscBLevel = std::clamp(
                heldSpectralOscBLevelBase_ + heldSpectralOscBLevel_, 0.0f, 1.0f);

            if (blockOscALevel != 1.0f) {
                for (size_t i = 0; i < numSamples; ++i) oscABuffer_[i] *= blockOscALevel;
            }
            if (blockOscBLevel != 1.0f) {
                for (size_t i = 0; i < numSamples; ++i) oscBBuffer_[i] *= blockOscBLevel;
            }

            // Per-voice MorphPosition modulation (R-023): block-rate, the offset
            // the last grid tick took, like the OscLevel offsets above.
            // The per-sample crossfade path that applies it is CrossfadeMix only.
            // The morph base is the target: the morph filter glides its
            // amount with its own smoother, at frame rate.
            applySpectralMorphAmount();

            // Per-voice SpectralTilt modulation (R-025): the same block-rate
            // scheme. Applied here, before the frames run, on top of the base
            // tilt; setMixTilt() only stores the base, so the engine's
            // per-sub-block base forward cannot discard the offset.
            applySpectralTilt();

            // SpectralMorph mode: FFT-based spectral interpolation (FR-006)
            spectralMorph_->processBlock(oscABuffer_.data(), oscBBuffer_.data(),
                                         spectralMorphBuffer_.data(), numSamples);
            morphPad_.processMono(spectralMorphBuffer_.data(), numSamples);
            std::copy(spectralMorphBuffer_.data(),
                      spectralMorphBuffer_.data() + numSamples,
                      mixBuffer_.data());
        } else {
            // CrossfadeMix mode: linear crossfade (FR-007)
            // Explicit branches at extremes avoid FMA contraction issues on ARM
            // where fma(oscA, 0.0f, oscB) can leak NaN/Inf from the zero-weighted osc.
            // While the mix position glides, the per-sample loop below
            // crossfades each sample at its own position (BR-032).
            if (mixPositionSmoother_.isComplete()) {
                mixPositionSmoother_.snapToTarget();
                const float mixPosition = std::clamp(
                    mixPositionSmoother_.getCurrentValue() + mixPositionModOffset_, 0.0f, 1.0f);
                if (mixPosition <= 0.0f) {
                    std::copy(oscABuffer_.data(), oscABuffer_.data() + numSamples,
                              mixBuffer_.data());
                } else if (mixPosition >= 1.0f) {
                    std::copy(oscBBuffer_.data(), oscBBuffer_.data() + numSamples,
                              mixBuffer_.data());
                } else {
                    const float mixA = 1.0f - mixPosition;
                    const float mixB = mixPosition;
                    for (size_t i = 0; i < numSamples; ++i) {
                        mixBuffer_[i] = oscABuffer_[i] * mixA + oscBBuffer_[i] * mixB;
                    }
                }
            } else {
                crossfadePerSample = true;
            }
        }

        // Step 4: Compute per-block modulation offsets (FR-024 through FR-027)
        const float keyTrackValue = (noteFrequency_ > 0.0f)
            ? (frequencyToMidiNote(noteFrequency_) - 60.0f) / 60.0f
            : 0.0f;

        // Step 4a: Filter with per-sample envelope modulation + modulation routing
        const float maxCutoff = static_cast<float>(sampleRate_) * 0.495f;
        const float keyTrackSemitones = (noteFrequency_ > 0.0f)
            ? filterKeyTrack_ * (frequencyToMidiNote(noteFrequency_) - 60.0f)
            : 0.0f;

        for (size_t i = 0; i < numSamples; ++i) {
            // Advance envelopes
            const float filterEnvVal = filterEnv_.process();
            const float modEnvVal = modEnv_.process();
            const float ampEnvVal = ampEnv_.process();

            // Advance LFO
            const float lfoVal = voiceLfo_.process();

            // Compute modulation offsets (FR-024 through FR-027)
            modRouter_.computeOffsets(
                ampEnvVal,
                filterEnvVal,
                modEnvVal,
                lfoVal,
                heldGateValue_,
                velocity_,
                keyTrackValue,
                aftertouch_
            );

            // Get scaled modulation offsets for each destination
            const float cutoffModSemitones =
                modRouter_.getOffset(VoiceModDest::FilterCutoff)
                * modDestScales_[static_cast<size_t>(VoiceModDest::FilterCutoff)];

            const float morphModOffset =
                modRouter_.getOffset(VoiceModDest::MorphPosition)
                * modDestScales_[static_cast<size_t>(VoiceModDest::MorphPosition)];

            // Apply FilterResonance modulation
            const float resonanceModOffset =
                modRouter_.getOffset(VoiceModDest::FilterResonance)
                * modDestScales_[static_cast<size_t>(VoiceModDest::FilterResonance)];

            // Apply OscALevel/OscBLevel modulation (042-ext-modulation-system FR-004)
            const float oscALevelOffset =
                modRouter_.getOffset(VoiceModDest::OscALevel)
                * modDestScales_[static_cast<size_t>(VoiceModDest::OscALevel)];
            const float oscBLevelOffset =
                modRouter_.getOffset(VoiceModDest::OscBLevel)
                * modDestScales_[static_cast<size_t>(VoiceModDest::OscBLevel)];
            // The level and mix smoothers advance once per sample in every
            // mode (BR-032); Spectral Morph reads them at the grid tick.
            const float oscALevel = oscALevelSmoother_.process();
            const float oscBLevel = oscBLevelSmoother_.process();
            const float mixPosition = std::clamp(
                mixPositionSmoother_.process() + mixPositionModOffset_, 0.0f, 1.0f);
            if (crossfadePerSample) {
                // The crossfade of Step 3 at this sample's position, with its
                // exact branches at the extremes.
                if (mixPosition <= 0.0f) {
                    mixBuffer_[i] = oscABuffer_[i];
                } else if (mixPosition >= 1.0f) {
                    mixBuffer_[i] = oscBBuffer_[i];
                } else {
                    mixBuffer_[i] = oscABuffer_[i] * (1.0f - mixPosition)
                                  + oscBBuffer_[i] * mixPosition;
                }
            }

            const float effectiveOscALevel = std::clamp(oscALevel + oscALevelOffset, 0.0f, 1.0f);
            const float effectiveOscBLevel = std::clamp(oscBLevel + oscBLevelOffset, 0.0f, 1.0f);

            const float oscASample = oscABuffer_[i] * effectiveOscALevel;
            const float oscBSample = oscBBuffer_[i] * effectiveOscBLevel;

            // Apply morph position modulation (FR-026) with OscLevel-scaled samples
            if (mixMode_ == MixMode::CrossfadeMix &&
                (morphModOffset != 0.0f || effectiveOscALevel != 1.0f || effectiveOscBLevel != 1.0f)) {
                const float modulatedMix = std::clamp(mixPosition + morphModOffset, 0.0f, 1.0f);
                mixBuffer_[i] = oscASample * (1.0f - modulatedMix)
                              + oscBSample * modulatedMix;
            }

            // Compute per-sample cutoff modulation (FR-011)
            // MPE brightness: map 0-1 to ±48 semitones from center (0.5)
            const float brightnessOffset = (expressionBrightness_ - 0.5f) * 96.0f;
            const float totalSemitones = filterEnvAmount_ * filterEnvVal
                                       + keyTrackSemitones
                                       + cutoffModSemitones
                                       + brightnessOffset;
            float effectiveCutoff = filterCutoffHz_ * semitonesToRatio(totalSemitones);
            effectiveCutoff = std::clamp(effectiveCutoff, 20.0f, maxCutoff);

            // Update filter cutoff and process sample
            setActiveFilterCutoff(effectiveCutoff);

            // Apply filter resonance modulation
            if (resonanceModOffset != 0.0f) {
                const float effectiveResonance = std::clamp(
                    filterResonance_ + resonanceModOffset, 0.1f, 30.0f);
                setActiveFilterResonance(effectiveResonance);
            }

            mixBuffer_[i] = processActiveFilter(mixBuffer_[i]);

            // Store amp envelope value for VCA stage below
            output[i] = ampEnvVal;
        }

        routerRanSinceNoteOn_ = true;

        // Apply DistortionDrive modulation at block rate: the offset the last
        // grid tick took, over the base drive, in every call. Also a zero
        // offset: skipping it left the previous offset standing until the
        // processor's next per-call base write, so the drive depended on where
        // the host cut its blocks. base + 0 is what that write sets.
        setActiveDistortionDrive(std::clamp(
            distortionDrive_ + heldDriveOffset_, 0.0f, 1.0f));

        // Apply TranceGateDepth modulation at block rate, likewise
        tranceGate_->setDepth(std::clamp(
            tranceGateDepth_ + heldGateDepthOffset_, 0.0f, 1.0f));

        // Step 5: Distortion (FR-013 through FR-015)
        if (distortionType_ != RuinaeDistortionType::Clean && distortionMix_ > 0.0f) {
            const bool spectral = distortionType_ == RuinaeDistortionType::SpectralDistortion;
            // Below kDistortionFadeInDrive the drive also fades the type in from the dry
            // signal, so drive 0 passes the voice unchanged for every type (R-019); from
            // there up each type's own drive law applies unchanged.
            const float fadeIn = activeDistortionDrive_ >= kDistortionFadeInDrive
                ? 1.0f
                : activeDistortionDrive_ / kDistortionFadeInDrive;
            const float wet = distortionMix_ * fadeIn;
            if (wet >= 1.0f) {
                if (spectral) {
                    // Keep the dry delay line in step with the STFT's own history.
                    delaySpectralDry(mixBuffer_.data(), nullptr, numSamples);
                }
                processActiveDistortionBlock(mixBuffer_.data(), numSamples);
                if (spectral) distPad_.processMono(mixBuffer_.data(), numSamples);
            } else {
                // Wet/dry blend: save dry, process wet, mix
                if (spectral) {
                    // SpectralDistortion's padded output is distPad_.totalLatencySamples()
                    // late (R-024, BR-046): delay the dry copy by the same amount so the
                    // blend is time-aligned.
                    delaySpectralDry(mixBuffer_.data(), distortionBuffer_.data(), numSamples);
                } else {
                    std::copy(mixBuffer_.data(), mixBuffer_.data() + numSamples,
                              distortionBuffer_.data());
                }
                processActiveDistortionBlock(mixBuffer_.data(), numSamples);
                if (spectral) distPad_.processMono(mixBuffer_.data(), numSamples);
                const float dry = 1.0f - wet;
                for (size_t s = 0; s < numSamples; ++s) {
                    mixBuffer_[s] = mixBuffer_[s] * wet + distortionBuffer_[s] * dry;
                }
            }
        } else if (distortionType_ == RuinaeDistortionType::SpectralDistortion) {
            // At mix 0 the stage rests, but its dry delay line runs on: the dry
            // part must be there when the mix rises again (RUI-039).
            delaySpectralDry(mixBuffer_.data(), nullptr, numSamples);
        }

        // Step 6-8: DC Blocker + TranceGate + VCA per sample.
        // The spectral stages delay the oscillator mix: the morph by its padded
        // latency in SpectralMorph mode, Spectral distortion by its padded
        // latency while its mix is above 0 (the dry half is delayed alike). The
        // VCA reads its gain from that long ago (R-017, BR-046). The delay line
        // is written in every mode, so a mode switch on a sounding voice finds
        // the recent gain history.
        size_t vcaDelay = 0;
        if (mixMode_ == MixMode::SpectralMorph && spectralMorph_) {
            vcaDelay += morphPad_.totalLatencySamples();
        }
        if (distortionType_ == RuinaeDistortionType::SpectralDistortion && distortionMix_ > 0.0f) {
            vcaDelay += distPad_.totalLatencySamples();
        }
        for (size_t i = 0; i < numSamples; ++i) {
            // DC blocking (post-distortion)
            float sample = dcBlocker_.process(mixBuffer_[i]);

            // TranceGate (FR-016 through FR-019)
            if (tranceGateEnabled_) {
                sample = tranceGate_->process(sample);
            }

            // Apply amplitude envelope (VCA) (FR-020) with MPE expression volume
            // and the note velocity (R-018)
            const float ampLevel = output[i] * expressionVolume_ * velocityGain_.process();
            output[i] = sample * delayVcaGain(ampLevel, vcaDelay);

            // NaN/Inf safety flush (FR-036)
            if (detail::isNaN(output[i]) || detail::isInf(output[i])) {
                output[i] = 0.0f;
            }
            output[i] = detail::flushDenormal(output[i]);
        }

        // A voice that ended renders on until the engine's next mod-cell tick
        // retires it (BR-246, R8).
        retiringToCellTick_ = !isActive();
    }

    // =========================================================================
    // Oscillator Configuration (FR-001 through FR-005)
    // =========================================================================

    /// @brief Set OSC A oscillator type (SC-004: zero allocations).
    void setOscAType(OscType type) noexcept {
        const OscType before = oscA_.getActiveType();
        oscA_.setType(type);
        // No stale FFT-oscillator samples cross a type change (BR-046).
        if (oscA_.getActiveType() != before) {
            oscAPad_.reset();
            if (spectralMorph_) spectralMorph_->sourceWaveformChanged();
        }
    }

    /// @brief Set OSC B oscillator type (SC-004: zero allocations).
    void setOscBType(OscType type) noexcept {
        const OscType before = oscB_.getActiveType();
        oscB_.setType(type);
        if (oscB_.getActiveType() != before) {
            oscBPad_.reset();
            if (spectralMorph_) spectralMorph_->sourceWaveformChanged();
        }
    }

    /// @brief Set a type-specific parameter on OSC A (068-osc-type-params FR-009).
    ///
    /// Forwards directly to the active oscillator slot via the OscillatorSlot
    /// virtual interface. Unrecognized OscParam values are silently discarded
    /// by the adapter (FR-001).
    void setOscAParam(OscParam param, float value) noexcept {
        oscA_.setParam(param, value);
        reportWaveformChange(oscAWaveforms_, param, value);
    }

    /// @brief Set a type-specific parameter on OSC B (068-osc-type-params FR-009).
    void setOscBParam(OscParam param, float value) noexcept {
        oscB_.setParam(param, value);
        reportWaveformChange(oscBWaveforms_, param, value);
    }

    /// @brief T9.33 test seam: the seed of both oscillators' Noise slots.
    void setNoiseSeedForTest(uint32_t seed) noexcept {
        oscA_.setNoiseSeedForTest(seed);
        oscB_.setNoiseSeedForTest(seed);
    }

    /// @brief Set the phase, in cycles [0, 1], at which OSC A starts a note (RUI-022).
    /// Takes effect at the next noteOn() of a silent voice; a sounding one does not jump.
    void setOscAStartPhase(float cycles) noexcept { oscAStartPhase_ = cycles; }

    /// @brief Set the phase, in cycles [0, 1], at which OSC B starts a note (RUI-022).
    void setOscBStartPhase(float cycles) noexcept { oscBStartPhase_ = cycles; }

    /// @brief Set OSC A coarse tuning in semitones [-48, +48].
    void setOscATuneSemitones(float semitones) noexcept {
        if (detail::isNaN(semitones) || detail::isInf(semitones)) return;
        oscATuneSemitones_ = std::clamp(semitones, -48.0f, 48.0f);
        updateOscFrequencies();
    }

    /// @brief Set OSC A fine tuning in cents [-100, +100].
    void setOscAFineCents(float cents) noexcept {
        if (detail::isNaN(cents) || detail::isInf(cents)) return;
        oscAFineCents_ = std::clamp(cents, -100.0f, 100.0f);
        updateOscFrequencies();
    }

    /// @brief Set OSC A output level [0.0, 1.0].
    void setOscALevel(float level) noexcept {
        if (detail::isNaN(level) || detail::isInf(level)) return;
        oscALevel_ = std::clamp(level, 0.0f, 1.0f);
        oscALevelSmoother_.setTarget(oscALevel_);
    }

    /// @brief Set OSC B coarse tuning in semitones [-48, +48].
    void setOscBTuneSemitones(float semitones) noexcept {
        if (detail::isNaN(semitones) || detail::isInf(semitones)) return;
        oscBTuneSemitones_ = std::clamp(semitones, -48.0f, 48.0f);
        updateOscFrequencies();
    }

    /// @brief Set OSC B fine tuning in cents [-100, +100].
    void setOscBFineCents(float cents) noexcept {
        if (detail::isNaN(cents) || detail::isInf(cents)) return;
        oscBFineCents_ = std::clamp(cents, -100.0f, 100.0f);
        updateOscFrequencies();
    }

    /// @brief Set OSC B output level [0.0, 1.0].
    void setOscBLevel(float level) noexcept {
        if (detail::isNaN(level) || detail::isInf(level)) return;
        oscBLevel_ = std::clamp(level, 0.0f, 1.0f);
        oscBLevelSmoother_.setTarget(oscBLevel_);
    }

    // =========================================================================
    // Mixer Configuration (FR-006, FR-007)
    // =========================================================================

    /// @brief Set the mixer mode (CrossfadeMix or SpectralMorph).
    ///
    /// Real-time safe: SpectralMorphFilter is always pre-allocated (SC-004).
    void setMixMode(MixMode mode) noexcept {
        // A voice whose envelope has ended must not come back to drain gain
        // left in the delay line by the other mode.
        if (mode != mixMode_ && !ampEnv_.isActive()) vcaGainDelayPending_ = 0;
        // The morph filter did not run in the other mode: on a sounding voice
        // it would play what it held then (RUI-040). noteOn() resets an idle one.
        if (mode != mixMode_ && mode == MixMode::SpectralMorph && ampEnv_.isActive()) {
            if (spectralMorph_) (*spectralMorph_).reset();
            morphPad_.reset();
        }
        mixMode_ = mode;
    }

    /// @brief Set the mix position between OSC A and OSC B.
    ///
    /// 0.0 = OSC A only, 1.0 = OSC B only, 0.5 = equal blend.
    /// The crossfade glides the base per sample (BR-032). The morph filter
    /// takes the target: it glides its amount itself, and its reset() at an
    /// idle note-on snaps to the amount stored here.
    void setMixPosition(float mix) noexcept {
        if (detail::isNaN(mix) || detail::isInf(mix)) return;
        mixPosition_ = std::clamp(mix, 0.0f, 1.0f);
        mixPositionSmoother_.setTarget(mixPosition_);
        if (spectralMorph_) spectralMorph_->setMorphAmount(mixPosition_);
    }

    /// The engine's AllVoice MorphPosition offset, added to the base (clamped
    /// to [0, 1]) before the per-voice route offset (BR-032).
    void setMixPositionModOffset(float offset) noexcept {
        if (detail::isNaN(offset) || detail::isInf(offset)) return;
        mixPositionModOffset_ = offset;
        if (spectralMorph_) {
            spectralMorph_->setMorphAmount(std::clamp(mixPosition_ + offset, 0.0f, 1.0f));
        }
    }

    /// @brief Set the spectral tilt (brightness control) for SpectralMorph mode.
    ///
    /// Range: -12.0 to +12.0 dB/octave. Pivot at 1 kHz.
    /// Stores the base only: processBlock() applies base + the per-voice
    /// SpectralTilt offset to the morph filter before each block (R-025).
    void setMixTilt(float tiltDb) noexcept {
        if (detail::isNaN(tiltDb) || detail::isInf(tiltDb)) return;
        mixTilt_ = std::clamp(tiltDb, -12.0f, 12.0f);
    }

    /// @brief Set the spectral shift for SpectralMorph mode from the knob's
    /// normalized value: 0 = -24 st, 0.5 = no shift, 1 = +24 st.
    void setMixShift(float normalized) noexcept {
        if (detail::isNaN(normalized) || detail::isInf(normalized)) return;
        mixShiftSemitones_ = (std::clamp(normalized, 0.0f, 1.0f) * 2.0f - 1.0f) * 24.0f;
        if (spectralMorph_) spectralMorph_->setSpectralShift(mixShiftSemitones_);
    }

    // =========================================================================
    // Filter Configuration (FR-010, FR-011, FR-012)
    // =========================================================================

    /// @brief Set the filter type (FR-010, SC-004: zero allocations).
    ///
    /// Switches between pre-allocated filter instances. All filter types are
    /// alive simultaneously; only the active one is processed, except during
    /// the kFilterFadeMs crossfade that follows a type change on a sounding
    /// voice (R-152): the incoming filter is reset, then both run and the
    /// output blends linearly from the old filter to the new one. The SVF
    /// types share one instance, so a switch between two of them stays a mode
    /// change on the running filter. An idle voice switches at once.
    void setFilterType(RuinaeFilterType type) noexcept {
        if (type == filterType_) {
            // Same type — for SVF modes we still need to update the mode
            updateSvfMode(type);
            return;
        }

        const RuinaeFilterType previous = filterType_;
        const bool fading = filterFadeRemaining_ > 0;
        filterType_ = type;

        // Update SVF mode if switching between SVF variants
        updateSvfMode(type);

        if (sharesFilterInstance(type, previous)) {
            // SVF -> SVF: same instance, mode change only. A running fade
            // continues against its outgoing filter.
            setActiveFilterCutoff(filterCutoffHz_);
            setActiveFilterResonance(filterResonance_);
            return;
        }

        if (fading && sharesFilterInstance(type, prevFilterType_)) {
            // Back to the filter that is still fading out: reverse the fade.
            prevFilterType_ = previous;
            filterFadeRemaining_ = filterFadeLength_ - filterFadeRemaining_;
            setActiveFilterCutoff(filterCutoffHz_);
            setActiveFilterResonance(filterResonance_);
            return;
        }

        // A third type during a fade: keep the filter that carries more of the
        // output as the outgoing one and drop the other.
        const bool keepFadingOut = fading && filterFadeRemaining_ * 2 > filterFadeLength_;
        prevFilterType_ = keepFadingOut ? prevFilterType_ : previous;
        filterFadeRemaining_ = ampEnv_.isActive() ? filterFadeLength_ : 0;

        // Apply current cutoff/resonance to the incoming filter, then clear its
        // state left from the last time it ran (reset also snaps smoothers to
        // the targets just set).
        setActiveFilterCutoff(filterCutoffHz_);
        setActiveFilterResonance(filterResonance_);
        resetFilter(type);
    }

    /// @brief Set the base filter cutoff frequency in Hz.
    ///
    /// Only stores the base: processBlock writes the effective cutoff (base
    /// plus envelope, key track and modulation) before every filtered sample,
    /// and noteOn writes the note's initial cutoff. Writing the bare base here
    /// as well gave the filter two alternating writers (R-008).
    void setFilterCutoff(float hz) noexcept {
        if (detail::isNaN(hz) || detail::isInf(hz)) return;
        filterCutoffHz_ = std::clamp(hz, 20.0f, 20000.0f);
    }

    /// @brief Set the filter resonance Q factor.
    void setFilterResonance(float q) noexcept {
        if (detail::isNaN(q) || detail::isInf(q)) return;
        filterResonance_ = std::clamp(q, 0.1f, 30.0f);
        setActiveFilterResonance(filterResonance_);
    }

    /// @brief Set the filter envelope modulation amount in semitones.
    void setFilterEnvAmount(float semitones) noexcept {
        if (detail::isNaN(semitones) || detail::isInf(semitones)) return;
        filterEnvAmount_ = std::clamp(semitones, -96.0f, 96.0f);
    }

    /// @brief Set the filter key tracking amount (0.0 to 1.0).
    void setFilterKeyTrack(float amount) noexcept {
        if (detail::isNaN(amount) || detail::isInf(amount)) return;
        filterKeyTrack_ = std::clamp(amount, 0.0f, 1.0f);
    }

    /// @brief Set ladder filter slope (1-4 poles = 6-24 dB/oct).
    void setFilterLadderSlope(int poles) noexcept {
        if (filterLadder_) filterLadder_->setSlope(std::clamp(poles, 1, 4));
    }

    /// @brief Set ladder filter drive (0-24 dB).
    void setFilterLadderDrive(float db) noexcept {
        if (detail::isNaN(db) || detail::isInf(db)) return;
        if (filterLadder_) filterLadder_->setDrive(std::clamp(db, 0.0f, 24.0f));
    }

    /// @brief Set formant filter vowel morph position (0-4: A,E,I,O,U).
    void setFilterFormantMorph(float position) noexcept {
        if (detail::isNaN(position) || detail::isInf(position)) return;
        if (filterFormant_) filterFormant_->setVowelMorph(std::clamp(position, 0.0f, 4.0f));
    }

    /// @brief Set formant filter gender (-1 male, 0 neutral, +1 female).
    void setFilterFormantGender(float amount) noexcept {
        if (detail::isNaN(amount) || detail::isInf(amount)) return;
        if (filterFormant_) filterFormant_->setGender(std::clamp(amount, -1.0f, 1.0f));
    }

    /// @brief Set comb filter damping (0 bright, 1 dark).
    void setFilterCombDamping(float amount) noexcept {
        if (detail::isNaN(amount) || detail::isInf(amount)) return;
        if (filterComb_) filterComb_->setDamping(std::clamp(amount, 0.0f, 1.0f));
    }

    /// @brief Set SVF slope (1=12dB single stage, 2=24dB cascaded).
    void setFilterSvfSlope(int stages) noexcept {
        const int previous = svfSlopeStages_;
        svfSlopeStages_ = std::clamp(stages, 1, 2);

        // Stage 2's cutoff is only tracked while it is in use, so bring it up to
        // date on the transition rather than relying on the next per-sample
        // update alone.
        if (previous < 2 && svfSlopeStages_ >= 2) {
            filterSvf2_.setCutoff(filterCutoffHz_);
        }
    }

    /// @brief Set SVF drive (0-24 dB post-filter soft clipping).
    void setFilterSvfDrive(float db) noexcept {
        if (detail::isNaN(db) || detail::isInf(db)) return;
        svfDriveDb_ = std::clamp(db, 0.0f, 24.0f);
    }

    /// @brief Set SVF gain for Peak/Shelf modes (-24 to +24 dB).
    void setFilterSvfGain(float db) noexcept {
        if (detail::isNaN(db) || detail::isInf(db)) return;
        svfGainDb_ = std::clamp(db, -24.0f, 24.0f);
        filterSvf_.setGain(svfGainDb_);
        filterSvf2_.setGain(svfGainDb_);
    }

    // --- Envelope filter setters ---

    /// @brief Set envelope filter sub-type (0=LP, 1=BP, 2=HP).
    void setFilterEnvSubType(int type) noexcept {
        if (!filterEnvFilter_) return;
        static constexpr EnvelopeFilter::FilterType types[] = {
            EnvelopeFilter::FilterType::Lowpass,
            EnvelopeFilter::FilterType::Bandpass,
            EnvelopeFilter::FilterType::Highpass
        };
        filterEnvFilter_->setFilterType(types[std::clamp(type, 0, 2)]);
    }

    /// @brief Set envelope filter sensitivity (-24 to +24 dB).
    void setFilterEnvSensitivity(float db) noexcept {
        if (detail::isNaN(db) || detail::isInf(db)) return;
        if (filterEnvFilter_) filterEnvFilter_->setSensitivity(std::clamp(db, -24.0f, 24.0f));
    }

    /// @brief Set envelope filter depth (0-1).
    void setFilterEnvDepth(float amount) noexcept {
        if (detail::isNaN(amount) || detail::isInf(amount)) return;
        if (filterEnvFilter_) filterEnvFilter_->setDepth(std::clamp(amount, 0.0f, 1.0f));
    }

    /// @brief Set envelope filter attack time in ms.
    void setFilterEnvAttack(float ms) noexcept {
        if (detail::isNaN(ms) || detail::isInf(ms)) return;
        if (filterEnvFilter_) filterEnvFilter_->setAttack(std::clamp(ms, 0.1f, 500.0f));
    }

    /// @brief Set envelope filter release time in ms.
    void setFilterEnvRelease(float ms) noexcept {
        if (detail::isNaN(ms) || detail::isInf(ms)) return;
        if (filterEnvFilter_) filterEnvFilter_->setRelease(std::clamp(ms, 1.0f, 5000.0f));
    }

    /// @brief Set envelope filter direction (0=Up, 1=Down).
    void setFilterEnvDirection(int dir) noexcept {
        if (!filterEnvFilter_) return;
        filterEnvFilter_->setDirection(dir == 0
            ? EnvelopeFilter::Direction::Up
            : EnvelopeFilter::Direction::Down);
    }

    // --- Self-oscillating filter setters ---

    /// @brief Set self-oscillating filter glide time in ms.
    void setFilterSelfOscGlide(float ms) noexcept {
        if (detail::isNaN(ms) || detail::isInf(ms)) return;
        if (filterSelfOsc_) filterSelfOsc_->setGlide(std::clamp(ms, 0.0f, 5000.0f));
    }

    /// @brief Set self-oscillating filter external input mix (0=pure osc, 1=external only).
    void setFilterSelfOscExtMix(float mix) noexcept {
        if (detail::isNaN(mix) || detail::isInf(mix)) return;
        if (filterSelfOsc_) filterSelfOsc_->setExternalMix(std::clamp(mix, 0.0f, 1.0f));
    }

    /// @brief Set self-oscillating filter wave shape (0=clean, 1=saturated).
    void setFilterSelfOscShape(float amount) noexcept {
        if (detail::isNaN(amount) || detail::isInf(amount)) return;
        if (filterSelfOsc_) filterSelfOsc_->setWaveShape(std::clamp(amount, 0.0f, 1.0f));
    }

    /// @brief Set self-oscillating filter release time in ms.
    void setFilterSelfOscRelease(float ms) noexcept {
        if (detail::isNaN(ms) || detail::isInf(ms)) return;
        if (filterSelfOsc_) filterSelfOsc_->setRelease(std::clamp(ms, 10.0f, 2000.0f));
    }

    // =========================================================================
    // Distortion Configuration (FR-013 through FR-015)
    // =========================================================================

    /// @brief Set the distortion type (FR-013, SC-004: zero allocations).
    ///
    /// Switches between pre-allocated distortion instances. The incoming one
    /// is reset first, so state left from the last time it ran is not
    /// replayed (R-026).
    void setDistortionType(RuinaeDistortionType type) noexcept {
        if (type == distortionType_) return;
        distortionType_ = type;
        resetActiveDistortion();
        setActiveDistortionDrive(distortionDrive_);
    }

    /// @brief Set the distortion drive (FR-014).
    void setDistortionDrive(float drive) noexcept {
        if (detail::isNaN(drive) || detail::isInf(drive)) return;
        distortionDrive_ = std::clamp(drive, 0.0f, 1.0f);
        setActiveDistortionDrive(distortionDrive_);
    }

    /// @brief Set the distortion character (FR-015).
    void setDistortionCharacter(float character) noexcept {
        if (detail::isNaN(character) || detail::isInf(character)) return;
        distortionCharacter_ = std::clamp(character, 0.0f, 1.0f);
    }

    /// @brief Set the distortion wet/dry mix [0.0, 1.0].
    /// 0.0 = fully dry (bypass), 1.0 = fully wet.
    void setDistortionMix(float mix) noexcept {
        if (detail::isNaN(mix) || detail::isInf(mix)) return;
        const float newMix = std::clamp(mix, 0.0f, 1.0f);
        // The stage did not run at mix 0: on a sounding voice it would play what
        // it held then (RUI-039). noteOn() resets the stage of an idle voice.
        if (distortionMix_ == 0.0f && newMix > 0.0f && isActive()) resetActiveDistortionStage();
        distortionMix_ = newMix;
    }

    // =========================================================================
    // Distortion Type-Specific Parameters
    // =========================================================================

    // --- Chaos Waveshaper ---

    void setDistortionChaosModel(int model) noexcept {
        if (distChaos_) distChaos_->setModel(static_cast<ChaosModel>(std::clamp(model, 0, 3)));
    }

    void setDistortionChaosSpeed(float normalized) noexcept {
        if (detail::isNaN(normalized) || detail::isInf(normalized)) return;
        // Map 0-1 to 0.01-100 (exponential)
        float speed = 0.01f * std::pow(10000.0f, std::clamp(normalized, 0.0f, 1.0f));
        if (distChaos_) distChaos_->setAttractorSpeed(speed);
    }

    void setDistortionChaosCoupling(float coupling) noexcept {
        if (detail::isNaN(coupling) || detail::isInf(coupling)) return;
        if (distChaos_) distChaos_->setInputCoupling(std::clamp(coupling, 0.0f, 1.0f));
    }

    // --- Spectral Distortion ---

    void setDistortionSpectralMode(int mode) noexcept {
        if (distSpectral_) distSpectral_->setMode(static_cast<SpectralDistortionMode>(std::clamp(mode, 0, 3)));
    }

    void setDistortionSpectralCurve(int curve) noexcept {
        if (distSpectral_) distSpectral_->setSaturationCurve(static_cast<WaveshapeType>(std::clamp(curve, 0, 8)));
    }

    void setDistortionSpectralBits(float normalized) noexcept {
        if (detail::isNaN(normalized) || detail::isInf(normalized)) return;
        // Map 0-1 to 1-16
        float bits = 1.0f + std::clamp(normalized, 0.0f, 1.0f) * 15.0f;
        if (distSpectral_) distSpectral_->setMagnitudeBits(bits);
    }

    // --- Granular Distortion ---

    void setDistortionGrainSize(float normalized) noexcept {
        if (detail::isNaN(normalized) || detail::isInf(normalized)) return;
        // Map 0-1 to 5-100ms
        float ms = 5.0f + std::clamp(normalized, 0.0f, 1.0f) * 95.0f;
        if (distGranular_) distGranular_->setGrainSize(ms);
    }

    void setDistortionGrainDensity(float normalized) noexcept {
        if (detail::isNaN(normalized) || detail::isInf(normalized)) return;
        // Map 0-1 to 1-8
        float density = 1.0f + std::clamp(normalized, 0.0f, 1.0f) * 7.0f;
        if (distGranular_) distGranular_->setGrainDensity(density);
    }

    void setDistortionGrainVariation(float variation) noexcept {
        if (detail::isNaN(variation) || detail::isInf(variation)) return;
        if (distGranular_) distGranular_->setDriveVariation(std::clamp(variation, 0.0f, 1.0f));
    }

    void setDistortionGrainJitter(float normalized) noexcept {
        if (detail::isNaN(normalized) || detail::isInf(normalized)) return;
        // Map 0-1 to 0-50ms
        float ms = std::clamp(normalized, 0.0f, 1.0f) * 50.0f;
        if (distGranular_) distGranular_->setPositionJitter(ms);
    }

    // --- Wavefolder ---

    void setDistortionFoldType(int type) noexcept {
        distWavefolder_.setType(static_cast<WavefoldType>(std::clamp(type, 0, 2)));
    }

    // --- Tape Saturator ---

    void setDistortionTapeModel(int model) noexcept {
        if (distTape_) distTape_->setModel(static_cast<TapeModel>(std::clamp(model, 0, 1)));
    }

    void setDistortionTapeSaturation(float saturation) noexcept {
        if (detail::isNaN(saturation) || detail::isInf(saturation)) return;
        if (distTape_) distTape_->setSaturation(std::clamp(saturation, 0.0f, 1.0f));
    }

    void setDistortionTapeBias(float normalized) noexcept {
        if (detail::isNaN(normalized) || detail::isInf(normalized)) return;
        // Map 0-1 to -1..+1
        float bias = std::clamp(normalized, 0.0f, 1.0f) * 2.0f - 1.0f;
        if (distTape_) distTape_->setBias(bias);
    }

    // --- Ring Modulator ---

    void setDistortionRingFreq(float hz) noexcept {
        if (detail::isNaN(hz) || detail::isInf(hz)) return;
        ringMod_->setFrequency(hz);
    }

    void setDistortionRingFreqMode(int mode) noexcept {
        ringMod_->setFreqMode(static_cast<RingModFreqMode>(std::clamp(mode, 0, 1)));
    }

    void setDistortionRingRatio(float ratio) noexcept {
        if (detail::isNaN(ratio) || detail::isInf(ratio)) return;
        ringMod_->setRatio(ratio);
    }

    void setDistortionRingWaveform(int waveform) noexcept {
        ringMod_->setCarrierWaveform(static_cast<RingModCarrierWaveform>(std::clamp(waveform, 0, 4)));
    }

    void setDistortionRingStereoSpread(float spread) noexcept {
        if (detail::isNaN(spread) || detail::isInf(spread)) return;
        ringMod_->setStereoSpread(spread);
    }

    void setDistortionRingNoteFrequency(float hz) noexcept {
        ringMod_->setNoteFrequency(hz);
    }

    // =========================================================================
    // TranceGate Configuration (FR-016 through FR-019)
    // =========================================================================

    void setTranceGateEnabled(bool enabled) noexcept {
        tranceGateEnabled_ = enabled;
    }

    void setTranceGateParams(const TranceGateParams& params) noexcept {
        tranceGateDepth_ = std::clamp(params.depth, 0.0f, 1.0f);
        tranceGate_->setParams(params);
    }

    /// @brief Sync this voice's trance gate timing to another voice's gate.
    void syncTranceGateTo(const RuinaeVoice& other) noexcept {
        tranceGate_->syncTo(*other.tranceGate_);
    }

    /// @brief Sync trance gate to host musical position (PPQ).
    void syncTranceGateToMusicalPosition(double ppq) noexcept {
        tranceGate_->syncToMusicalPosition(ppq);
    }

    void setTranceGateStep(int index, float level) noexcept {
        tranceGate_->setStep(index, level);
    }

    void setTranceGateRate(float hz) noexcept {
        tranceGate_->setRate(hz);
    }

    void setTranceGateDepth(float depth) noexcept {
        tranceGateDepth_ = std::clamp(depth, 0.0f, 1.0f);
        tranceGate_->setDepth(tranceGateDepth_);
    }

    void setTranceGateTempo(double bpm) noexcept {
        tranceGate_->setTempo(bpm);
    }

    [[nodiscard]] float getGateValue() const noexcept {
        return tranceGateEnabled_ ? tranceGate_->getGateValue() : 1.0f;
    }

    [[nodiscard]] int getTranceGateCurrentStep() const noexcept {
        return tranceGate_->getCurrentStep();
    }

    [[nodiscard]] size_t getTranceGateSamplesPerStep() const noexcept {
        return tranceGate_->getSamplesPerStep();
    }

    [[nodiscard]] double getTranceGateTempoBPM() const noexcept {
        return tranceGate_->getTempoBPM();
    }

    [[nodiscard]] int getTranceGateNumSteps() const noexcept {
        return tranceGate_->getNumSteps();
    }

    [[nodiscard]] bool getTranceGateTempoSync() const noexcept {
        return tranceGate_->isTempoSync();
    }

    [[nodiscard]] size_t getTranceGateSampleCounter() const noexcept {
        return tranceGate_->getSampleCounter();
    }

    // =========================================================================
    // Aftertouch (FR-010, 042-ext-modulation-system)
    // =========================================================================

    /// @brief Set channel aftertouch value for per-voice modulation.
    ///
    /// Clamped to [0, 1]. NaN/Inf values are silently ignored (value unchanged).
    /// The stored value is passed to computeOffsets() in processBlock().
    ///
    /// @param value Aftertouch pressure [0.0, 1.0]
    void setAftertouch(float value) noexcept {
        if (detail::isNaN(value) || detail::isInf(value)) return;
        aftertouch_ = std::clamp(value, 0.0f, 1.0f);
    }

    // =========================================================================
    // MPE Per-Note Expression
    // =========================================================================

    /// @brief Set the VST3 noteId for this voice (MPE routing).
    void setNoteId(int32_t noteId) noexcept { noteId_ = noteId; }
    [[nodiscard]] int32_t noteId() const noexcept { return noteId_; }

    /// @brief Set the MIDI note number for noteId lookup.
    void setMidiNote(int note) noexcept { midiNote_ = note; }
    [[nodiscard]] int midiNote() const noexcept { return midiNote_; }

    /// @brief Set per-note tuning offset in semitones and update oscillator frequencies.
    void setExpressionTuning(float semitones) noexcept {
        expressionTuning_ = semitones;
        updateOscFrequencies();
    }
    [[nodiscard]] float expressionTuning() const noexcept { return expressionTuning_; }

    /// @brief Return the per-note expressions to neutral, for a voice that
    ///        takes another note without a retrigger (mono legato).
    void resetExpression() noexcept {
        expressionTuning_ = 0.0f;
        expressionVolume_ = 1.0f;
        expressionBrightness_ = 0.5f;
        updateOscFrequencies();
    }

    /// @brief Set per-note volume multiplier (0 = silent, 1 = unity, 4 = max).
    void setExpressionVolume(float gain) noexcept {
        expressionVolume_ = std::clamp(gain, 0.0f, 4.0f);
    }

    /// @brief Set per-note brightness (0-1, affects filter cutoff).
    void setExpressionBrightness(float brightness) noexcept {
        expressionBrightness_ = std::clamp(brightness, 0.0f, 1.0f);
    }

    // =========================================================================
    // Modulation Routing (FR-024 through FR-027)
    // =========================================================================

    void setModRoute(int index, VoiceModRoute route) noexcept {
        modRouter_.setRoute(index, route);
    }

    void setModRouteScale(VoiceModDest dest, float scale) noexcept {
        const auto idx = static_cast<size_t>(dest);
        if (idx < static_cast<size_t>(VoiceModDest::NumDestinations)) {
            modDestScales_[idx] = scale;
        }
    }

    // =========================================================================
    // Envelope/LFO Access (FR-022, FR-023)
    // =========================================================================

    /// @brief How far note velocity scales the VCA: gain = 1 + amount * (velocity - 1).
    /// 0 = every note at full level, 1 = level proportional to velocity.
    void setAmpVelocityAmount(float amount) noexcept {
        if (!detail::isFinite(amount)) return;
        ampVelocityAmount_ = std::clamp(amount, 0.0f, 1.0f);
        velocityGain_.setTarget(velocityGainTarget());
    }

    ADSREnvelope& getAmpEnvelope() noexcept { return ampEnv_; }
    ADSREnvelope& getFilterEnvelope() noexcept { return filterEnv_; }
    ADSREnvelope& getModEnvelope() noexcept { return modEnv_; }
    LFO& getVoiceLFO() noexcept { return voiceLfo_; }
    [[nodiscard]] const LFO& getVoiceLFO() const noexcept { return voiceLfo_; }

    /// @brief The voice's current note frequency in Hz, after any portamento
    /// glide has been applied.
    [[nodiscard]] float getNoteFrequency() const noexcept { return noteFrequency_; }

    /// @brief Current filter cutoff in Hz (post-clamp, including any
    /// engine-level modulation the engine has pushed down).
    [[nodiscard]] float getFilterCutoff() const noexcept { return filterCutoffHz_; }

    /// @brief Delay the comb filter runs at now, in samples (for tests).
    [[nodiscard]] float getCombDelaySamples() const noexcept {
        return filterComb_ ? filterComb_->getDelaySamples() : 0.0f;
    }

    /// @brief Current oscillator mix / morph position [0,1]: the base target
    /// plus the engine's AllVoice offset (BR-032).
    [[nodiscard]] float getMixPosition() const noexcept {
        return std::clamp(mixPosition_ + mixPositionModOffset_, 0.0f, 1.0f);
    }

    /// @brief Current filter resonance (Q), including any engine-level
    /// modulation the engine has pushed down.
    [[nodiscard]] float getFilterResonance() const noexcept { return filterResonance_; }

    /// @brief The per-voice route offset for `dest` after the last processed
    /// sample, in the destination's units (semitones, Q, ...): the router's
    /// summed offset times the destination scale.
    [[nodiscard]] float getModRouteOffset(VoiceModDest dest) const noexcept {
        const auto idx = static_cast<size_t>(dest);
        if (idx >= static_cast<size_t>(VoiceModDest::NumDestinations)) return 0.0f;
        return modRouter_.getOffset(dest) * modDestScales_[idx];
    }

    [[nodiscard]] const ADSREnvelope& getAmpEnvelope() const noexcept { return ampEnv_; }
    [[nodiscard]] const ADSREnvelope& getFilterEnvelope() const noexcept { return filterEnv_; }
    [[nodiscard]] const ADSREnvelope& getModEnvelope() const noexcept { return modEnv_; }

private:
    // =========================================================================
    // Filter Pre-allocation and Dispatch
    // =========================================================================

    /// @brief Prepare all 4 filter types unconditionally.
    void prepareAllFilters() noexcept {
        filterSvf_.prepare(sampleRate_);
        filterSvf_.enableSmoothing(true);
        filterSvf_.setMode(SVFMode::Lowpass);
        filterSvf_.setCutoff(filterCutoffHz_);
        filterSvf_.setResonance(filterResonance_);

        filterSvf2_.prepare(sampleRate_);
        filterSvf2_.enableSmoothing(true);
        filterSvf2_.setMode(SVFMode::Lowpass);
        filterSvf2_.setCutoff(filterCutoffHz_);
        filterSvf2_.setResonance(filterResonance_);

        filterLadder_ = std::make_unique<LadderFilter>();
        filterLadder_->prepare(sampleRate_, static_cast<int>(maxBlockSize_));
        filterLadder_->setModel(LadderModel::Nonlinear);
        filterLadder_->setOversamplingFactor(1);  // 1x for per-sample processing path
        filterLadder_->setCutoff(filterCutoffHz_);
        filterLadder_->setResonance(remapResonanceForLadder(filterResonance_));

        filterFormant_ = std::make_unique<FormantFilter>();
        filterFormant_->prepare(sampleRate_);

        filterComb_ = std::make_unique<FeedbackComb>();
        filterComb_->prepare(sampleRate_, 0.05f);
        combGlideLength_ = std::max(
            1, static_cast<int>(std::lround(kCombGlideMs * 0.001 * sampleRate_)));
        setCombDelayTarget(filterCutoffHz_);
        snapCombDelay();
        combMakeup_ = updateCombFeedback(*filterComb_, filterResonance_);

        filterEnvFilter_ = std::make_unique<EnvelopeFilter>();
        filterEnvFilter_->prepare(sampleRate_);
        filterEnvFilter_->setMix(1.0f);  // Fully wet in voice chain

        filterSelfOsc_ = std::make_unique<SelfOscillatingFilter>();
        filterSelfOsc_->prepare(sampleRate_, static_cast<int>(maxBlockSize_));
        filterSelfOsc_->setExternalMix(0.5f);
    }

    /// @brief Update SVF mode based on filter type enum (both stages).
    void updateSvfMode(RuinaeFilterType type) noexcept {
        switch (type) {
            case RuinaeFilterType::SVF_LP:
                filterSvf_.setMode(SVFMode::Lowpass);
                filterSvf2_.setMode(SVFMode::Lowpass);
                break;
            case RuinaeFilterType::SVF_HP:
                filterSvf_.setMode(SVFMode::Highpass);
                filterSvf2_.setMode(SVFMode::Highpass);
                break;
            case RuinaeFilterType::SVF_BP:
                filterSvf_.setMode(SVFMode::Bandpass);
                filterSvf2_.setMode(SVFMode::Bandpass);
                break;
            case RuinaeFilterType::SVF_Notch:
                filterSvf_.setMode(SVFMode::Notch);
                filterSvf2_.setMode(SVFMode::Notch);
                break;
            case RuinaeFilterType::SVF_Allpass:
                filterSvf_.setMode(SVFMode::Allpass);
                filterSvf2_.setMode(SVFMode::Allpass);
                break;
            case RuinaeFilterType::SVF_Peak:
                filterSvf_.setMode(SVFMode::Peak);
                filterSvf2_.setMode(SVFMode::Peak);
                filterSvf_.setGain(svfGainDb_);
                filterSvf2_.setGain(svfGainDb_);
                break;
            case RuinaeFilterType::SVF_LowShelf:
                filterSvf_.setMode(SVFMode::LowShelf);
                filterSvf2_.setMode(SVFMode::LowShelf);
                filterSvf_.setGain(svfGainDb_);
                filterSvf2_.setGain(svfGainDb_);
                break;
            case RuinaeFilterType::SVF_HighShelf:
                filterSvf_.setMode(SVFMode::HighShelf);
                filterSvf2_.setMode(SVFMode::HighShelf);
                filterSvf_.setGain(svfGainDb_);
                filterSvf2_.setGain(svfGainDb_);
                break;
            default: break;
        }
    }

    /// @brief True when two filter types run on the same instance (the SVF types).
    [[nodiscard]] static bool sharesFilterInstance(RuinaeFilterType a,
                                                   RuinaeFilterType b) noexcept {
        return a == b || (isSvfType(a) && isSvfType(b));
    }

    [[nodiscard]] static bool isSvfType(RuinaeFilterType t) noexcept {
        switch (t) {
            case RuinaeFilterType::SVF_LP:
            case RuinaeFilterType::SVF_HP:
            case RuinaeFilterType::SVF_BP:
            case RuinaeFilterType::SVF_Notch:
            case RuinaeFilterType::SVF_Allpass:
            case RuinaeFilterType::SVF_Peak:
            case RuinaeFilterType::SVF_LowShelf:
            case RuinaeFilterType::SVF_HighShelf:
                return true;
            default:
                return false;
        }
    }

    /// @brief Reset the currently active filter (zeros state) and drop any
    /// type crossfade in progress.
    ///
    /// Use only for full voice reset (e.g., stolen voice). For note retrigger,
    /// use snapActiveFilterToTarget() to avoid output discontinuity.
    void resetActiveFilter() noexcept {
        filterFadeRemaining_ = 0;
        resetFilter(filterType_);
    }

    /// @brief Reset the filter instance that serves @p type (zeros state).
    void resetFilter(RuinaeFilterType type) noexcept {
        switch (type) {
            case RuinaeFilterType::SVF_LP:
            case RuinaeFilterType::SVF_HP:
            case RuinaeFilterType::SVF_BP:
            case RuinaeFilterType::SVF_Notch:
            case RuinaeFilterType::SVF_Allpass:
            case RuinaeFilterType::SVF_Peak:
            case RuinaeFilterType::SVF_LowShelf:
            case RuinaeFilterType::SVF_HighShelf:
                filterSvf_.reset();
                filterSvf2_.reset();
                break;
            case RuinaeFilterType::Ladder:
                if (filterLadder_) (*filterLadder_).reset();
                break;
            case RuinaeFilterType::Formant:
                if (filterFormant_) (*filterFormant_).reset();
                break;
            case RuinaeFilterType::Comb:
                if (filterComb_) (*filterComb_).reset();
                snapCombDelay();
                break;
            case RuinaeFilterType::EnvelopeFilter:
                if (filterEnvFilter_) (*filterEnvFilter_).reset();
                break;
            case RuinaeFilterType::SelfOscillating:
                if (filterSelfOsc_) (*filterSelfOsc_).reset();
                break;
            default: break;
        }
    }

    /// @brief Snap filter coefficients to target without zeroing state.
    ///
    /// For SVF: instantly moves smoothed coefficients (g, k, mix) to their
    /// targets. Integrator state is preserved for output continuity.
    /// For other filter types: no-op (setCutoff already updated coefficients).
    void snapActiveFilterToTarget() noexcept {
        switch (filterType_) {
            case RuinaeFilterType::SVF_LP:
            case RuinaeFilterType::SVF_HP:
            case RuinaeFilterType::SVF_BP:
            case RuinaeFilterType::SVF_Notch:
            case RuinaeFilterType::SVF_Allpass:
            case RuinaeFilterType::SVF_Peak:
            case RuinaeFilterType::SVF_LowShelf:
            case RuinaeFilterType::SVF_HighShelf:
                filterSvf_.snapToTarget();
                filterSvf2_.snapToTarget();
                break;
            case RuinaeFilterType::Comb:
                // A new note starts at its own comb pitch, not at the end of a
                // glide from the previous note's (R-218 glides only within a note).
                snapCombDelay();
                break;
            default:
                // Ladder/Formant/EnvFilter/SelfOsc: setCutoff already set the
                // new coefficients. No additional snap needed.
                break;
        }
    }

    /// @brief Set cutoff on the active filter (and on the outgoing one while a
    /// type crossfade runs).
    void setActiveFilterCutoff(float hz) noexcept {
        setFilterCutoffFor(filterType_, hz);
        if (filterFadeRemaining_ > 0) setFilterCutoffFor(prevFilterType_, hz);
    }

    /// @brief Set cutoff on the filter instance that serves @p type.
    void setFilterCutoffFor(RuinaeFilterType type, float hz) noexcept {
        switch (type) {
            case RuinaeFilterType::SVF_LP:
            case RuinaeFilterType::SVF_HP:
            case RuinaeFilterType::SVF_BP:
            case RuinaeFilterType::SVF_Notch:
            case RuinaeFilterType::SVF_Allpass:
            case RuinaeFilterType::SVF_Peak:
            case RuinaeFilterType::SVF_LowShelf:
            case RuinaeFilterType::SVF_HighShelf:
                filterSvf_.setCutoff(hz);
                // setCutoff runs a std::tan. In single-stage mode filterSvf2_ is
                // never processed, so that was a transcendental per sample per
                // voice whose result nothing read. This function runs before
                // processActiveFilter in the same iteration, so a 1 -> 2 slope
                // switch still primes stage 2 before its first use.
                if (svfSlopeStages_ >= 2) {
                    filterSvf2_.setCutoff(hz);
                }
                break;
            case RuinaeFilterType::Ladder:
                if (filterLadder_) filterLadder_->setCutoff(hz);
                break;
            case RuinaeFilterType::Formant: {
                const float semitones = 12.0f * std::log2(std::max(hz, 20.0f) / 1000.0f);
                if (filterFormant_) filterFormant_->setFormantShift(semitones);
                break;
            }
            case RuinaeFilterType::Comb:
                if (filterComb_) setCombDelayTarget(hz);
                break;
            case RuinaeFilterType::EnvelopeFilter:
                if (filterEnvFilter_) {
                    filterEnvFilter_->setMinFrequency(std::max(20.0f, hz / 10.0f));
                    filterEnvFilter_->setMaxFrequency(hz);
                }
                break;
            case RuinaeFilterType::SelfOscillating:
                // Every cutoff write here is modulation (per-sample envelope,
                // key track, routes), so it must not re-arm the kick that
                // resets the ladder (R-008, R-020, R-091).
                if (filterSelfOsc_) filterSelfOsc_->setCutoffModulated(hz);
                break;
            default: break;
        }
    }

    /// @brief Set resonance on the active filter (and on the outgoing one while
    /// a type crossfade runs).
    void setActiveFilterResonance(float q) noexcept {
        setFilterResonanceFor(filterType_, q);
        if (filterFadeRemaining_ > 0) setFilterResonanceFor(prevFilterType_, q);
    }

    /// @brief Set resonance on the filter instance that serves @p type.
    void setFilterResonanceFor(RuinaeFilterType type, float q) noexcept {
        switch (type) {
            case RuinaeFilterType::SVF_LP:
            case RuinaeFilterType::SVF_HP:
            case RuinaeFilterType::SVF_BP:
            case RuinaeFilterType::SVF_Notch:
            case RuinaeFilterType::SVF_Allpass:
            case RuinaeFilterType::SVF_Peak:
            case RuinaeFilterType::SVF_LowShelf:
            case RuinaeFilterType::SVF_HighShelf:
                filterSvf_.setResonance(q);
                filterSvf2_.setResonance(q);
                break;
            case RuinaeFilterType::Ladder:
                if (filterLadder_) filterLadder_->setResonance(remapResonanceForLadder(q));
                break;
            case RuinaeFilterType::Formant:
                // FormantFilter doesn't have a direct resonance parameter
                break;
            case RuinaeFilterType::Comb:
                if (filterComb_) combMakeup_ = updateCombFeedback(*filterComb_, q);
                break;
            case RuinaeFilterType::EnvelopeFilter:
                if (filterEnvFilter_) filterEnvFilter_->setResonance(std::clamp(q, 0.5f, 20.0f));
                break;
            case RuinaeFilterType::SelfOscillating:
                if (filterSelfOsc_) filterSelfOsc_->setResonance(remapResonanceForSelfOsc(q));
                break;
            default: break;
        }
    }

    /// @brief Process a single sample through the active filter, blended with
    /// the outgoing filter while a type crossfade runs (R-152).
    [[nodiscard]] float processActiveFilter(float input) noexcept {
        const float current = processFilter(filterType_, input);
        if (filterFadeRemaining_ == 0) return current;
        const float outgoing = processFilter(prevFilterType_, input);
        const float outgoingWeight = static_cast<float>(filterFadeRemaining_)
                                   / static_cast<float>(filterFadeLength_);
        --filterFadeRemaining_;
        return current + (outgoing - current) * outgoingWeight;
    }

    /// @brief Process a single sample through the filter instance for @p type.
    [[nodiscard]] float processFilter(RuinaeFilterType type, float input) noexcept {
        switch (type) {
            case RuinaeFilterType::SVF_LP:
            case RuinaeFilterType::SVF_HP:
            case RuinaeFilterType::SVF_BP:
            case RuinaeFilterType::SVF_Notch:
            case RuinaeFilterType::SVF_Allpass:
            case RuinaeFilterType::SVF_Peak:
            case RuinaeFilterType::SVF_LowShelf:
            case RuinaeFilterType::SVF_HighShelf: {
                float out = filterSvf_.process(input);
                if (svfSlopeStages_ >= 2)
                    out = filterSvf2_.process(out);
                if (svfDriveDb_ > 0.0f) {
                    // Drive fades the saturator in from the linear path over its
                    // first kSvfDriveBlendDb, so drive 0+ sounds like drive 0
                    // (R-014). From there up the law is the plain tanh.
                    const float shaped = std::tanh(out * dbToGain(svfDriveDb_));
                    if (svfDriveDb_ >= kSvfDriveBlendDb) {
                        out = shaped;
                    } else {
                        const float mix = svfDriveDb_ / kSvfDriveBlendDb;
                        out = out * (1.0f - mix) + shaped * mix;
                    }
                }
                return out;
            }
            case RuinaeFilterType::Ladder:
                return filterLadder_ ? filterLadder_->process(input) : input;
            case RuinaeFilterType::Formant:
                return filterFormant_ ? filterFormant_->process(input) : input;
            case RuinaeFilterType::Comb:
                if (!filterComb_) return input;
                advanceCombDelay();
                return filterComb_->process(input) * combMakeup_;
            case RuinaeFilterType::EnvelopeFilter:
                return filterEnvFilter_ ? filterEnvFilter_->process(input) : input;
            case RuinaeFilterType::SelfOscillating:
                return filterSelfOsc_ ? filterSelfOsc_->process(input) : input;
            default:
                return input;
        }
    }

    // =========================================================================
    // Distortion Pre-allocation and Dispatch
    // =========================================================================

    /// @brief Prepare all distortion types unconditionally.
    void prepareAllDistortions() noexcept {
        distChaos_ = std::make_unique<ChaosWaveshaper>();
        distChaos_->prepare(sampleRate_, maxBlockSize_);
        distChaos_->setChaosAmount(distortionDrive_);

        distSpectral_ = std::make_unique<SpectralDistortion>();
        distSpectral_->prepare(sampleRate_, 512);
        // Padded to the 44.1 kHz latency in ms; the dry path matches it (BR-046).
        distPad_.prepare(sampleRate_, distSpectral_->latency(), 512);
        spectralDryDelay_.assign(distPad_.totalLatencySamples(), 0.0f);
        spectralDryPos_ = 0;
        distSpectral_->setDrive(distortionDrive_ * 10.0f);

        distGranular_ = std::make_unique<GranularDistortion>();
        distGranular_->prepare(sampleRate_, maxBlockSize_);
        distGranular_->setDrive(1.0f + distortionDrive_ * 19.0f);
        distGranular_->setMix(1.0f);

        distWavefolder_.setFoldAmount(distortionDrive_ * 10.0f);

        distTape_ = std::make_unique<TapeSaturator>();
        distTape_->prepare(sampleRate_, maxBlockSize_);
        distTape_->setDrive(-24.0f + distortionDrive_ * 48.0f);

        ringMod_->prepare(sampleRate_, maxBlockSize_);
        ringMod_->setAmplitude(distortionDrive_);
    }

    /// @brief Push `in` through the spectral dry delay line (length = SpectralDistortion
    /// latency). Writes the delayed samples to `out` when it is not null.
    void delaySpectralDry(const float* in, float* out, size_t numSamples) noexcept {
        const size_t len = spectralDryDelay_.size();
        if (len == 0) {
            if (out) std::copy(in, in + numSamples, out);
            return;
        }
        for (size_t s = 0; s < numSamples; ++s) {
            const float delayed = spectralDryDelay_[spectralDryPos_];
            spectralDryDelay_[spectralDryPos_] = in[s];
            if (++spectralDryPos_ >= len) spectralDryPos_ = 0;
            if (out) out[s] = delayed;
        }
    }

    /// @brief Push @p gain into the VCA gain delay line and return the gain
    /// written @p delay samples ago (R-017, BR-046); @p delay is at most the
    /// line's length, 0 returns @p gain.
    float delayVcaGain(float gain, size_t delay) noexcept {
        const size_t len = vcaGainDelay_.size();
        if (len == 0) return gain;
        assert(delay <= len);
        // Read before write: a delay of len reads the oldest entry.
        const float delayed = delay == 0
            ? gain
            : vcaGainDelay_[vcaGainDelayPos_ >= delay ? vcaGainDelayPos_ - delay
                                                      : vcaGainDelayPos_ + len - delay];
        vcaGainDelay_[vcaGainDelayPos_] = gain;
        if (++vcaGainDelayPos_ >= len) vcaGainDelayPos_ = 0;
        if (gain != 0.0f) {
            vcaGainDelayPending_ = delay;
        } else if (vcaGainDelayPending_ > 0) {
            --vcaGainDelayPending_;
        }
        return delayed;
    }

    /// @brief Zero the VCA gain delay line.
    void clearVcaGainDelay() noexcept {
        std::fill(vcaGainDelay_.begin(), vcaGainDelay_.end(), 0.0f);
        vcaGainDelayPos_ = 0;
        vcaGainDelayPending_ = 0;
    }

    /// @brief Reset the currently active distortion and its dry delay line.
    void resetActiveDistortion() noexcept {
        resetActiveDistortionStage();
        if (distortionType_ == RuinaeDistortionType::SpectralDistortion) {
            std::fill(spectralDryDelay_.begin(), spectralDryDelay_.end(), 0.0f);
            spectralDryPos_ = 0;
        }
    }

    /// @brief Reset the currently active distortion, but not the delay line of
    /// its dry part.
    void resetActiveDistortionStage() noexcept {
        switch (distortionType_) {
            case RuinaeDistortionType::ChaosWaveshaper:
                if (distChaos_) (*distChaos_).reset();
                break;
            case RuinaeDistortionType::SpectralDistortion:
                if (distSpectral_) (*distSpectral_).reset();
                distPad_.reset();
                break;
            case RuinaeDistortionType::GranularDistortion:
                if (distGranular_) (*distGranular_).reset();
                break;
            case RuinaeDistortionType::TapeSaturator:
                if (distTape_) (*distTape_).reset();
                break;
            case RuinaeDistortionType::RingModulator:
                (*ringMod_).reset();
                break;
            default: break; // Clean and Wavefolder: nothing to reset
        }
    }

    /// @brief Set drive on the active distortion.
    void setActiveDistortionDrive(float drive) noexcept {
        activeDistortionDrive_ = drive;
        switch (distortionType_) {
            case RuinaeDistortionType::ChaosWaveshaper:
                if (distChaos_) distChaos_->setChaosAmount(drive);
                break;
            case RuinaeDistortionType::SpectralDistortion:
                if (distSpectral_) distSpectral_->setDrive(drive * 10.0f);
                break;
            case RuinaeDistortionType::GranularDistortion:
                if (distGranular_) distGranular_->setDrive(1.0f + drive * 19.0f);
                break;
            case RuinaeDistortionType::Wavefolder:
                distWavefolder_.setFoldAmount(drive * 10.0f);
                break;
            case RuinaeDistortionType::TapeSaturator:
                if (distTape_) distTape_->setDrive(-24.0f + drive * 48.0f);
                break;
            case RuinaeDistortionType::RingModulator:
                ringMod_->setAmplitude(drive);
                break;
            default: break; // Clean: no drive
        }
    }

    /// @brief Process a block through the active distortion.
    void processActiveDistortionBlock(float* buffer, size_t numSamples) noexcept {
        switch (distortionType_) {
            case RuinaeDistortionType::Clean:
                // True bypass
                break;
            case RuinaeDistortionType::ChaosWaveshaper:
                if (distChaos_) distChaos_->processBlock(buffer, numSamples);
                break;
            case RuinaeDistortionType::SpectralDistortion:
                // NOT in-place: requires separate input/output buffers
                // Use oscABuffer_ as scratch (free at distortion stage) to avoid
                // clobbering distortionBuffer_ which holds the dry signal for wet/dry blend
                if (distSpectral_) {
                    distSpectral_->processBlock(buffer, oscABuffer_.data(), numSamples);
                    std::copy(oscABuffer_.data(),
                              oscABuffer_.data() + numSamples,
                              buffer);
                }
                break;
            case RuinaeDistortionType::GranularDistortion:
                if (distGranular_) distGranular_->process(buffer, numSamples);
                break;
            case RuinaeDistortionType::Wavefolder:
                distWavefolder_.processBlock(buffer, numSamples);
                break;
            case RuinaeDistortionType::TapeSaturator:
                if (distTape_) distTape_->process(buffer, numSamples);
                break;
            case RuinaeDistortionType::RingModulator:
                ringMod_->processBlock(buffer, numSamples);
                break;
            default: break;
        }
    }

    // =========================================================================
    // Values Held per Grid Interval
    // =========================================================================

    /// @brief Give a new note its own modulation from its first sample, whether
    /// it starts on a tick or between two: kept, the values held per grid
    /// interval were the last note's for up to one interval (RUI-010).
    ///
    /// Runs in the first processBlock() of the note and not in noteOn(): a gate
    /// that is not per voice stands still on a silent voice, and the engine sets
    /// it to the song position, or to a sounding voice's gate, only after
    /// noteOn(). Read there, it stood where the host's last block began.
    void startNoteModulation() noexcept {
        noteModulationPending_ = false;
        const float keyTrack = (noteFrequency_ > 0.0f)
            ? (frequencyToMidiNote(noteFrequency_) - 60.0f) / 60.0f
            : 0.0f;
        modRouter_.computeOffsets(ampEnv_.getOutput(), filterEnv_.getOutput(), modEnv_.getOutput(),
                                  0.0f, getGateValue(), velocity_, keyTrack, aftertouch_);
        takeHeldOffsets();
        if (!noteStartsSilent_) return;
        noteStartsSilent_ = false;
        // Where a route moves them, the distortion and the morph filter start on
        // the routed value: they snap their smoothers on reset. Without a route
        // noteOn() has set them up, and nothing changes here.
        if (modRouter_.hasRouteTo(VoiceModDest::DistortionDrive)) {
            setActiveDistortionDrive(std::clamp(
                distortionDrive_ + heldDriveOffset_, 0.0f, 1.0f));
            resetActiveDistortion();
        }
        if (spectralMorph_) {
            const bool morphRouted = modRouter_.hasRouteTo(VoiceModDest::MorphPosition);
            const bool tiltRouted = modRouter_.hasRouteTo(VoiceModDest::SpectralTilt);
            if (morphRouted) applySpectralMorphAmount();
            if (tiltRouted) applySpectralTilt();
            if (morphRouted || tiltRouted) (*spectralMorph_).reset();
        }
    }

    /// @brief Take the values held for a grid interval from the router: at a
    /// tick, and at a note's start, whose first interval may have begun before.
    void takeHeldOffsets() noexcept {
        // The Gate Output source: the gate runs after the per-sample
        // modulation loop, so the loop reads one gate value per interval.
        heldGateValue_ = getGateValue();
        heldDriveOffset_ =
            modRouter_.getOffset(VoiceModDest::DistortionDrive)
            * modDestScales_[static_cast<size_t>(VoiceModDest::DistortionDrive)];
        heldGateDepthOffset_ =
            modRouter_.getOffset(VoiceModDest::TranceGateDepth)
            * modDestScales_[static_cast<size_t>(VoiceModDest::TranceGateDepth)];
        heldSpectralOscALevel_ =
            modRouter_.getOffset(VoiceModDest::OscALevel)
            * modDestScales_[static_cast<size_t>(VoiceModDest::OscALevel)];
        heldSpectralOscBLevel_ =
            modRouter_.getOffset(VoiceModDest::OscBLevel)
            * modDestScales_[static_cast<size_t>(VoiceModDest::OscBLevel)];
        heldSpectralMorphOffset_ =
            modRouter_.getOffset(VoiceModDest::MorphPosition)
            * modDestScales_[static_cast<size_t>(VoiceModDest::MorphPosition)];
        heldSpectralTiltOffset_ =
            modRouter_.getOffset(VoiceModDest::SpectralTilt)
            * modDestScales_[static_cast<size_t>(VoiceModDest::SpectralTilt)];
    }

    /// @brief Set the morph filter's amount: base plus the held route offset.
    void applySpectralMorphAmount() noexcept {
        const float morphBase = std::clamp(
            mixPosition_ + mixPositionModOffset_, 0.0f, 1.0f);
        spectralMorph_->setMorphAmount(
            std::clamp(morphBase + heldSpectralMorphOffset_, 0.0f, 1.0f));
    }

    /// @brief Set the morph filter's tilt: base plus the held route offset.
    void applySpectralTilt() noexcept {
        spectralMorph_->setSpectralTilt(
            std::clamp(mixTilt_ + heldSpectralTiltOffset_, -12.0f, 12.0f));
    }

    // =========================================================================
    // Waveform Changes for the Spectral Morph
    // =========================================================================

    /// @brief Tell the morph filter when an oscillator gets another waveform.
    ///
    /// The engine sets every parameter on every block, so only a changed value
    /// counts. The listed choices are the ones that can turn the polarity of a
    /// waveform over.
    void reportWaveformChange(std::array<float, 4>& held, OscParam param, float value) noexcept {
        size_t slot = 0;
        switch (param) {
            case OscParam::Waveform: slot = 0; break;
            case OscParam::PDWaveform: slot = 1; break;
            case OscParam::SyncSlaveWaveform: slot = 2; break;
            case OscParam::SyncMode: slot = 3; break;
            default: return;
        }
        if (held[slot] == value) return;
        held[slot] = value;
        if (spectralMorph_) spectralMorph_->sourceWaveformChanged();
    }

    // =========================================================================
    // Oscillator Frequency Helpers
    // =========================================================================

    /// @brief Start both oscillators of a silent voice at their set phase (RUI-022).
    void startOscillators() noexcept {
        oscA_.setStartPhase(static_cast<double>(oscAStartPhase_));
        oscB_.setStartPhase(static_cast<double>(oscBStartPhase_));
        // The pad would play the end of the last note first. SpectralFreeze runs on, its pad too.
        if (oscA_.getActiveType() == OscType::Additive) oscAPad_.reset();
        if (oscB_.getActiveType() == OscType::Additive) oscBPad_.reset();
    }

    /// @brief Recompute per-oscillator frequencies from noteFrequency_ and
    ///        per-osc tuning offsets (semitones + cents).
    void updateOscFrequencies() noexcept {
        // Apply MPE expression tuning to base frequency
        const float tuningRatio = semitonesToRatio(expressionTuning_);
        const float effectiveFreq = noteFrequency_ * tuningRatio;

        const float freqA = effectiveFreq
            * semitonesToRatio(oscATuneSemitones_ + oscAFineCents_ / 100.0f
                               + oscAPitchModSemitones_);
        const float freqB = effectiveFreq
            * semitonesToRatio(oscBTuneSemitones_ + oscBFineCents_ / 100.0f
                               + oscBPitchModSemitones_);
        oscA_.setFrequency(freqA);
        oscB_.setFrequency(freqB);

        // Forward note frequency to ring modulator for NoteTrack mode (FR-016)
        ringMod_->setNoteFrequency(effectiveFreq);
    }

    // =========================================================================
    // Ladder Filter Helpers
    // =========================================================================

    /// @brief Remap voice resonance (SVF Q range [0.1, 30]) to ladder resonance [0, 3.8].
    ///
    /// The ladder filter resonance range [0, 4] has a self-oscillation threshold at ~3.9.
    /// We cap at 3.8 to stay safely below that boundary while still allowing strong resonance.
    [[nodiscard]] static float remapResonanceForLadder(float q) noexcept {
        float normalized = std::clamp((q - 0.1f) / 29.9f, 0.0f, 1.0f);
        return normalized * 3.8f;
    }

    /// @brief Remap voice resonance (Q range [0.1, 30]) for SelfOscillatingFilter.
    ///
    /// SelfOscillatingFilter takes a normalized [0, 1] resonance and only
    /// oscillates above 0.9 -- that gate arms both the impulse that seeds the
    /// oscillation and the gain normalisation that brings it to a usable level.
    /// A plain linear remap therefore confines every oscillating setting to
    /// Q > 27, leaving the lower 90% of the control silent for a filter type
    /// whose entire purpose is to oscillate.
    ///
    /// Instead the upper two thirds of the Q range is dedicated to the
    /// oscillating region, so Q >= 10 rings and the range below it stays
    /// available as a merely-resonant filter. The knee is well below the
    /// oscillation gate rather than just above it: the filter's internal ladder
    /// only sustains once its feedback passes k ~ 4.0, which normalized 0.9
    /// alone does not reach, so a knee placed at the gate still decays.
    [[nodiscard]] static float remapResonanceForSelfOsc(float q) noexcept {
        constexpr float kOscKneeQ = 10.0f;      // Q at which oscillation begins
        constexpr float kOscKneeNorm = 0.9f;    // filter's internal oscillation gate
        const float clamped = std::clamp(q, 0.1f, 30.0f);

        if (clamped <= kOscKneeQ) {
            return kOscKneeNorm * (clamped - 0.1f) / (kOscKneeQ - 0.1f);
        }
        return kOscKneeNorm
             + (1.0f - kOscKneeNorm) * (clamped - kOscKneeQ) / (30.0f - kOscKneeQ);
    }

    // =========================================================================
    // Comb Filter Helpers
    // =========================================================================

    /// @brief Aim the comb's delay at the period of @p freqHz (R-218).
    ///
    /// @p freqHz is the effective cutoff: the base cutoff times the per-sample
    /// envelope, key-track and voice-route modulation. The base reaches the
    /// voice once per block, so writing the product straight to the comb made
    /// the delay jump at every block edge (11 samples per 64-sample block at
    /// the bottom of a 48 kHz sweep), and at high feedback each jump clicked.
    ///
    /// A base change therefore keeps the delay where it is: the delay becomes
    /// direct * glide, with glide set so the product is unchanged, and glide
    /// then ramps linearly back to exactly 1 over combGlideLength_ samples
    /// (kCombGlideMs). Per-sample modulation rides on top unchanged. With no
    /// glide running the comb gets the direct delay, computed with
    /// FeedbackComb::setDelayMs's arithmetic, so a parked base cutoff renders
    /// exactly as before, modulated or not.
    void setCombDelayTarget(float freqHz) noexcept {
        const float freq = std::max(freqHz, 20.0f);
        const float delayMs = 1000.0f / freq;
        combDirectDelay_ = static_cast<float>(delayMs * 0.001 * sampleRate_);
        if (filterCutoffHz_ == combBaseHz_) return;
        combBaseHz_ = filterCutoffHz_;
        combGlide_ = filterComb_->getDelaySamples() / combDirectDelay_;
        combGlideStep_ = (1.0f - combGlide_) / static_cast<float>(combGlideLength_);
        combGlideRemaining_ = combGlideLength_;
    }

    /// @brief Set the comb's delay for this sample, advancing a running glide.
    void advanceCombDelay() noexcept {
        if (combGlideRemaining_ > 0) {
            --combGlideRemaining_;
            combGlide_ = (combGlideRemaining_ == 0) ? 1.0f : combGlide_ + combGlideStep_;
        }
        filterComb_->setDelaySamples(
            combGlideRemaining_ == 0 ? combDirectDelay_ : combDirectDelay_ * combGlide_);
    }

    /// @brief Put the comb on its direct delay at once (new note, filter reset).
    void snapCombDelay() noexcept {
        combBaseHz_ = filterCutoffHz_;
        combGlide_ = 1.0f;
        combGlideRemaining_ = 0;
        if (filterComb_) filterComb_->setDelaySamples(combDirectDelay_);
    }

    /// Time a base-cutoff change takes to reach the comb in full (R-218).
    static constexpr double kCombGlideMs = 2.0;

    /// @brief Map Q [0.1, 30] to comb feedback [0, 0.98]; returns the output
    /// level compensation for that feedback (R-156).
    ///
    /// A feedback comb's tooth gain is 1 / (1 - g): +34 dB at g = 0.98, which
    /// put a single voice at +22 dBFS at full resonance. Above g = 0.5 the
    /// output is scaled by 1 - (g - 0.5) * kCombMakeupSlope, falling linearly
    /// from unity to 0.1 (-20 dB) at g = 0.98; below g = 0.5 it is unchanged.
    [[nodiscard]] static float updateCombFeedback(FeedbackComb& comb, float q) noexcept {
        const float normalizedQ = std::clamp((q - 0.1f) / 29.9f, 0.0f, 1.0f);
        const float feedback = normalizedQ * 0.98f;
        comb.setFeedback(feedback);
        return 1.0f - std::max(0.0f, feedback - 0.5f) * kCombMakeupSlope;
    }

    /// (1 - 0.1) / (0.98 - 0.5): -20 dB of makeup at the top of the range.
    static constexpr float kCombMakeupSlope = 1.875f;

    // =========================================================================
    // Sub-components
    // =========================================================================

    // Oscillators
    SelectableOscillator oscA_;
    SelectableOscillator oscB_;
    float oscATuneSemitones_{0.0f};
    float oscAFineCents_{0.0f};
    float oscALevel_{1.0f};
    float oscAStartPhase_{0.0f};         ///< Phase at which OSC A starts a note, in cycles
    float oscAPitchModSemitones_{0.0f};  ///< Per-voice mod offset for OSC A pitch
    float oscBTuneSemitones_{0.0f};
    float oscBFineCents_{0.0f};
    float oscBLevel_{1.0f};
    float oscBStartPhase_{0.0f};         ///< Phase at which OSC B starts a note, in cycles
    float oscBPitchModSemitones_{0.0f};  ///< Per-voice mod offset for OSC B pitch
    /// FFT size of the Additive and SpectralFreeze slots at 44.1 kHz (oscillator_adapters.h).
    static constexpr size_t kFftOscSizeAt44k1 = 1024;
    /// The oscillator types whose slots run an FFT and are padded (BR-046).
    static constexpr bool isFftOscType(OscType type) noexcept {
        return type == OscType::Additive || type == OscType::SpectralFreeze;
    }
    ReferenceLatencyPad oscAPad_;  ///< OSC A FFT types to their 44.1 kHz delay in ms
    ReferenceLatencyPad oscBPad_;  ///< OSC B FFT types to their 44.1 kHz delay in ms

    // Shared oscillator resources (owned here, shared with both oscillators)
    struct SharedOscResources {
        std::unique_ptr<WavetableData> wavetable;
        std::unique_ptr<MinBlepTable> minBlepTable;
    } oscResources_;

    // Scratch buffers (allocated in prepare)
    std::vector<float> oscABuffer_;
    std::vector<float> oscBBuffer_;
    std::vector<float> mixBuffer_;
    std::vector<float> spectralDryDelay_;       // Dry delay for SpectralDistortion latency (R-024)
    size_t spectralDryPos_ = 0;
    ReferenceLatencyPad distPad_;  // SpectralDistortion wet output to its 44.1 kHz latency in ms (BR-046)
    std::vector<float> distortionBuffer_;     // For SpectralDistortion (non-in-place)
    std::vector<float> spectralMorphBuffer_;    // For SpectralMorphFilter output

    // Mixer
    MixMode mixMode_{MixMode::CrossfadeMix};
    float mixPosition_{0.5f};
    float mixTilt_{0.0f};   // Base spectral tilt in dB/octave [-12, +12]
    float mixShiftSemitones_{0.0f};  // Spectral shift in semitones [-24, +24]
    std::unique_ptr<SpectralMorphFilter> spectralMorph_;  // Pre-allocated at prepare() (SC-004)
    // The waveform choices of each oscillator as last set, for reportWaveformChange()
    std::array<float, 4> oscAWaveforms_{};
    std::array<float, 4> oscBWaveforms_{};
    /// SpectralMorph FFT size at 44.1 kHz; rateScaledPow2 of it at other rates.
    static constexpr size_t kSpectralMorphFftSizeAt44k1 = 1024;
    ReferenceLatencyPad morphPad_;  // Morph output to its 44.1 kHz latency in ms (BR-046)
    /// VCA gain delayed by the spectral stages' latency, so the gain meets the
    /// samples it was computed for (R-017, BR-046). Written in every mode.
    std::vector<float> vcaGainDelay_;
    size_t vcaGainDelayPos_ = 0;
    /// Samples until every nonzero gain in vcaGainDelay_ has been read out.
    size_t vcaGainDelayPending_ = 0;

    // Pre-allocated filters (FR-010: all types alive simultaneously)
    SVF filterSvf_;
    SVF filterSvf2_;                    // Second SVF stage for 24dB cascade
    int svfSlopeStages_{1};             // 1=12dB (single), 2=24dB (cascaded)
    float svfDriveDb_{0.0f};            // 0-24 dB post-filter saturation
    /// Drive over which the SVF saturator fades in from the linear path (R-014)
    static constexpr float kSvfDriveBlendDb = 3.0f;
    float svfGainDb_{0.0f};             // -24 to +24 dB (Peak/LowShelf/HighShelf)
    std::unique_ptr<LadderFilter> filterLadder_;
    std::unique_ptr<FormantFilter> filterFormant_;
    std::unique_ptr<FeedbackComb> filterComb_;
    float combMakeup_{1.0f};            // Comb output level compensation (R-156)
    float combDirectDelay_{1.0f};       // Comb delay the effective cutoff asks for, samples (R-218)
    float combBaseHz_{0.0f};            // Base cutoff the comb glide last saw
    float combGlide_{1.0f};             // Delay factor gliding back to 1 after a base change
    float combGlideStep_{0.0f};         // Per-sample glide increment
    int combGlideLength_{1};            // kCombGlideMs in samples
    int combGlideRemaining_{0};         // Samples left on the glide
    std::unique_ptr<EnvelopeFilter> filterEnvFilter_;
    std::unique_ptr<SelfOscillatingFilter> filterSelfOsc_;
    RuinaeFilterType filterType_{RuinaeFilterType::SVF_LP};
    /// Filter type crossfade (R-152): the outgoing type and the samples left
    static constexpr float kFilterFadeMs = 10.0f;
    RuinaeFilterType prevFilterType_{RuinaeFilterType::SVF_LP};
    size_t filterFadeLength_{0};
    size_t filterFadeRemaining_{0};
    float filterCutoffHz_{1000.0f};
    float filterResonance_{0.707f};
    float filterEnvAmount_{0.0f};
    float filterKeyTrack_{0.0f};

    // Pre-allocated distortions (FR-013: all types alive simultaneously)
    std::unique_ptr<ChaosWaveshaper> distChaos_;
    std::unique_ptr<SpectralDistortion> distSpectral_;
    std::unique_ptr<GranularDistortion> distGranular_;
    Wavefolder distWavefolder_;  // Stateless, tiny — keep inline
    std::unique_ptr<TapeSaturator> distTape_;
    /// Held by pointer to keep the voice's inline size under the SC-009 bar (its
    /// two NoiseOscillators carry the reference-rate state); built with the voice
    /// (engine construction), never on the audio thread.
    std::unique_ptr<RingModulator> ringMod_ = std::make_unique<RingModulator>();
    RuinaeDistortionType distortionType_{RuinaeDistortionType::Clean};
    float distortionDrive_{0.0f};
    float activeDistortionDrive_{0.0f};  ///< Drive last applied (base + modulation)
    /// Drive below which the active type fades in from dry (R-019); laws above it unchanged
    static constexpr float kDistortionFadeInDrive = 0.1f;
    float distortionCharacter_{0.5f};
    float distortionMix_{1.0f};

    // TranceGate (FR-016: post-distortion, pre-VCA)
    /// Held by pointer to keep the voice's inline size under the SC-009 bar;
    /// built with the voice (engine construction), never on the audio thread.
    std::unique_ptr<TranceGate> tranceGate_ = std::make_unique<TranceGate>();
    bool tranceGateEnabled_{false};
    float tranceGateDepth_{1.0f};

    // Envelopes
    ADSREnvelope ampEnv_;       // ENV 1
    ADSREnvelope filterEnv_;    // ENV 2
    ADSREnvelope modEnv_;       // ENV 3

    // Per-voice LFO
    LFO voiceLfo_;

    // DC Blocker (post-distortion)
    DCBlocker dcBlocker_;

    // Modulation
    VoiceModRouter modRouter_;
    static constexpr size_t kNumModDests = static_cast<size_t>(VoiceModDest::NumDestinations);
    std::array<float, kNumModDests> modDestScales_{};

    // Voice state
    float noteFrequency_{0.0f};
    float velocity_{0.0f};
    float aftertouch_{0.0f};  ///< Channel aftertouch [0, 1] (FR-010, 042-ext-modulation-system)

    // Velocity > Amp (R-018): the VCA gain the note velocity sets, ramped while a voice sounds
    static constexpr float kVelocityGainSmoothMs = 5.0f;
    float ampVelocityAmount_{1.0f};
    OnePoleSmoother velocityGain_{1.0f};

    [[nodiscard]] float velocityGainTarget() const noexcept {
        return 1.0f + ampVelocityAmount_ * (velocity_ - 1.0f);
    }

    // MPE per-note expression fields
    int32_t noteId_{-1};                 ///< VST3 noteId for MPE NoteExpression routing
    int midiNote_{-1};                   ///< MIDI note number (0-127), for noteId lookup
    float expressionTuning_{0.0f};       ///< Per-note tuning offset in semitones (kTuningTypeID)
    float expressionVolume_{1.0f};       ///< Per-note gain multiplier (kVolumeTypeID), 0-4x
    float expressionBrightness_{0.5f};   ///< Per-note brightness (kBrightnessTypeID), 0-1

    double sampleRate_{0.0};
    size_t maxBlockSize_{0};
    bool prepared_{false};
    /// Ended, still rendering until the engine's next mod-cell tick (R8).
    bool retiringToCellTick_ = false;

    // Per-voice portamento (073-per-step-mods, FR-034)
    float portamentoTimeMs_{0.0f};      ///< Portamento glide duration (ms). 0 = instant.
    float portamentoSourceFreq_{0.0f};  ///< Frequency at start of portamento
    float portamentoTargetFreq_{0.0f};  ///< Target frequency
    float portamentoProgress_{1.0f};    ///< 0.0 = start, 1.0 = complete
    float heldGlideFreq_{0.0f};         ///< Glide pitch the last grid tick took (BR-033)

    // Block-rate modulation offsets (router offset x destination scale) the
    // last grid tick of processBlock took; held for the interval (BR-033).
    float heldGateValue_{1.0f};         ///< Gate Output source value, read at the tick
    float heldDriveOffset_{0.0f};
    float heldGateDepthOffset_{0.0f};
    float heldSpectralOscALevel_{0.0f};
    float heldSpectralOscBLevel_{0.0f};
    float heldSpectralMorphOffset_{0.0f};
    float heldSpectralTiltOffset_{0.0f};
    /// False from noteOn() until processBlock computes the router for the note:
    /// a tick before that keeps the OSC pitch offsets noteOn() cleared.
    bool routerRanSinceNoteOn_{false};
    /// startNoteModulation() is due, and the note starts from silence
    bool noteModulationPending_{false};
    bool noteStartsSilent_{false};

    // Level and mix smoothers (BR-032, ruling R3): oscALevel_, oscBLevel_ and
    // mixPosition_ are their targets; stepped once per rendered sample.
    static constexpr float kLevelSmoothMs = 5.0f;
    OnePoleSmoother oscALevelSmoother_{1.0f};
    OnePoleSmoother oscBLevelSmoother_{1.0f};
    OnePoleSmoother mixPositionSmoother_{0.5f};
    float mixPositionModOffset_{0.0f};       ///< The engine's AllVoice MorphPosition offset
    float heldSpectralOscALevelBase_{1.0f};  ///< Smoothed OSC A level the last tick took
    float heldSpectralOscBLevelBase_{1.0f};  ///< Smoothed OSC B level the last tick took

    /// Snap the level and mix smoothers to their targets; the Spectral Morph
    /// levels take them at once, so a note started between ticks uses them.
    void snapLevelSmoothers() noexcept {
        oscALevelSmoother_.snapToTarget();
        oscBLevelSmoother_.snapToTarget();
        mixPositionSmoother_.snapToTarget();
        heldSpectralOscALevelBase_ = oscALevelSmoother_.getCurrentValue();
        heldSpectralOscBLevelBase_ = oscBLevelSmoother_.getCurrentValue();
    }
};

} // namespace Krate::DSP
