#pragma once

// ==============================================================================
// Audio Processor
// ==============================================================================
// Constitution Principle I: VST3 Architecture Separation
// - This is the Processor component (IAudioProcessor + IComponent)
// - MUST be completely separate from Controller
// - MUST function without Controller instantiation
//
// Constitution Principle II: Real-Time Audio Thread Safety
// - NEVER allocate memory in process()
// - NEVER use locks/mutexes
// - Pre-allocate ALL buffers in setupProcessing()
//
// Innexus is an INSTRUMENT:
// - MIDI event input bus
// - Stereo audio output bus (no audio inputs)
// ==============================================================================

#include "plugin_ids.h"
#include "innexus_voice.h"
#include "controller/display_data.h"
#include "dsp/sample_analysis.h"
#include "state/component_state.h"
#include "dsp/sample_analyzer.h"
#include "dsp/live_analysis_pipeline.h"
#include "dsp/evolution_engine.h"
#include "dsp/harmonic_blender.h"
#include "dsp/harmonic_modulator.h"
#include "dsp/harmonic_physics.h"
#include "dsp/spectral_decay_envelope.h"
#include "processor/block_slicer.h"

#include <krate/dsp/core/block_context.h>
#include <krate/dsp/core/control_clock.h>
#include <krate/dsp/processors/harmonic_frame_utils.h>
#include <krate/dsp/processors/harmonic_oscillator_bank.h>
#include <krate/dsp/processors/harmonic_snapshot.h>
#include <krate/dsp/processors/harmonic_types.h>
#include <krate/dsp/processors/residual_synthesizer.h>
#include <krate/dsp/processors/residual_types.h>
#include <krate/dsp/primitives/adsr_envelope.h>
#include <krate/dsp/primitives/delay_line.h>
#include <krate/dsp/primitives/grid_delivered_value.h>
#include <krate/dsp/primitives/smoother.h>
#include <krate/dsp/primitives/streaming_resampler.h>
#include <krate/dsp/systems/sympathetic_resonance.h>
#include <krate/dsp/systems/voice_allocator.h>
#include <krate/dsp/core/midi_utils.h>
#include <krate/dsp/core/pitch_utils.h>

#include "base/source/timer.h"
#include "public.sdk/source/vst/vstaudioeffect.h"
#include "public.sdk/source/vst/utility/dataexchange.h"

#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <tuple>
#include <vector>

namespace Innexus {

class Processor : public Steinberg::Vst::AudioEffect, public Steinberg::ITimerCallback
{
public:
    Processor();
    ~Processor() override;

    // --- IAudioProcessor ---
    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override;
    Steinberg::tresult PLUGIN_API terminate() override;

    /// The controller messages process() requested (a memory-slot recall's or a sample analysis's ADSR values),
    /// sent from the message thread: allocating an IMessage on the audio thread is not real-time safe.
    void onTimer(Steinberg::Timer* timer) override;
    Steinberg::tresult PLUGIN_API setActive(Steinberg::TBool state) override;
    Steinberg::tresult PLUGIN_API setupProcessing(
        Steinberg::Vst::ProcessSetup& newSetup) override;
    /// The release and resonance tail (BR-136, design 2.6); relaxed atomics only, any host thread.
    Steinberg::uint32 PLUGIN_API getTailSamples() override;
    Steinberg::tresult PLUGIN_API process(
        Steinberg::Vst::ProcessData& data) override;
    Steinberg::tresult PLUGIN_API setBusArrangements(
        Steinberg::Vst::SpeakerArrangement* inputs, Steinberg::int32 numIns,
        Steinberg::Vst::SpeakerArrangement* outputs, Steinberg::int32 numOuts) override;
    Steinberg::tresult PLUGIN_API canProcessSampleSize(
        Steinberg::int32 symbolicSampleSize) override;

    // --- IComponent ---
    Steinberg::tresult PLUGIN_API setState(Steinberg::IBStream* state) override;
    Steinberg::tresult PLUGIN_API getState(Steinberg::IBStream* state) override;

    // --- IConnectionPoint (DataExchange lifecycle) ---
    Steinberg::tresult PLUGIN_API connect(
        Steinberg::Vst::IConnectionPoint* other) override;
    Steinberg::tresult PLUGIN_API disconnect(
        Steinberg::Vst::IConnectionPoint* other) override;

    // --- IMessage handler (FR-029: JSON import via IMessage) ---
    Steinberg::tresult PLUGIN_API notify(
        Steinberg::Vst::IMessage* message) override;

    static Steinberg::FUnknown* createInstance(void*)
    {
        return static_cast<Steinberg::Vst::IAudioProcessor*>(new Processor());
    }

    // --- MIDI Event Dispatcher Callbacks ---
    // Used by Krate::Plugins::dispatchMidiEvent (midi_event_dispatcher.h), from onEvent
    void onNoteOn(int16_t pitch, float velocity, int32_t noteId);
    void onNoteOff(int16_t pitch, int32_t noteId);
    void onPitchBend(float bipolar);
    void onNoteExpression(int32_t noteId, uint32_t typeId, double value);

    // Backward-compatible overloads for tests (noteId defaults to -1)
    void onNoteOn(int16_t pitch, float velocity) { onNoteOn(pitch, velocity, -1); }
    void onNoteOff(int16_t pitch) { onNoteOff(pitch, -1); }

    /// The slicer's parameter-queue capacity: at least every parameter the controller registers (every ID lies
    /// below it).
    static constexpr std::size_t kMaxQueues = 1024;
    static_assert(static_cast<std::size_t>(kSympatheticDecayId) < kMaxQueues,
                  "one automation queue per registered parameter");

    // --- The shared host-block slicer's handler (block_slicer.h; block-rate adoption landing 1, T3.30) ---
    /// Landing 3a (T3.32): Trigger for the memory buttons, Discrete for every stepCount > 0 ID, Continuous otherwise.
    [[nodiscard]] static Krate::Plugins::AutomationPolicy policyOf(Steinberg::Vst::ParamID id) noexcept;
    /// One delivered value (normalized 0.0 to 1.0): the parameter atomics and their side effects.
    void onParam(Steinberg::Vst::ParamID id, double value, Krate::Plugins::AutomationPolicy policy);
    /// At the position of the delivery: the responsiveness forwarded to the live analysis, the input-source switch
    /// and its crossfade (T3.33), the modulator rate targets (a Discrete enable, sync or note-value step lands between
    /// ticks); onCell and render read the other atomics onParam wrote.
    void onParamsDelivered(std::size_t offset) noexcept;
    /// The plugin's own cut source (T3.33): in Sidechain mode with a sidechain bus, the offset in the call where the
    /// live analysis emits its next frame, so a slice ends there and the next one loads the frame at that sample;
    /// otherwise the call's end.
    [[nodiscard]] std::size_t nextCut(std::size_t from) const noexcept;
    /// Nothing to do at a cut: the frame emitted there is loaded by the render that starts at it.
    void onCut(std::size_t /*offset*/) noexcept {}
    /// One MIDI event, through the shared dispatcher, at the slice start equal to its sample offset (T3.32).
    void onEvent(const Steinberg::Vst::Event& e);
    /// The output for the samples [offset, offset + n); the slicer cuts a call at every reference-cell tick.
    void render(std::size_t offset, std::size_t n, const Krate::DSP::BlockContext& ctx);
    /// Landing 2 (T3.31): every reference-cell tick is wanted, so the slicer cuts there.
    [[nodiscard]] static bool wantsCell() noexcept { return true; }
    /// A reference-cell tick at offset: the ADSR setters and the modulator rate targets run here, before the events
    /// at the tick (T3.32); the cell's other control work (physics and morph smoothers, frozen-frame morph load,
    /// spectral decay step) runs at the start of the slice that begins here, after the slice's control regions.
    void onCell(std::size_t offset) noexcept;
    /// The first slice after activation: master gain starts at its parameter value (a static preset renders as
    /// before).
    void snapToParameters() noexcept;

