// ==============================================================================
// Ruinae Plugin - Engine Composition
// ==============================================================================
// Complete polyphonic Ruinae synthesizer engine composing all sub-components:
// - 16 pre-allocated RuinaeVoice instances (voice pool)
// - VoiceAllocator (polyphonic voice management)
// - MonoHandler (monophonic mode with legato/portamento)
// - NoteProcessor (pitch bend smoothing, velocity curves)
// - ModulationEngine (global modulation: LFOs, Chaos, Rungler, Macros)
// - 2x SVF (global stereo filter)
// - RuinaeEffectsChain (delay, reverb)
// - Master output with soft limiting, NaN/Inf flush
//
// Signal flow:
//   noteOn/Off -> VoiceAllocator/MonoHandler -> RuinaeVoice[0..15]
//   -> Stereo Pan + Sum -> Stereo Width -> Global Filter -> Effects Chain
//   -> Master Gain -> Soft Limit -> NaN/Inf Flush -> Output
//
// Feature: 044-engine-composition
// Reference: specs/044-engine-composition/spec.md
// ==============================================================================

#pragma once

// Layer 0
#include <krate/dsp/core/block_context.h>
#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/core/math_constants.h>
#include <krate/dsp/core/modulation_types.h>
#include <krate/dsp/core/pitch_utils.h>
#include <krate/dsp/core/sigmoid.h>

// Layer 1
#include <krate/dsp/primitives/adsr_envelope.h>
#include <krate/dsp/primitives/smoother.h>
#include <krate/dsp/primitives/svf.h>

// Layer 2
#include <krate/dsp/processors/mono_handler.h>
#include <krate/dsp/processors/note_processor.h>

// Shared DSP systems
#include <krate/dsp/systems/modulation_engine.h>
#include <krate/dsp/systems/poly_synth_engine.h>  // For VoiceMode enum
#include <krate/dsp/systems/voice_allocator.h>

// Plugin engine components (co-located)
#include "ruinae_effects_chain.h"
#include "ruinae_types.h"
#include "ruinae_voice.h"

// Standard library
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <tuple>
#include <utility>
#include <vector>

namespace Krate::DSP {

// =============================================================================
// RuinaeEngine Class (FR-001 through FR-044)
// =============================================================================

/// @brief Complete polyphonic Ruinae synthesizer engine (Layer 3).
///
/// Composes 16 pre-allocated RuinaeVoice instances with VoiceAllocator,
/// MonoHandler, NoteProcessor, ModulationEngine, global stereo SVF filter,
/// RuinaeEffectsChain, and master output into the top-level DSP system.
///
/// @par Thread Safety
/// Single-threaded model. All methods must be called from the same thread.
///
/// @par Real-Time Safety
/// processBlock() and all setters are fully real-time safe.
/// prepare() is NOT real-time safe (allocates scratch buffers).
class RuinaeEngine {
public:
    // =========================================================================
    // Constants (FR-002)
    // =========================================================================

    static constexpr size_t kMaxPolyphony = 16;
    static constexpr float kMinMasterGain = 0.0f;
    static constexpr float kMaxMasterGain = 2.0f;
    /// Shortest amp-envelope release, the note-off declick (R-162); the same
    /// 2 ms as the Hard voice-steal fade.
    static constexpr float kMinAmpReleaseMs = 2.0f;

    // =========================================================================
    // Lifecycle (FR-003, FR-004)
    // =========================================================================

    /// @brief Default constructor (FR-001).
    /// Pre-initializes all state variables. No heap allocation.
    RuinaeEngine() noexcept
    {
        noteOnTimestamps_.fill(0);
        voicePanPositions_.fill(0.5f);
    }

    /// @brief Initialize all sub-components for the given sample rate (FR-003).
    /// NOT real-time safe. Allocates scratch buffers.
    /// @param sampleRate Sample rate in Hz (must be > 0)
    /// @param maxBlockSize Maximum number of samples per processBlock call
    void prepare(double sampleRate, size_t maxBlockSize) noexcept {
        sampleRate_ = sampleRate;

        // Initialize all 16 voices. The Voice LFO Rate parameter spans the
        // same 0.01-50 Hz as LFO 1/2 (voice_lfo_params.h).
        for (auto& voice : voices_) {
            voice.prepare(sampleRate, maxBlockSize);
            voice.getVoiceLFO().setMaxFrequency(50.0f);
        }

        // Initialize sub-components
        allocator_.reset();
        [[maybe_unused]] auto initEvents = allocator_.setVoiceCount(polyphonyCount_);
        monoHandler_.prepare(sampleRate);
        noteProcessor_.prepare(sampleRate);

        // Initialize global stereo filter
        globalFilterL_.prepare(sampleRate);
        globalFilterL_.setMode(SVFMode::Lowpass);
        globalFilterL_.setCutoff(globalFilterCutoffHz_);
        globalFilterL_.setResonance(globalFilterResonance_);
        globalFilterR_.prepare(sampleRate);
        globalFilterR_.setMode(SVFMode::Lowpass);
        globalFilterR_.setCutoff(globalFilterCutoffHz_);
        globalFilterR_.setResonance(globalFilterResonance_);
        // Modulation sets cutoff and resonance once per sub-block: the SVF
        // glides its coefficients per sample instead of stepping them (R-047).
        snapGlobalFilterCoefficients();
        heldMod_ = HeldModulation{};

        // Initialize global modulation engine. The LFO Rate parameter spans
        // 0.01-50 Hz (lfo_params.h), above the LFO's default 20 Hz clamp.
        globalModEngine_.prepare(sampleRate, maxBlockSize);
        // The engine's cell driver: a fixed kModSubBlock grid at every rate
        // (ruling R2), with the one-cell analysis delay (R-051).
        globalModEngine_.prepareCells(kModSubBlock);
        globalModEngine_.setLFOMaxFrequency(50.0f);

        // Initialize effects chain
        effectsChain_.prepare(sampleRate, maxBlockSize);

        // Allocate scratch buffers
        voiceScratchBuffer_.resize(maxBlockSize, 0.0f);
        mixBufferL_.resize(maxBlockSize, 0.0f);
        mixBufferR_.resize(maxBlockSize, 0.0f);

        // Reset state
        timestampCounter_ = 0;
        noteOnTimestamps_.fill(0);
        monoVoiceNote_ = -1;
        monoNoteIds_.fill(-1);
        hardSteals_.fill(HardStealFade{});
        hardStealFadeSamples_ = std::max<size_t>(
            1, static_cast<size_t>(std::lround(kHardStealFadeSeconds * sampleRate)));

        // Recalculate pan positions
        recalculatePanPositions();

        // Level and image smoothers (BR-032, ruling R3); they snap to their
        // targets on the first rendered sample (processBlock).
        const auto rate = static_cast<float>(sampleRate);
        masterGainSmoother_.configure(kMasterGainSmoothMs, rate);
        stereoWidthSmoother_.configure(kImageSmoothMs, rate);
        stereoSpreadSmoother_.configure(kImageSmoothMs, rate);
        snapSmoothersPending_ = true;

        prepared_ = true;
    }

    /// @brief Clear all internal state without reallocation (FR-004).
    /// After reset(), no voices are active and processBlock produces silence.
    /// Real-time safe.
    void reset() noexcept {
        for (auto& voice : voices_) {
            voice.reset();
        }
        pendingTransientLevel_ = 0.0f;
        allocator_.reset();
        [[maybe_unused]] auto resetEvents = allocator_.setVoiceCount(polyphonyCount_);
        monoHandler_.reset();
        noteProcessor_.reset();
        globalFilterL_.reset();
        globalFilterR_.reset();
        globalModEngine_.reset();
        effectsChain_.reset();
        heldMod_ = HeldModulation{};

        // Clear scratch buffers
        std::fill(voiceScratchBuffer_.begin(), voiceScratchBuffer_.end(), 0.0f);
        std::fill(mixBufferL_.begin(), mixBufferL_.end(), 0.0f);
        std::fill(mixBufferR_.begin(), mixBufferR_.end(), 0.0f);

        // Reset state tracking
        timestampCounter_ = 0;
        noteOnTimestamps_.fill(0);
        monoVoiceNote_ = -1;
        monoNoteIds_.fill(-1);
        hardSteals_.fill(HardStealFade{});
        snapSmoothersPending_ = true;
    }

    // =========================================================================
    // Note Dispatch (FR-005 through FR-009)
    // =========================================================================

    /// @brief Dispatch a note-on event (FR-005, FR-007).
    /// In Poly mode, routes through VoiceAllocator.
    /// In Mono mode, routes through MonoHandler.
    /// @param note MIDI note number (0-127)
    /// @param velocity MIDI velocity (0-127, 0 treated as noteOff)
    /// @param legato Glide a sounding voice instead of starting one (arp Slide)
    /// @param continuesLegatoBatch In Poly mode, this legato note belongs to the
    ///        same Slide step as the previous legato note although a processBlock
    ///        ran in between (a strummed chord); see dispatchPolyLegatoNoteOn.
    void noteOn(uint8_t note, uint8_t velocity, bool legato = false,
                bool continuesLegatoBatch = false) noexcept {
        (void)startNote(note, velocity, legato, continuesLegatoBatch);
    }

    /// @brief Dispatch a note-off event (FR-006, FR-008).
    /// @param note MIDI note number (0-127)
    void noteOff(uint8_t note) noexcept {
        if (!prepared_) return;

        if (mode_ == VoiceMode::Poly) {
            dispatchPolyNoteOff(note);
        } else {
            dispatchMonoNoteOff(note);
        }
    }

    // =========================================================================
    // MPE Note Identity & Expression
    // =========================================================================

    /// @brief noteId-aware noteOn for MPE support.
    /// Only the voice that started sounding this note takes its noteId; a
    /// note-on that sounds nothing (rejected, velocity 0, a mono note that does
    /// not win the priority) stamps no voice (R-167, R-168).
    void noteOn(uint8_t note, uint8_t velocity, int32_t noteId, bool legato = false) noexcept {
        if (!prepared_) return;
        const int voice = startNote(note, velocity, legato, false);
        if (noteId < 0) return;
        if (mode_ != VoiceMode::Poly) monoNoteIds_[note] = noteId;
        if (voice < 0) return;
        voices_[static_cast<size_t>(voice)].setNoteId(noteId);
        voices_[static_cast<size_t>(voice)].setMidiNote(static_cast<int>(note));
    }

    /// @brief noteId-aware noteOff for MPE support.
    /// A note-off whose noteId no longer owns the note was superseded by a later
    /// note-on of the same pitch and is ignored (R-035).
    void noteOff(uint8_t note, int32_t noteId) noexcept {
        if (!prepared_) return;
        if (noteId < 0) {
            noteOff(note);
            return;
        }

        if (mode_ == VoiceMode::Poly) {
            for (size_t i = 0; i < polyphonyCount_; ++i) {
                // A voice fading for a Hard steal holds its queued note's id
                if (voices_[i].noteId() == noteId &&
                    (voices_[i].isActive() || hardSteals_[i].remaining > 0)) {
                    // Release this voice's own allocator slot, whatever pitch the event names
                    const int slotNote = allocator_.getVoiceNote(i);
                    if (allocator_.getVoiceState(i) == VoiceState::Active && slotNote >= 0) {
                        dispatchPolyNoteOff(static_cast<uint8_t>(slotNote));
                    } else {
                        releasePolyVoice(i);
                    }
                    voices_[i].setNoteId(-1);
                    return;
                }
            }
            return;
        }

        const int32_t owner = monoNoteIds_[note];
        if (owner >= 0 && owner != noteId) return;
        dispatchMonoNoteOff(note);
    }

    /// @brief Find a voice by its VST3 noteId.
    /// @return Pointer to matching voice, or nullptr if not found.
    RuinaeVoice* findVoiceByNoteId(int32_t noteId) noexcept {
        if (noteId < 0) return nullptr;
        for (size_t i = 0; i < polyphonyCount_; ++i) {
            if (voices_[i].noteId() == noteId && voices_[i].isActive()) {
                return &voices_[i];
            }
        }
        return nullptr;
    }

    /// @brief Apply a NoteExpression value to the voice with the given noteId.
    /// A note that waits for a Hard-steal fade gets it when it starts: the voice
    /// still sounds the note it replaces (RUI-F102).
    void setNoteExpression(int32_t noteId, uint32_t typeId, double value) noexcept {
        const int fading = voiceFadingForNoteId(noteId);
        HardStealFade* queued = fading >= 0 ? &hardSteals_[static_cast<size_t>(fading)] : nullptr;
        RuinaeVoice* voice = queued ? nullptr : findVoiceByNoteId(noteId);
        if (!queued && !voice) return;

        // NoteExpressionTypeIDs: kVolumeTypeID=0, kPanTypeID=1,
        // kTuningTypeID=2, kBrightnessTypeID=5
        switch (typeId) {
            case 2: { // kTuningTypeID
                // VST3 tuning: 0.5 = center, range ±120 semitones
                const float semitones = 240.0f * (static_cast<float>(value) - 0.5f);
                if (queued) queued->tuning = semitones;
                else voice->setExpressionTuning(semitones);
                break;
            }
            case 0: { // kVolumeTypeID
                // VST3 volume: 0-1, mapped to 0-4x gain
                const float gain = static_cast<float>(value) * 4.0f;
                if (queued) queued->volume = gain;
                else voice->setExpressionVolume(gain);
                break;
            }
            case 5: { // kBrightnessTypeID
                const auto brightness = static_cast<float>(value);
                if (queued) queued->brightness = brightness;
                else voice->setExpressionBrightness(brightness);
                break;
            }
            default:
                break;
        }
    }

    // =========================================================================
    // Polyphony Configuration (FR-010)
    // =========================================================================

    /// @brief Set the number of available voices (FR-010).
    /// Clamped to [1, kMaxPolyphony]. Releases excess voices; they keep
    /// rendering until their release ends.
    /// @param count Number of voices to use
    void setPolyphony(size_t count) noexcept {
        count = std::max<size_t>(count, 1);
        count = std::min(count, kMaxPolyphony);

        polyphonyCount_ = count;

        // Forward to allocator, which returns NoteOff events for excess voices
        auto events = allocator_.setVoiceCount(count);
        for (const auto& event : events) {
            if (event.type == VoiceEvent::Type::NoteOff) {
                releasePolyVoice(event.voiceIndex);
            }
        }

        // A voice that still sounds keeps its place; its next note takes the
        // new one (RUI-F104)
        for (size_t i = 0; i < kMaxPolyphony; ++i) {
            if (!voiceSounds(i)) placeVoice(i);
        }
    }

    // =========================================================================
    // Voice Mode (FR-011)
    // =========================================================================

    /// @brief Switch between Poly and Mono modes (FR-011).
    /// When switching Poly->Mono: the newest voice whose key is still held
    /// survives at index 0 and every held key enters the mono note stack; a
    /// released voice is never re-gated. When switching Mono->Poly: voice 0
    /// continues under its held key, which the allocator then tracks.
    /// Released voices finish their tails in either mode.
    /// @param mode Target voice mode
    void setMode(VoiceMode mode) noexcept {
        if (mode == mode_) return; // No-op if same mode

        // Mono rendering has no steal fades: a fade still running starts its
        // queued note now, so the mode switch sees settled voices.
        for (size_t i = 0; i < kMaxPolyphony; ++i) {
            if (hardSteals_[i].remaining > 0) finishHardSteal(i);
        }

        if (mode == VoiceMode::Mono) {
            switchPolyToMono();
        } else {
            switchMonoToPoly();
        }

        mode_ = mode;
    }

    // =========================================================================
    // Stereo Voice Mixing (FR-012, FR-013, FR-014)
    // =========================================================================

    /// @brief Set stereo spread for voice panning (FR-013).
    /// 0.0 = all voices center, 1.0 = fully spread across stereo field.
    /// @param spread Spread amount [0.0, 1.0]
    void setStereoSpread(float spread) noexcept {
        if (detail::isNaN(spread) || detail::isInf(spread)) return;
        stereoSpread_ = std::clamp(spread, 0.0f, 1.0f);
        stereoSpreadSmoother_.setTarget(stereoSpread_);
        for (size_t i = 0; i < kMaxPolyphony; ++i) scalePanPosition(i);
    }
    [[nodiscard]] float getStereoSpread() const noexcept { return stereoSpread_; }

