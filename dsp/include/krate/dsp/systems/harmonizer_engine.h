// ==============================================================================
// Layer 3: System Component - Multi-Voice Harmonizer Engine
// ==============================================================================
// Orchestrates shared pitch analysis, per-voice pitch shifting, level/pan
// mixing, and mono-to-stereo constant-power panning. Composes existing
// Layer 0-2 components without introducing new DSP algorithms.
//
// Signal flow: mono input -> [PitchTracker] -> per-voice [DelayLine ->
// PitchShiftProcessor -> Level/Pan] -> stereo sum -> dry/wet mix -> stereo output.
//
// Constitution Compliance:
// - Principle II: Real-Time Safety (noexcept, zero allocations in process)
// - Principle III: Modern C++ (constexpr, std::array, C++20)
// - Principle IX: Layer 3 (depends on Layer 0, 1, 2 only)
// - Principle XII: Test-First Development
//
// Reference: specs/064-harmonizer-engine/spec.md
// ==============================================================================

#pragma once

#include <krate/dsp/core/control_clock.h>
#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/core/math_constants.h>
#include <krate/dsp/core/scale_harmonizer.h>
#include <krate/dsp/primitives/delay_line.h>
#include <krate/dsp/primitives/pitch_detector.h>
#include <krate/dsp/primitives/pitch_tracker.h>
#include <krate/dsp/primitives/smoother.h>
#include <krate/dsp/primitives/spectral_buffer.h>
#include <krate/dsp/primitives/stft.h>
#include <krate/dsp/processors/pitch_shift_processor.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace Krate::DSP {

// =============================================================================
// HarmonyMode Enum (T009)
// =============================================================================

/// @brief Harmony intelligence mode selector.
enum class HarmonyMode : uint8_t {
    Chromatic = 0,  ///< Fixed semitone shift, no pitch tracking or scale awareness
    Scalic = 1,     ///< Diatonic interval in a configured key/scale, with pitch tracking
};

// =============================================================================
// HarmonizerEngine Class (T010-T014)
// =============================================================================

/// @brief Multi-voice harmonizer engine (Layer 3 - Systems).
///
/// Orchestrates shared pitch analysis, per-voice pitch shifting, level/pan
/// mixing, and mono-to-stereo constant-power panning. Composes existing
/// Layer 0-2 components without introducing new DSP algorithms.
///
/// @par Shared-Analysis Architecture (spec 065)
/// In PhaseVocoder mode, the engine runs a single forward FFT analysis per
/// block and shares the resulting spectrum across all active voices via
/// const reference (FR-017, FR-019). Each voice performs only its own
/// phase rotation, synthesis iFFT, and OLA reconstruction. This eliminates
/// 75% of forward FFT computation for 4 voices. Per-voice onset delays
/// are applied post-pitch in PhaseVocoder mode (FR-025). In all other modes
/// (Simple, Granular, PitchSync), the standard per-voice process() path
/// is used unchanged (FR-014).
///
/// @par Real-Time Safety
/// All processing methods are noexcept. Zero heap allocations after prepare().
/// No locks, no I/O, no exceptions in the process path.
///
/// @par Thread Safety
/// Parameter setters are safe to call between process() calls from the same thread.
/// No cross-thread safety is provided -- the host must serialize parameter changes
/// with processing.
class HarmonizerEngine {
public:
    // =========================================================================
    // Constants
    // =========================================================================
    static constexpr int kMaxVoices = 4;
    static constexpr float kMinLevelDb = -60.0f;       ///< At or below = mute
    static constexpr float kMaxLevelDb = 6.0f;
    static constexpr int kMinInterval = -24;
    static constexpr int kMaxInterval = 24;
    static constexpr float kMinPan = -1.0f;
    static constexpr float kMaxPan = 1.0f;
    static constexpr float kMaxDelayMs = 50.0f;
    static constexpr float kMinDetuneCents = -50.0f;
    static constexpr float kMaxDetuneCents = 50.0f;

    // Smoothing time constants (milliseconds)
    static constexpr float kPitchSmoothTimeMs = 10.0f;
    static constexpr float kLevelSmoothTimeMs = 5.0f;
    static constexpr float kPanSmoothTimeMs = 5.0f;
    static constexpr float kDryWetSmoothTimeMs = 10.0f;
    static constexpr float kVoiceCountScaleSmoothTimeMs = 10.0f;

    // Transition ramps (milliseconds)
    static constexpr float kVoiceFadeInMs = 100.0f;     ///< Added / re-armed voices
    static constexpr float kVoiceFadeOutMs = 10.0f;     ///< Voices removed by setNumVoices
    static constexpr float kModeSwitchFadeMs = 10.0f;   ///< Wet fade-out before a mode switch
    static constexpr float kRefillFadeMs = 10.0f;       ///< Input fade into the empty buffers of an added voice

    /// Onset-delay smoothing: one-pole (time to 99 %), and a slew cap in
    /// samples per sample so a large jump bends the pitch by at most
    /// a factor 0.5..1.5 instead of scrubbing through the buffer.
    static constexpr float kDelaySmoothTimeMs = 50.0f;
    static constexpr float kMaxDelaySlewPerSample = 0.5f;

    /// A muted voice keeps rendering until its smoothed level is below this.
    static constexpr float kSilentLevel = 1e-4f;

    // =========================================================================
    // Lifecycle
    // =========================================================================
    HarmonizerEngine() noexcept = default;