    // --- Public API for analysis (used by setState to trigger re-analysis) ---
    void loadSample(const std::string& filePath);

    /// @brief Inject a pre-built analysis result (TEST ONLY).
    /// Takes ownership of the pointer. Previous analysis is deleted.
    /// @note This bypasses the background thread for deterministic testing.
    void testInjectAnalysis(SampleAnalysis* analysis)
    {
        auto* old = currentAnalysis_.exchange(analysis, std::memory_order_acq_rel);
        delete old;
    }

    /// @brief Sends the pending controller messages now, as the timer does (TEST ONLY).
    void flushControllerMessagesForTest() { flushControllerMessages(); }

    /// @brief The latency mode the live analysis pipeline runs in (TEST ONLY, BR-129).
    [[nodiscard]] LatencyMode liveLatencyModeForTest() const noexcept { return liveAnalysis_.getLatencyMode(); }

    /// @brief The live analysis pipeline (TEST ONLY, T9.47): its analysis rate and whether a frame waits to be loaded.
    [[nodiscard]] const LiveAnalysisPipeline& liveAnalysisForTest() const noexcept { return liveAnalysis_; }

    /// @brief Host samples still to push before the live analysis emits its next frame (TEST ONLY, T9.47): the
    /// distance nextCut cuts at.
    [[nodiscard]] std::size_t liveHostSamplesToNextFrameForTest() const noexcept
    {
        return liveHostSamplesToNextFrame();
    }

    /// @brief The live frame the last render loaded (TEST ONLY, T9.47).
    [[nodiscard]] const Krate::DSP::HarmonicFrame& currentLiveFrameForTest() const noexcept
    {
        return currentLiveFrame_;
    }

    /// @brief The harmonic level, residual level, brightness and transient emphasis smoothers' current plain values,
    /// in that order (TEST ONLY, BR-130).
    [[nodiscard]] std::array<float, 4> levelSmootherValuesForTest() const noexcept
    {
        return {harmonicLevelSmoother_.getCurrentValue(), residualLevelSmoother_.getCurrentValue(),
                brightnessSmoother_.getCurrentValue(), transientEmphasisSmoother_.getCurrentValue()};
    }

    /// @brief Whether the message timer exists (TEST ONLY): nullptr in a bare Linux test (no run loop).
    [[nodiscard]] bool hasMessageTimerForTest() const noexcept { return messageTimer_.get() != nullptr; }

    /// @brief Get loaded file path (TEST ONLY, for state round-trip verification).
    const std::string& getLoadedFilePath() const { return loadedFilePath_; }

    /// @brief Get a voice's active resonance type (TEST ONLY).
    /// 0 = Modal, 1 = Waveguide; -1 if voice index is out of range.
    int testVoiceResonanceType(size_t v) const
    {
        return v < voices_.size()
            ? voices_[v].activeResonanceType_
            : -1;
    }

    /// @brief Whether a voice's bow exciter runs 2x oversampled (TEST ONLY); false if out of range.
    [[nodiscard]] bool testVoiceBowOversampling(size_t v) const
    {
        return v < voices_.size() && voices_[v].bowExciter.isOversamplingEnabled();
    }

    /// @brief Residual-synth loadFrame() call count for a voice (TEST ONLY).
    /// Used to verify evolution/blend frame rebuilds are hop-rate gated (WI-6).
    size_t testResidualLoadFrameCount(size_t v) const
    {
        return v < voices_.size()
            ? voices_[v].residualSynth.loadFrameCallCount()
            : 0;
    }

    /// @brief Reset the residual-synth loadFrame() counters on all voices (TEST ONLY).
    void testResetResidualLoadFrameCounts()
    {
        for (auto& voice : voices_)
            voice.residualSynth.resetLoadFrameCallCount();
    }

    /// @brief The last published display block (TEST ONLY).
    /// Used to verify ADSR playback state travels as copied scalars (WI-9).
    const DisplayData& testDisplayData() const { return displayDataBuffer_; }

    /// @brief Get current release time in ms (TEST ONLY, for state round-trip verification).
    float getReleaseTimeMs() const
    {
        return releaseTimeMs_.load(std::memory_order_relaxed);
    }

    /// @brief Get current inharmonicity amount (TEST ONLY, for state round-trip verification).
    float getInharmonicityAmount() const
    {
        return inharmonicityAmount_.load(std::memory_order_relaxed);
    }

    /// @brief Get current master gain (TEST ONLY, for state round-trip verification).
    float getMasterGain() const
    {
        return masterGain_.load(std::memory_order_relaxed);
    }

    /// @brief Get current harmonic level (TEST ONLY).
    float getHarmonicLevel() const
    {
        return harmonicLevel_.load(std::memory_order_relaxed);
    }

    /// @brief Get current residual level (TEST ONLY).
    float getResidualLevel() const
    {
        return residualLevel_.load(std::memory_order_relaxed);
    }

    /// @brief Get current residual brightness (TEST ONLY).
    float getResidualBrightness() const
    {
        return residualBrightness_.load(std::memory_order_relaxed);
    }

    /// @brief Get current transient emphasis (TEST ONLY).
    float getTransientEmphasis() const
    {
        return transientEmphasis_.load(std::memory_order_relaxed);
    }

    /// @brief Get current input source (TEST ONLY).
    float getInputSource() const
    {
        return inputSource_.load(std::memory_order_relaxed);
    }

    /// @brief Get current latency mode (TEST ONLY).
    float getLatencyMode() const
    {
        return latencyMode_.load(std::memory_order_relaxed);
    }

    /// @brief Get current residual frame count from analysis (TEST ONLY).
    /// Returns 0 if no analysis is loaded or analysis has no residual frames.
    size_t getResidualFrameCount() const
    {
        const auto* analysis = currentAnalysis_.load(std::memory_order_acquire);
        if (!analysis) return 0;
        return analysis->residualFrames.size();
    }

    /// @brief Get source crossfade samples remaining (TEST ONLY).
    int getSourceCrossfadeSamplesRemaining() const
    {
        return sourceCrossfadeSamplesRemaining_;
    }

    /// @brief Get source crossfade length in samples (TEST ONLY).
    int getSourceCrossfadeLengthSamples() const
    {
        return sourceCrossfadeLengthSamples_;
    }

    /// @brief Get manual freeze active state (TEST ONLY).
    bool getManualFreezeActive() const { return manualFreezeActive_; }

    /// @brief Get the frozen harmonic frame (TEST ONLY).
    const Krate::DSP::HarmonicFrame& getManualFrozenFrame() const
    {
        return manualFrozenFrame_;
    }

    /// @brief Get the voice struct (TEST ONLY).
    const InnexusVoice& getVoice() const { return voice_; }

    /// @brief Get the frozen residual frame (TEST ONLY).
    const Krate::DSP::ResidualFrame& getManualFrozenResidualFrame() const
    {
        return manualFrozenResidualFrame_;
    }

    /// @brief Get manual freeze recovery length in samples (TEST ONLY).
    int getManualFreezeRecoveryLengthSamples() const
    {
        return manualFreezeRecoveryLengthSamples_;
    }

    /// @brief Get manual freeze recovery samples remaining (TEST ONLY).
    int getManualFreezeRecoverySamplesRemaining() const
    {
        return manualFreezeRecoverySamplesRemaining_;
    }