    /// @brief Set stereo width (FR-014).
    /// 0.0 = mono, 1.0 = natural stereo, 2.0 = extra wide.
    /// @param width Width amount [0.0, 2.0]
    void setStereoWidth(float width) noexcept {
        if (detail::isNaN(width) || detail::isInf(width)) return;
        stereoWidth_ = std::clamp(width, 0.0f, 2.0f);
        stereoWidthSmoother_.setTarget(stereoWidth_);
    }
    [[nodiscard]] float getStereoWidth() const noexcept { return stereoWidth_; }

    // =========================================================================
    // Global Filter (FR-015, FR-016, FR-017)
    // =========================================================================

    /// @brief Enable/disable the global post-mix filter (FR-015).
    void setGlobalFilterEnabled(bool enabled) noexcept {
        // The coefficients do not glide while the filter is off: start from
        // the current targets rather than from the value it was switched off at.
        if (enabled && !globalFilterEnabled_) snapGlobalFilterCoefficients();
        globalFilterEnabled_ = enabled;
    }

    /// @brief Set global filter cutoff frequency (FR-016).
    void setGlobalFilterCutoff(float hz) noexcept {
        if (detail::isNaN(hz) || detail::isInf(hz)) return;
        globalFilterCutoffHz_ = std::clamp(hz, 20.0f, 20000.0f);
        globalFilterL_.setCutoff(globalFilterCutoffHz_);
        globalFilterR_.setCutoff(globalFilterCutoffHz_);
    }
    [[nodiscard]] float getGlobalFilterCutoff() const noexcept { return globalFilterCutoffHz_; }

    /// @brief Set global filter resonance (FR-016).
    void setGlobalFilterResonance(float q) noexcept {
        if (detail::isNaN(q) || detail::isInf(q)) return;
        globalFilterResonance_ = std::clamp(q, 0.1f, 30.0f);
        globalFilterL_.setResonance(globalFilterResonance_);
        globalFilterR_.setResonance(globalFilterResonance_);
    }
    [[nodiscard]] float getGlobalFilterResonance() const noexcept { return globalFilterResonance_; }

    /// @brief Set global filter mode (FR-017).
    void setGlobalFilterType(SVFMode mode) noexcept {
        globalFilterL_.setMode(mode);
        globalFilterR_.setMode(mode);
    }

    // =========================================================================
    // Global Modulation (FR-018, FR-019, FR-020, FR-021)
    // =========================================================================

    /// @brief Set a global modulation routing (FR-019).
    /// @param curve  Response curve shape (default: Linear)
    /// @param scaleMul  Contribution multiplier applied after the amount clamp, so
    ///                  x2 / x4 extend the depth; the per-destination +/-1 clamp of
    ///                  the summed offset still bounds it (default: 1.0 = no scaling)
    /// @param bypass  If true, route is inactive (default: false)
    /// @param smoothMs  Per-route signal smoothing time in ms (0 = off)
    void setGlobalModRoute(int slot, ModSource source,
                           RuinaeModDest dest, float amount,
                           ModCurve curve = ModCurve::Linear,
                           float scaleMul = 1.0f,
                           bool bypass = false,
                           float smoothMs = 0.0f) noexcept {
        if (slot < 0 || std::cmp_greater_equal(slot, kMaxModRoutings)) return;

        ModRouting routing;
        routing.source = source;
        routing.destParamId = static_cast<uint32_t>(dest);
        routing.amount = std::clamp(amount, -1.0f, 1.0f) * scaleMul;
        routing.curve = curve;
        routing.smoothMs = smoothMs;
        routing.active = !bypass && (source != ModSource::None);
        globalModEngine_.setRouting(static_cast<size_t>(slot), routing);
    }

    /// @brief Clear a global modulation routing (FR-019).
    void clearGlobalModRoute(int slot) noexcept {
        if (slot < 0 || std::cmp_greater_equal(slot, kMaxModRoutings)) return;
        globalModEngine_.clearRouting(static_cast<size_t>(slot));
    }

    // =========================================================================
    // Global Modulation Source Config (FR-022)
    // =========================================================================

    void setGlobalLFO1Rate(float hz) noexcept { globalModEngine_.setLFO1Rate(hz); }
    void setGlobalLFO1Waveform(Waveform shape) noexcept { globalModEngine_.setLFO1Waveform(shape); }
    void setGlobalLFO2Rate(float hz) noexcept { globalModEngine_.setLFO2Rate(hz); }
    void setGlobalLFO2Waveform(Waveform shape) noexcept { globalModEngine_.setLFO2Waveform(shape); }
    void setGlobalLFO1TempoSync(bool enabled) noexcept { globalModEngine_.setLFO1TempoSync(enabled); }
    void setGlobalLFO2TempoSync(bool enabled) noexcept { globalModEngine_.setLFO2TempoSync(enabled); }

    // LFO 1 extended params
    void setGlobalLFO1PhaseOffset(float degrees) noexcept { globalModEngine_.setLFO1PhaseOffset(degrees); }
    void setGlobalLFO1Retrigger(bool enabled) noexcept { globalModEngine_.setLFO1Retrigger(enabled); }
    void setGlobalLFO1NoteValue(NoteValue value, NoteModifier modifier = NoteModifier::None) noexcept {
        globalModEngine_.setLFO1NoteValue(value, modifier);
    }
    void setGlobalLFO1Unipolar(bool enabled) noexcept { globalModEngine_.setLFO1Unipolar(enabled); }
    void setGlobalLFO1Depth(float depth) noexcept { globalModEngine_.setLFO1Depth(depth); }
    void setGlobalLFO1FadeIn(float ms) noexcept { globalModEngine_.setLFO1FadeIn(ms); }
    void setGlobalLFO1Symmetry(float value) noexcept { globalModEngine_.setLFO1Symmetry(value); }
    void setGlobalLFO1Quantize(int steps) noexcept { globalModEngine_.setLFO1Quantize(steps); }

    // LFO 2 extended params
    void setGlobalLFO2PhaseOffset(float degrees) noexcept { globalModEngine_.setLFO2PhaseOffset(degrees); }
    void setGlobalLFO2Retrigger(bool enabled) noexcept { globalModEngine_.setLFO2Retrigger(enabled); }
    void setGlobalLFO2NoteValue(NoteValue value, NoteModifier modifier = NoteModifier::None) noexcept {
        globalModEngine_.setLFO2NoteValue(value, modifier);
    }
    void setGlobalLFO2Unipolar(bool enabled) noexcept { globalModEngine_.setLFO2Unipolar(enabled); }
    void setGlobalLFO2Depth(float depth) noexcept { globalModEngine_.setLFO2Depth(depth); }
    void setGlobalLFO2FadeIn(float ms) noexcept { globalModEngine_.setLFO2FadeIn(ms); }
    void setGlobalLFO2Symmetry(float value) noexcept { globalModEngine_.setLFO2Symmetry(value); }
    void setGlobalLFO2Quantize(int steps) noexcept { globalModEngine_.setLFO2Quantize(steps); }
    void setChaosSpeed(float speed) noexcept { globalModEngine_.setChaosSpeed(speed); }
    void setChaosModel(ChaosModel model) noexcept { globalModEngine_.setChaosModel(model); }
    void setChaosTempoSync(bool enabled) noexcept { globalModEngine_.setChaosTempoSync(enabled); }
    void setChaosDepth(float depth) noexcept { globalModEngine_.setChaosDepth(depth); }
    void setChaosNoteValue(NoteValue value, NoteModifier modifier = NoteModifier::None) noexcept {
        globalModEngine_.setChaosNoteValue(value, modifier);
    }

    void setMacroValue(size_t index, float value) noexcept {
        globalModEngine_.setMacroValue(index, value);
    }

    // Rungler source setters (FR-010, Spec 057)
    void setRunglerOsc1Freq(float hz) noexcept { globalModEngine_.setRunglerOsc1Freq(hz); }
    void setRunglerOsc2Freq(float hz) noexcept { globalModEngine_.setRunglerOsc2Freq(hz); }
    void setRunglerDepth(float depth) noexcept { globalModEngine_.setRunglerDepth(depth); }
    void setRunglerFilter(float amount) noexcept { globalModEngine_.setRunglerFilter(amount); }
    void setRunglerBits(size_t bits) noexcept { globalModEngine_.setRunglerBits(bits); }
    void setRunglerLoopMode(bool loop) noexcept { globalModEngine_.setRunglerLoopMode(loop); }

    // Env Follower source setters
    void setEnvFollowerSensitivity(float v) noexcept { globalModEngine_.setEnvFollowerSensitivity(v); }
    void setEnvFollowerAttack(float ms) noexcept { globalModEngine_.setEnvFollowerAttack(ms); }
    void setEnvFollowerRelease(float ms) noexcept { globalModEngine_.setEnvFollowerRelease(ms); }

    // Sample & Hold source setters
    void setSampleHoldRate(float hz) noexcept { globalModEngine_.setSampleHoldRate(hz); }
    void setSampleHoldSyncBeats(double beats) noexcept { globalModEngine_.setSampleHoldSyncBeats(beats); }
    void setSampleHoldSlew(float ms) noexcept { globalModEngine_.setSampleHoldSlew(ms); }

    // Random source setters
    // NOTE: setRandomTempoSync and setRandomTempo are NOT forwarded -- Random sync is handled
    // entirely at processor level via NoteValue-to-Hz conversion (same pattern as S&H)
    void setRandomRate(float hz) noexcept { globalModEngine_.setRandomRate(hz); }
    void setRandomSyncBeats(double beats) noexcept { globalModEngine_.setRandomSyncBeats(beats); }
    void setRandomSmoothness(float v) noexcept { globalModEngine_.setRandomSmoothness(v); }

    // Pitch Follower source setters
    void setPitchFollowerMinHz(float hz) noexcept { globalModEngine_.setPitchFollowerMinHz(hz); }
    void setPitchFollowerMaxHz(float hz) noexcept { globalModEngine_.setPitchFollowerMaxHz(hz); }
    void setPitchFollowerConfidence(float v) noexcept { globalModEngine_.setPitchFollowerConfidence(v); }
    void setPitchFollowerTrackingSpeed(float ms) noexcept { globalModEngine_.setPitchFollowerTrackingSpeed(ms); }

    // Transient Detector source setters
    void setTransientSensitivity(float v) noexcept { globalModEngine_.setTransientSensitivity(v); }
    void setTransientAttack(float ms) noexcept { globalModEngine_.setTransientAttack(ms); }
    void setTransientDecay(float ms) noexcept { globalModEngine_.setTransientDecay(ms); }

    // External source slots (plugin-injectable modulation sources)
    void setExternalSourceValue(uint8_t slot, float value) noexcept {
        globalModEngine_.setExternalSourceValue(slot, value);
    }

    /// @brief Set sidechain audio input for the current block.
    /// When connected, EnvFollower/PitchFollower/Transient analyze this instead
    /// of the synth's own output. Pointers are cleared after each processBlock.
    void setSidechainInput(const float* left, const float* right) noexcept {
        sidechainL_ = left;
        sidechainR_ = right;
    }

    // =========================================================================
    // Modulation State Query (for UI feedback)
    // =========================================================================

    /// @brief Get the current global modulation offset for a destination.
    /// Call after processBlock() to read the most recent modulation state.
    [[nodiscard]] float getGlobalModOffset(RuinaeModDest dest) const noexcept {
        return globalModEngine_.getModulationOffset(static_cast<uint32_t>(dest));
    }

    /// @brief Get the base (unmodulated) mix position [0,1].
    [[nodiscard]] float getBaseMixPosition() const noexcept { return voiceMixPosition_; }

    /// @brief Get the base (unmodulated) mix tilt in dB [-12,+12].
    [[nodiscard]] float getBaseMixTilt() const noexcept { return voiceMixTilt_; }

    // =========================================================================
    // Performance Controllers (FR-023, FR-024, FR-025)
    // =========================================================================

    /// @brief Set pitch bend value (FR-023).
    /// @param bipolar Pitch bend value [-1.0, +1.0]
    void setPitchBend(float bipolar) noexcept {
        if (detail::isNaN(bipolar) || detail::isInf(bipolar)) return;
        bipolar = std::clamp(bipolar, -1.0f, 1.0f);
        noteProcessor_.setPitchBend(bipolar);
    }

    /// @brief Set aftertouch value forwarded to all voices (FR-024).
    /// @param value Aftertouch pressure [0.0, 1.0]
    void setAftertouch(float value) noexcept {
        if (detail::isNaN(value) || detail::isInf(value)) return;
        value = std::clamp(value, 0.0f, 1.0f);
        for (auto& voice : voices_) {
            voice.setAftertouch(value);
        }
    }

    /// @brief Set mod wheel value as macro 0 (FR-025).
    /// @param value Mod wheel position [0.0, 1.0]
    void setModWheel(float value) noexcept {
        if (detail::isNaN(value) || detail::isInf(value)) return;
        value = std::clamp(value, 0.0f, 1.0f);
        globalModEngine_.setMacroValue(0, value);
    }

    // =========================================================================
    // Effects Chain (FR-026, FR-027, FR-028)
    // =========================================================================

    /// @brief Direct access to the effects chain (for modulation type crossfade).
    RuinaeEffectsChain& effectsChain() noexcept { return effectsChain_; }
    [[nodiscard]] const RuinaeEffectsChain& effectsChain() const noexcept { return effectsChain_; }

    void setDelayEnabled(bool enabled) noexcept { effectsChain_.setDelayEnabled(enabled); }
    void setReverbEnabled(bool enabled) noexcept { effectsChain_.setReverbEnabled(enabled); }

    void setDelayType(RuinaeDelayType type) noexcept { effectsChain_.setDelayType(type); }
    void setDelayTypeDirect(RuinaeDelayType type) noexcept { effectsChain_.setDelayTypeDirect(type); }
    void setDelayTime(float ms) noexcept { effectsChain_.setDelayTime(ms); }
    void setDelayFeedback(float amount) noexcept { effectsChain_.setDelayFeedback(amount); }
    void setDelayMix(float mix) noexcept {
        baseDelayMix_ = std::clamp(mix, 0.0f, 1.0f);
        effectsChain_.setDelayMix(baseDelayMix_);
    }

    // Digital delay type-specific
    void setDelayDigitalEra(int era) noexcept { effectsChain_.setDelayDigitalEra(era); }
    void setDelayDigitalAge(float amount) noexcept { effectsChain_.setDelayDigitalAge(amount); }
    void setDelayDigitalLimiter(int character) noexcept { effectsChain_.setDelayDigitalLimiter(character); }
    void setDelayDigitalModDepth(float depth) noexcept { effectsChain_.setDelayDigitalModDepth(depth); }
    void setDelayDigitalModRate(float rateHz) noexcept { effectsChain_.setDelayDigitalModRate(rateHz); }
    void setDelayDigitalModWaveform(int waveform) noexcept { effectsChain_.setDelayDigitalModWaveform(waveform); }
    void setDelayDigitalWidth(float percent) noexcept { effectsChain_.setDelayDigitalWidth(percent); }
    void setDelayDigitalWavefoldAmount(float amount) noexcept { effectsChain_.setDelayDigitalWavefoldAmount(amount); }
    void setDelayDigitalWavefoldModel(int model) noexcept { effectsChain_.setDelayDigitalWavefoldModel(model); }
    void setDelayDigitalWavefoldSymmetry(float sym) noexcept { effectsChain_.setDelayDigitalWavefoldSymmetry(sym); }

    // Tape delay type-specific
    void setDelayTapeMotorInertia(float ms) noexcept { effectsChain_.setDelayTapeMotorInertia(ms); }
    void setDelayTapeWear(float amount) noexcept { effectsChain_.setDelayTapeWear(amount); }
    void setDelayTapeSaturation(float amount) noexcept { effectsChain_.setDelayTapeSaturation(amount); }
    void setDelayTapeAge(float amount) noexcept { effectsChain_.setDelayTapeAge(amount); }
    void setDelayTapeSpliceEnabled(bool enabled) noexcept { effectsChain_.setDelayTapeSpliceEnabled(enabled); }
    void setDelayTapeSpliceIntensity(float intensity) noexcept { effectsChain_.setDelayTapeSpliceIntensity(intensity); }
    void setDelayTapeHeadEnabled(size_t idx, bool enabled) noexcept { effectsChain_.setDelayTapeHeadEnabled(idx, enabled); }
    void setDelayTapeHeadLevel(size_t idx, float dB) noexcept { effectsChain_.setDelayTapeHeadLevel(idx, dB); }
    void setDelayTapeHeadPan(size_t idx, float pan) noexcept { effectsChain_.setDelayTapeHeadPan(idx, pan); }