    /// @brief Initialize all internal components and pre-allocate buffers.
    /// @param sampleRate Audio sample rate in Hz (e.g. 44100.0)
    /// @param maxBlockSize Maximum number of samples per process() call
    void prepare(double sampleRate, std::size_t maxBlockSize) noexcept {
        sampleRate_ = sampleRate;
        maxBlockSize_ = maxBlockSize;

        const auto sampleRateF = static_cast<float>(sampleRate);

        // Prepare all 4 PitchShiftProcessors
        for (auto& voice : voices_) {
            voice.pitchShifter.prepare(sampleRate, maxBlockSize);
        }

        // Prepare all 4 DelayLines (50ms max)
        for (auto& voice : voices_) {
            voice.delayLine.prepare(sampleRate, kMaxDelayMs / 1000.0f);
        }

        // Prepare PitchTracker
        pitchTracker_.prepare(sampleRate);

        // Configure per-voice smoothers
        for (auto& voice : voices_) {
            voice.levelSmoother.configure(kLevelSmoothTimeMs, sampleRateF);
            voice.panSmoother.configure(kPanSmoothTimeMs, sampleRateF);
            voice.pitchSmoother.configure(kPitchSmoothTimeMs, sampleRateF);
        }

        // The control grid (T2.13, design 2.8): fixed in samples (ruling R2's
        // policy for engine grids), the length of the calls Ruinae's effects
        // chain makes at 512-sample host blocks.
        cellClock_.prepare(ControlClock::fixedSamples(kControlCellSamples));
        renderCount_ = 0;
        heldSharedPeriod_ = 0.0f;
        heldSharedConfidence_ = 0.0f;

        // Configure global dry/wet smoothers (10ms)
        dryLevelSmoother_.configure(kDryWetSmoothTimeMs, sampleRateF);
        wetLevelSmoother_.configure(kDryWetSmoothTimeMs, sampleRateF);
        voiceCountScaleSmoother_.configure(kVoiceCountScaleSmoothTimeMs, sampleRateF);

        // Transition ramps
        delaySmoothStep_ = 1.0f - calculateOnePolCoefficient(kDelaySmoothTimeMs, sampleRateF);
        modeSwitchStep_ = 1.0f / (kModeSwitchFadeMs * sampleRateF / 1000.0f);
        for (auto& voice : voices_) {
            voice.delayTargetSamples = voice.delayMs * sampleRateF / 1000.0f;
            voice.delaySamples = voice.delayTargetSamples;
            voice.refillGain = 1.0;
        }
        refillStep_ = 1000.0 / (static_cast<double>(kRefillFadeMs) * sampleRate);
        firstCell_ = true;

        // Allocate scratch buffers
        delayScratch_.resize(maxBlockSize, 0.0f);
        voiceScratch_.resize(maxBlockSize, 0.0f);

        // Prepare shared pitch detector (PitchSync mode optimization)
        // Same window size as the per-voice detectors in PitchSyncGranularShifter
        sharedPitchDetector_.prepare(sampleRate, PitchDetector::fullRangeWindowSize(sampleRate));

        // Prepare shared-analysis resources for PhaseVocoder mode (spec 065),
        // at the frame the prepared voices use at this rate (T5.7)
        const auto fftSize = voices_[0].pitchShifter.getPhaseVocoderActiveFftSize();
        const auto hopSize = voices_[0].pitchShifter.getPhaseVocoderActiveHopSize();
        sharedStft_.prepare(fftSize, hopSize, WindowType::Hann);
        sharedAnalysisSpectrum_.prepare(fftSize);
        pvVoiceScratch_.resize(maxBlockSize, 0.0f);

        prepared_ = true;

        // Nothing is sounding yet: a pending mode switch completes now.
        wetRendering_ = false;
        modeSwitchGain_ = 1.0f;
        if (requestedPitchShiftMode_ != pitchShiftMode_) {
            applyPitchShiftMode();
        }
    }

    /// @brief Reset all processing state without changing configuration.
    void reset() noexcept {
        // Reset all 4 PitchShiftProcessors
        for (auto& voice : voices_) {
            voice.pitchShifter.reset();
        }

        // Reset all 4 DelayLines
        for (auto& voice : voices_) {
            voice.delayLine.reset();
        }

        // Reset PitchTracker
        pitchTracker_.reset();

        // Settle all smoothers on their targets. Their targets are the
        // configured levels, pans and intervals: zeroing them silenced the dry
        // and wet buses until each setter was called again.
        for (auto& voice : voices_) {
            voice.levelSmoother.snapToTarget();
            voice.panSmoother.snapToTarget();
            voice.pitchSmoother.snapToTarget();
        }
        dryLevelSmoother_.snapToTarget();
        wetLevelSmoother_.snapToTarget();
        voiceCountScaleSmoother_.snapTo(computeVoiceCountScale());

        // Voices still fading out are dropped, onset delays settle, and a
        // pending mode switch completes: after a reset nothing is sounding.
        for (int v = numActiveVoices_; v < kMaxVoices; ++v) {
            auto& voice = voices_[static_cast<std::size_t>(v)];
            if (voice.fadeInIncrement < 0.0f) {
                voice.fadeInGain = 0.0f;
                voice.fadeInIncrement = 0.0f;
            }
        }
        for (auto& voice : voices_) {
            voice.delaySamples = voice.delayTargetSamples;
            voice.refillGain = 1.0;
        }
        firstCell_ = true;
        wetRendering_ = false;
        modeSwitchGain_ = 1.0f;
        if (requestedPitchShiftMode_ != pitchShiftMode_) {
            applyPitchShiftMode();
        }

        // Zero scratch buffers
        std::fill(delayScratch_.begin(), delayScratch_.end(), 0.0f);
        std::fill(voiceScratch_.begin(), voiceScratch_.end(), 0.0f);

        // Reset shared pitch detector
        sharedPitchDetector_.reset();

        // Reset shared-analysis resources (spec 065)
        sharedStft_.reset();
        sharedAnalysisSpectrum_.reset();
        std::fill(pvVoiceScratch_.begin(), pvVoiceScratch_.end(), 0.0f);

        // Reset pitch tracking state
        lastDetectedNote_ = -1;

        // Rewind the control grid; the shifters' own grids were rewound above.
        cellClock_.reset();
        renderCount_ = 0;
        heldSharedPeriod_ = 0.0f;
        heldSharedConfidence_ = 0.0f;
    }

    /// @brief Check whether prepare() has been called successfully.
    /// @return true if the engine is ready to process audio.
    [[nodiscard]] bool isPrepared() const noexcept {
        return prepared_;
    }

    // =========================================================================
    // Audio Processing
    // =========================================================================

    /// @brief Process one block of audio: mono input to stereo output.
    /// @param input Pointer to mono input samples (numSamples)
    /// @param outputL Pointer to left output channel (numSamples, zeroed + written)
    /// @param outputR Pointer to right output channel (numSamples, zeroed + written)
    /// @param numSamples Number of samples to process (must be <= maxBlockSize)
    void process(const float* input, float* outputL, float* outputR,
                 std::size_t numSamples) noexcept {
        processBlock<true>(input, outputL, outputR, nullptr, numSamples);
    }