    /// @brief Get confidence-gate freeze recovery samples remaining (TEST ONLY).
    int getConfidenceGateFreezeRecoverySamplesRemaining() const
    {
        return voice_.freezeRecoverySamplesRemaining;
    }

    /// @brief Get one voice's state (TEST ONLY).
    const InnexusVoice& getVoiceForTest(int index) const
    {
        return (*voicesPtr_)[static_cast<size_t>(index)];
    }

    /// @brief Get freeze parameter value (TEST ONLY).
    float getFreeze() const
    {
        return freeze_.load(std::memory_order_relaxed);
    }

    /// @brief Get responsiveness parameter value (TEST ONLY).
    float getResponsiveness() const
    {
        return responsiveness_.load(std::memory_order_relaxed);
    }

    /// @brief Get morph position parameter value (TEST ONLY).
    float getMorphPosition() const
    {
        return morphPosition_.load(std::memory_order_relaxed);
    }

    /// @brief Get current auto-freeze (confidence-gated) state (TEST ONLY).
    bool getAutoFreezeActive() const { return voice_.isFrozen; }

    /// @brief Get morph position smoother (TEST ONLY).
    const Krate::DSP::GridDeliveredValue& getMorphPositionSmoother() const
    {
        return morphPositionSmoother_;
    }

    /// @brief Get the morphed harmonic frame (TEST ONLY).
    const Krate::DSP::HarmonicFrame& getMorphedFrame() const
    {
        return voice_.morphedFrame;
    }

    /// @brief Get the morphed residual frame (TEST ONLY).
    const Krate::DSP::ResidualFrame& getMorphedResidualFrame() const
    {
        return voice_.morphedResidualFrame;
    }

    /// @brief Get current filter type (TEST ONLY).
    int getCurrentFilterType() const { return currentFilterType_; }

    /// @brief Get harmonic filter type from atomic parameter value (TEST ONLY).
    /// Computes the discrete filter type (0-4) from the normalized atomic,
    /// matching the logic in process().
    int getHarmonicFilterTypeFromParam() const
    {
        const float filterNorm = harmonicFilterType_.load(std::memory_order_relaxed);
        return std::clamp(static_cast<int>(std::round(filterNorm * 4.0f)), 0, 4);
    }

    /// @brief Get filter mask array (TEST ONLY).
    const std::array<float, Krate::DSP::kMaxPartials>& getFilterMask() const
    {
        return filterMask_;
    }

    /// @brief Get a memory slot by index (TEST ONLY). Clamps to 0-7.
    const Krate::DSP::MemorySlot& getMemorySlot(int index) const
    {
        return memorySlots_[static_cast<size_t>(std::clamp(index, 0, 7))];
    }

    /// @brief The occupied slots the evolution engine moves between (TEST ONLY, BR-129).
    [[nodiscard]] int evolutionWaypointCountForTest() const noexcept { return evolutionEngine_.getNumWaypoints(); }

    /// @brief Get selected slot index from normalized parameter (TEST ONLY).
    int getSelectedSlotIndex() const
    {
        float norm = memorySlot_.load(std::memory_order_relaxed);
        return std::clamp(static_cast<int>(std::round(norm * 7.0f)), 0, 7);
    }

    // M6 Test Accessors
    float getStereoSpread() const { return stereoSpread_.load(std::memory_order_relaxed); }
    float getEvolutionEnable() const { return evolutionEnable_.load(std::memory_order_relaxed); }
    float getEvolutionSpeed() const { return evolutionSpeed_.load(std::memory_order_relaxed); }
    float getEvolutionDepth() const { return evolutionDepth_.load(std::memory_order_relaxed); }
    float getEvolutionMode() const { return evolutionMode_.load(std::memory_order_relaxed); }
    float getMod1Enable() const { return mod1Enable_.load(std::memory_order_relaxed); }
    float getMod1Waveform() const { return mod1Waveform_.load(std::memory_order_relaxed); }
    float getMod1Rate() const { return mod1Rate_.load(std::memory_order_relaxed); }
    float getMod1Depth() const { return mod1Depth_.load(std::memory_order_relaxed); }
    float getMod1RangeStart() const { return mod1RangeStart_.load(std::memory_order_relaxed); }
    float getMod1RangeEnd() const { return mod1RangeEnd_.load(std::memory_order_relaxed); }
    float getMod1Target() const { return mod1Target_.load(std::memory_order_relaxed); }
    float getMod1RateSync() const { return mod1RateSync_.load(std::memory_order_relaxed); }
    float getMod1NoteValue() const { return mod1NoteValue_.load(std::memory_order_relaxed); }
    float getMod2Enable() const { return mod2Enable_.load(std::memory_order_relaxed); }
    float getMod2Waveform() const { return mod2Waveform_.load(std::memory_order_relaxed); }
    float getMod2Rate() const { return mod2Rate_.load(std::memory_order_relaxed); }
    float getMod2Depth() const { return mod2Depth_.load(std::memory_order_relaxed); }
    float getMod2RangeStart() const { return mod2RangeStart_.load(std::memory_order_relaxed); }
    float getMod2RangeEnd() const { return mod2RangeEnd_.load(std::memory_order_relaxed); }
    float getMod2Target() const { return mod2Target_.load(std::memory_order_relaxed); }
    float getMod2RateSync() const { return mod2RateSync_.load(std::memory_order_relaxed); }
    float getMod2NoteValue() const { return mod2NoteValue_.load(std::memory_order_relaxed); }
    float getDetuneSpread() const { return detuneSpread_.load(std::memory_order_relaxed); }
    float getBlendEnable() const { return blendEnable_.load(std::memory_order_relaxed); }
    float getBlendSlotWeight(int index) const
    {
        return blendSlotWeights_[static_cast<size_t>(std::clamp(index, 0, 7))].load(std::memory_order_relaxed);
    }
    float getBlendLiveWeight() const { return blendLiveWeight_.load(std::memory_order_relaxed); }

    // Harmonic Physics (Spec A) test accessors
    float getWarmth() const { return warmth_.load(std::memory_order_relaxed); }
    float getCoupling() const { return coupling_.load(std::memory_order_relaxed); }
    float getStability() const { return stability_.load(std::memory_order_relaxed); }
    float getEntropy() const { return entropy_.load(std::memory_order_relaxed); }

    // ADSR Envelope (Spec 124) test accessors
    float getAdsrAttackMs() const { return adsrAttackMs_.load(std::memory_order_relaxed); }
    float getAdsrDecayMs() const { return adsrDecayMs_.load(std::memory_order_relaxed); }
    float getAdsrSustainLevel() const { return adsrSustainLevel_.load(std::memory_order_relaxed); }
    float getAdsrReleaseMs() const { return adsrReleaseMs_.load(std::memory_order_relaxed); }
    float getAdsrAmount() const { return adsrAmount_.load(std::memory_order_relaxed); }
    float getAdsrTimeScale() const { return adsrTimeScale_.load(std::memory_order_relaxed); }
    float getAdsrAttackCurve() const { return adsrAttackCurve_.load(std::memory_order_relaxed); }
    float getAdsrDecayCurve() const { return adsrDecayCurve_.load(std::memory_order_relaxed); }
    float getAdsrReleaseCurve() const { return adsrReleaseCurve_.load(std::memory_order_relaxed); }

    // Partial Count test accessor
    float getPartialCount() const { return partialCount_.load(std::memory_order_relaxed); }