    // Granular delay type-specific
    void setDelayGranularSize(float ms) noexcept { effectsChain_.setDelayGranularSize(ms); }
    void setDelayGranularDensity(float gps) noexcept { effectsChain_.setDelayGranularDensity(gps); }
    void setDelayGranularPitch(float st) noexcept { effectsChain_.setDelayGranularPitch(st); }
    void setDelayGranularPitchSpray(float amt) noexcept { effectsChain_.setDelayGranularPitchSpray(amt); }
    void setDelayGranularPitchQuant(int mode) noexcept { effectsChain_.setDelayGranularPitchQuant(mode); }
    void setDelayGranularPositionSpray(float amt) noexcept { effectsChain_.setDelayGranularPositionSpray(amt); }
    void setDelayGranularReverseProb(float prob) noexcept { effectsChain_.setDelayGranularReverseProb(prob); }
    void setDelayGranularPanSpray(float amt) noexcept { effectsChain_.setDelayGranularPanSpray(amt); }
    void setDelayGranularJitter(float amt) noexcept { effectsChain_.setDelayGranularJitter(amt); }
    void setDelayGranularTexture(float amt) noexcept { effectsChain_.setDelayGranularTexture(amt); }
    void setDelayGranularWidth(float amt) noexcept { effectsChain_.setDelayGranularWidth(amt); }
    void setDelayGranularEnvelope(int type) noexcept { effectsChain_.setDelayGranularEnvelope(type); }
    void setDelayGranularFreeze(bool frozen) noexcept { effectsChain_.setDelayGranularFreeze(frozen); }

    // Spectral delay type-specific
    void setDelaySpectralFFTSize(int index) noexcept { effectsChain_.setDelaySpectralFFTSize(index); }
    void setDelaySpectralSpread(float ms) noexcept { effectsChain_.setDelaySpectralSpread(ms); }
    void setDelaySpectralDirection(int dir) noexcept { effectsChain_.setDelaySpectralDirection(dir); }
    void setDelaySpectralCurve(int curve) noexcept { effectsChain_.setDelaySpectralCurve(curve); }
    void setDelaySpectralTilt(float tilt) noexcept { effectsChain_.setDelaySpectralTilt(tilt); }
    void setDelaySpectralDiffusion(float amt) noexcept { effectsChain_.setDelaySpectralDiffusion(amt); }
    void setDelaySpectralWidth(float amt) noexcept { effectsChain_.setDelaySpectralWidth(amt); }
    void setDelaySpectralFreeze(bool enabled) noexcept { effectsChain_.setDelaySpectralFreeze(enabled); }

    // PingPong delay type-specific
    void setDelayPingPongRatio(int ratio) noexcept { effectsChain_.setDelayPingPongRatio(ratio); }
    void setDelayPingPongCrossFeed(float amt) noexcept { effectsChain_.setDelayPingPongCrossFeed(amt); }
    void setDelayPingPongWidth(float pct) noexcept { effectsChain_.setDelayPingPongWidth(pct); }
    void setDelayPingPongModDepth(float depth) noexcept { effectsChain_.setDelayPingPongModDepth(depth); }
    void setDelayPingPongModRate(float hz) noexcept { effectsChain_.setDelayPingPongModRate(hz); }

    void setReverbParams(const ReverbParams& params) noexcept { effectsChain_.setReverbParams(params); }
    void setReverbType(int type) noexcept { effectsChain_.setReverbType(type); }
    void setReverbTypeDirect(int type) noexcept { effectsChain_.setReverbTypeDirect(type); }
    [[nodiscard]] int activeReverbTypeForTest() const noexcept { return effectsChain_.activeReverbTypeForTest(); }
    [[nodiscard]] bool isReverbCrossfadingForTest() const noexcept { return effectsChain_.isReverbCrossfadingForTest(); }

    // Phaser
    void setPhaserEnabled(bool enabled) noexcept { effectsChain_.setPhaserEnabled(enabled); }
    void setPhaserRate(float hz) noexcept { effectsChain_.setPhaserRate(hz); }
    void setPhaserDepth(float amount) noexcept { effectsChain_.setPhaserDepth(amount); }
    void setPhaserFeedback(float amount) noexcept { effectsChain_.setPhaserFeedback(amount); }
    void setPhaserMix(float mix) noexcept { effectsChain_.setPhaserMix(mix); }
    void setPhaserStages(int stages) noexcept { effectsChain_.setPhaserStages(stages); }
    void setPhaserCenterFrequency(float hz) noexcept { effectsChain_.setPhaserCenterFrequency(hz); }
    void setPhaserStereoSpread(float degrees) noexcept { effectsChain_.setPhaserStereoSpread(degrees); }
    void setPhaserWaveform(int waveform) noexcept { effectsChain_.setPhaserWaveform(waveform); }
    void setPhaserTempoSync(bool enabled) noexcept { effectsChain_.setPhaserTempoSync(enabled); }
    void setPhaserNoteValue(NoteValue value, NoteModifier modifier) noexcept {
        effectsChain_.setPhaserNoteValue(value, modifier);
    }
    void setPhaserTempo(float bpm) noexcept { effectsChain_.setPhaserTempo(bpm); }

    // Harmonizer (spec 067)
    void setHarmonizerEnabled(bool enabled) noexcept { effectsChain_.setHarmonizerEnabled(enabled); }
    void setHarmonizerHarmonyMode(int mode) noexcept { effectsChain_.setHarmonizerHarmonyMode(mode); }
    void setHarmonizerKey(int rootNote) noexcept { effectsChain_.setHarmonizerKey(rootNote); }
    void setHarmonizerScale(int scaleType) noexcept { effectsChain_.setHarmonizerScale(scaleType); }
    void setHarmonizerPitchShiftMode(int mode) noexcept { effectsChain_.setHarmonizerPitchShiftMode(mode); }
    void setHarmonizerFormantPreserve(bool enabled) noexcept { effectsChain_.setHarmonizerFormantPreserve(enabled); }
    void setHarmonizerNumVoices(int count) noexcept { effectsChain_.setHarmonizerNumVoices(count); }
    void setHarmonizerDryLevel(float dB) noexcept { effectsChain_.setHarmonizerDryLevel(dB); }
    void setHarmonizerWetLevel(float dB) noexcept { effectsChain_.setHarmonizerWetLevel(dB); }
    void setHarmonizerVoiceInterval(int voiceIndex, int steps) noexcept { effectsChain_.setHarmonizerVoiceInterval(voiceIndex, steps); }
    void setHarmonizerVoiceLevel(int voiceIndex, float dB) noexcept { effectsChain_.setHarmonizerVoiceLevel(voiceIndex, dB); }
    void setHarmonizerVoicePan(int voiceIndex, float pan) noexcept { effectsChain_.setHarmonizerVoicePan(voiceIndex, pan); }
    void setHarmonizerVoiceDelay(int voiceIndex, float ms) noexcept { effectsChain_.setHarmonizerVoiceDelay(voiceIndex, ms); }
    void setHarmonizerVoiceDetune(int voiceIndex, float cents) noexcept { effectsChain_.setHarmonizerVoiceDetune(voiceIndex, cents); }

    /// @brief Get total processing latency from effects chain (FR-028): 0 (R-055).
    [[nodiscard]] static constexpr size_t getLatencySamples() noexcept {
        return RuinaeEffectsChain::getLatencySamples();
    }

    // =========================================================================
    // Master Output (FR-029, FR-030, FR-031)
    // =========================================================================

    /// @brief Set master output gain (FR-029).
    void setMasterGain(float gain) noexcept {
        if (detail::isNaN(gain) || detail::isInf(gain)) return;
        masterGain_ = std::clamp(gain, kMinMasterGain, kMaxMasterGain);
        masterGainSmoother_.setTarget(masterGain_);
    }
    [[nodiscard]] float getMasterGain() const noexcept { return masterGain_; }

    /// @brief Enable/disable the soft limiter (FR-030).
    void setSoftLimitEnabled(bool enabled) noexcept {
        softLimitEnabled_ = enabled;
    }

    /// @brief Legacy setter — gain compensation has been removed.
    /// Kept for preset/settings compatibility (the hidden parameter is still serialized).
    /// The engine now sums voices naturally and relies on the soft limiter.
    void setGainCompensationEnabled([[maybe_unused]] bool enabled) noexcept {
        // No-op: dynamic voice-count gain compensation removed to eliminate
        // audible gain pumping artifacts when releasing voices finish.
    }

    // =========================================================================
    // Processing (FR-032 through FR-034)
    // =========================================================================

    /// @brief Process one block of stereo audio samples (FR-032).
    ///
    /// Processing flow:
    /// 1.  Clear mix buffers
    /// 2.  Build BlockContext, set tempo on components
    /// Steps 3-15 run per piece of a fixed kModSubBlock grid counted across
    /// buffers; steps 3-6 only at the start of a grid cell:
    /// 3.  Process global modulation with the previous cell's analysis signal
    /// 4.  Read global modulation offsets for engine-level params
    /// 5.  Apply global modulation to filter cutoff, master volume, etc.
    /// 6.  Process pitch bend smoother
    /// 7.  Process each active voice: frequency update, processBlock, stereo pan
    /// 8.  Apply stereo width (Mid/Side)
    /// 9.  Apply global filter (if enabled)
    /// 10. Process effects chain in-place
    /// 11. Apply master gain
    /// 12. Apply soft limiter (if enabled)
    /// 13. Flush NaN/Inf to 0.0
    /// 14. Write to output
    /// 15. Copy output (or sidechain) to the analysis buffers for the next cell
    /// 16. Deferred voiceFinished notifications
    ///
    /// @param left Pointer to left channel output buffer
    /// @param right Pointer to right channel output buffer
    /// @param numSamples Number of samples to process
    void processBlock(float* left, float* right, size_t numSamples) noexcept {
        // Legato noteOns after this block start a new batch (R-028).
        ++legatoSerial_;

        // Early-out: not prepared or zero samples
        if (!prepared_ || numSamples == 0) {
            if (left != nullptr) {
                std::fill(left, left + numSamples, 0.0f);
            }
            if (right != nullptr) {
                std::fill(right, right + numSamples, 0.0f);
            }
            return;
        }

        // The first rendered sample after prepare() or reset() starts on the
        // values set since, with no glide (a fresh instance, a preset load).
        if (snapSmoothersPending_) {
            masterGainSmoother_.snapToTarget();
            stereoWidthSmoother_.snapToTarget();
            stereoSpreadSmoother_.snapToTarget();
            snapSmoothersPending_ = false;
        }

        // Defensive: clamp to scratch buffer size
        numSamples = std::min(numSamples, voiceScratchBuffer_.size());

        // Step 1: Clear stereo mix buffers
        std::fill(mixBufferL_.begin(), mixBufferL_.begin() + numSamples, 0.0f);
        std::fill(mixBufferR_.begin(), mixBufferR_.begin() + numSamples, 0.0f);

        // Step 2: Build block context
        BlockContext ctx{};
        ctx.sampleRate = sampleRate_;
        ctx.blockSize = numSamples;
        ctx.tempoBPM = blockContext_.tempoBPM;
        ctx.isPlaying = blockContext_.isPlaying;
        ctx.transportPositionSamples = blockContext_.transportPositionSamples;
        ctx.projectTimeMusic = blockContext_.projectTimeMusic;
        ctx.projectTimeMusicValid = blockContext_.projectTimeMusicValid;

        // Sync trance gates to host musical position (transport-locked)
        if (tranceGateEnabled_ && ctx.isPlaying && ctx.projectTimeMusicValid) {
            for (auto& voice : voices_) {
                voice.syncTranceGateToMusicalPosition(ctx.projectTimeMusic);
            }
        }

        // The whole chain runs on a fixed grid of kModSubBlock samples counted
        // across buffers (the cell clock of globalModEngine_, which
        // ModulationEngine::processCells advances). At the start of every grid cell the
        // global modulation engine advances one full cell and its offsets are
        // held for the cell; a buffer or note-event cut inside a cell renders
        // the pieces with those held offsets. The voices, the effects and the
        // output stages then run piece by piece, so every buffer size renders
        // the same audio (R-151). Evaluated at every cut instead, a 32-sample
        // buffer updated modulation every 32 samples and a 512 one every 64.
        //
        // Self-analysis (Env Follower, Pitch Follower, chaos coupling) reads
        // the analysis signal one cell late from the engine's ring: the synth's
        // own output, or a connected sidechain. A cell starts only after the
        // previous cell's output is final, so the delay is exactly
        // kModSubBlock samples at any buffer size (R-051). It read the
        // previous call's output by index, a splice whose delay was the
        // previous call's length.
        // The Transient source detects a connected sidechain's audio; without one it fires on the
        // block's non-legato note-ons (a chord struck over the previous one's release is too small
        // a level rise in the synth's own output to detect).
        const bool sidechainConnected = sidechainL_ != nullptr;
        globalModEngine_.setTransientAudioDetection(sidechainConnected);
        if (!sidechainConnected && pendingTransientLevel_ > 0.0f) {
            globalModEngine_.triggerTransient(pendingTransientLevel_);
        }
        pendingTransientLevel_ = 0.0f;

        for (size_t start = 0; start < numSamples;) {
            // The cell phase before processCells advances the clock.
            const size_t phase = globalModEngine_.cellClock().phase();
            const size_t len = std::min(kModSubBlock - phase, numSamples - start);
            // The song position of this piece (the synced S&H and Random follow it)
            ctx.projectTimeMusic = blockContext_.projectTimeMusic
                                   + static_cast<double>(start) / sampleRate_ * (ctx.tempoBPM / 60.0);

            // Steps 7-14: the voices (poly or mono) and the output stages for this piece.
            const auto renderPiece = [&]() noexcept {
                if (mode_ == VoiceMode::Poly) {
                    processBlockPoly(start, len, phase, heldMod_.voiceCutoff,
                                     heldMod_.voiceMorph,
                                     heldMod_.voiceTilt, heldMod_.voiceResonance,
                                     heldMod_.voiceFilterEnvAmt);
                } else {
                    processBlockMono(start, len, phase, heldMod_.voiceCutoff,
                                     heldMod_.voiceMorph,
                                     heldMod_.voiceTilt, heldMod_.voiceResonance,
                                     heldMod_.voiceFilterEnvAmt);
                }
                renderOutputPiece(left, right, start, len, phase);
            };

            // Step 15: the piece's analysis signal, read one cell later. The
            // piece never crosses a cell start, so processCells sees one piece:
            // at a cell start it runs the engine over the previous cell's
            // analysis, calls onCell (steps 3-6, then the render), and only then
            // takes this piece's samples into its ring; inside a cell nothing is
            // evaluated, so the piece renders first. Either way the ring reads
            // the rendered output (or the sidechain).
            const float* srcL = sidechainConnected ? sidechainL_ + start : left + start;
            const float* srcR = sidechainConnected ? sidechainR_ + start : right + start;
            if (phase != 0) {
                renderPiece();
            }
            globalModEngine_.processCells(ctx, srcL, srcR, len, [&](size_t) noexcept {
                evaluateModulationCell();
                renderPiece();
            });
            start += len;
        }
        // Clear sidechain pointers (must be re-set each block by processor)
        sidechainL_ = nullptr;
        sidechainR_ = nullptr;
    }

    /// Samples until the next modulation grid cell starts (0 at a cell start).
    /// The grid is counted across buffers, so it does not depend on the host
    /// buffer size; the processor applies controller data on it (R-006).
    [[nodiscard]] size_t samplesToNextModCell() const noexcept {
        return globalModEngine_.samplesToNextCell();
    }

    /// The modulation cell clock (the global modulation engine's cell grid).
    /// processBlock is the only code that advances it.
    [[nodiscard]] ControlClock& modCellClock() noexcept { return globalModEngine_.cellClock(); }

    /// Length of one modulation grid cell in samples.
    [[nodiscard]] static constexpr size_t modCellSamples() noexcept { return kModSubBlock; }

    // =========================================================================
    // Voice Parameter Forwarding (FR-035)
    // =========================================================================

    // --- Oscillators ---

    void setOscAType(OscType type) noexcept {
        for (auto& voice : voices_) { voice.setOscAType(type); }
    }