    /// @brief Process one block, writing the harmony (wet) bus only.
    ///
    /// Identical to process() except that the dry term is left out: outputL/R
    /// receive the scaled voices alone. The smoothed dry gain of each sample is
    /// written to dryGainOut, so a caller can add its own (e.g. stereo) dry
    /// signal at the same, ramped Dry Level.
    /// @param input Pointer to mono input samples (numSamples)
    /// @param outputL Pointer to left wet output (numSamples, zeroed + written)
    /// @param outputR Pointer to right wet output (numSamples, zeroed + written)
    /// @param dryGainOut Per-sample smoothed dry gain (numSamples)
    /// @param numSamples Number of samples to process (must be <= maxBlockSize)
    void processWetOnly(const float* input, float* outputL, float* outputR,
                        float* dryGainOut, std::size_t numSamples) noexcept {
        processBlock<false>(input, outputL, outputR, dryGainOut, numSamples);
    }

private:
    template <bool kAddDry>
    void processBlock(const float* input, float* outputL, float* outputR,
                      float* dryGainOut, std::size_t numSamples) noexcept {
        // FR-015: Pre-condition guard -- if not prepared, zero-fill and return
        if (!prepared_) {
            std::fill(outputL, outputL + numSamples, 0.0f);
            std::fill(outputR, outputR + numSamples, 0.0f);
            if constexpr (!kAddDry) {
                std::fill(dryGainOut, dryGainOut + numSamples, 0.0f);
            }
            return;
        }

        // Step 0: Zero output buffers (harmony bus accumulation target)
        std::fill(outputL, outputL + numSamples, 0.0f);
        std::fill(outputR, outputR + numSamples, 0.0f);

        // The call is cut at the absolute 64-sample cell grid (block-rate audit
        // T2.13, design 2.8): all control-rate work happens once per cell, at
        // its tick, and the per-sample work runs per piece. Nothing depends on
        // where the caller cuts its calls.
        cellClock_.forEachPiece(numSamples, [&](std::size_t offset, std::size_t len,
                                                bool startsOnTick) {
            if (startsOnTick) {
                cellStart();
            }
            float* dryOut = nullptr;
            if constexpr (!kAddDry) {
                dryOut = dryGainOut + offset;
            }
            renderPiece<kAddDry>(input + offset, outputL + offset, outputR + offset,
                                 dryOut, len);
        });
    }

    /// Control-rate work of one 64-sample cell, at its tick. For calls that
    /// are whole cells starting on ticks this is the order the per-call code
    /// had: the previous cell's mode-switch completion, the count-scale target,
    /// the render state, then each voice's pitch for the cell.
    void cellStart() noexcept {
        // 1. A pending Pitch Shift Mode switch completes once the wet fade
        //    reached 0 or the bus was silent in the previous cell (R-176).
        if (requestedPitchShiftMode_ != pitchShiftMode_ &&
            (modeSwitchGain_ <= 0.0f || !wetRendering_)) {
            applyPitchShiftMode();
            if (wetRendering_) {
                // The wet bus is at 0: fade the new mode's voices in.
                applyVoiceFadeIn();
            }
            modeSwitchGain_ = 1.0f;
        }

        // 2. Scale the wet bus by 1/sqrt(N) for gain-neutral voice stacking,
        //    where N is the number of audible (non-muted) voices. The scale is
        //    smoothed over 10 ms: a step in N is a gain step on the whole
        //    harmony bus (R-178). It snaps when the bus was silent last cell.
        voiceCountScaleSmoother_.setTarget(computeVoiceCountScale());
        if (!wetRendering_) {
            voiceCountScaleSmoother_.snapToTarget();
        }

        // 3. Which voices sound this cell: the active ones not yet faded to
        //    silence, plus removed voices still fading out (R-178).
        renderCount_ = updateVoiceRenderState();
        bool anyRendered = false;
        for (int v = 0; v < renderCount_; ++v) {
            anyRendered = anyRendered || voices_[static_cast<std::size_t>(v)].rendered;
        }
        wetRendering_ = anyRendered;

        // FR-018: If numVoices==0, skip all voice processing and pitch tracking
        if (renderCount_ == 0) {
            return;
        }

        // 4. Scalic (FR-008/FR-009): the note the tracker holds BEFORE this
        //    cell's input is pushed; a note detected in cell k retargets k+1.
        if (harmonyMode_ == HarmonyMode::Scalic && pitchTracker_.isPitchValid()) {
            lastDetectedNote_ = pitchTracker_.getMidiNote();
        }

        // 5. PitchSync: the shared detector's result, read by the same causal
        //    rule and held for the cell.
        if (pitchShiftMode_ == PitchMode::PitchSync) {
            heldSharedPeriod_ = sharedPitchDetector_.getDetectedPeriod();
            heldSharedConfidence_ = sharedPitchDetector_.getConfidence();
        }

        // 6. Each voice's pitch for the cell: the smoother's first sample of
        //    the cell, then advanced through the rest of it. A muted voice
        //    follows its real target too, so an unmuted voice starts at its
        //    interval rather than gliding from unison (R-179).
        const std::size_t restOfCell = cellClock_.interval() - 1;
        for (int v = 0; v < renderCount_; ++v) {
            auto& voice = voices_[static_cast<std::size_t>(v)];
            if (!voice.rendered && v >= numActiveVoices_) continue;
            voice.pitchSmoother.setTarget(computeTargetSemitones(voice));
            const float smoothedPitch = voice.pitchSmoother.process();
            if (restOfCell > 0) {
                voice.pitchSmoother.advanceSamples(restOfCell);
            }
            voice.pitchShifter.setSemitones(smoothedPitch);
        }
    }