    /// @brief Get active partial count from parameter (TEST ONLY).
    /// Denormalizes to {48, 64, 80, 96}.
    int getActivePartialCount() const
    {
        const float norm = partialCount_.load(std::memory_order_relaxed);
        constexpr int kCounts[] = {48, 64, 80, 96};
        int idx = std::clamp(static_cast<int>(std::round(norm * 3.0f)), 0, 3);
        return kCounts[idx];
    }

    // ADSR Playback State (Spec 124: T048) test accessors
    float getAdsrEnvelopeOutput() const { return adsrEnvelopeOutput_.load(std::memory_order_relaxed); }
    int getAdsrStage() const { return adsrStage_.load(std::memory_order_relaxed); }
    bool getAdsrActive() const { return adsrActive_.load(std::memory_order_relaxed); }

    // Waveguide String Resonance (Spec 129) test accessors
    float getResonanceType() const { return resonanceType_.load(std::memory_order_relaxed); }
    float getWaveguideStiffness() const { return waveguideStiffness_.load(std::memory_order_relaxed); }
    float getWaveguidePickPosition() const { return waveguidePickPosition_.load(std::memory_order_relaxed); }

    // Physical Modelling (Spec 127) test accessors
    float getPhysModelMix() const { return physModelMix_.load(std::memory_order_relaxed); }
    float getResonanceDecay() const { return resonanceDecay_.load(std::memory_order_relaxed); }
    float getResonanceBrightness() const { return resonanceBrightness_.load(std::memory_order_relaxed); }
    float getResonanceStretch() const { return resonanceStretch_.load(std::memory_order_relaxed); }
    float getResonanceScatter() const { return resonanceScatter_.load(std::memory_order_relaxed); }

    // Analysis Feedback Loop (Spec B) test accessors
    float getFeedbackAmount() const { return feedbackAmount_.load(std::memory_order_relaxed); }
    float getFeedbackDecay() const { return feedbackDecay_.load(std::memory_order_relaxed); }

    // Body Resonance (Spec 131) test accessors
    float getBodySize() const { return bodySize_.load(std::memory_order_relaxed); }
    float getBodyMaterial() const { return bodyMaterial_.load(std::memory_order_relaxed); }
    float getBodyMix() const { return bodyMix_.load(std::memory_order_relaxed); }

    // Sympathetic Resonance (Spec 132) test accessors
    float getSympatheticAmount() const { return sympatheticAmount_.load(std::memory_order_relaxed); }
    float getSympatheticDecay() const { return sympatheticDecay_.load(std::memory_order_relaxed); }
    int getSympatheticResonatorCount() const { return sympatheticResonance_.getActiveResonatorCount(); }

    /// @brief The analysis feedback ring's delay D in samples (TEST ONLY): ControlClock::referenceTime(512, fs).
    std::size_t testFeedbackDelaySamples() const noexcept { return feedbackDelaySamples_; }

    /// @brief One read of the analysis feedback ring (TEST ONLY, SC-006, T3.33): the mono output written d samples
    /// before the last one (d = 0: the last one).
    float testFeedbackRingRead(std::size_t d) const noexcept { return feedbackRing_.read(d); }

    /// @brief Send display data to controller: the shared display buffer (Tier 3)
    /// and a DataExchange block (Tier 1/2), both pre-allocated.
    /// Called at end of process() when output is produced; allocates nothing.
    void sendDisplayData(Steinberg::Vst::ProcessData& data);


private:
    void handleNoteOn(int noteNumber, float velocity, int32_t noteId);
    void handleNoteOff(int noteNumber, int32_t noteId);
    void handlePitchBend(float bendSemitones);
    void updateReleaseDecayCoeff(InnexusVoice& voice);
    void checkForNewAnalysis();
    /// Gives every voice's residual synth the geometry its frames were analysed with (T5.19, BR-065): the sample
    /// analysis's rate, FFT size and hop time in Sample mode with a residual analysis, else the live pipeline's
    /// (analysis rate, short-window FFT and its hop in host samples, T5.33). Only when it changed; no allocation (audio thread safe).
    void syncResidualGeometry() noexcept;
    /// Sets the harmonic level, residual level, brightness and transient emphasis smoothers' targets from their
    /// parameters (the one normalized-to-plain conversion) and, when @p snap, snaps them there (BR-130). No allocation.
    void syncLevelSmoothers(bool snap) noexcept;
    /// The enabled modulators' rate-smoother targets from the rate, sync and note-value atomics and the tempo (M6,
    /// FR-024, FR-033): at every reference-cell tick and after every delivery (T3.32).
    void updateModRateTargets() noexcept;
    void cleanupPendingDeletion();
    /// Sends the controller messages process() requested (recalledAdsrPending_, detectedAdsrPending_). Message thread
    /// only: the timer, notify() and setActive() (the flush points when Timer::create returns nullptr, Linux tests).
    void flushControllerMessages();
    void applyModulatorAmplitude(bool mod1Enabled, bool mod2Enabled);
    /// Runs the harmonic physics on voice_.morphedFrame; periodSeconds is the time since the previous call on this
    /// path, so its dynamics run in time (FR-018, block-rate T5.33, BR-066).
    void applyHarmonicPhysics(double periodSeconds) noexcept;
    /// A sample-mode frame load: frames advance in the file's own 512-sample frames, k = 1 at every host rate.
    static constexpr double kSamplePhysicsPeriodSeconds = HarmonicPhysics::kReferenceFramePeriodSeconds;
    /// A live sidechain frame: one live analysis hop, 512 samples at the 44.1 kHz analysis rate at every host rate
    /// (T5.33, T9.47).
    [[nodiscard]] double livePhysicsPeriodSeconds() const noexcept
    {
        return sampleRate_ > 0.0 ? liveHopSeconds() : kSamplePhysicsPeriodSeconds;
    }
    /// The live analysis hop in seconds: the short hop at the pipeline's analysis rate (44.1 kHz at every host rate
    /// once prepared, T9.47).
    [[nodiscard]] double liveHopSeconds() const noexcept
    {
        return static_cast<double>(kShortWindowConfig.hopSize) / liveAnalysis_.analysisSampleRate();
    }
    /// Host samples still to push before the live analysis emits its next frame (never 0): nextCut's distance. With
    /// the 44.1 kHz resampler in front (T9.47) the pipeline counts 44.1 kHz samples, and the resampler names the host
    /// sample that completes the last of them.
    [[nodiscard]] std::size_t liveHostSamplesToNextFrame() const noexcept
    {
        const std::size_t analysisSamples = liveAnalysis_.samplesToNextFrame();
        return liveResampled_ ? liveResampler_.inputSamplesForOutputs(analysisSamples) : analysisSamples;
    }
    /// A sidechain note-on load's offset, this load's instant minus its 44.1 kHz instant (block-rate T9.66), on the
    /// live loads' timeline: a live load (broadcastFrameToVoices) is taken on the host sample that completes its last
    /// 44.1 kHz sample j, floor(j fs / 44.1 kHz) + 1, against 44.1 kHz's load at sample j + 1, and is passed the offset
    /// -frac(j fs / 44.1 kHz) (T9.65), which leaves out the constant 1 - fs / 44.1 kHz. A note-on, placed by its own
    /// host sample, takes that constant's opposite, so a voice's live loads fall on its note-on's 44.1 kHz grid
    /// (the bandwidth noise's reference ticks, HarmonicOscillatorBank::setNoiseReferenceRate). 0 for the 44.1 kHz family.
    [[nodiscard]] double liveNoteLoadOffset() const noexcept
    {
        return liveResampled_ ? sampleRate_ / Krate::DSP::kVoicingReferenceRateHz - 1.0 : 0.0;
    }
    /// The sidechain path of one slice (T3.33), after its synthesis: the mono output [offset, offset + n) into the
    /// feedback ring, the downmix with the ring's feedback mixed in, and pushSamples (Sidechain mode only).
    void processSidechainSlice(std::size_t offset, std::size_t n, const float* outL, const float* outR) noexcept;