    void setOscBType(OscType type) noexcept {
        for (auto& voice : voices_) { voice.setOscBType(type); }
    }

    /// @brief Set a type-specific parameter on OSC A for all voices (068-osc-type-params FR-010).
    void setOscAParam(OscParam param, float value) noexcept {
        for (auto& voice : voices_) { voice.setOscAParam(param, value); }
    }

    /// @brief Set a type-specific parameter on OSC B for all voices (068-osc-type-params FR-010).
    void setOscBParam(OscParam param, float value) noexcept {
        for (auto& voice : voices_) { voice.setOscBParam(param, value); }
    }

    void setOscATuneSemitones(float semitones) noexcept {
        if (detail::isNaN(semitones) || detail::isInf(semitones)) return;
        for (auto& voice : voices_) { voice.setOscATuneSemitones(semitones); }
    }

    void setOscAFineCents(float cents) noexcept {
        if (detail::isNaN(cents) || detail::isInf(cents)) return;
        for (auto& voice : voices_) { voice.setOscAFineCents(cents); }
    }

    void setOscALevel(float level) noexcept {
        if (detail::isNaN(level) || detail::isInf(level)) return;
        for (auto& voice : voices_) { voice.setOscALevel(level); }
    }

    void setOscAStartPhase(float cycles) noexcept {
        if (detail::isNaN(cycles) || detail::isInf(cycles)) return;
        for (auto& voice : voices_) { voice.setOscAStartPhase(cycles); }
    }

    void setOscBTuneSemitones(float semitones) noexcept {
        if (detail::isNaN(semitones) || detail::isInf(semitones)) return;
        for (auto& voice : voices_) { voice.setOscBTuneSemitones(semitones); }
    }

    void setOscBFineCents(float cents) noexcept {
        if (detail::isNaN(cents) || detail::isInf(cents)) return;
        for (auto& voice : voices_) { voice.setOscBFineCents(cents); }
    }

    void setOscBLevel(float level) noexcept {
        if (detail::isNaN(level) || detail::isInf(level)) return;
        for (auto& voice : voices_) { voice.setOscBLevel(level); }
    }

    void setOscBStartPhase(float cycles) noexcept {
        if (detail::isNaN(cycles) || detail::isInf(cycles)) return;
        for (auto& voice : voices_) { voice.setOscBStartPhase(cycles); }
    }

    // --- Mixer ---

    void setMixMode(MixMode mode) noexcept {
        for (auto& voice : voices_) { voice.setMixMode(mode); }
    }

    void setMixPosition(float mix) noexcept {
        if (detail::isNaN(mix) || detail::isInf(mix)) return;
        voiceMixPosition_ = std::clamp(mix, 0.0f, 1.0f);
        // The base; the AllVoice offset goes through setMixPositionModOffset
        // per piece, so the voice glides the base alone (BR-032).
        for (auto& voice : voices_) { voice.setMixPosition(voiceMixPosition_); }
    }

    void setMixTilt(float tiltDb) noexcept {
        if (detail::isNaN(tiltDb) || detail::isInf(tiltDb)) return;
        voiceMixTilt_ = std::clamp(tiltDb, -12.0f, 12.0f);
        for (auto& voice : voices_) { voice.setMixTilt(voiceMixTilt_); }
    }

    /// Spectral Shift knob, normalized: 0 = -24 st, 0.5 = no shift, 1 = +24 st.
    void setMixShift(float normalized) noexcept {
        if (detail::isNaN(normalized) || detail::isInf(normalized)) return;
        for (auto& voice : voices_) { voice.setMixShift(normalized); }
    }

    // --- Filter ---

    void setFilterType(RuinaeFilterType type) noexcept {
        for (auto& voice : voices_) { voice.setFilterType(type); }
    }

    void setFilterCutoff(float hz) noexcept {
        if (detail::isNaN(hz) || detail::isInf(hz)) return;
        voiceFilterCutoffHz_ = std::clamp(hz, 20.0f, 20000.0f);
        for (auto& voice : voices_) { voice.setFilterCutoff(voiceFilterCutoffHz_); }
    }
    [[nodiscard]] float getFilterCutoff() const noexcept { return voiceFilterCutoffHz_; }

    void setFilterResonance(float q) noexcept {
        if (detail::isNaN(q) || detail::isInf(q)) return;
        voiceFilterResonance_ = std::clamp(q, 0.1f, 30.0f);
        for (auto& voice : voices_) { voice.setFilterResonance(voiceFilterResonance_); }
    }
    [[nodiscard]] float getFilterResonance() const noexcept { return voiceFilterResonance_; }

    void setFilterEnvAmount(float semitones) noexcept {
        if (detail::isNaN(semitones) || detail::isInf(semitones)) return;
        voiceFilterEnvAmount_ = std::clamp(semitones, -96.0f, 96.0f);
        for (auto& voice : voices_) { voice.setFilterEnvAmount(voiceFilterEnvAmount_); }
    }

    void setFilterKeyTrack(float amount) noexcept {
        if (detail::isNaN(amount) || detail::isInf(amount)) return;
        for (auto& voice : voices_) { voice.setFilterKeyTrack(amount); }
    }

    void setFilterLadderSlope(int poles) noexcept {
        for (auto& voice : voices_) { voice.setFilterLadderSlope(poles); }
    }

    void setFilterLadderDrive(float db) noexcept {
        if (detail::isNaN(db) || detail::isInf(db)) return;
        for (auto& voice : voices_) { voice.setFilterLadderDrive(db); }
    }

    void setFilterFormantMorph(float position) noexcept {
        if (detail::isNaN(position) || detail::isInf(position)) return;
        for (auto& voice : voices_) { voice.setFilterFormantMorph(position); }
    }

    void setFilterFormantGender(float amount) noexcept {
        if (detail::isNaN(amount) || detail::isInf(amount)) return;
        for (auto& voice : voices_) { voice.setFilterFormantGender(amount); }
    }

    void setFilterCombDamping(float amount) noexcept {
        if (detail::isNaN(amount) || detail::isInf(amount)) return;
        for (auto& voice : voices_) { voice.setFilterCombDamping(amount); }
    }

    void setFilterSvfSlope(int stages) noexcept {
        for (auto& voice : voices_) { voice.setFilterSvfSlope(stages); }
    }

    void setFilterSvfDrive(float db) noexcept {
        if (detail::isNaN(db) || detail::isInf(db)) return;
        for (auto& voice : voices_) { voice.setFilterSvfDrive(db); }
    }

    void setFilterSvfGain(float db) noexcept {
        if (detail::isNaN(db) || detail::isInf(db)) return;
        for (auto& voice : voices_) { voice.setFilterSvfGain(db); }
    }

    // --- Envelope Filter ---

    void setFilterEnvSubType(int type) noexcept {
        for (auto& voice : voices_) { voice.setFilterEnvSubType(type); }
    }

    void setFilterEnvSensitivity(float db) noexcept {
        if (detail::isNaN(db) || detail::isInf(db)) return;
        for (auto& voice : voices_) { voice.setFilterEnvSensitivity(db); }
    }

    void setFilterEnvDepth(float amount) noexcept {
        if (detail::isNaN(amount) || detail::isInf(amount)) return;
        for (auto& voice : voices_) { voice.setFilterEnvDepth(amount); }
    }

    void setFilterEnvAttack(float ms) noexcept {
        if (detail::isNaN(ms) || detail::isInf(ms)) return;
        for (auto& voice : voices_) { voice.setFilterEnvAttack(ms); }
    }

    void setFilterEnvRelease(float ms) noexcept {
        if (detail::isNaN(ms) || detail::isInf(ms)) return;
        for (auto& voice : voices_) { voice.setFilterEnvRelease(ms); }
    }

    void setFilterEnvDirection(int dir) noexcept {
        for (auto& voice : voices_) { voice.setFilterEnvDirection(dir); }
    }

    // --- Self-Oscillating Filter ---

    void setFilterSelfOscGlide(float ms) noexcept {
        if (detail::isNaN(ms) || detail::isInf(ms)) return;
        for (auto& voice : voices_) { voice.setFilterSelfOscGlide(ms); }
    }

    void setFilterSelfOscExtMix(float mix) noexcept {
        if (detail::isNaN(mix) || detail::isInf(mix)) return;
        for (auto& voice : voices_) { voice.setFilterSelfOscExtMix(mix); }
    }

    void setFilterSelfOscShape(float amount) noexcept {
        if (detail::isNaN(amount) || detail::isInf(amount)) return;
        for (auto& voice : voices_) { voice.setFilterSelfOscShape(amount); }
    }

    void setFilterSelfOscRelease(float ms) noexcept {
        if (detail::isNaN(ms) || detail::isInf(ms)) return;
        for (auto& voice : voices_) { voice.setFilterSelfOscRelease(ms); }
    }

    // --- Distortion ---

    void setDistortionType(RuinaeDistortionType type) noexcept {
        for (auto& voice : voices_) { voice.setDistortionType(type); }
    }

    void setDistortionDrive(float drive) noexcept {
        if (detail::isNaN(drive) || detail::isInf(drive)) return;
        for (auto& voice : voices_) { voice.setDistortionDrive(drive); }
    }

    void setDistortionCharacter(float character) noexcept {
        if (detail::isNaN(character) || detail::isInf(character)) return;
        for (auto& voice : voices_) { voice.setDistortionCharacter(character); }
    }

    void setDistortionMix(float mix) noexcept {
        if (detail::isNaN(mix) || detail::isInf(mix)) return;
        for (auto& voice : voices_) { voice.setDistortionMix(mix); }
    }

    // --- Distortion Type-Specific ---

    void setDistortionChaosModel(int model) noexcept {
        for (auto& voice : voices_) { voice.setDistortionChaosModel(model); }
    }
    void setDistortionChaosSpeed(float normalized) noexcept {
        if (detail::isNaN(normalized) || detail::isInf(normalized)) return;
        for (auto& voice : voices_) { voice.setDistortionChaosSpeed(normalized); }
    }
    void setDistortionChaosCoupling(float coupling) noexcept {
        if (detail::isNaN(coupling) || detail::isInf(coupling)) return;
        for (auto& voice : voices_) { voice.setDistortionChaosCoupling(coupling); }
    }

    void setDistortionSpectralMode(int mode) noexcept {
        for (auto& voice : voices_) { voice.setDistortionSpectralMode(mode); }
    }
    void setDistortionSpectralCurve(int curve) noexcept {
        for (auto& voice : voices_) { voice.setDistortionSpectralCurve(curve); }
    }
    void setDistortionSpectralBits(float normalized) noexcept {
        if (detail::isNaN(normalized) || detail::isInf(normalized)) return;
        for (auto& voice : voices_) { voice.setDistortionSpectralBits(normalized); }
    }

    void setDistortionGrainSize(float normalized) noexcept {
        if (detail::isNaN(normalized) || detail::isInf(normalized)) return;
        for (auto& voice : voices_) { voice.setDistortionGrainSize(normalized); }
    }
    void setDistortionGrainDensity(float normalized) noexcept {
        if (detail::isNaN(normalized) || detail::isInf(normalized)) return;
        for (auto& voice : voices_) { voice.setDistortionGrainDensity(normalized); }
    }
    void setDistortionGrainVariation(float variation) noexcept {
        if (detail::isNaN(variation) || detail::isInf(variation)) return;
        for (auto& voice : voices_) { voice.setDistortionGrainVariation(variation); }
    }
    void setDistortionGrainJitter(float normalized) noexcept {
        if (detail::isNaN(normalized) || detail::isInf(normalized)) return;
        for (auto& voice : voices_) { voice.setDistortionGrainJitter(normalized); }
    }

    void setDistortionFoldType(int type) noexcept {
        for (auto& voice : voices_) { voice.setDistortionFoldType(type); }
    }

    void setDistortionTapeModel(int model) noexcept {
        for (auto& voice : voices_) { voice.setDistortionTapeModel(model); }
    }
    void setDistortionTapeSaturation(float saturation) noexcept {
        if (detail::isNaN(saturation) || detail::isInf(saturation)) return;
        for (auto& voice : voices_) { voice.setDistortionTapeSaturation(saturation); }
    }
    void setDistortionTapeBias(float normalized) noexcept {
        if (detail::isNaN(normalized) || detail::isInf(normalized)) return;
        for (auto& voice : voices_) { voice.setDistortionTapeBias(normalized); }
    }

    // --- Ring Modulator ---

    void setDistortionRingFreq(float freqNormalized) noexcept {
        if (detail::isNaN(freqNormalized) || detail::isInf(freqNormalized)) return;
        // Denormalize: 0-1 log-mapped to 0.1-20000 Hz
        const float hz = 0.1f * std::pow(200000.0f, std::clamp(freqNormalized, 0.0f, 1.0f));
        for (auto& voice : voices_) { voice.setDistortionRingFreq(hz); }
    }

    void setDistortionRingFreqMode(int mode) noexcept {
        for (auto& voice : voices_) { voice.setDistortionRingFreqMode(mode); }
    }

    void setDistortionRingRatio(float ratioNormalized) noexcept {
        if (detail::isNaN(ratioNormalized) || detail::isInf(ratioNormalized)) return;
        // Denormalize: 0-1 linear-mapped to 0.25-16.0
        const float ratio = 0.25f + std::clamp(ratioNormalized, 0.0f, 1.0f) * 15.75f;
        for (auto& voice : voices_) { voice.setDistortionRingRatio(ratio); }
    }

    void setDistortionRingWaveform(int waveform) noexcept {
        for (auto& voice : voices_) { voice.setDistortionRingWaveform(waveform); }
    }

    void setDistortionRingStereoSpread(float spread) noexcept {
        if (detail::isNaN(spread) || detail::isInf(spread)) return;
        for (auto& voice : voices_) { voice.setDistortionRingStereoSpread(spread); }
    }

    // --- Trance Gate ---

    void setTranceGateEnabled(bool enabled) noexcept {
        tranceGateEnabled_ = enabled;
        for (auto& voice : voices_) { voice.setTranceGateEnabled(enabled); }
    }

    void setTranceGateParams(const TranceGateParams& params) noexcept {
        // The block loop re-applies baseTranceGateRateHz_ (+ AllVoice offset) to
        // every sounding voice, so the free-run rate must land in the base too.
        if (detail::isFinite(params.rateHz))
            baseTranceGateRateHz_ = std::clamp(params.rateHz, 0.1f, 100.0f);
        // The voices get the rate with that offset at once: a gate slowed by it would jump over steps in the time
        // until the block loop puts it back (RUI-038).
        TranceGateParams voiceParams = params;
        voiceParams.rateHz = modulatedGateRate();
        for (auto& voice : voices_) { voice.setTranceGateParams(voiceParams); }
    }

    void setTranceGateRate(float hz) noexcept {
        if (detail::isNaN(hz) || detail::isInf(hz)) return;
        baseTranceGateRateHz_ = std::clamp(hz, 0.1f, 100.0f);
        for (auto& voice : voices_) { voice.setTranceGateRate(modulatedGateRate()); }
    }

    void setTranceGateStep(int index, float level) noexcept {
        for (auto& voice : voices_) { voice.setTranceGateStep(index, level); }
    }

    /// Get the current trance gate step from the first active voice (for UI indicator).
    /// Returns -1 if no voice is active or trance gate is disabled.
    [[nodiscard]] int getTranceGateCurrentStep() const noexcept {
        for (const auto& voice : voices_) {
            if (voice.isActive()) {
                return voice.getTranceGateCurrentStep();
            }
        }
        return -1;
    }

    // Debug: get voice index of first active voice
    [[nodiscard]] int getTranceGateActiveVoiceIndex() const noexcept {
        for (size_t i = 0; i < voices_.size(); ++i) {
            if (voices_[i].isActive()) return static_cast<int>(i);
        }
        return -1;
    }

    // Debug accessors for trance gate (first active voice)
    [[nodiscard]] size_t getTranceGateSamplesPerStep() const noexcept {
        for (const auto& voice : voices_) {
            if (voice.isActive()) return voice.getTranceGateSamplesPerStep();
        }
        return 0;
    }
    [[nodiscard]] double getTranceGateTempoBPM() const noexcept {
        for (const auto& voice : voices_) {
            if (voice.isActive()) return voice.getTranceGateTempoBPM();
        }
        return 0.0;
    }
    [[nodiscard]] int getTranceGateNumSteps() const noexcept {
        for (const auto& voice : voices_) {
            if (voice.isActive()) return voice.getTranceGateNumSteps();
        }
        return 0;
    }
    [[nodiscard]] bool getTranceGateTempoSync() const noexcept {
        for (const auto& voice : voices_) {
            if (voice.isActive()) return voice.getTranceGateTempoSync();
        }
        return false;
    }
    [[nodiscard]] size_t getTranceGateSampleCounter() const noexcept {
        for (const auto& voice : voices_) {
            if (voice.isActive()) return voice.getTranceGateSampleCounter();
        }
        return 0;
    }