    /// The per-sample work on one piece of a cell (no pitch changes inside a
    /// cell): the analysis pushes, the voices, and the dry / wet blend.
    template <bool kAddDry>
    void renderPiece(const float* input, float* outputL, float* outputR,
                     float* dryGainOut, std::size_t numSamples) noexcept {
        if (renderCount_ > 0) {
            // Push input to PitchTracker (Scalic mode only, FR-008/FR-009)
            if (harmonyMode_ == HarmonyMode::Scalic) {
                pitchTracker_.pushBlock(input, numSamples);
            }

            if (pitchShiftMode_ == PitchMode::PhaseVocoder) {
                // ====== SHARED-ANALYSIS PATH (spec 065) ======
                renderPhaseVocoderPiece(input, outputL, outputR, numSamples);
            } else if (pitchShiftMode_ == PitchMode::PitchSync) {
                // ====== SHARED PITCH DETECTION PATH (PitchSync optimization) ======
                // Run a single PitchDetector on the input and pass results to all voices.
                // Eliminates 75% redundant autocorrelation for 4-voice configurations.
                // The voices take the period and confidence held at the cell's tick.
                sharedPitchDetector_.pushBlock(input, numSamples);

                for (int v = 0; v < renderCount_; ++v) {
                    auto& voice = voices_[static_cast<std::size_t>(v)];

                    // A muted voice keeps running its delay and shifter, and
                    // only its output is dropped: the grain and delay buffers
                    // stay current, so unmuting resumes at the interval with
                    // no audio from before the mute (R-179).
                    if (!voice.rendered && v >= numActiveVoices_) continue;

                    // Process delay line (pre-pitch in non-PV modes)
                    applyOnsetDelay(voice, input, delayScratch_.data(), numSamples);

                    // Process pitch shift with shared pitch detection
                    voice.pitchShifter.processWithSharedPitch(
                        delayScratch_.data(), voiceScratch_.data(), numSamples,
                        heldSharedPeriod_, heldSharedConfidence_);

                    // Per-sample accumulation with level and pan smoothing
                    accumulateOrAdvance(voice, outputL, outputR, numSamples);
                }
            } else {
                // ====== STANDARD PER-VOICE PATH (Simple, Granular) ======

                for (int v = 0; v < renderCount_; ++v) {
                    auto& voice = voices_[static_cast<std::size_t>(v)];

                    // Muted voices: see the PitchSync path above.
                    if (!voice.rendered && v >= numActiveVoices_) continue;

                    // Process delay line (pre-pitch in non-PV modes)
                    applyOnsetDelay(voice, input, delayScratch_.data(), numSamples);

                    // Process pitch shift
                    voice.pitchShifter.process(delayScratch_.data(),
                                               voiceScratch_.data(), numSamples);

                    // Per-sample accumulation with level and pan smoothing
                    accumulateOrAdvance(voice, outputL, outputR, numSamples);
                }
            }
        }

        // Per-sample dry/wet blend (FR-017 steps 6-7). A requested Pitch Shift
        // Mode change fades the wet bus out first (R-176); the switch itself
        // happens at the first tick after the fade reaches 0.
        const bool modeSwitchPending = requestedPitchShiftMode_ != pitchShiftMode_;

        for (std::size_t s = 0; s < numSamples; ++s) {
            float dryGain = dryLevelSmoother_.process();
            float wetGain = wetLevelSmoother_.process();
            const float countScale = voiceCountScaleSmoother_.process();
            if (modeSwitchPending) {
                modeSwitchGain_ = std::max(0.0f, modeSwitchGain_ - modeSwitchStep_);
            } else if (modeSwitchGain_ < 1.0f) {
                modeSwitchGain_ = std::min(1.0f, modeSwitchGain_ + modeSwitchStep_);
            }
            const float wetScale = wetGain * countScale * modeSwitchGain_;

            if constexpr (kAddDry) {
                outputL[s] = wetScale * outputL[s] + dryGain * input[s];
                outputR[s] = wetScale * outputR[s] + dryGain * input[s];
            } else {
                outputL[s] *= wetScale;
                outputR[s] *= wetScale;
                dryGainOut[s] = dryGain;
            }
        }
    }

    /// The PhaseVocoder path on one piece. The shared STFT is fed one sample
    /// at a time so that a frame lands on the sample that completes it: the
    /// samples before it render from the OLA as it was, and the frame's output
    /// starts at that sample, whatever the piece lengths (B1; the same rule
    /// PitchShiftProcessor's own phase vocoder follows since T2.12). Pulling a
    /// whole call after its frames placed a frame's output by where the call
    /// started.
    void renderPhaseVocoderPiece(const float* input, float* outputL, float* outputR,
                                 std::size_t numSamples) noexcept {
        // Muted voices keep their level, pan and onset delay in step.
        for (int v = 0; v < renderCount_; ++v) {
            auto& voice = voices_[static_cast<std::size_t>(v)];
            if (!voice.rendered && v < numActiveVoices_) {
                advanceMutedVoice(voice, numSamples);
            }
        }

        std::size_t start = 0;
        for (std::size_t s = 0; s < numSamples; ++s) {
            // Push input to shared STFT (once for all voices)
            sharedStft_.pushSamples(input + s, 1);
            if (!sharedStft_.canAnalyze()) continue;

            // Sample s completes a frame: [start, s) renders without it.
            if (s > start) {
                pullPhaseVocoderVoices(outputL + start, outputR + start, s - start);
            }
            start = s;

            // Process all ready analysis frames
            while (sharedStft_.canAnalyze()) {
                sharedStft_.analyze(sharedAnalysisSpectrum_);

                // Pass shared spectrum to each active voice
                for (int v = 0; v < renderCount_; ++v) {
                    auto& voice = voices_[static_cast<std::size_t>(v)];
                    if (!voice.rendered) continue;

                    float pitchRatio = semitonesToRatio(
                        voice.pitchShifter.getSemitones());

                    // FR-025: Unity-pitch bypass at engine level
                    // Matches PhaseVocoderPitchShifter::processUnityPitch()
                    // behavior for SC-002 output equivalence
                    if (std::abs(pitchRatio - 1.0f) < 0.0001f) {
                        voice.pitchShifter.synthesizePassthrough(
                            sharedAnalysisSpectrum_);
                    } else {
                        voice.pitchShifter.processWithSharedAnalysis(
                            sharedAnalysisSpectrum_, pitchRatio);
                    }
                }
            }
        }
        pullPhaseVocoderVoices(outputL + start, outputR + start, numSamples - start);
    }