    /// Find voice by noteId. Returns nullptr if not found.
    InnexusVoice* findVoiceByNoteId(int32_t noteId);

    /// Get the number of currently active voices.
    int getActiveVoiceCount() const;

    /// Broadcast the current morphed frame (in voice_) to all active voices.
    /// Each voice loads at its own pitch (midiNote + pitchBend + expressionTuning).
    /// Also broadcasts residual frame if residual synth is prepared.
    /// loadOffsetSamples: this load's instant minus its 44.1 kHz instant (HarmonicOscillatorBank::setReferenceLoadOffset).
    void broadcastFrameToVoices(int activePartialCount, bool loadResidual, double loadOffsetSamples = 0.0);

    // =========================================================================
    // Parameter Atomics
    // =========================================================================
    std::atomic<float> bypass_{0.0f};
    std::atomic<float> masterGain_{1.0f};
    std::atomic<float> releaseTimeMs_{100.0f};
    std::atomic<float> inharmonicityAmount_{1.0f};
    std::atomic<float> partialCount_{0.0f};          // normalized: 0=48, 1/3=64, 2/3=80, 1=96

    // M2 Residual parameters (FR-021, FR-022, FR-023)
    std::atomic<float> harmonicLevel_{0.5f};       // normalized, default = 1.0 plain
    std::atomic<float> residualLevel_{0.15f};      // normalized, default = 0.3 plain
    std::atomic<float> residualBrightness_{0.5f};  // normalized, default = 0.0 plain = neutral
    std::atomic<float> transientEmphasis_{0.0f};   // normalized, default = 0.0 plain

    // M3 Sidechain parameters (FR-002, FR-004)
    std::atomic<float> inputSource_{0.0f};         // 0.0 = Sample, 1.0 = Sidechain
    std::atomic<float> latencyMode_{0.0f};         // 0.0 = LowLatency, 1.0 = HighPrecision

    // M4 Musical Control parameters (FR-001, FR-010, FR-019, FR-029)
    std::atomic<float> freeze_{0.0f};              // 0.0 = off, 1.0 = on
    std::atomic<float> morphPosition_{0.0f};       // 0.0 to 1.0
    std::atomic<float> harmonicFilterType_{0.0f};  // normalized (0-4 mapped)
    std::atomic<float> responsiveness_{0.5f};      // 0.0 to 1.0

    // M5 Harmonic Memory parameters (FR-005, FR-006, FR-011)
    std::atomic<float> memorySlot_{0.0f};             // normalized 0-1, denorm to slot 0-7
    std::atomic<float> memoryCapture_{0.0f};          // momentary trigger
    std::atomic<float> memoryRecall_{0.0f};           // momentary trigger
    float previousCaptureTrigger_ = 0.0f;
    float previousRecallTrigger_ = 0.0f;

    // Controller messages process() requests and flushControllerMessages() sends (message thread). The values
    // travel in the adsr* atomics; the flag is taken with exchange(false), so a request that lands during a send
    // is sent next time, never lost.
    std::atomic<bool> recalledAdsrPending_{false};   // Spec 124 FR-015: a memory-slot recall's 9 ADSR values
    std::atomic<bool> detectedAdsrPending_{false};   // Spec 124 T018: a sample analysis's detected ADSR
    Steinberg::IPtr<Steinberg::Timer> messageTimer_; // nullptr without a run loop (bare Linux tests)
    static constexpr Steinberg::uint32 kMessageTimerIntervalMs = 50;

    // M6 Creative Extensions parameters (FR-043)
    // Stereo Output
    std::atomic<float> stereoSpread_{0.0f};           // 0.0-1.0, default 0.0
    // Evolution Engine
    std::atomic<float> evolutionEnable_{0.0f};        // 0/1, default 0
    std::atomic<float> evolutionSpeed_{0.0f};         // normalized, plain 0.01-10.0 Hz
    std::atomic<float> evolutionDepth_{0.5f};         // 0.0-1.0, default 0.5
    std::atomic<float> evolutionMode_{0.0f};          // normalized, 0-2
    // Modulator 1
    std::atomic<float> mod1Enable_{0.0f};             // 0/1
    std::atomic<float> mod1Waveform_{0.0f};           // normalized, 0-4
    std::atomic<float> mod1Rate_{0.0f};               // normalized, plain 0.01-20.0 Hz
    std::atomic<float> mod1Depth_{0.0f};              // 0.0-1.0
    std::atomic<float> mod1RangeStart_{0.0f};         // normalized, plain 1-96
    std::atomic<float> mod1RangeEnd_{1.0f};           // normalized, plain 1-96
    std::atomic<float> mod1Target_{0.0f};             // normalized, 0-2
    std::atomic<float> mod1RateSync_{1.0f};            // 0/1, default 1 (synced)
    std::atomic<float> mod1NoteValue_{0.5f};           // normalized, default index 10/20=0.5
    // Modulator 2
    std::atomic<float> mod2Enable_{0.0f};             // 0/1
    std::atomic<float> mod2Waveform_{0.0f};           // normalized, 0-4
    std::atomic<float> mod2Rate_{0.0f};               // normalized, plain 0.01-20.0 Hz
    std::atomic<float> mod2Depth_{0.0f};              // 0.0-1.0
    std::atomic<float> mod2RangeStart_{0.0f};         // normalized, plain 1-96
    std::atomic<float> mod2RangeEnd_{1.0f};           // normalized, plain 1-96
    std::atomic<float> mod2Target_{0.0f};             // normalized, 0-2
    std::atomic<float> mod2RateSync_{1.0f};            // 0/1, default 1 (synced)
    std::atomic<float> mod2NoteValue_{0.5f};           // normalized, default index 10/20=0.5
    // Detune
    std::atomic<float> detuneSpread_{0.0f};           // 0.0-1.0
    // Multi-Source Blend
    std::atomic<float> blendEnable_{0.0f};            // 0/1
    std::array<std::atomic<float>, 8> blendSlotWeights_{}; // each 0.0-1.0
    std::atomic<float> blendLiveWeight_{0.0f};        // 0.0-1.0

    // Harmonic Physics parameters (Spec A: 122-harmonic-physics)
    std::atomic<float> warmth_{0.0f};                 // 0.0-1.0, default 0.0
    std::atomic<float> coupling_{0.0f};               // 0.0-1.0, default 0.0
    std::atomic<float> stability_{0.0f};              // 0.0-1.0, default 0.0
    std::atomic<float> entropy_{0.0f};                // 0.0-1.0, default 0.0

    // Analysis Feedback Loop parameters (Spec B: 123-analysis-feedback-loop)
    std::atomic<float> feedbackAmount_{0.0f};         // 0.0-1.0, default 0.0
    std::atomic<float> feedbackDecay_{0.2f};          // 0.0-1.0, default 0.2

    // Physical Modelling parameters (Spec 127: 127-modal-resonator-bank)
    std::atomic<float> physModelMix_{0.0f};              // 0.0-1.0, default 0.0
    std::atomic<float> resonanceDecay_{0.5f};            // plain seconds, default 0.5
    std::atomic<float> resonanceBrightness_{0.5f};       // 0.0-1.0, default 0.5
    std::atomic<float> resonanceStretch_{0.0f};          // 0.0-1.0, default 0.0
    std::atomic<float> resonanceScatter_{0.0f};          // 0.0-1.0, default 0.0