    // --- Amplitude Envelope ---

    void setAmpAttack(float ms) noexcept {
        if (detail::isNaN(ms) || detail::isInf(ms)) return;
        for (auto& voice : voices_) { voice.getAmpEnvelope().setAttack(ms); }
    }

    void setAmpDecay(float ms) noexcept {
        if (detail::isNaN(ms) || detail::isInf(ms)) return;
        for (auto& voice : voices_) { voice.getAmpEnvelope().setDecay(ms); }
    }

    void setAmpSustain(float level) noexcept {
        if (detail::isNaN(level) || detail::isInf(level)) return;
        for (auto& voice : voices_) { voice.getAmpEnvelope().setSustain(level); }
    }

    /// Floored at kMinAmpReleaseMs: release 0 reached the envelope as its own
    /// 0.1 ms minimum and cut a held tone within ~5 samples, a click at
    /// note-off (R-162). Amp only; the filter and mod envelopes keep 0.1 ms.
    void setAmpRelease(float ms) noexcept {
        if (detail::isNaN(ms) || detail::isInf(ms)) return;
        const float floored = std::max(ms, kMinAmpReleaseMs);
        for (auto& voice : voices_) { voice.getAmpEnvelope().setRelease(floored); }
    }

    void setAmpAttackCurve(EnvCurve curve) noexcept {
        for (auto& voice : voices_) { voice.getAmpEnvelope().setAttackCurve(curve); }
    }

    void setAmpDecayCurve(EnvCurve curve) noexcept {
        for (auto& voice : voices_) { voice.getAmpEnvelope().setDecayCurve(curve); }
    }

    void setAmpReleaseCurve(EnvCurve curve) noexcept {
        for (auto& voice : voices_) { voice.getAmpEnvelope().setReleaseCurve(curve); }
    }

    void setAmpAttackCurve(float amount) noexcept {
        if (detail::isNaN(amount) || detail::isInf(amount)) return;
        for (auto& voice : voices_) { voice.getAmpEnvelope().setAttackCurve(amount); }
    }

    void setAmpDecayCurve(float amount) noexcept {
        if (detail::isNaN(amount) || detail::isInf(amount)) return;
        for (auto& voice : voices_) { voice.getAmpEnvelope().setDecayCurve(amount); }
    }

    void setAmpReleaseCurve(float amount) noexcept {
        if (detail::isNaN(amount) || detail::isInf(amount)) return;
        for (auto& voice : voices_) { voice.getAmpEnvelope().setReleaseCurve(amount); }
    }

    void setAmpAttackBezierCurve(float cp1x, float cp1y, float cp2x, float cp2y) noexcept {
        if (!ADSREnvelope::bezierPointsFinite(cp1x, cp1y, cp2x, cp2y)) return;
        for (auto& voice : voices_) { voice.getAmpEnvelope().setAttackBezierCurve(cp1x, cp1y, cp2x, cp2y); }
    }

    void setAmpDecayBezierCurve(float cp1x, float cp1y, float cp2x, float cp2y) noexcept {
        if (!ADSREnvelope::bezierPointsFinite(cp1x, cp1y, cp2x, cp2y)) return;
        for (auto& voice : voices_) { voice.getAmpEnvelope().setDecayBezierCurve(cp1x, cp1y, cp2x, cp2y); }
    }

    void setAmpReleaseBezierCurve(float cp1x, float cp1y, float cp2x, float cp2y) noexcept {
        if (!ADSREnvelope::bezierPointsFinite(cp1x, cp1y, cp2x, cp2y)) return;
        for (auto& voice : voices_) { voice.getAmpEnvelope().setReleaseBezierCurve(cp1x, cp1y, cp2x, cp2y); }
    }

    // --- Filter Envelope ---

    void setFilterAttack(float ms) noexcept {
        if (detail::isNaN(ms) || detail::isInf(ms)) return;
        for (auto& voice : voices_) { voice.getFilterEnvelope().setAttack(ms); }
    }

    void setFilterDecay(float ms) noexcept {
        if (detail::isNaN(ms) || detail::isInf(ms)) return;
        for (auto& voice : voices_) { voice.getFilterEnvelope().setDecay(ms); }
    }

    void setFilterSustain(float level) noexcept {
        if (detail::isNaN(level) || detail::isInf(level)) return;
        for (auto& voice : voices_) { voice.getFilterEnvelope().setSustain(level); }
    }

    void setFilterRelease(float ms) noexcept {
        if (detail::isNaN(ms) || detail::isInf(ms)) return;
        for (auto& voice : voices_) { voice.getFilterEnvelope().setRelease(ms); }
    }

    void setFilterAttackCurve(EnvCurve curve) noexcept {
        for (auto& voice : voices_) { voice.getFilterEnvelope().setAttackCurve(curve); }
    }

    void setFilterDecayCurve(EnvCurve curve) noexcept {
        for (auto& voice : voices_) { voice.getFilterEnvelope().setDecayCurve(curve); }
    }

    void setFilterReleaseCurve(EnvCurve curve) noexcept {
        for (auto& voice : voices_) { voice.getFilterEnvelope().setReleaseCurve(curve); }
    }

    void setFilterAttackCurve(float amount) noexcept {
        if (detail::isNaN(amount) || detail::isInf(amount)) return;
        for (auto& voice : voices_) { voice.getFilterEnvelope().setAttackCurve(amount); }
    }

    void setFilterDecayCurve(float amount) noexcept {
        if (detail::isNaN(amount) || detail::isInf(amount)) return;
        for (auto& voice : voices_) { voice.getFilterEnvelope().setDecayCurve(amount); }
    }

    void setFilterReleaseCurve(float amount) noexcept {
        if (detail::isNaN(amount) || detail::isInf(amount)) return;
        for (auto& voice : voices_) { voice.getFilterEnvelope().setReleaseCurve(amount); }
    }

    void setFilterAttackBezierCurve(float cp1x, float cp1y, float cp2x, float cp2y) noexcept {
        if (!ADSREnvelope::bezierPointsFinite(cp1x, cp1y, cp2x, cp2y)) return;
        for (auto& voice : voices_) { voice.getFilterEnvelope().setAttackBezierCurve(cp1x, cp1y, cp2x, cp2y); }
    }

    void setFilterDecayBezierCurve(float cp1x, float cp1y, float cp2x, float cp2y) noexcept {
        if (!ADSREnvelope::bezierPointsFinite(cp1x, cp1y, cp2x, cp2y)) return;
        for (auto& voice : voices_) { voice.getFilterEnvelope().setDecayBezierCurve(cp1x, cp1y, cp2x, cp2y); }
    }

    void setFilterReleaseBezierCurve(float cp1x, float cp1y, float cp2x, float cp2y) noexcept {
        if (!ADSREnvelope::bezierPointsFinite(cp1x, cp1y, cp2x, cp2y)) return;
        for (auto& voice : voices_) { voice.getFilterEnvelope().setReleaseBezierCurve(cp1x, cp1y, cp2x, cp2y); }
    }

    // --- Modulation Envelope ---

    void setModAttack(float ms) noexcept {
        if (detail::isNaN(ms) || detail::isInf(ms)) return;
        for (auto& voice : voices_) { voice.getModEnvelope().setAttack(ms); }
    }

    void setModDecay(float ms) noexcept {
        if (detail::isNaN(ms) || detail::isInf(ms)) return;
        for (auto& voice : voices_) { voice.getModEnvelope().setDecay(ms); }
    }

    void setModSustain(float level) noexcept {
        if (detail::isNaN(level) || detail::isInf(level)) return;
        for (auto& voice : voices_) { voice.getModEnvelope().setSustain(level); }
    }

    void setModRelease(float ms) noexcept {
        if (detail::isNaN(ms) || detail::isInf(ms)) return;
        for (auto& voice : voices_) { voice.getModEnvelope().setRelease(ms); }
    }

    void setModAttackCurve(EnvCurve curve) noexcept {
        for (auto& voice : voices_) { voice.getModEnvelope().setAttackCurve(curve); }
    }

    void setModDecayCurve(EnvCurve curve) noexcept {
        for (auto& voice : voices_) { voice.getModEnvelope().setDecayCurve(curve); }
    }

    void setModReleaseCurve(EnvCurve curve) noexcept {
        for (auto& voice : voices_) { voice.getModEnvelope().setReleaseCurve(curve); }
    }

    void setModAttackCurve(float amount) noexcept {
        if (detail::isNaN(amount) || detail::isInf(amount)) return;
        for (auto& voice : voices_) { voice.getModEnvelope().setAttackCurve(amount); }
    }

    void setModDecayCurve(float amount) noexcept {
        if (detail::isNaN(amount) || detail::isInf(amount)) return;
        for (auto& voice : voices_) { voice.getModEnvelope().setDecayCurve(amount); }
    }

    void setModReleaseCurve(float amount) noexcept {
        if (detail::isNaN(amount) || detail::isInf(amount)) return;
        for (auto& voice : voices_) { voice.getModEnvelope().setReleaseCurve(amount); }
    }

    void setModAttackBezierCurve(float cp1x, float cp1y, float cp2x, float cp2y) noexcept {
        if (!ADSREnvelope::bezierPointsFinite(cp1x, cp1y, cp2x, cp2y)) return;
        for (auto& voice : voices_) { voice.getModEnvelope().setAttackBezierCurve(cp1x, cp1y, cp2x, cp2y); }
    }

    void setModDecayBezierCurve(float cp1x, float cp1y, float cp2x, float cp2y) noexcept {
        if (!ADSREnvelope::bezierPointsFinite(cp1x, cp1y, cp2x, cp2y)) return;
        for (auto& voice : voices_) { voice.getModEnvelope().setDecayBezierCurve(cp1x, cp1y, cp2x, cp2y); }
    }

    void setModReleaseBezierCurve(float cp1x, float cp1y, float cp2x, float cp2y) noexcept {
        if (!ADSREnvelope::bezierPointsFinite(cp1x, cp1y, cp2x, cp2y)) return;
        for (auto& voice : voices_) { voice.getModEnvelope().setReleaseBezierCurve(cp1x, cp1y, cp2x, cp2y); }
    }

    // --- Per-voice modulation routing ---

    void setVoiceModRoute(int index, VoiceModRoute route) noexcept {
        for (auto& voice : voices_) { voice.setModRoute(index, route); }
    }

    void setVoiceModRouteScale(VoiceModDest dest, float scale) noexcept {
        for (auto& voice : voices_) { voice.setModRouteScale(dest, scale); }
    }

    // --- Per-voice LFO (the "Voice LFO" mod source) ---

    void setVoiceLfoRate(float hz) noexcept {
        for (auto& voice : voices_) { voice.getVoiceLFO().setFrequency(hz); }
    }

    void setVoiceLfoWaveform(Waveform shape) noexcept {
        for (auto& voice : voices_) { voice.getVoiceLFO().setWaveform(shape); }
    }

    /// Velocity > Amp amount [0, 1] for every voice (R-018).
    void setAmpVelocityAmount(float amount) noexcept {
        for (auto& voice : voices_) { voice.setAmpVelocityAmount(amount); }
    }

    // =========================================================================
    // Mono Mode Configuration (FR-036)
    // =========================================================================

    void setMonoPriority(MonoMode mode) noexcept {
        monoHandler_.setMode(mode);
    }

    void setLegato(bool enabled) noexcept {
        userLegato_ = enabled;
        monoHandler_.setLegato(enabled);
    }

    /// @brief Mono Portamento Time: the MonoHandler's glide for every mono note
    ///        except an arp slide step (R-031).
    void setMonoPortamentoTime(float ms) noexcept {
        if (detail::isNaN(ms) || detail::isInf(ms)) return;
        monoPortamentoTimeMs_ = ms;
        if (!monoSlideGlide_) applyMonoGlideTime(ms);
    }
    [[nodiscard]] float getMonoPortamentoTime() const noexcept { return monoPortamentoTimeMs_; }

    /// @brief Arp Slide Time: the glide of an arp slide step, in Poly (each
    ///        voice's portamento, FR-034) and in Mono (startNote's legato path).
    void setSlideTime(float ms) noexcept {
        if (detail::isNaN(ms) || detail::isInf(ms)) return;
        slideTimeMs_ = ms;
        if (monoSlideGlide_) applyMonoGlideTime(ms);
        for (size_t i = 0; i < kMaxPolyphony; ++i) {
            voices_[i].setPortamentoTime(ms);
        }
    }
    [[nodiscard]] float getSlideTime() const noexcept { return slideTimeMs_; }

    void setPortamentoMode(PortaMode mode) noexcept {
        monoHandler_.setPortamentoMode(mode);
    }

    // =========================================================================
    // Voice Allocator Configuration (FR-037)
    // =========================================================================

    void setAllocationMode(AllocationMode mode) noexcept {
        allocator_.setAllocationMode(mode);
    }

    void setStealMode(StealMode mode) noexcept {
        allocator_.setStealMode(mode);
    }

    // =========================================================================
    // NoteProcessor Configuration (FR-038)
    // =========================================================================

    void setPitchBendRange(float semitones) noexcept {
        if (detail::isNaN(semitones) || detail::isInf(semitones)) return;
        noteProcessor_.setPitchBendRange(semitones);
    }

    void setTuningReference(float a4Hz) noexcept {
        if (detail::isNaN(a4Hz) || detail::isInf(a4Hz)) return;
        noteProcessor_.setTuningReference(a4Hz);
    }

    void setVelocityCurve(VelocityCurve curve) noexcept {
        noteProcessor_.setVelocityCurve(curve);
    }

    // =========================================================================
    // Tempo and Transport (FR-039)
    // =========================================================================

    void setTempo(double bpm) noexcept {
        blockContext_.tempoBPM = bpm;
        effectsChain_.setDelayTempo(bpm);
        effectsChain_.setPhaserTempo(static_cast<float>(bpm));
        effectsChain_.flanger().setTempo(bpm);
        effectsChain_.chorus().setTempo(bpm);
        // Forward tempo to all voices' trance gates
        for (auto& voice : voices_) {
            voice.setTranceGateTempo(bpm);
        }
    }

    void setBlockContext(const BlockContext& ctx) noexcept {
        blockContext_ = ctx;
    }

    // =========================================================================
    // State Queries (FR-040)
    // =========================================================================

    /// @brief Get the number of active voices (FR-040).
    [[nodiscard]] uint32_t getActiveVoiceCount() const noexcept {
        if (mode_ == VoiceMode::Poly) {
            return allocator_.getActiveVoiceCount();
        }
        // In mono mode, count voice 0 if active
        return voices_[0].isActive() ? 1 : 0;
    }

    /// @brief Allocator note of a poly voice whose gate is on (key down), or -1.
    [[nodiscard]] int gatedVoiceNoteForTest(size_t voiceIndex) const noexcept {
        if (allocator_.getVoiceState(voiceIndex) != VoiceState::Active) return -1;
        return allocator_.getVoiceNote(voiceIndex);
    }

    /// @brief Get the current voice mode (FR-040).
    [[nodiscard]] VoiceMode getMode() const noexcept {
        return mode_;
    }

    // =========================================================================
    // Voice Envelope Access (for playback visualization)
    // =========================================================================

    /// @brief Check if a specific voice is active.
    [[nodiscard]] bool isVoiceActive(size_t voiceIndex) const noexcept {
        if (voiceIndex >= kMaxPolyphony) return false;
        return voices_[voiceIndex].isActive();
    }

    /// @brief Get the index of the most recently triggered active voice.
    /// @return Voice index (0 to kMaxPolyphony-1), or 0 if no active voices.
    [[nodiscard]] size_t getMostRecentActiveVoice() const noexcept {
        size_t bestVoice = 0;
        uint64_t maxTimestamp = 0;

        size_t count = (mode_ == VoiceMode::Poly) ? polyphonyCount_ : 1;
        for (size_t i = 0; i < count; ++i) {
            if (voices_[i].isActive() && noteOnTimestamps_[i] > maxTimestamp) {
                maxTimestamp = noteOnTimestamps_[i];
                bestVoice = i;
            }
        }
        return bestVoice;
    }