    /// Pull numSamples of each rendered PhaseVocoder voice's OLA output and
    /// mix it with its onset delay, level and pan.
    void pullPhaseVocoderVoices(float* outputL, float* outputR,
                                std::size_t numSamples) noexcept {
        for (int v = 0; v < renderCount_; ++v) {
            auto& voice = voices_[static_cast<std::size_t>(v)];
            if (!voice.rendered) continue;

            // Pull OLA output into pvVoiceScratch_
            std::size_t available =
                voice.pitchShifter.sharedAnalysisSamplesAvailable();
            std::size_t toPull = std::min(numSamples, available);

            // FR-013a/T037: Zero-fill pvVoiceScratch_ first, then
            // overwrite with pulled samples. Samples not covered by
            // pullSharedAnalysisOutput remain zero.
            std::fill(pvVoiceScratch_.begin(),
                      pvVoiceScratch_.begin() +
                          static_cast<std::ptrdiff_t>(numSamples),
                      0.0f);
            if (toPull > 0) {
                voice.pitchShifter.pullSharedAnalysisOutput(
                    pvVoiceScratch_.data(), toPull);
            }
            // The frame lag at 44.1 kHz in ms (T5.7): 0 samples at 44.1 kHz.
            voice.pitchShifter.padSharedOutput(pvVoiceScratch_.data(), numSamples);

            // FR-025: Apply per-voice delay POST-pitch in PV mode
            applyOnsetDelay(voice, pvVoiceScratch_.data(),
                            voiceScratch_.data(), numSamples);

            // Per-sample accumulation with level and pan smoothing
            accumulateVoice(voice, outputL, outputR, numSamples);
        }
    }

public:
    // =========================================================================
    // Global Configuration (T027)
    // =========================================================================

    /// @brief Set the harmony mode (Chromatic or Scalic).
    void setHarmonyMode(HarmonyMode mode) noexcept {
        harmonyMode_ = mode;
    }

    /// @brief Set the number of active harmony voices. Clamped to [0, kMaxVoices].
    void setNumVoices(int count) noexcept {
        const int newCount = std::clamp(count, 0, kMaxVoices);
        if (newCount > numActiveVoices_) {
            const float increment = fadeIncrement(kVoiceFadeInMs);
            for (int v = numActiveVoices_; v < newCount; ++v) {
                auto& voice = voices_[static_cast<std::size_t>(v)];
                if (voice.fadeInIncrement < 0.0f) {
                    // Still fading out after a removal, so still audible:
                    // turn the ramp around from where it is.
                    voice.fadeInIncrement = increment;
                } else if (numActiveVoices_ > 0) {
                    // Fade in newly activated voices to prevent click
                    // (mid-stream addition).
                    voice.fadeInGain = 0.0f;
                    voice.fadeInIncrement = increment;
                    // Its shifter and delay line were emptied when it stopped
                    // (updateVoiceRenderState). They refill with a faded input
                    // (refillGain): the edge of the refill leaves the shifter
                    // up to 100 ms later, when this fade is nearly open.
                    voice.levelSmoother.snapToTarget();
                    voice.panSmoother.snapToTarget();
                    voice.pitchSmoother.snapToTarget();
                } else if (voice.fadeInIncrement == 0.0f) {
                    // Initial enable (0→N) is handled by the effects chain
                    // crossfade + applyVoiceFadeIn(); a voice that finished a
                    // fade-out earlier starts from full gain again.
                    voice.fadeInGain = 1.0f;
                }
            }
        } else if (newCount < numActiveVoices_) {
            // Removed voices fade out before they are dropped (R-178).
            const float decrement = -fadeIncrement(kVoiceFadeOutMs);
            for (int v = newCount; v < numActiveVoices_; ++v) {
                auto& voice = voices_[static_cast<std::size_t>(v)];
                if (voice.fadeInGain > 0.0f) {
                    voice.fadeInIncrement = decrement;
                }
            }
        }
        numActiveVoices_ = newCount;
    }

    /// @brief Get the current number of active harmony voices.
    [[nodiscard]] int getNumVoices() const noexcept {
        return numActiveVoices_;
    }

    /// @brief Set the root note for Scalic mode.
    void setKey(int rootNote) noexcept {
        scaleHarmonizer_.setKey(rootNote);
    }

    /// @brief Set the scale type for Scalic mode.
    void setScale(ScaleType type) noexcept {
        scaleHarmonizer_.setScale(type);
    }

    /// @brief Set the pitch shifting algorithm for all voices.
    ///
    /// While the harmony sounds, the wet bus fades out over 10 ms, the
    /// shifters and the shared analysis are reset, and the new mode's voices
    /// fade back in (R-176). With nothing sounding the switch is immediate.
    void setPitchShiftMode(PitchMode mode) noexcept {
        requestedPitchShiftMode_ = mode;
        if (mode != pitchShiftMode_ && !wetRendering_) {
            applyPitchShiftMode();
        }
    }

    /// @brief Enable or disable formant preservation for all voices.
    void setFormantPreserve(bool enable) noexcept {
        formantPreserve_ = enable;
        for (auto& voice : voices_) {
            voice.pitchShifter.setFormantPreserve(enable);
        }
    }

    /// @brief Set the dry signal level in decibels.
    void setDryLevel(float dB) noexcept {
        float gain = dbToGain(dB);
        dryLevelSmoother_.setTarget(gain);
    }

    /// @brief Set the wet (harmony) signal level in decibels.
    void setWetLevel(float dB) noexcept {
        float gain = dbToGain(dB);
        wetLevelSmoother_.setTarget(gain);
    }

    // =========================================================================
    // Per-Voice Configuration (T028)
    // =========================================================================

    /// @brief Set the interval for a specific voice.
    void setVoiceInterval(int voiceIndex, int diatonicSteps) noexcept {
        if (voiceIndex < 0 || voiceIndex >= kMaxVoices) return;
        auto& voice = voices_[static_cast<std::size_t>(voiceIndex)];
        voice.interval = std::clamp(diatonicSteps, kMinInterval, kMaxInterval);
    }

    /// @brief Set the output level for a specific voice.
    void setVoiceLevel(int voiceIndex, float dB) noexcept {
        if (voiceIndex < 0 || voiceIndex >= kMaxVoices) return;
        auto& voice = voices_[static_cast<std::size_t>(voiceIndex)];
        float clampedDb = std::clamp(dB, kMinLevelDb, kMaxLevelDb);
        voice.levelDb = clampedDb;

        // Mute threshold: at or below -60dB, gain is 0
        if (clampedDb <= kMinLevelDb) {
            voice.linearGain = 0.0f;
        } else {
            voice.linearGain = dbToGain(clampedDb);
        }
        voice.levelSmoother.setTarget(voice.linearGain);
    }

    /// @brief Set the stereo pan position for a specific voice.
    void setVoicePan(int voiceIndex, float pan) noexcept {
        if (voiceIndex < 0 || voiceIndex >= kMaxVoices) return;
        auto& voice = voices_[static_cast<std::size_t>(voiceIndex)];
        voice.pan = std::clamp(pan, kMinPan, kMaxPan);
        voice.panSmoother.setTarget(voice.pan);
    }