    // Waveguide String Resonance parameters (Spec 129: 129-waveguide-string-resonance)
    std::atomic<float> resonanceType_{0.0f};             // normalized, default 0 (Modal)
    std::atomic<float> waveguideStiffness_{0.0f};        // 0.0-1.0, default 0.0
    std::atomic<float> waveguidePickPosition_{0.13f};    // 0.0-1.0, default 0.13

    // Bow Exciter parameters (Spec 130: 130-bow-model-exciter)
    std::atomic<float> bowPressure_{0.3f};               // 0.0-1.0, default 0.3
    std::atomic<float> bowSpeed_{0.5f};                  // 0.0-1.0, default 0.5
    std::atomic<float> bowPosition_{0.13f};              // 0.0-1.0, default 0.13
    std::atomic<float> bowOversampling_{0.0f};           // bool, default 0.0 (off)

    // Body Resonance parameters (Spec 131: 131-body-resonance)
    std::atomic<float> bodySize_{0.5f};                  // 0.0-1.0, default 0.5
    std::atomic<float> bodyMaterial_{0.5f};              // 0.0-1.0, default 0.5
    std::atomic<float> bodyMix_{0.0f};                   // 0.0-1.0, default 0.0

    // Sympathetic Resonance parameters (Spec 132: 132-sympathetic-resonance)
    std::atomic<float> sympatheticAmount_{0.0f};         // 0.0-1.0, default 0.0
    std::atomic<float> sympatheticDecay_{0.5f};          // 0.0-1.0, default 0.5

    // Impact Exciter parameters (Spec 128: 128-impact-exciter)
    std::atomic<float> exciterType_{0.0f};               // normalized, default 0 (Residual)
    std::atomic<float> impactHardness_{0.5f};            // 0.0-1.0, default 0.5
    std::atomic<float> impactMass_{0.3f};                // 0.0-1.0, default 0.3
    std::atomic<float> impactBrightness_{0.5f};          // normalized 0.0-1.0, default 0.5 (plain 0.0)
    std::atomic<float> impactPosition_{0.13f};           // 0.0-1.0, default 0.13

    // ADSR Envelope parameters (Spec 124: 124-adsr-envelope-detection)
    std::atomic<float> adsrAttackMs_{10.0f};          // plain ms, default 10ms
    std::atomic<float> adsrDecayMs_{100.0f};          // plain ms, default 100ms
    std::atomic<float> adsrSustainLevel_{1.0f};       // 0.0-1.0, default 1.0
    std::atomic<float> adsrReleaseMs_{100.0f};        // plain ms, default 100ms
    std::atomic<float> adsrAmount_{0.0f};             // 0.0-1.0, default 0.0 (bypass)
    std::atomic<float> adsrTimeScale_{1.0f};          // 0.25-4.0, default 1.0
    std::atomic<float> adsrAttackCurve_{0.0f};        // -1.0 to +1.0, default 0.0
    std::atomic<float> adsrDecayCurve_{0.0f};         // -1.0 to +1.0, default 0.0
    std::atomic<float> adsrReleaseCurve_{0.0f};       // -1.0 to +1.0, default 0.0

    // =========================================================================
    // Voice Pool (Phase 2: polyphonic rendering)
    // Heap-allocated to avoid stack overflow (8 voices * ~15KB = ~120KB)
    // =========================================================================
    static constexpr int kMaxVoices = 8;
    std::unique_ptr<std::array<InnexusVoice, kMaxVoices>> voicesPtr_ =
        std::make_unique<std::array<InnexusVoice, kMaxVoices>>();
    std::array<InnexusVoice, kMaxVoices>& voices_ = *voicesPtr_;
    InnexusVoice& voice_ = (*voicesPtr_)[0]; ///< Convenience alias for mono mode / Phase 1 compat
    Krate::DSP::VoiceAllocator voiceAllocator_;
    std::atomic<float> voiceMode_{0.0f};  ///< 0=Mono, 1/2=4 Voices, 2/2=8 Voices

    // Parameter smoothers (FR-025)
    Krate::DSP::OnePoleSmoother harmonicLevelSmoother_;
    Krate::DSP::OnePoleSmoother residualLevelSmoother_;
    Krate::DSP::OnePoleSmoother brightnessSmoother_;
    Krate::DSP::OnePoleSmoother transientEmphasisSmoother_;

    // M6 Parameter smoothers
    Krate::DSP::OnePoleSmoother stereoSpreadSmoother_;      // 10ms (FR-011)
    Krate::DSP::OnePoleSmoother evolutionSpeedSmoother_;    // 5ms (FR-023)
    Krate::DSP::OnePoleSmoother evolutionDepthSmoother_;    // 5ms (FR-023)
    Krate::DSP::OnePoleSmoother mod1RateSmoother_;          // 5ms (FR-033)
    Krate::DSP::OnePoleSmoother mod1DepthSmoother_;         // 5ms (FR-033)
    Krate::DSP::OnePoleSmoother mod2RateSmoother_;          // 5ms (FR-033)
    Krate::DSP::OnePoleSmoother mod2DepthSmoother_;         // 5ms (FR-033)
    Krate::DSP::OnePoleSmoother detuneSpreadSmoother_;      // 5ms (FR-033)
    std::array<Krate::DSP::OnePoleSmoother, 9> blendWeightSmootherArray_; // 5ms (FR-041): [0-7]=slots, [8]=live

    // Harmonic Physics smoothers (Spec A: 122-harmonic-physics)
    // Read on the reference cell (block-rate T3.31): the value of cell k depends only on k
    Krate::DSP::GridDeliveredValue warmthSmoother_;
    Krate::DSP::GridDeliveredValue couplingSmoother_;
    Krate::DSP::GridDeliveredValue stabilitySmoother_;
    Krate::DSP::GridDeliveredValue entropySmoother_;

    // ADSR Envelope — per-voice (in voice_.adsr / voice_.adsrAmountSmoother)

    // ADSR Playback State atomics (Spec 124: T048)
    // Updated per-block in process() for ADSRDisplay playback dot visualization.
    std::atomic<float> adsrEnvelopeOutput_{0.0f};
    std::atomic<int> adsrStage_{0};
    std::atomic<bool> adsrActive_{false};

    /// One-shot flag: send ADSR playback state pointers to controller (T049)

    /// Atomic pointer for lock-free analysis transfer (FR-058)
    std::atomic<SampleAnalysis*> currentAnalysis_{nullptr};

    /// Deferred deletion: old analysis pointer flagged for cleanup.
    /// Deletion happens in destructor/terminate, never on audio thread (SC-010).
    SampleAnalysis* pendingDeletion_ = nullptr;

    /// Background analysis engine
    SampleAnalyzer sampleAnalyzer_;

    // Voice state, frame tracking, release envelope, anti-click,
    // confidence-gated freeze — all in voice_

    // Constants used by confidence-gated freeze logic
    static constexpr float kConfidenceThreshold = 0.3f;
    static constexpr float kConfidenceHysteresis = 0.05f;
    static constexpr float kDecayRecoveryAmplitudeRatio = 0.1f;
    static constexpr float kFreezeRecoveryTimeSec = 0.007f; // 7ms default

    // =========================================================================
    // Pitch Bend (FR-051)
    // =========================================================================
    static constexpr float kPitchBendRangeSemitones = 12.0f; // +/- 12 semitones

    // =========================================================================
    // Anti-Click (FR-057)
    // =========================================================================
    static constexpr float kMinAntiClickMs = 20.0f; // 20ms minimum
    static constexpr float kAntiClickTimeSec = 0.020f; // 20ms crossfade for voice steal