    /// @brief T9.33 test seam: another realisation of every voice's Noise
    ///        oscillator (OSC A and B, OscillatorAdapter<NoiseOscillator>), for
    ///        the block-rate probe's N-seed means. No other stream changes.
    void setNoiseSeedForTest(uint32_t seed) noexcept {
        for (auto& voice : voices_) voice.setNoiseSeedForTest(seed);
    }

    /// @brief Get the amp envelope of a specific voice (for display state readback).
    /// @brief Read-only access to a voice, for tests and UI introspection.
    [[nodiscard]] const RuinaeVoice& getVoice(size_t voiceIndex) const noexcept {
        return voices_[voiceIndex];
    }

    [[nodiscard]] const ADSREnvelope& getVoiceAmpEnvelope(size_t voiceIndex) const noexcept {
        return voices_[std::min(voiceIndex, kMaxPolyphony - 1)].getAmpEnvelope();
    }

    /// @brief Get the filter envelope of a specific voice (for display state readback).
    [[nodiscard]] const ADSREnvelope& getVoiceFilterEnvelope(size_t voiceIndex) const noexcept {
        return voices_[std::min(voiceIndex, kMaxPolyphony - 1)].getFilterEnvelope();
    }

    /// @brief Get the mod envelope of a specific voice (for display state readback).
    [[nodiscard]] const ADSREnvelope& getVoiceModEnvelope(size_t voiceIndex) const noexcept {
        return voices_[std::min(voiceIndex, kMaxPolyphony - 1)].getModEnvelope();
    }

private:
    /// @brief Body of noteOn(): returns the index of the voice that now sounds
    ///        @p note, or -1 when no voice took it.
    int startNote(uint8_t note, uint8_t velocity, bool legato,
                  bool continuesLegatoBatch) noexcept {
        if (!prepared_) return -1;

        if (legato) {
            // Legato noteOn: suppress envelope retrigger, apply portamento
            if (mode_ == VoiceMode::Poly) {
                return dispatchPolyLegatoNoteOn(note, velocity, continuesLegatoBatch);
            }
            // Mono mode: route through MonoHandler with legato behavior.
            // Temporarily enable legato on the MonoHandler, dispatch, restore.
            // The slide glides with the Slide Time until the next non-slide note.
            monoSlideGlide_ = true;
            applyMonoGlideTime(slideTimeMs_);
            monoHandler_.setLegato(true);
            const int voice = dispatchMonoNoteOn(note, velocity);
            monoHandler_.setLegato(userLegato_);
            return voice;
        }

        // Retrigger global LFOs on non-legato note-on (if retrigger enabled)
        globalModEngine_.noteOn();
        // Without a sidechain the Transient source fires on this note (processBlock decides,
        // once it knows whether this block has a sidechain), peaking at the velocity
        pendingTransientLevel_ = std::max(pendingTransientLevel_, static_cast<float>(velocity) / 127.0f);

        if (mode_ == VoiceMode::Poly) {
            return dispatchPolyNoteOn(note, velocity);
        }
        monoSlideGlide_ = false;
        applyMonoGlideTime(monoPortamentoTimeMs_);
        return dispatchMonoNoteOn(note, velocity);
    }

    /// @brief Give the MonoHandler glide time @p ms. Writes only on a change:
    ///        MonoHandler::setPortamentoTime re-derives a running glide from its
    ///        current position, so a per-block rewrite of the same value would
    ///        stretch the glide far past the set time.
    void applyMonoGlideTime(float ms) noexcept {
        if (ms == monoGlideTimeMs_) return;
        monoGlideTimeMs_ = ms;
        monoHandler_.setPortamentoTime(ms);
    }

    // =========================================================================
    // Poly Mode Note Dispatch
    // =========================================================================

    /// The sounding voice whose trance gate a note on voice @p target follows,
    /// or -1 when no other voice sounds (RUI-F101). A voice in a Hard-steal fade
    /// restarts its gate when the fade ends, so it is taken only when every
    /// other voice fades too: a whole chord stolen at once stays together.
    [[nodiscard]] int gateSyncSourceFor(size_t target) const noexcept {
        int fading = -1;
        for (size_t i = 0; i < polyphonyCount_; ++i) {
            if (i == target || !voices_[i].isActive()) continue;
            if (hardSteals_[i].remaining == 0) return static_cast<int>(i);
            if (fading < 0) fading = static_cast<int>(i);
        }
        return fading;
    }

    /// The voice in a Hard-steal fade that the note with @p noteId waits for, or
    /// -1. That voice already holds the id of its queued note.
    [[nodiscard]] int voiceFadingForNoteId(int32_t noteId) const noexcept {
        if (noteId < 0) return -1;
        for (size_t i = 0; i < polyphonyCount_; ++i) {
            if (hardSteals_[i].remaining > 0 && voices_[i].noteId() == noteId) return static_cast<int>(i);
        }
        return -1;
    }

    /// @return The voice the allocator started for @p note, or -1.
    int dispatchPolyNoteOn(uint8_t note, uint8_t velocity) noexcept {
        auto events = allocator_.noteOn(note, velocity);
        int started = -1;

        for (const auto& event : events) {
            switch (event.type) {
                case VoiceEvent::Type::NoteOn: {
                    float vel = noteProcessor_.mapVelocity(
                        static_cast<int>(event.velocity)).amplitude;
                    const int syncSourceVoice = gateSyncSourceFor(event.voiceIndex);
                    auto& steal = hardSteals_[event.voiceIndex];
                    if (steal.remaining > 0) {
                        // Hard steal: the note starts when the victim's fade ends
                        steal.note = event.note;
                        steal.velocity = vel;
                        steal.syncSource = syncSourceVoice;
                        steal.released = false;
                        // No expression of a note that waited before this one
                        steal.tuning = 0.0f;
                        steal.volume = 1.0f;
                        steal.brightness = 0.5f;
                    } else {
                        // A silent voice takes its place for the current voice count
                        if (!voiceSounds(event.voiceIndex)) placeVoice(event.voiceIndex);
                        float freq = noteProcessor_.getFrequency(event.note);
                        voices_[event.voiceIndex].noteOn(freq, vel);
                        // Sync new voice's trance gate to existing active voice
                        if (syncSourceVoice >= 0) {
                            voices_[event.voiceIndex].syncTranceGateTo(
                                voices_[static_cast<size_t>(syncSourceVoice)]);
                        }
                    }
                    // A retriggered or stolen voice drops its previous note's id (R-035)
                    voices_[event.voiceIndex].setNoteId(-1);
                    started = static_cast<int>(event.voiceIndex);
                    noteOnTimestamps_[event.voiceIndex] = ++timestampCounter_;
                    break;
                }
                case VoiceEvent::Type::Steal: {
                    // Hard steal of a sounding voice for another note: fade the
                    // victim out before the new note starts (R-034). A same-note
                    // retrigger also arrives as Steal; it re-gates from the
                    // current level like a Soft steal.
                    const auto i = event.voiceIndex;
                    if (event.note != note && voices_[i].isActive()) {
                        if (hardSteals_[i].remaining == 0) {
                            hardSteals_[i].remaining = hardStealFadeSamples_;
                        }
                    } else {
                        releasePolyVoice(i);
                    }
                    break;
                }
                case VoiceEvent::Type::NoteOff: {  // Soft steal or released voice
                    releasePolyVoice(event.voiceIndex);
                    break;
                }
            }
        }
        return started;
    }

    /// Release voice @p i, or the note queued behind its Hard-steal fade.
    void releasePolyVoice(size_t i) noexcept {
        if (hardSteals_[i].remaining > 0) {
            hardSteals_[i].released = true;
        } else {
            voices_[i].noteOff();
        }
    }

    /// End voice @p i's Hard-steal fade: reset the voice and start its queued note.
    void finishHardSteal(size_t i) noexcept {
        auto& steal = hardSteals_[i];
        steal.remaining = 0;
        const int slotNote = allocator_.getVoiceNote(i);
        const uint8_t note = slotNote >= 0 ? static_cast<uint8_t>(slotNote) : steal.note;
        // The queued note's id and key were stamped on the fading voice
        const int32_t noteId = voices_[i].noteId();
        const int midiNote = voices_[i].midiNote();
        voices_[i].reset();
        placeVoice(i);
        voices_[i].noteOn(noteProcessor_.getFrequency(note), steal.velocity);
        voices_[i].setNoteId(noteId);
        voices_[i].setMidiNote(midiNote);
        voices_[i].setExpressionTuning(steal.tuning);
        voices_[i].setExpressionVolume(steal.volume);
        voices_[i].setExpressionBrightness(steal.brightness);
        if (steal.syncSource >= 0 &&
            voices_[static_cast<size_t>(steal.syncSource)].isActive()) {
            voices_[i].syncTranceGateTo(voices_[static_cast<size_t>(steal.syncSource)]);
        }
        if (steal.released) voices_[i].noteOff();
        steal = HardStealFade{};
    }

    /// @brief Poly legato noteOn: glide one gated voice to the new note without
    /// retriggering envelopes (FR-033, R-028).
    ///
    /// An arp Slide on a chord sends one legato noteOn per new chord note. Each
    /// must take its own voice, so a voice taken in this batch (stamped with the
    /// batch serial) is not taken again: N old voices glide to N new notes. A
    /// voice already holding `note` is kept as it is (no glide); otherwise the
    /// most recent gated voice glides. With no candidate left (more new notes
    /// than old voices) the note gets a fresh voice. Old voices left over are
    /// released by the caller's note-offs.
    /// @return The voice that now sounds @p note, or -1.
    int dispatchPolyLegatoNoteOn(uint8_t note, uint8_t velocity,
                                 bool continuesBatch) noexcept {
        const uint32_t batch = continuesBatch ? legatoBatchSerial_ : legatoSerial_;
        legatoBatchSerial_ = batch;

        int bestVoice = -1;
        int sameNoteVoice = -1;
        uint64_t bestTimestamp = 0;
        for (size_t i = 0; i < polyphonyCount_; ++i) {
            if (allocator_.getVoiceState(i) != VoiceState::Active || legatoStamp_[i] == batch) {
                continue;
            }
            if (sameNoteVoice < 0 && allocator_.getVoiceNote(i) == static_cast<int>(note)) {
                sameNoteVoice = static_cast<int>(i);
            }
            if (noteOnTimestamps_[i] > bestTimestamp) {
                bestTimestamp = noteOnTimestamps_[i];
                bestVoice = static_cast<int>(i);
            }
        }

        if (sameNoteVoice >= 0) {
            legatoStamp_[static_cast<size_t>(sameNoteVoice)] = batch;
            return sameNoteVoice;
        }
        if (bestVoice >= 0) {
            const auto v = static_cast<size_t>(bestVoice);
            voices_[v].glideToFrequency(noteProcessor_.getFrequency(note));
            voices_[v].setNoteId(-1);  // the glided voice now plays another note
            allocator_.setVoiceNote(v, note);
            noteOnTimestamps_[v] = ++timestampCounter_;
            legatoStamp_[v] = batch;
            return bestVoice;
        }
        // The fresh voice belongs to this batch too: a later note of the
        // same batch must not glide it away.
        const uint64_t before = timestampCounter_;
        const int started = dispatchPolyNoteOn(note, velocity);
        if (timestampCounter_ != before) {
            for (size_t i = 0; i < kMaxPolyphony; ++i) {
                if (noteOnTimestamps_[i] == timestampCounter_) legatoStamp_[i] = batch;
            }
        }
        return started;
    }

    void dispatchPolyNoteOff(uint8_t note) noexcept {
        auto events = allocator_.noteOff(note);

        for (const auto& event : events) {
            if (event.type == VoiceEvent::Type::NoteOff) {
                releasePolyVoice(event.voiceIndex);
            }
        }
    }

    // =========================================================================
    // Mono Mode Note Dispatch
    // =========================================================================

    /// @return 0 when voice 0 now sounds @p note, else -1.
    int dispatchMonoNoteOn(uint8_t note, uint8_t velocity) noexcept {
        monoNoteIds_[note] = -1;  // the noteId overload records this key's id after the call
        auto monoEvent = monoHandler_.noteOn(
            static_cast<int>(note), static_cast<int>(velocity));

        if (!monoEvent.isNoteOn) return -1;

        float freq = noteProcessor_.getFrequency(note);
        float vel = noteProcessor_.mapVelocity(
            static_cast<int>(velocity)).amplitude;

        if (monoEvent.retrigger) {
            voices_[0].noteOn(freq, vel);
        } else {
            // Legato: update frequency without retriggering envelopes
            voices_[0].setFrequency(freq);
        }
        monoVoiceNote_ = monoWinnerNote(monoEvent);
        if (monoVoiceNote_ != static_cast<int8_t>(note)) return -1;

        // Voice 0 now plays this key: the previous key's id and per-note
        // expression do not carry over (R-168).
        if (!monoEvent.retrigger) voices_[0].resetExpression();
        voices_[0].setNoteId(-1);
        voices_[0].setMidiNote(static_cast<int>(note));
        return 0;
    }

    void dispatchMonoNoteOff(uint8_t note) noexcept {
        monoNoteIds_[note] = -1;
        auto monoEvent = monoHandler_.noteOff(static_cast<int>(note));

        if (!monoEvent.isNoteOn) {
            // All notes released
            voices_[0].noteOff();
            monoVoiceNote_ = -1;
        } else {
            // Returning to a held note: voice 0 takes that key's id, with its
            // expression back at neutral (R-168)
            const int8_t winner = monoWinnerNote(monoEvent);
            if (monoEvent.retrigger) {
                // Legato off: returning to a held note re-attacks (FR-018, R-037).
                // processBlockMono sets the gliding pitch from the next chunk on.
                voices_[0].noteOn(
                    noteProcessor_.getFrequency(static_cast<uint8_t>(winner)),
                    noteProcessor_.mapVelocity(static_cast<int>(monoEvent.velocity)).amplitude);
            }
            if (winner != monoVoiceNote_) {
                voices_[0].resetExpression();
                voices_[0].setNoteId(monoNoteIds_[static_cast<uint8_t>(winner)]);
                voices_[0].setMidiNote(winner);
            }
            monoVoiceNote_ = winner;
        }
    }

    /// MonoHandler glides at a fixed A4 = 440 Hz with no bend. This ratio carries
    /// the tuning reference and the smoothed pitch bend from noteProcessor_, so
    /// mono plays at the same pitch as poly (R-141, R-011).
    [[nodiscard]] float monoPitchScale() const noexcept {
        return noteProcessor_.getFrequency(69) / kA4FrequencyHz;
    }

    /// The held key the MonoHandler sounds after @p event (its priority winner),
    /// recovered from the event's 12-TET A4 = 440 Hz frequency. Kept current so
    /// a Mono->Poly switch hands voice 0 to the key whose release ends it (R-032).
    [[nodiscard]] static int8_t monoWinnerNote(const MonoNoteEvent& event) noexcept {
        const long note = std::lround(frequencyToMidiNote(event.frequency));
        return static_cast<int8_t>(std::clamp(note, 0L, 127L));
    }

    // =========================================================================
    // Mode Switching
    // =========================================================================