    /// @brief Set the onset delay for a specific voice.
    /// The read tap glides to the new time (R-180); see kDelaySmoothTimeMs.
    void setVoiceDelay(int voiceIndex, float ms) noexcept {
        if (voiceIndex < 0 || voiceIndex >= kMaxVoices) return;
        auto& voice = voices_[static_cast<std::size_t>(voiceIndex)];
        voice.delayMs = std::clamp(ms, 0.0f, kMaxDelayMs);
        voice.delayTargetSamples = voice.delayMs * static_cast<float>(sampleRate_) /
                                   1000.0f;
        if (!wetRendering_) {
            voice.delaySamples = voice.delayTargetSamples;  // nothing sounding yet
        }
    }

    /// @brief Snap all internal smoothers to their current targets.
    /// Call this when transitioning from disabled to enabled to avoid
    /// a fade-in from zero (smoothers don't advance while disabled).
    void snapParameters() noexcept {
        dryLevelSmoother_.snapToTarget();
        wetLevelSmoother_.snapToTarget();
        voiceCountScaleSmoother_.snapTo(computeVoiceCountScale());
        for (auto& voice : voices_) {
            voice.levelSmoother.snapToTarget();
            voice.panSmoother.snapToTarget();
            voice.pitchSmoother.snapToTarget();
            voice.delaySamples = voice.delayTargetSamples;
        }
    }

    /// @brief Apply a per-voice fade-in ramp for all active voices.
    /// Called by the effects chain when enabling the harmonizer, to smooth
    /// pitch shifter startup transients during the crossfade transition.
    void applyVoiceFadeIn() noexcept {
        const float increment = fadeIncrement(kVoiceFadeInMs);
        for (int v = 0; v < numActiveVoices_; ++v) {
            auto& voice = voices_[static_cast<std::size_t>(v)];
            voice.fadeInGain = 0.0f;
            voice.fadeInIncrement = increment;
        }
    }

    /// @brief Set the micro-detuning for a specific voice.
    void setVoiceDetune(int voiceIndex, float cents) noexcept {
        if (voiceIndex < 0 || voiceIndex >= kMaxVoices) return;
        auto& voice = voices_[static_cast<std::size_t>(voiceIndex)];
        voice.detuneCents = std::clamp(cents, kMinDetuneCents, kMaxDetuneCents);
    }

    // =========================================================================
    // Query Methods (FR-013, FR-012, SC-010)
    // =========================================================================

    /// @brief Get the smoothed detected frequency from the PitchTracker.
    /// @return Frequency in Hz. Returns 0 if no pitch detected or in Chromatic mode.
    [[nodiscard]] float getDetectedPitch() const noexcept {
        return pitchTracker_.getFrequency();
    }

    /// @brief Get the committed MIDI note from the PitchTracker.
    /// @return MIDI note number (0-127). Returns -1 if no note committed.
    [[nodiscard]] int getDetectedNote() const noexcept {
        return pitchTracker_.getMidiNote();
    }

    /// @brief Get the raw confidence value from the PitchTracker.
    /// @return Confidence in [0.0, 1.0]. Higher = more reliable pitch estimate.
    [[nodiscard]] float getPitchConfidence() const noexcept {
        return pitchTracker_.getConfidence();
    }

    /// @brief Get the engine's processing latency in samples.
    /// @return Latency matching the underlying PitchShiftProcessor for the
    ///         configured mode. Returns 0 if not prepared.
    [[nodiscard]] std::size_t getLatencySamples() const noexcept {
        if (!prepared_) return 0;
        return voices_[0].pitchShifter.getLatencySamples();
    }

private:
    // =========================================================================
    // Internal Voice Structure
    // =========================================================================
    struct Voice {
        PitchShiftProcessor pitchShifter;   // L2: per-voice pitch shifting
        DelayLine           delayLine;       // L1: per-voice onset delay
        OnePoleSmoother     levelSmoother;   // L1: smooths gain changes (5ms)
        OnePoleSmoother     panSmoother;     // L1: smooths pan changes (5ms)
        OnePoleSmoother     pitchSmoother;   // L1: smooths semitone shift changes (10ms)

        // Configuration (set by public API, read in process)
        int   interval     = 0;       // diatonic steps (Scalic) or raw semitones (Chromatic)
        float levelDb      = 0.0f;    // output level in dB [-60, +6]
        float pan          = 0.0f;    // stereo position [-1.0, +1.0]
        float delayMs      = 0.0f;    // onset delay [0, 50] ms
        float detuneCents  = 0.0f;    // micro-detuning [-50, +50] cents

        // Computed (derived from configuration + pitch tracking)
        float targetSemitones = 0.0f; // total semitone shift (interval + detune)
        float linearGain      = 1.0f; // dbToGain(levelDb), 0 if muted
        float delayTargetSamples = 0.0f; // delayMs * sampleRate / 1000
        double delaySamples   = 0.0;  // smoothed read tap, glides to the target (double: T5.74)

        // Fade on activation and removal (prevents clicks when numVoices
        // changes or the pitch shift mode switches). Linear ramp, applied
        // quadratically; a negative increment is a fade-out to removal.
        float fadeInGain      = 1.0f;
        float fadeInIncrement = 0.0f; // per-sample increment (0 = not fading)

        // Set per cell by updateVoiceRenderState(): the voice produces audio.
        bool rendered = false;
        // ... it is in the voice count or still fades out after its removal. A
        // muted voice runs on, except in PhaseVocoder mode (advanceMutedVoice).
        bool running = false;

        // Gain of the input into a voice that starts on empty buffers, 0→1
        // over kRefillFadeMs.
        double refillGain = 1.0;
    };

    /// Per-sample increment of a 0→1 ramp lasting `ms`.
    [[nodiscard]] float fadeIncrement(float ms) const noexcept {
        const float samples = ms * static_cast<float>(sampleRate_) / 1000.0f;
        return (samples > 0.0f) ? (1.0f / samples) : 1.0f;
    }