    // =========================================================================
    // Sidechain Routing (FR-001, FR-011, FR-014)
    // =========================================================================
    /// The slicer's cap (block-rate design 2.4, T3.33): no slice is longer than the sidechain downmix buffer, whatever
    /// the host passes; a constant, never derived from maxSamplesPerBlock.
    static constexpr std::size_t kMaxSliceSamples = 8192;

    /// Pre-allocated stereo-to-mono downmix buffer of one slice
    std::array<float, kMaxSliceSamples> sidechainBuffer_{};
    static_assert(kMaxSliceSamples == std::tuple_size_v<decltype(sidechainBuffer_)>,
                  "the slice cap is the size of the sidechain downmix buffer");

    /// Crossfade state for input source switching (FR-011)
    int sourceCrossfadeSamplesRemaining_ = 0;
    int sourceCrossfadeLengthSamples_ = 0;

    /// Start a two-signal transition of lengthSamples on every active voice
    /// (BR-191, ruling R19 (a)): each copies its live bank as the outgoing
    /// signal, then the live bank takes the new frame.
    void beginHarmonicTransitionOnActiveVoices(int lengthSamples) noexcept
    {
        for (auto& v : voices_)
        {
            if (v.active)
                v.beginHarmonicTransition(lengthSamples);
        }
    }

    /// Tracks previous input source to detect switches
    int previousInputSource_ = 0; // 0 = Sample

    // =========================================================================
    // Analysis Feedback Loop (Spec B: FR-005, FR-006, FR-016)
    // =========================================================================
    /// The mono output, back into the analysis input one reference cell later (BR-054, T3.33): a ring of
    /// feedbackDelaySamples_ = ControlClock::referenceTime(512, fs), prepared in setupProcessing; written per sample
    /// in Sidechain mode. At 44.1 kHz with 512-sample blocks it is the previous block, as the block buffer was.
    Krate::DSP::DelayLine feedbackRing_;
    std::size_t feedbackDelaySamples_ = 0;

    /// Tracks previous freeze state for feedback buffer clear on disengage (FR-016)
    bool previousFreezeForFeedback_ = false;

    // =========================================================================
    // Live Analysis Pipeline (FR-003, FR-005, FR-008, FR-009)
    // =========================================================================
    LiveAnalysisPipeline liveAnalysis_;

    /// Every host rate analyses at 44.1 kHz (block-rate T9.47, BR-063, BR-066). The 44.1 kHz family reaches it
    /// through the pipeline's own decimator (88.2 / 176.4 kHz by 2 / 4); any other rate (the 48 kHz family) is
    /// resampled to 44.1 kHz here, in front of a pipeline prepared at 44.1 kHz. Prepared in setupProcessing.
    bool liveResampled_ = false;
    Krate::DSP::StreamingResampler liveResampler_;
    /// The resampled sidechain of one slice: maxOutputSamples(kMaxSliceSamples), sized in setupProcessing.
    std::vector<float> liveResampledBuffer_;
    /// 44.1 kHz samples out of liveResampler_ since its reset (block-rate T9.65): where a live frame loads against
    /// its 44.1 kHz instant (render).
    std::uint64_t liveResamplerOut_ = 0;

    /// Latest harmonic frame from live analysis
    Krate::DSP::HarmonicFrame currentLiveFrame_{};

    /// Latest residual frame from live analysis
    Krate::DSP::ResidualFrame currentLiveResidualFrame_{};

    /// Latest polyphonic frame from live analysis (for multi-voice display)
    Krate::DSP::PolyphonicFrame currentLivePolyFrame_{};

    // =========================================================================
    // Manual Freeze State (M4: FR-002, FR-003, FR-007)
    // =========================================================================
    bool manualFreezeActive_ = false;
    Krate::DSP::HarmonicFrame manualFrozenFrame_{};
    Krate::DSP::ResidualFrame manualFrozenResidualFrame_{};

    /// Crossfade from frozen to live when manual freeze is disengaged (FR-006)
    int manualFreezeRecoverySamplesRemaining_ = 0;
    int manualFreezeRecoveryLengthSamples_ = 0;
    static constexpr float kManualFreezeRecoveryTimeSec = 0.010f; // 10ms

    /// WI-6: down-counter that gates evolution/blend frame reconstruction to the
    /// analysis hop rate instead of per-sample (~500x less residual-STFT work).
    int evoBlendRebuildCounter_ = 0;

    /// Tracks the previous freeze parameter value to detect transitions
    bool previousFreezeState_ = false;

    // =========================================================================
    // Morph Interpolation (M4: FR-010 to FR-018)
    // =========================================================================
    Krate::DSP::GridDeliveredValue morphPositionSmoother_;  // on the reference cell (block-rate T3.31)
    // morphedFrame_ and morphedResidualFrame_ are now in voice_

    // =========================================================================
    // Harmonic Filter (M4: FR-019 to FR-028)
    // =========================================================================
    std::array<float, Krate::DSP::kMaxPartials> filterMask_{};
    int currentFilterType_ = 0;

    // =========================================================================
    // Harmonic Memory Slots (M5: FR-010)
    // =========================================================================
    std::array<Krate::DSP::MemorySlot, 8> memorySlots_{};

    // =========================================================================
    // M6: Evolution Engine (FR-014 to FR-023)
    // =========================================================================
    EvolutionEngine evolutionEngine_;

    // =========================================================================
    // M6: Harmonic Modulators (FR-024 to FR-029, FR-051)
    // =========================================================================
    HarmonicModulator mod1_;
    HarmonicModulator mod2_;

    // =========================================================================
    // M6: Harmonic Blender (FR-034 to FR-042)
    // =========================================================================
    HarmonicBlender harmonicBlender_;

    // =========================================================================
    // Harmonic Physics (Spec A: 122-harmonic-physics)
    // =========================================================================
    HarmonicPhysics harmonicPhysics_;

    // =========================================================================
    // Sympathetic Resonance (Spec 132: 132-sympathetic-resonance)
    // Global (non-per-voice) component: post-voice-accumulation, pre-master-gain
    // =========================================================================
    Krate::DSP::SympatheticResonance sympatheticResonance_;

    // =========================================================================
    // Display Data (M7: FR-048)
    // =========================================================================
    std::unique_ptr<Steinberg::Vst::DataExchangeHandler> dataExchange_;
    DisplayData displayDataBuffer_{}; // Processor-side buffer, no atomic needed
    uint32_t displayFrameCounter_ = 0; // Monotonic counter across all sends
    int displaySendIntervalSamples_ = 0; // Throttle: samples between sends (~30Hz)
    int displaySendAccumulatorSamples_ = 0;

    // =========================================================================
    // SharedDisplayBridge (Tier 3 fallback for hosts without DataExchange)
    // =========================================================================
    struct SharedDisplay {
        DisplayData buffer{};
        std::atomic<uint32_t> frameCounter{0};
    };

    uint64_t instanceId_ = 0;
    SharedDisplay sharedDisplay_;