    void switchPolyToMono() noexcept {
        // Keys still down are the allocator's Active slots; a voice in its
        // release (key up) must never become a held mono note (R-027).
        // Collected oldest first.
        std::array<size_t, kMaxPolyphony> held{};
        size_t heldCount = 0;
        for (size_t i = 0; i < polyphonyCount_; ++i) {
            if (allocator_.getVoiceState(i) != VoiceState::Active ||
                allocator_.getVoiceNote(i) < 0) {
                continue;
            }
            size_t pos = heldCount++;
            while (pos > 0 && noteOnTimestamps_[held[pos - 1]] > noteOnTimestamps_[i]) {
                held[pos] = held[pos - 1];
                --pos;
            }
            held[pos] = i;
        }

        monoHandler_.reset();
        monoVoiceNote_ = -1;
        monoNoteIds_.fill(-1);

        if (heldCount > 0) {
            // The newest held voice survives at index 0. Every other voice is
            // released and finishes its tail in processBlockMono.
            const size_t survivor = held[heldCount - 1];
            const auto survivorNote = static_cast<uint8_t>(allocator_.getVoiceNote(survivor));
            // Each held key keeps the noteId it arrived with (R-168)
            for (size_t k = 0; k < heldCount; ++k) {
                monoNoteIds_[static_cast<size_t>(allocator_.getVoiceNote(held[k]))] =
                    voices_[held[k]].noteId();
            }
            for (size_t i = (survivor == 0) ? 1 : 0; i < kMaxPolyphony; ++i) {
                if (voices_[i].isActive()) {
                    voices_[i].noteOff();
                }
            }
            if (survivor != 0) {
                voices_[0].noteOn(noteProcessor_.getFrequency(survivorNote), 0.8f);
                voices_[0].setNoteId(monoNoteIds_[survivorNote]);
                voices_[0].setMidiNote(static_cast<int>(survivorNote));
            }

            // Every held key enters the mono note stack, so releasing the
            // newest returns to the others. The survivor goes in first (the
            // glide starts on its pitch) and again last (it is the newest
            // key); the others go in between, oldest first.
            MonoNoteEvent event = monoHandler_.noteOn(survivorNote, 100);
            for (size_t k = 0; k + 1 < heldCount; ++k) {
                (void)monoHandler_.noteOn(allocator_.getVoiceNote(held[k]), 100);
            }
            if (heldCount > 1) {
                event = monoHandler_.noteOn(survivorNote, 100);
            }
            monoVoiceNote_ = monoWinnerNote(event);
        } else if (voices_[0].isActive() && allocator_.getVoiceNote(0) >= 0) {
            // No key down: nothing is re-gated and the releasing voices finish.
            // processBlockMono sets voice 0's pitch from the MonoHandler's
            // glide, so seed that with voice 0's note (pressed and released:
            // the stack stays empty) or its tail would jump pitch.
            const int tailNote = allocator_.getVoiceNote(0);
            (void)monoHandler_.noteOn(tailNote, 100);
            (void)monoHandler_.noteOff(tailNote);
        }

        allocator_.reset();
        [[maybe_unused]] auto ev2 = allocator_.setVoiceCount(polyphonyCount_);
    }

    void switchMonoToPoly() noexcept {
        const int8_t heldNote = monoVoiceNote_;
        monoHandler_.reset();
        monoVoiceNote_ = -1;
        allocator_.reset();
        [[maybe_unused]] auto ev3 = allocator_.setVoiceCount(polyphonyCount_);

        // Voice 0 continues with its key held: the allocator must know it, or
        // that key's noteOff finds no slot and voice 0 never releases (R-032).
        // Right after reset() every slot is Idle with timestamp 0, so each
        // allocation mode picks slot 0; the NoteOn event is not dispatched
        // (voice 0 is already sounding). Should another slot be picked, the
        // allocator is cleared again and voice 0 is released instead of left
        // without a note-off.
        if (heldNote >= 0 && voices_[0].isActive()) {
            const auto events = allocator_.noteOn(static_cast<uint8_t>(heldNote), 100);
            const bool adopted = !events.empty() &&
                                 events.front().type == VoiceEvent::Type::NoteOn &&
                                 events.front().voiceIndex == 0;
            if (adopted) {
                noteOnTimestamps_[0] = ++timestampCounter_;
            } else {
                allocator_.reset();
                [[maybe_unused]] auto ev4 = allocator_.setVoiceCount(polyphonyCount_);
                voices_[0].noteOff();
            }
        }
    }

    /// @brief Jump the global filters' coefficients to their current targets
    ///        and leave per-sample coefficient smoothing on.
    void snapGlobalFilterCoefficients() noexcept {
        globalFilterL_.enableSmoothing(false);  // snaps to the targets
        globalFilterR_.enableSmoothing(false);
        globalFilterL_.enableSmoothing(true);
        globalFilterR_.enableSmoothing(true);
    }

    // =========================================================================
    // Stereo Pan Position Calculation
    // =========================================================================

    /// @brief Put every voice at its place for the polyphony count and the
    ///        stereo spread (FR-013), whether it sounds or not.
    ///
    /// With spread = 0, all voices are center-panned (0.5).
    /// With spread = 1, voices are evenly distributed from left to right.
    /// voicePanPositions_ holds the positions at the target spread; while the
    /// spread glides, voiceNormalizedPositions_ gives them per sample.
    void recalculatePanPositions() noexcept {
        for (size_t i = 0; i < kMaxPolyphony; ++i) placeVoice(i);
    }

    /// Put voice @p i at its place for the current polyphony count.
    void placeVoice(size_t i) noexcept {
        // Distribute voices evenly across [0, 1]; a single or excess voice is centred
        voiceNormalizedPositions_[i] = (polyphonyCount_ > 1 && i < polyphonyCount_)
            ? static_cast<float>(i) / static_cast<float>(polyphonyCount_ - 1)
            : 0.5f;
        scalePanPosition(i);
    }

    /// Scale voice @p i's place by the spread: center is 0.5, spread
    /// interpolates toward the edges.
    void scalePanPosition(size_t i) noexcept {
        voicePanPositions_[i] = 0.5f + (voiceNormalizedPositions_[i] - 0.5f) * stereoSpread_;
    }

    /// Whether voice @p i can be heard: moving it in the image would click.
    [[nodiscard]] bool voiceSounds(size_t i) const noexcept {
        return voices_[i].isActive() || hardSteals_[i].remaining > 0;
    }

    /// Equal-power pan gains of voice `i` at the target spread.
    [[nodiscard]] std::pair<float, float> settledPanGains(size_t i) const noexcept {
        const float panPosition = voicePanPositions_[i];
        return {std::cos(panPosition * kPi * 0.5f), std::sin(panPosition * kPi * 0.5f)};
    }

    /// Advance the spread smoother over one piece (BR-032): while it glides,
    /// spreadScratch_ holds its value per sample and the voices pan per
    /// sample from it. Called once per piece, by processBlockPoly or
    /// processBlockMono. @return true while the spread glides.
    bool advanceSpreadSmoother(size_t numSamples) noexcept {
        if (stereoSpreadSmoother_.isComplete()) {
            stereoSpreadSmoother_.snapToTarget();
            return false;
        }
        // A piece never crosses the kModSubBlock cell.
        for (size_t s = 0; s < std::min(numSamples, kModSubBlock); ++s) {
            spreadScratch_[s] = stereoSpreadSmoother_.process();
        }
        return true;
    }

    /// Equal-power pan gains of voice `i` at spread `spread`.
    [[nodiscard]] std::pair<float, float> voicePanGains(size_t i, float spread) const noexcept {
        const float panPosition = 0.5f + (voiceNormalizedPositions_[i] - 0.5f) * spread;
        return {std::cos(panPosition * kPi * 0.5f), std::sin(panPosition * kPi * 0.5f)};
    }

    // =========================================================================
    // Block Processing - Poly Mode
    // =========================================================================

    /// @brief Start a modulation grid cell (the onCell of processCells):
    /// advance the pitch bend smoother by one cell and hold it and the global
    /// modulation offsets for the cell.
    ///
    /// processCells has just run the engine over one cell with the cell's
    /// kModSubBlock analysis samples (the previous cell's output or sidechain);
    /// its offsets are the values at the cell's last sample, which the whole
    /// cell renders with.
    void evaluateModulationCell() noexcept {
        // Step 6: the bend settles in its configured time whatever the host
        // block size (R-010); voices read it through getFrequency.
        [[maybe_unused]] auto bendValue = noteProcessor_.processPitchBend(kModSubBlock);

        // Step 4: read the global modulation offsets (FR-020, FR-021)
        const auto offset = [this](RuinaeModDest dest) {
            return globalModEngine_.getModulationOffset(static_cast<uint32_t>(dest));
        };
        heldMod_.globalCutoff = offset(RuinaeModDest::GlobalFilterCutoff);
        heldMod_.globalResonance = offset(RuinaeModDest::GlobalFilterResonance);
        heldMod_.masterVolumeFrom = heldMod_.masterVolume;
        heldMod_.masterVolume = offset(RuinaeModDest::MasterVolume);
        heldMod_.effectMix = offset(RuinaeModDest::EffectMix);
        heldMod_.voiceCutoff = offset(RuinaeModDest::AllVoiceFilterCutoff);
        heldMod_.voiceMorph = offset(RuinaeModDest::AllVoiceMorphPosition);
        heldMod_.voiceTranceGate = offset(RuinaeModDest::AllVoiceTranceGateRate);
        heldMod_.voiceTilt = offset(RuinaeModDest::AllVoiceSpectralTilt);
        heldMod_.voiceResonance = offset(RuinaeModDest::AllVoiceResonance);
        heldMod_.voiceFilterEnvAmt = offset(RuinaeModDest::AllVoiceFilterEnvAmt);
    }

    /// @brief Steps 8-14 for one piece of a grid cell: width, global filter,
    /// effects, master gain, soft limiter, NaN flush, output.
    /// @param phase Samples into the grid cell at the piece's first sample.
    void renderOutputPiece(float* left, float* right, size_t start, size_t len,
                           size_t phase) noexcept {
        float* mixL = mixBufferL_.data() + start;
        float* mixR = mixBufferR_.data() + start;

        // Step 8: Apply stereo width (Mid/Side) (FR-014), gliding per sample
        // (BR-032); skipped only while it rests exactly at 1.
        if (!stereoWidthSmoother_.isComplete()
            || stereoWidthSmoother_.getCurrentValue() != 1.0f) {
            for (size_t s = 0; s < len; ++s) {
                const float width = stereoWidthSmoother_.process();
                const float mid = (mixL[s] + mixR[s]) * 0.5f;
                const float side = (mixL[s] - mixR[s]) * 0.5f;
                mixL[s] = mid + side * width;
                mixR[s] = mid - side * width;
            }
        }

        // Step 9: Apply global filter if enabled (FR-015). Global filter:
        // exponential semitone scaling (±48 semitones = ±4 octaves). Disabled,
        // its targets are kept current so enabling it starts from them.
        constexpr float kFilterModSemitones = 48.0f;
        const float cutoffHz = std::clamp(
            globalFilterCutoffHz_ * semitonesToRatio(heldMod_.globalCutoff * kFilterModSemitones),
            20.0f, 20000.0f);
        const float resonance = std::clamp(
            globalFilterResonance_ + heldMod_.globalResonance * 10.0f, 0.1f, 30.0f);
        globalFilterL_.setCutoff(cutoffHz);
        globalFilterR_.setCutoff(cutoffHz);
        globalFilterL_.setResonance(resonance);
        globalFilterR_.setResonance(resonance);
        if (globalFilterEnabled_) {
            globalFilterL_.processBlock(mixL, len);
            globalFilterR_.processBlock(mixR, len);
        }

        // Step 10: Process effects chain in-place (FR-026). Effect mix
        // modulation (FR-032 step 5) is applied unconditionally, like the
        // global filter and master gain: a zero offset must write the base
        // value back, otherwise removing a route (or dropping its depth to
        // zero) leaves the last modulated mix stuck until the user touches
        // the parameter. The delay mix glides per sample from it.
        effectsChain_.setDelayMix(std::clamp(baseDelayMix_ + heldMod_.effectMix, 0.0f, 1.0f));
        effectsChain_.processBlock(mixL, mixR, len);

        // Steps 11-13: master gain, soft limiter, NaN/Inf flush.
        // No dynamic voice-count gain compensation — voices are summed
        // naturally (like Surge and most professional synths). The soft
        // limiter (tanh) at step 12 prevents clipping when many voices
        // overlap. This avoids audible gain pumping artifacts that occur
        // with 1/sqrt(N) compensation when releasing voices finish.
        // The Master Volume modulation offset ramps linearly across each grid
        // cell, from the previous cell's value to this one's: held constant
        // per cell it stepped every 64 samples (R-047). The base gain glides
        // per sample (BR-032).
        const float from = heldMod_.masterVolumeFrom;
        const float to = heldMod_.masterVolume;
        const float offsetStep = (to - from) / static_cast<float>(kModSubBlock);
        for (size_t s = 0; s < len; ++s) {
            // Step 11: Master gain
            const size_t cellPos = phase + s + 1;
            const float offset = (cellPos == kModSubBlock)
                ? to
                : from + offsetStep * static_cast<float>(cellPos);
            const float effectiveGain = std::clamp(
                masterGainSmoother_.process() + offset * 2.0f, kMinMasterGain, kMaxMasterGain);
            float sampleL = mixL[s] * effectiveGain;
            float sampleR = mixR[s] * effectiveGain;

            // Step 12: Soft limiter (FR-030)
            // Uses threshold-based soft limiting: linear below 0.85,
            // tanh saturation above. Transparent for normal signals,
            // only compresses peaks that would otherwise clip.
            if (softLimitEnabled_) {
                sampleL = Sigmoid::softLimit(sampleL);
                sampleR = Sigmoid::softLimit(sampleR);
            }

            // Step 13: NaN/Inf flush (FR-031)
            if (detail::isNaN(sampleL) || detail::isInf(sampleL)) sampleL = 0.0f;
            if (detail::isNaN(sampleR) || detail::isInf(sampleR)) sampleR = 0.0f;

            // Step 14: Write to output
            left[start + s] = sampleL;
            right[start + s] = sampleR;
        }
    }

    /// @brief The free-run Trance Gate rate the voices play: the base plus the AllVoice offset of the running cell.
    [[nodiscard]] float modulatedGateRate() const noexcept {
        return std::clamp(baseTranceGateRateHz_ + heldMod_.voiceTranceGate * 50.0f, 0.1f, 100.0f);
    }