    /// The voice's pitch target: interval + detune, or the scalic interval
    /// above the last detected note.
    [[nodiscard]] float computeTargetSemitones(const Voice& voice) const noexcept {
        if (harmonyMode_ == HarmonyMode::Chromatic) {
            return static_cast<float>(voice.interval) + voice.detuneCents / 100.0f;
        }
        if (lastDetectedNote_ >= 0) {
            auto result = scaleHarmonizer_.calculate(lastDetectedNote_, voice.interval);
            return static_cast<float>(result.semitones) + voice.detuneCents / 100.0f;
        }
        return voice.detuneCents / 100.0f;
    }

    /// 1/sqrt(N) over the active voices with a non-zero level target.
    [[nodiscard]] float computeVoiceCountScale() const noexcept {
        int audibleVoices = 0;
        for (int v = 0; v < numActiveVoices_; ++v) {
            if (voices_[static_cast<std::size_t>(v)].linearGain > 0.0f) {
                ++audibleVoices;
            }
        }
        return (audibleVoices > 1)
            ? 1.0f / std::sqrt(static_cast<float>(audibleVoices))
            : 1.0f;
    }

    /// Decide which voices render this block and return the loop bound.
    ///
    /// "Muted" is the smoothed level, not the target: a voice stepped to
    /// -60 dB keeps rendering while its 5 ms ramp is audible (R-178). A voice
    /// removed by setNumVoices renders until its fade-out completes; one that
    /// is already silent is dropped at once.
    ///
    /// A voice that stops running is emptied, so that it never comes back with
    /// audio from before it stopped (RUI-034): in PhaseVocoder mode a muted
    /// voice, in every mode one that left the voice count. One that starts
    /// while the engine runs therefore meets the running input with empty
    /// buffers, and fades it in. The PhaseVocoder needs no such fade: its
    /// first frame is windowed.
    int updateVoiceRenderState() noexcept {
        int renderCount = 0;
        for (int v = 0; v < kMaxVoices; ++v) {
            auto& voice = voices_[static_cast<std::size_t>(v)];
            const bool inCount = v < numActiveVoices_;
            const bool fadingOut = !inCount && voice.fadeInIncrement < 0.0f;
            const bool audible = voice.linearGain > 0.0f ||
                                 voice.levelSmoother.getCurrentValue() >= kSilentLevel;
            if (fadingOut && !audible) {
                voice.fadeInGain = 0.0f;
                voice.fadeInIncrement = 0.0f;
            }
            const bool wasRendered = voice.rendered;
            const bool wasRunning = voice.running;
            voice.rendered = (inCount || fadingOut) && audible;
            voice.running = inCount || voice.rendered;
            if (voice.running) {
                renderCount = v + 1;
            }
            const bool stopped = (pitchShiftMode_ == PitchMode::PhaseVocoder)
                                     ? wasRendered && !voice.rendered
                                     : wasRunning && !voice.running;
            if (stopped) {
                voice.pitchShifter.reset();
                voice.pitchShifter.snapParameters();
                voice.delayLine.reset();
            }
            if (!wasRunning && voice.running && !firstCell_ &&
                pitchShiftMode_ != PitchMode::PhaseVocoder) {
                voice.refillGain = 0.0;
            }
        }
        firstCell_ = false;
        return renderCount;
    }

    /// Advance the onset-delay read tap one sample toward its target:
    /// one-pole glide, capped at kMaxDelaySlewPerSample. The tap is double (T5.74): in float the step
    /// diff * (1 - c) fell under half an ulp of the tap before the 1e-3 snap, and the glide stalled
    /// 0.94 samples short at 50 ms / 192 kHz (0.054 at 44.1 kHz).
    float nextDelaySamples(Voice& voice) const noexcept {
        const double diff = static_cast<double>(voice.delayTargetSamples) - voice.delaySamples;
        if (std::abs(diff) < 1e-3) {
            voice.delaySamples = voice.delayTargetSamples;
        } else {
            constexpr auto kMaxSlew = static_cast<double>(kMaxDelaySlewPerSample);
            voice.delaySamples += std::clamp(diff * static_cast<double>(delaySmoothStep_), -kMaxSlew, kMaxSlew);
        }
        return static_cast<float>(voice.delaySamples);
    }

    /// Onset delay: the line is always written, so the tap never reads audio
    /// left from an earlier non-zero setting (R-180). At 0 ms the read is
    /// the sample just written. A voice that has just started on empty buffers
    /// gets its input faded in (refillGain).
    void applyOnsetDelay(Voice& voice, const float* in, float* out,
                         std::size_t numSamples) noexcept {
        for (std::size_t s = 0; s < numSamples; ++s) {
            float x = in[s];
            if (voice.refillGain < 1.0) {
                x *= static_cast<float>(voice.refillGain);
                voice.refillGain = std::min(1.0, voice.refillGain + refillStep_);
            }
            voice.delayLine.write(x);
            out[s] = voice.delayLine.readLinear(nextDelaySamples(voice));
        }
    }

    /// Add voiceScratch_ to the stereo bus with level, pan and the voice fade.
    void accumulateVoice(Voice& voice, float* outputL, float* outputR,
                         std::size_t numSamples) noexcept {
        for (std::size_t s = 0; s < numSamples; ++s) {
            float levelGain = voice.levelSmoother.process();
            float panVal = voice.panSmoother.process();

            // Constant-power pan (FR-005)
            float angle = (panVal + 1.0f) * kPi * 0.25f;
            float leftGain = std::cos(angle);
            float rightGain = std::sin(angle);

            // Quadratic fade curve: gentle start, avoids click when the
            // pitch shifter delay line begins producing output
            float fadeGain = voice.fadeInGain * voice.fadeInGain;
            float sample = voiceScratch_[s] * levelGain * fadeGain;
            outputL[s] += sample * leftGain;
            outputR[s] += sample * rightGain;

            // Advance the voice fade (linear ramp, applied quadratically)
            if (voice.fadeInIncrement > 0.0f) {
                voice.fadeInGain += voice.fadeInIncrement;
                if (voice.fadeInGain >= 1.0f) {
                    voice.fadeInGain = 1.0f;
                    voice.fadeInIncrement = 0.0f;
                }
            } else if (voice.fadeInIncrement < 0.0f) {
                voice.fadeInGain += voice.fadeInIncrement;
                if (voice.fadeInGain <= 0.0f) {
                    voice.fadeInGain = 0.0f;
                    voice.fadeInIncrement = 0.0f;
                }
            }
        }
    }