    // =========================================================================
    // State-load hand-off (BR-129; the model is processor_state.cpp, "State-load hand-off")
    // =========================================================================
    /// What a host-thread call leaves for the audio thread: the parts of a state or of a slot import that live in
    /// objects process() reads and writes (the parameter atomics are stored at once).
    struct PendingLoad
    {
        std::array<Krate::DSP::MemorySlot, 8> slots{};
        std::uint8_t slotMask = 0;          ///< bit i: slots[i] is to be applied
        std::uint8_t snapshotOnlyMask = 0;  ///< bit i: an import, slots[i].snapshot only (the live slot keeps its ADSR)
        bool wholeState = false;            ///< a state: also the evolution waypoints, blend weights, bow oversampling
        /// While the load is published: the analysis to install (a state's residual frames), or nullptr.
        /// After it is applied: the analysis it replaced, for the next host-thread call to free.
        SampleAnalysis* analysis = nullptr;
    };
    static constexpr int kLoadIdle = 0;      ///< nothing pending
    static constexpr int kLoadWriting = 1;   ///< a host-thread call owns pendingLoad_
    static constexpr int kLoadReady = 2;     ///< published, not yet applied
    static constexpr int kLoadApplying = 3;  ///< being applied (audio thread, or processing stopped)

    /// Host thread, under lifecycleMutex_: takes pendingLoad_ for writing (waits while a load is being applied) and
    /// returns the state it held, kLoadIdle or kLoadReady. From kLoadIdle it frees the analysis the last apply replaced.
    int acquirePendingLoad() noexcept;
    /// Host thread, under lifecycleMutex_, after acquirePendingLoad: publishes pendingLoad_; applies it at once when
    /// processing is stopped.
    void publishPendingLoad() noexcept;
    /// Applies a published load: the top of process(), or a host-thread call while processing is stopped. Never waits,
    /// allocates nothing, frees nothing.
    void consumePendingLoad() noexcept;
    /// Host thread, under lifecycleMutex_, processing stopped: applies a published load and frees what it replaced.
    void applyPendingLoadNow() noexcept;
    /// The thread that writes memorySlots_ (process(), or the host thread while processing is stopped): the copy
    /// getState reads.
    void publishMemorySlots() noexcept;
    /// Host thread, under lifecycleMutex_: the slots as last published.
    [[nodiscard]] const std::array<Krate::DSP::MemorySlot, 8>& latestPublishedMemorySlots() noexcept;

    // Heap-allocated with the object, like the slicer: a Processor may live on a stack (tests, tools).
    std::unique_ptr<PendingLoad> pendingLoad_ = std::make_unique<PendingLoad>();
    std::atomic<int> pendingLoadState_{kLoadIdle};
    /// True between setActive(true) and setActive(false): process() may run, so a load is handed over.
    std::atomic<bool> active_{false};
    /// Held by setState, getState, the load messages, setActive and setupProcessing; never by process().
    std::mutex lifecycleMutex_;

    // memorySlots_ as getState reads it: a triple buffer. The writer owns slotCopyBack_, the reader slotCopyFront_,
    // slotCopyMiddle_ holds the third index and the "fresh" bit.
    using SlotArray = std::array<Krate::DSP::MemorySlot, 8>;
    static constexpr std::uint8_t kSlotCopyIndexMask = 0x3;
    static constexpr std::uint8_t kSlotCopyFresh = 0x4;
    std::unique_ptr<std::array<SlotArray, 3>> slotCopies_ = std::make_unique<std::array<SlotArray, 3>>();
    std::atomic<std::uint8_t> slotCopyMiddle_{1};
    std::uint8_t slotCopyBack_ = 0;
    std::uint8_t slotCopyFront_ = 2;

    /// @brief Live state -> the snapshot getState writes, in the state's units (state/component_state.h). @p pending:
    /// a load the audio thread has not applied yet (held by the caller), saved as if it were applied; or nullptr.
    void captureState(ComponentState& s, const PendingLoad* pending);
    /// @brief A loaded snapshot -> the live state (setState, after readComponentState). Under lifecycleMutex_.
    void applyState(const ComponentState& s);

    // =========================================================================
    // Processing State
    // =========================================================================
    double sampleRate_ = 44100.0;
    std::string loadedFilePath_; // for state persistence (FR-056)

    // =========================================================================
    // The shared host-block slicer (T3.30)
    // =========================================================================
    // Heap-allocated with the object: about 300 KiB, too large for a Processor that lives on a stack (tests, tools).
    using Slicer = Krate::Plugins::HostBlockSlicer<kMaxQueues>;
    std::unique_ptr<Slicer> slicer_ = std::make_unique<Slicer>();

    /// The reference cell (block-rate design 2.9), handed to the slicer; no handler member wants it yet.
    Krate::DSP::ControlClock cell_;

    /// The call being processed, set in process() around slicer_->run() for render and nextCut.
    Steinberg::Vst::ProcessData* callData_ = nullptr;
    /// The analysis, read in process() before slicer_->run() in every call, read by render.
    const SampleAnalysis* callAnalysis_ = nullptr;
    /// The offset in the call the rendered slices reached (T3.33): the live analysis stands there, so its next frame
    /// is emitted samplesToNextFrame() later (nextCut). 0 at the call start, offset + n after each render.
    std::size_t callRenderedTo_ = 0;
    /// The ADSR gate, written by onCell at every reference-cell tick (T3.32), read by render.
    bool callAdsrActive_ = false;
    /// Written by render when it reaches its end, read by the publishing after run(); cleared in process().
    bool callRendered_ = false;
    bool callHasSoundOutput_ = false;

    // Block-rate T5.19 (BR-065, BR-188): the analysis geometry the voices' residual synths were last given by
    // syncResidualGeometry() (rate, FFT size, hop seconds); valid = false forces the next call to set it.
    double residualGeometryRate_ = 0.0;
    std::size_t residualGeometryFftSize_ = 0;
    double residualGeometryHopSeconds_ = 0.0;
    bool residualGeometryValid_ = false;
    // Every exciter's drive into the modal resonator (T5.19 the Residual, T9.27 Impact and Bow): 44100 / fs, exactly 1
    // by a branch at 44.1 kHz. The exciters' outputs are per-sample forces at every rate, and the modal bank sums its
    // input per sample (H / fs matched, T5.20), so the drive carries 1 / fs as a force integrated per sample does
    // (unscaled, the Impact and Bow drive overdrove the bank's soft clip, +12 / +19 dB in the 12.47 kHz band at
    // 96 / 192 kHz). The waveguide's loop gain is per period: it takes the excitation as is.
    float modalDriveScale_ = 1.0f;

    // Block-rate landings 2 and 3a (T3.31, T3.32): the control values the regions of render read, written at the start
    // of every slice (a delivered step or an event can change them at any slice start).
    std::size_t callHopSizeInSamples_ = 0;
    std::size_t callTotalFrames_ = 0;
    int callActivePartialCount_ = 0;
    float callPhysModelMix_ = 0.0f;
    ExciterType callExciterType_ = ExciterType::Residual;
    bool callHasSampleResidual_ = false;
    bool callHasResidual_ = false;
    bool callMod1Enabled_ = false;
    bool callMod2Enabled_ = false;
    bool callEvolutionEnabled_ = false;
    bool callBlendEnabled_ = false;
    int callMaxVoices_ = 1;
    /// Set by onCell; the slice that starts at the tick runs the cell's work and clears it (the silent return too).
    bool cellWorkDue_ = false;
    /// The global clocks (modulators, evolution, frame rebuild, the per-sample smoothers) are stopped: set at the
    /// first reference-cell tick with no voice active (and at activation), cleared when a note-on activates a voice
    /// (BR-057, ruling R24 (b)). While set and no voice sounds, render takes the silent return.
    bool globalClocksStopped_ = true;

    /// Master gain, smoothed per sample (design 2.12, ruling R3); snapped on the first slice after activation.
    static constexpr float kMasterGainSmoothMs = 20.0f;
    Krate::DSP::OnePoleSmoother masterGainSmoother_;
};

} // namespace Innexus