    void processBlockPoly(size_t start, size_t numSamples, size_t cellPhase,
                          float allVoiceFilterCutoffOffset,
                          float allVoiceMorphOffset,
                          float allVoiceTiltOffset,
                          float allVoiceResonanceOffset,
                          float allVoiceFilterEnvAmtOffset) noexcept {
        // Track which voices were active before processing (for deferred finish)
        std::array<bool, kMaxPolyphony> wasActive{};
        for (size_t i = 0; i < kMaxPolyphony; ++i) {
            wasActive[i] = voices_[i].needsRender();
        }

        // Step 7c: Forward AllVoice modulation offsets (FR-021)
        // Exponential semitone scaling: cutoff * 2^(offset * 48 / 12)
        // ±1.0 offset = ±48 semitones (4 octaves), perceptually symmetric.
        //
        // Forwarded unconditionally. A zero offset is not a no-op to skip: it is
        // exactly when the base value has to be written back, otherwise removing
        // a route (or dropping its depth to zero) leaves the last modulated value
        // stuck on every voice. semitonesToRatio(0) is 1 and adding 0 changes
        // nothing, so a zero offset restores the base by construction.
        // Per-voice modulation is handled internally by each voice;
        // the global offset shifts the base value for all voices.
        {
            constexpr float kFilterModSemitones = 48.0f;
            float modCutoff = std::clamp(
                voiceFilterCutoffHz_ * semitonesToRatio(
                    allVoiceFilterCutoffOffset * kFilterModSemitones),
                20.0f, 20000.0f);
            for (size_t i = 0; i < kMaxPolyphony; ++i) {
                if (voices_[i].isActive()) voices_[i].setFilterCutoff(modCutoff);
            }
        }
        {
            // The voice adds the offset to its smoothed base (BR-032).
            for (size_t i = 0; i < kMaxPolyphony; ++i) {
                if (voices_[i].isActive()) voices_[i].setMixPositionModOffset(allVoiceMorphOffset);
            }
        }
        {
            const float modRate = modulatedGateRate();
            for (size_t i = 0; i < kMaxPolyphony; ++i) {
                if (voices_[i].isActive()) voices_[i].setTranceGateRate(modRate);
            }
        }
        {
            float modTilt = std::clamp(
                voiceMixTilt_ + allVoiceTiltOffset * 24.0f,
                -12.0f, 12.0f);
            for (size_t i = 0; i < kMaxPolyphony; ++i) {
                if (voices_[i].isActive()) voices_[i].setMixTilt(modTilt);
            }
        }
        {
            float modReso = std::clamp(
                voiceFilterResonance_ + allVoiceResonanceOffset * 10.0f,
                0.1f, 30.0f);
            for (size_t i = 0; i < kMaxPolyphony; ++i) {
                if (voices_[i].isActive()) voices_[i].setFilterResonance(modReso);
            }
        }
        {
            float modEnvAmt = std::clamp(
                voiceFilterEnvAmount_ + allVoiceFilterEnvAmtOffset * 48.0f,
                -96.0f, 96.0f);
            for (size_t i = 0; i < kMaxPolyphony; ++i) {
                if (voices_[i].isActive()) voices_[i].setFilterEnvAmount(modEnvAmt);
            }
        }

        // Step 7: Process each active voice. Every slot renders, not just the
        // first polyphonyCount_: lowering polyphony releases the excess voices,
        // and they must finish their release rather than freeze (R-033).
        // Allocation stays limited by the allocator's voice count.
        // While the spread glides, every voice pans per sample (BR-032).
        const bool spreadGliding = advanceSpreadSmoother(numSamples);
        for (size_t i = 0; i < kMaxPolyphony; ++i) {
            auto& steal = hardSteals_[i];
            if (steal.remaining == 0 && !voices_[i].needsRender()) continue;

            auto [leftGain, rightGain] = settledPanGains(i);
            size_t done = 0;

            // Hard steal (R-034): the victim keeps its pitch and fades out
            // linearly; at the end of the fade the queued note starts on the
            // reset voice and renders the rest of the sub-block.
            if (steal.remaining > 0) {
                const size_t fadeLen = std::min(steal.remaining, numSamples);
                voices_[i].processBlock(voiceScratchBuffer_.data(), fadeLen, cellPhase,
                                        kModSubBlock);
                const float step = 1.0f / static_cast<float>(hardStealFadeSamples_);
                for (size_t s = 0; s < fadeLen; ++s) {
                    const float fade =
                        static_cast<float>(steal.remaining - s - 1) * step;
                    const auto [gl, gr] = spreadGliding
                        ? voicePanGains(i, spreadScratch_[s])
                        : std::pair<float, float>{leftGain, rightGain};
                    mixBufferL_[start + s] += voiceScratchBuffer_[s] * fade * gl;
                    mixBufferR_[start + s] += voiceScratchBuffer_[s] * fade * gr;
                }
                steal.remaining -= fadeLen;
                if (steal.remaining > 0) continue;
                finishHardSteal(i);
                // The queued note may sit at another place than the victim
                std::tie(leftGain, rightGain) = settledPanGains(i);
                done = fadeLen;
            }

            if (done >= numSamples || !voices_[i].needsRender()) continue;

            // Step 7a: Update frequency with pitch bend
            int voiceNote = allocator_.getVoiceNote(i);
            if (voiceNote >= 0) {
                float freq = noteProcessor_.getFrequency(
                    static_cast<uint8_t>(voiceNote));
                voices_[i].setFrequency(freq);
            }

            // Step 7d: Process voice into scratch buffer (mono output). The
            // piece lies in one cell; the voice updates its block-rate values
            // only at the cell start (BR-033).
            const size_t len = numSamples - done;
            voices_[i].processBlock(voiceScratchBuffer_.data(), len, cellPhase + done,
                                    kModSubBlock);

            // Step 7e: Pan and sum into stereo mix buffers (FR-012)
            if (spreadGliding) {
                for (size_t s = 0; s < len; ++s) {
                    const auto [gl, gr] = voicePanGains(i, spreadScratch_[done + s]);
                    mixBufferL_[start + done + s] += voiceScratchBuffer_[s] * gl;
                    mixBufferR_[start + done + s] += voiceScratchBuffer_[s] * gr;
                }
            } else {
                for (size_t s = 0; s < len; ++s) {
                    mixBufferL_[start + done + s] += voiceScratchBuffer_[s] * leftGain;
                    mixBufferR_[start + done + s] += voiceScratchBuffer_[s] * rightGain;
                }
            }
        }

        // A voice that ended renders on to the next mod-cell tick and retires
        // there (BR-246, R8): its frozen state, and the moment the allocator
        // takes it back, are functions of absolute time, not of the host's cuts.
        if (cellPhase + numSamples == kModSubBlock) {
            for (auto& voice : voices_) voice.retireAtCellTick();
        }

        // Step 16: Deferred voiceFinished notifications (FR-033, FR-034)
        // A voice still fading for a Hard steal holds its queued note's slot.
        for (size_t i = 0; i < kMaxPolyphony; ++i) {
            if (wasActive[i] && !voices_[i].needsRender() && hardSteals_[i].remaining == 0) {
                allocator_.voiceFinished(i);
            }
        }
    }

    // =========================================================================
    // Block Processing - Mono Mode
    // =========================================================================

    void processBlockMono(size_t blockStart, size_t numSamples, size_t gridPhase,
                          float allVoiceFilterCutoffOffset,
                          float allVoiceMorphOffset,
                          float allVoiceTiltOffset,
                          float allVoiceResonanceOffset,
                          float allVoiceFilterEnvAmtOffset) noexcept {
        // Forward AllVoice modulation offsets to voice 0 (FR-021)
        // Exponential semitone scaling (same as poly path)
        {
            constexpr float kFilterModSemitones = 48.0f;
            float modCutoff = std::clamp(
                voiceFilterCutoffHz_ * semitonesToRatio(
                    allVoiceFilterCutoffOffset * kFilterModSemitones),
                20.0f, 20000.0f);
            voices_[0].setFilterCutoff(modCutoff);
        }
        // The voice adds the offset to its smoothed base (BR-032).
        voices_[0].setMixPositionModOffset(allVoiceMorphOffset);
        voices_[0].setTranceGateRate(modulatedGateRate());
        {
            float modTilt = std::clamp(
                voiceMixTilt_ + allVoiceTiltOffset * 24.0f,
                -12.0f, 12.0f);
            voices_[0].setMixTilt(modTilt);
        }
        {
            float modReso = std::clamp(
                voiceFilterResonance_ + allVoiceResonanceOffset * 10.0f,
                0.1f, 30.0f);
            voices_[0].setFilterResonance(modReso);
        }
        {
            float modEnvAmt = std::clamp(
                voiceFilterEnvAmount_ + allVoiceFilterEnvAmtOffset * 48.0f,
                -96.0f, 96.0f);
            voices_[0].setFilterEnvAmount(modEnvAmt);
        }

        // Track if voice 0 was active
        bool wasActive = voices_[0].needsRender();

        {
            // Step 7b: portamento (FR-009).
            //
            // The glide ramp is advanced once per sample, but the voice renders
            // in chunks. A one-sample processBlock re-runs all of the voice's
            // per-call block-rate work -- keytrack log2, oscillator frequency
            // divisions, distortion and gate modulation setup -- for every
            // single sample. Chunking moves the pitch update to a 32-sample
            // boundary, about 0.7 ms at 44.1 kHz, which is well below the
            // threshold where a glide stops sounding continuous. Going to full
            // block-rate portamento would reintroduce audible zipper.
            // The chunks lie on a grid counted across calls (kPortamentoChunk
            // divides the modulation cell, so the cell phase places it): a
            // chunk started at every call or event cut stepped the glide at
            // buffer-size-dependent points (R-150). A piece that starts inside
            // a chunk renders at the glide's current frequency, which a new
            // note may have just set.
            // The single mono voice stays centred; spread only distributes
            // several voices (R-012).
            const float panPosition = 0.5f;
            const float leftGain = std::cos(panPosition * kPi * 0.5f);
            const float rightGain = std::sin(panPosition * kPi * 0.5f);

            static_assert(kModSubBlock % kPortamentoChunk == 0);
            for (size_t start = 0; start < numSamples;) {
                const size_t chunkPhase = (gridPhase + start) % kPortamentoChunk;
                const size_t chunk = std::min(kPortamentoChunk - chunkPhase, numSamples - start);
                // Checked per chunk, not per call: the glide state must not
                // depend on where the calls cut.
                if (!voices_[0].needsRender()) {
                    start += chunk;
                    continue;
                }

                // A chunk start advances the glide across the whole chunk and
                // renders at the frequency it ends on.
                float glidingFreq = monoHandler_.getCurrentFrequency();
                if (chunkPhase == 0) {
                    for (size_t s = 0; s < kPortamentoChunk; ++s) {
                        glidingFreq = monoHandler_.processPortamento();
                    }
                }
                voices_[0].setFrequency(glidingFreq * monoPitchScale());

                voices_[0].processBlock(monoChunkBuffer_.data(), chunk, chunkPhase,
                                        kPortamentoChunk);

                for (size_t s = 0; s < chunk; ++s) {
                    mixBufferL_[blockStart + start + s] += monoChunkBuffer_[s] * leftGain;
                    mixBufferR_[blockStart + start + s] += monoChunkBuffer_[s] * rightGain;
                }
                start += chunk;
            }
        }

        // Voices 1..15 still sounding were released by a Poly->Mono switch:
        // they finish their release tails at their own pitch and pan instead
        // of freezing until the next switch back to Poly (R-027). While the
        // spread glides they pan per sample (BR-032).
        const bool spreadGliding = advanceSpreadSmoother(numSamples);
        for (size_t i = 1; i < kMaxPolyphony; ++i) {
            if (!voices_[i].needsRender()) continue;
            voices_[i].processBlock(voiceScratchBuffer_.data(), numSamples, gridPhase,
                                    kModSubBlock);
            if (spreadGliding) {
                for (size_t s = 0; s < numSamples; ++s) {
                    const auto [gl, gr] = voicePanGains(i, spreadScratch_[s]);
                    mixBufferL_[blockStart + s] += voiceScratchBuffer_[s] * gl;
                    mixBufferR_[blockStart + s] += voiceScratchBuffer_[s] * gr;
                }
                continue;
            }
            const float panPosition = voicePanPositions_[i];
            const float leftGain = std::cos(panPosition * kPi * 0.5f);
            const float rightGain = std::sin(panPosition * kPi * 0.5f);
            for (size_t s = 0; s < numSamples; ++s) {
                mixBufferL_[blockStart + s] += voiceScratchBuffer_[s] * leftGain;
                mixBufferR_[blockStart + s] += voiceScratchBuffer_[s] * rightGain;
            }
        }

        // A voice that ended retires at the mod-cell tick (BR-246, R8).
        if (gridPhase + numSamples == kModSubBlock) {
            for (auto& voice : voices_) voice.retireAtCellTick();
        }

        // Deferred voiceFinished for voice 0
        if (wasActive && !voices_[0].needsRender()) {
            allocator_.voiceFinished(0);
        }
    }

    // =========================================================================
    // Sub-Components
    // =========================================================================

    std::array<RuinaeVoice, kMaxPolyphony> voices_;
    VoiceAllocator allocator_;
    MonoHandler monoHandler_;
    NoteProcessor noteProcessor_;
    ModulationEngine globalModEngine_;
    SVF globalFilterL_;
    SVF globalFilterR_;
    RuinaeEffectsChain effectsChain_;

    // =========================================================================
    // Scratch Buffers (allocated in prepare())
    // =========================================================================

    /// Samples the mono voice renders between portamento frequency updates.
    /// 32 samples is about 0.7 ms at 44.1 kHz.
    static constexpr size_t kPortamentoChunk = 32;

    /// Length of the Hard voice-steal fade-out (R-034).
    static constexpr double kHardStealFadeSeconds = 0.002;

    /// Render target for one mono chunk. Fixed size, so no allocation and no
    /// dependency on the host's block size.
    std::array<float, kPortamentoChunk> monoChunkBuffer_{};

    std::vector<float> voiceScratchBuffer_;
    std::vector<float> mixBufferL_;
    std::vector<float> mixBufferR_;
    /// Modulation grid cell: the engine evaluates modulation once per
    /// kModSubBlock samples, on a grid counted across buffers.
    static constexpr size_t kModSubBlock = 64;
    /// The global modulation offsets a grid cell renders with.
    struct HeldModulation {
        float globalCutoff{0.0f};
        float globalResonance{0.0f};
        float masterVolume{0.0f};
        float masterVolumeFrom{0.0f};  ///< the previous cell's (ramp start)
        float effectMix{0.0f};
        float voiceCutoff{0.0f};
        float voiceMorph{0.0f};
        float voiceTranceGate{0.0f};
        float voiceTilt{0.0f};
        float voiceResonance{0.0f};
        float voiceFilterEnvAmt{0.0f};
    };
    HeldModulation heldMod_{};

    /// Level and image smoothers (BR-032, ruling R3), stepped once per
    /// rendered sample; masterGain_, stereoWidth_ and stereoSpread_ are their
    /// targets.
    static constexpr float kMasterGainSmoothMs = 20.0f;
    static constexpr float kImageSmoothMs = 5.0f;
    OnePoleSmoother masterGainSmoother_{1.0f};
    OnePoleSmoother stereoWidthSmoother_{1.0f};
    OnePoleSmoother stereoSpreadSmoother_{0.0f};
    /// prepare() / reset() ran: the next rendered sample snaps the smoothers.
    bool snapSmoothersPending_{true};
    /// The spread smoother's value per sample of the piece while it glides.
    std::array<float, kModSubBlock> spreadScratch_{};
    /// Each voice's place in [0, 1] before the spread scales it.
    std::array<float, kMaxPolyphony> voiceNormalizedPositions_{};

    // Sidechain input pointers (set per block, cleared after use)
    const float* sidechainL_ = nullptr;
    const float* sidechainR_ = nullptr;
    // Strongest non-legato note-on since the last block, velocity / 127 (Transient source)
    float pendingTransientLevel_ = 0.0f;

    // =========================================================================
    // State
    // =========================================================================

    VoiceMode mode_{VoiceMode::Poly};
    size_t polyphonyCount_{8};
    float masterGain_{1.0f};
    bool softLimitEnabled_{true};
    bool globalFilterEnabled_{false};
    float stereoSpread_{0.0f};
    float stereoWidth_{1.0f};
    double sampleRate_{0.0};
    bool prepared_{false};
    uint64_t timestampCounter_{0};
    std::array<uint64_t, kMaxPolyphony> noteOnTimestamps_{};
    // Poly legato batches (R-028): legatoSerial_ advances once per processBlock,
    // so the legato noteOns of one arp Slide step share it; a voice taken in a
    // batch carries the batch's serial in legatoStamp_. Starts at 1 so no voice
    // counts as taken before the first block.
    uint32_t legatoSerial_{1};
    uint32_t legatoBatchSerial_{1};  ///< serial of the last batch, for strummed notes
    std::array<uint32_t, kMaxPolyphony> legatoStamp_{};
    /// Hard voice steal (R-034): the victim fades out linearly over
    /// hardStealFadeSamples_, then the voice is reset and the queued note
    /// starts. A NoteOff for the queued note during the fade is kept and
    /// applied right after it starts.
    struct HardStealFade {
        size_t remaining{0};      ///< samples left in the fade; 0 = no fade
        uint8_t note{0};          ///< queued note
        float velocity{0.0f};     ///< queued note's mapped velocity
        int syncSource{-1};       ///< voice to sync the trance gate to, or -1
        bool released{false};     ///< the queued note was released during the fade
        float tuning{0.0f};       ///< the queued note's expression, in the voice's units
        float volume{1.0f};
        float brightness{0.5f};
    };
    std::array<HardStealFade, kMaxPolyphony> hardSteals_{};
    size_t hardStealFadeSamples_{88};  ///< 2 ms; set in prepare()
    std::array<float, kMaxPolyphony> voicePanPositions_{};
    int8_t monoVoiceNote_{-1};
    /// Mono mode: the noteId each held key arrived with (-1: none), so voice 0
    /// takes the right id when it returns to a held key (R-168). prepare() and
    /// reset() fill it with -1.
    std::array<int32_t, 128> monoNoteIds_{};
    bool userLegato_{false};    ///< Cached user legato setting for save/restore during arp slide
    float monoPortamentoTimeMs_{0.0f};  ///< Mono Portamento Time (R-031)
    float slideTimeMs_{0.0f};           ///< Arp Slide Time
    float monoGlideTimeMs_{0.0f};       ///< The time monoHandler_ holds now
    bool monoSlideGlide_{false};        ///< The last mono note-on was an arp slide step
    bool tranceGateEnabled_{false}; ///< Cached trance gate enabled state for processBlock sync
    BlockContext blockContext_{};
    float globalFilterCutoffHz_{1000.0f};
    float globalFilterResonance_{0.707f};
    float voiceFilterCutoffHz_ = 1000.0f;
    float voiceFilterResonance_ = 0.707f;
    float voiceFilterEnvAmount_ = 0.0f;
    float voiceMixPosition_ = 0.5f;
    float voiceMixTilt_ = 0.0f;
    float baseDelayMix_ = 0.0f;
    float baseTranceGateRateHz_ = 4.0f;
};

} // namespace Krate::DSP