    /// Mix a rendered voice into the bus; a muted voice (its shifter ran, see
    /// the Simple / Granular / PitchSync paths) only advances its level and
    /// pan smoothers, so unmuting ramps over 5 ms from where it would be.
    void accumulateOrAdvance(Voice& voice, float* outputL, float* outputR,
                             std::size_t numSamples) noexcept {
        if (voice.rendered) {
            accumulateVoice(voice, outputL, outputR, numSamples);
        } else {
            voice.levelSmoother.advanceSamples(numSamples);
            voice.panSmoother.advanceSamples(numSamples);
        }
    }

    /// Keep a muted PhaseVocoder voice in step with wall-clock time.
    ///
    /// The PhaseVocoder path skips the synthesis for a silent voice, which is
    /// the point of muting it. But if the smoothers are frozen too, unmuting
    /// resumes them from wherever they were left: the level smoother jumps to
    /// full gain in one block rather than ramping over its 5 ms, which clicks.
    /// The pitch smoother follows the voice's real target (in cellStart(), on
    /// the cell grid), so an unmuted voice starts at its interval rather than
    /// gliding from unison (R-179). The onset delay follows the shifter here,
    /// so its line is written with the silence the voice produces, and so
    /// does the shifter's lag pad (T5.7), so an unmuted voice stays aligned.
    void advanceMutedVoice(Voice& voice, std::size_t numSamples) noexcept {
        voice.levelSmoother.advanceSamples(numSamples);
        voice.panSmoother.advanceSamples(numSamples);
        std::fill(pvVoiceScratch_.begin(),
                  pvVoiceScratch_.begin() + static_cast<std::ptrdiff_t>(numSamples), 0.0f);
        voice.pitchShifter.padSharedOutput(pvVoiceScratch_.data(), numSamples);
        for (std::size_t s = 0; s < numSamples; ++s) {
            voice.delayLine.write(0.0f);
            (void)nextDelaySamples(voice);
        }
    }

    /// Switch every voice to the requested mode: reset the shifters with
    /// their pitch smoothers on target, and clear the shared analysis so the
    /// new mode never replays audio from the last time it ran (R-176).
    void applyPitchShiftMode() noexcept {
        pitchShiftMode_ = requestedPitchShiftMode_;
        for (int v = 0; v < kMaxVoices; ++v) {
            auto& voice = voices_[static_cast<std::size_t>(v)];
            voice.pitchShifter.setMode(pitchShiftMode_);
            voice.pitchShifter.reset();
            voice.pitchShifter.snapParameters();
            if (v >= numActiveVoices_) {
                // A removed voice still fading out has just lost its state.
                if (voice.fadeInIncrement < 0.0f) {
                    voice.fadeInGain = 0.0f;
                    voice.fadeInIncrement = 0.0f;
                }
            }
        }
        sharedStft_.reset();
        sharedAnalysisSpectrum_.reset();
        sharedPitchDetector_.reset();
        std::fill(pvVoiceScratch_.begin(), pvVoiceScratch_.end(), 0.0f);
    }

    // =========================================================================
    // Members
    // =========================================================================

    // Shared analysis components
    PitchTracker     pitchTracker_;      // Shared, Scalic mode only
    ScaleHarmonizer  scaleHarmonizer_;   // Shared, Scalic mode only

    // Voices (always 4 allocated, only numActiveVoices_ used)
    std::array<Voice, kMaxVoices> voices_;

    // Global configuration
    HarmonyMode harmonyMode_    = HarmonyMode::Chromatic;
    int         numActiveVoices_ = 0;
    PitchMode   pitchShiftMode_ = PitchMode::Simple;
    bool        formantPreserve_ = false;

    // Global level smoothers (independent, FR-007)
    OnePoleSmoother dryLevelSmoother_;
    OnePoleSmoother wetLevelSmoother_;
    OnePoleSmoother voiceCountScaleSmoother_{1.0f};  // 1/sqrt(N), 10 ms

    // Mode switch (R-176): the requested mode takes over once the wet fade
    // reaches 0. wetRendering_ = some voice produced audio in the last block.
    PitchMode   requestedPitchShiftMode_ = PitchMode::Simple;
    float       modeSwitchGain_  = 1.0f;
    float       modeSwitchStep_  = 0.0f;
    bool        wetRendering_    = false;

    // Onset-delay glide (R-180): per-sample one-pole step toward the target
    float       delaySmoothStep_ = 1.0f;

    // Input fade into the empty buffers of a voice added while the engine runs
    double      refillStep_ = 1.0;     ///< per-sample step of Voice::refillGain
    bool        firstCell_  = true;    ///< no cell has run since prepare() / reset()

    // Scratch buffers (pre-allocated in prepare())
    std::vector<float> delayScratch_;   // Delayed input per voice
    std::vector<float> voiceScratch_;   // Pitch-shifted voice output

    // Shared pitch detection (PitchSync mode optimization)
    // Runs a single PitchDetector on the mono input and passes results to all
    // PitchSync voices, eliminating 75% redundant autocorrelation for 4 voices.
    PitchDetector sharedPitchDetector_;

    // Shared-analysis resources (PhaseVocoder mode only, spec 065)
    // All three are pre-allocated in prepare() and never resized in process().
    STFT sharedStft_;                          ///< Shared forward FFT; runs once per block instead of per-voice (FR-017)
    SpectralBuffer sharedAnalysisSpectrum_;     ///< Shared analysis result; passed as const ref to all voices (FR-019)
    std::vector<float> pvVoiceScratch_;         ///< Per-voice OLA output scratch buffer; sized to maxBlockSize

    // State
    double      sampleRate_       = 44100.0;
    std::size_t maxBlockSize_     = 0;
    bool        prepared_         = false;
    int         lastDetectedNote_ = -1; // Last valid MIDI note from PitchTracker

    // The control grid (block-rate audit T2.13, design 2.8): control-rate
    // work (render state, mode switch, pitch, tracker read-out) at every tick
    // of an absolute 64-sample grid whose phase survives every call.
    static constexpr std::size_t kControlCellSamples = 64;
    ControlClock cellClock_;
    int          renderCount_          = 0;    ///< voice loop bound, set at the cell's tick
    float        heldSharedPeriod_     = 0.0f; ///< PitchSync: detector period read at the tick
    float        heldSharedConfidence_ = 0.0f; ///< PitchSync: detector confidence read at the tick
};

} // namespace Krate::DSP
