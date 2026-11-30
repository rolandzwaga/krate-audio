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
// ==============================================================================

#include "public.sdk/source/vst/vstaudioeffect.h"
#include <krate/dsp/core/crossfade_utils.h>
#include <krate/dsp/core/dsp_utils.h>
#include <krate/dsp/effects/bbd_delay.h>
#include <krate/dsp/effects/digital_delay.h>
#include <krate/dsp/effects/pattern_freeze_mode.h>
#include <krate/dsp/effects/granular_delay.h>
#include <krate/dsp/effects/multi_tap_delay.h>
#include <krate/dsp/effects/ping_pong_delay.h>
#include <krate/dsp/effects/reverse_delay.h>
#include <krate/dsp/effects/shimmer_delay.h>
#include <krate/dsp/effects/spectral_delay.h>
#include <krate/dsp/effects/tape_delay.h>
#include "parameters/bbd_params.h"
#include "parameters/digital_params.h"
#include "parameters/freeze_params.h"
#include "parameters/granular_params.h"
#include "parameters/multitap_params.h"
#include "parameters/pingpong_params.h"
#include "parameters/reverse_params.h"
#include "parameters/shimmer_params.h"
#include "parameters/spectral_params.h"
#include "parameters/tape_params.h"
#include "parameters/dropdown_mappings.h"

#include <array>
#include <atomic>
#include <vector>

namespace Iterum {

// ==============================================================================
// Processor Class
// ==============================================================================

class Processor : public Steinberg::Vst::AudioEffect {
public:
    Processor();
    ~Processor() override = default;

    // ===========================================================================
    // IPluginBase
    // ===========================================================================

    /// Called when the plugin is first loaded
    Steinberg::tresult PLUGIN_API initialize(FUnknown* context) override;

    /// Called when the plugin is unloaded
    Steinberg::tresult PLUGIN_API terminate() override;

    // ===========================================================================
    // IAudioProcessor
    // ===========================================================================

    /// Called before processing starts - allocate ALL buffers here
    /// Constitution Principle II: Pre-allocate everything in this method
    Steinberg::tresult PLUGIN_API setupProcessing(
        Steinberg::Vst::ProcessSetup& setup) override;

    /// Called when audio processing starts/stops
    Steinberg::tresult PLUGIN_API setActive(Steinberg::TBool state) override;

    /// Main audio processing callback
    /// Constitution Principle II: NO allocations, NO locks, NO exceptions
    Steinberg::tresult PLUGIN_API process(
        Steinberg::Vst::ProcessData& data) override;

    /// Report audio I/O configuration support
    Steinberg::tresult PLUGIN_API setBusArrangements(
        Steinberg::Vst::SpeakerArrangement* inputs, Steinberg::int32 numIns,
        Steinberg::Vst::SpeakerArrangement* outputs, Steinberg::int32 numOuts) override;

    /// An infinite tail in every mode (specs/iterum-freeze/design.md 2.9, R3): hosts read it at activation and
    /// the SDK has no tail-changed restart flag, so a mode-dependent tail could never reach them
    Steinberg::uint32 PLUGIN_API getTailSamples() override { return Steinberg::Vst::kInfiniteTail; }

    // ===========================================================================
    // IComponent
    // ===========================================================================

    /// Save processor state (called by host for project save)
    /// Constitution Principle I: State sync via setComponentState()
    Steinberg::tresult PLUGIN_API getState(Steinberg::IBStream* state) override;

    /// Restore processor state (called by host for project load)
    Steinberg::tresult PLUGIN_API setState(Steinberg::IBStream* state) override;

    /// The shared preset state messages (preset_state_transport.h): a save asks for getState's bytes, a
    /// preset-browser load takes the setState path, so a browser load and a host load apply the same way
    Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage* message) override;

    // ===========================================================================
    // Factory
    // ===========================================================================

    static FUnknown* createInstance(void*) {
        return static_cast<Steinberg::Vst::IAudioProcessor*>(new Processor());
    }

    /// Test access to the MultiTap DSP (read-only)
    [[nodiscard]] const Krate::DSP::MultiTapDelay& multiTapDelayForTest() const noexcept { return multiTapDelay_; }

protected:
    // ==========================================================================
    // Parameter Handling
    // ==========================================================================

    /// Process parameter changes from the input queue
    /// Called at the start of each process() call
    void processParameterChanges(Steinberg::Vst::IParameterChanges* changes);

    /// Process a single mode's output into the given buffers
    /// @param mode The delay mode to process
    /// @param inputL Left input buffer
    /// @param inputR Right input buffer
    /// @param outputL Left output buffer (will be overwritten)
    /// @param outputR Right output buffer (will be overwritten)
    /// @param numSamples Number of samples to process
    /// @param ctx Block context with tempo/transport info
    void processMode(int mode, const float* inputL, const float* inputR,
                     float* outputL, float* outputR, size_t numSamples,
                     const Krate::DSP::BlockContext& ctx);

    /// Reset a single mode's DSP state (clears delay buffers, snaps smoothers)
    /// Called when switching TO a mode to prevent stale buffer playback
    void resetMode(int mode) noexcept;

    /// Writes the MultiTap Tempo output parameter (915) when the tempo moved by 0.05 BPM or more and at least 50 ms
    /// have passed since the last point, and on the first block after activation. At most 20 points a second.
    void sendTempoOutput(Steinberg::Vst::IParameterChanges* outputChanges, double tempoBPM,
                         Steinberg::int32 numSamples) noexcept;

private:
    // ==========================================================================
    // Processing State
    // ==========================================================================

    // Sample rate for DSP calculations
    double sampleRate_ = 44100.0;

    // Maximum expected block size (for buffer pre-allocation)
    Steinberg::int32 maxBlockSize_ = 0;

    // ==========================================================================
    // Mode Crossfade State (spec 041-mode-switch-clicks)
    // Constitution Principle II: All buffers pre-allocated in setupProcessing()
    // ==========================================================================

    /// Crossfade duration in milliseconds (50ms for click-free transitions)
    static constexpr float kCrossfadeTimeMs = 50.0f;

    /// Current mode being processed (target of crossfade)
    int currentProcessingMode_ = 5;  // Default to Digital

    /// Previous mode (source of crossfade, only valid during crossfade)
    int previousMode_ = 5;

    /// Crossfade position [0.0 = start, 1.0 = complete]
    float crossfadePosition_ = 1.0f;

    /// Per-sample increment for crossfade position
    float crossfadeIncrement_ = 0.0f;

    /// True while crossfade is in progress
    bool crossfadeActive_ = false;

    /// Work buffer for previous mode's left channel output during crossfade
    std::vector<float> crossfadeBufferL_;

    /// Work buffer for previous mode's right channel output during crossfade
    std::vector<float> crossfadeBufferR_;

    /// A copy of the input that both modes of a crossfade read (a host may process in place: input == output)
    std::vector<float> crossfadeInputL_;
    std::vector<float> crossfadeInputR_;

    // ==========================================================================
    // Parameters (atomic for thread-safe access)
    // Constitution Principle VI: Use std::atomic for simple shared state
    // ==========================================================================

    std::atomic<float> gain_{1.0f};
    // Note: bypass_ removed - DAWs provide their own bypass functionality
    std::atomic<int> mode_{5};  // DelayMode enum value (5 = Digital)

    // ==========================================================================
    // Mode-Specific Parameter Packs
    // ==========================================================================

    GranularParams granularParams_;   // Granular Delay (spec 034)
    SpectralParams spectralParams_;   // Spectral Delay (spec 033)
    FreezeParams freezeParams_;       // Freeze Mode (spec 031)
    ReverseParams reverseParams_;     // Reverse Delay (spec 030)
    ShimmerParams shimmerParams_;     // Shimmer Delay (spec 029)
    TapeParams tapeParams_;           // Tape Delay (spec 024)
    BBDParams bbdParams_;             // BBD Delay (spec 025)
    DigitalParams digitalParams_;     // Digital Delay (spec 026)
    PingPongParams pingPongParams_;   // PingPong Delay (spec 027)
    MultiTapParams multiTapParams_;   // MultiTap Delay (spec 028)

    // ==========================================================================
    // DSP Components
    // ==========================================================================

    Krate::DSP::GranularDelay granularDelay_;

    // Spectral: one engine per FFT Size, every one prepared in setupProcessing, so a new FFT Size takes effect while
    // running (SpectralDelay sizes its STFT in prepare(), which must not run on the audio thread). A change crossfades
    // from the old engine to the new one over the mode crossfade's 50 ms.
    static constexpr std::array<size_t, 4> kSpectralFftSizes{512, 1024, 2048, 4096};
    std::array<Krate::DSP::SpectralDelay, kSpectralFftSizes.size()> spectralDelays_;
    size_t spectralActive_ = 1;      ///< The engine that plays (index into kSpectralFftSizes; 1 = 1024)
    size_t spectralFadingOut_ = 1;   ///< The engine fading out while spectralFadePos_ < 1
    float spectralFadePos_ = 1.0f;   ///< 0 -> 1 across an FFT Size change; 1 = no fade
    std::vector<float> spectralFadeL_;  ///< The fading engine's own copy of the input
    std::vector<float> spectralFadeR_;
    void applySpectralParams(Krate::DSP::SpectralDelay& engine);
    [[nodiscard]] static size_t spectralIndexOf(int fftSize) noexcept;
    Krate::DSP::PatternFreezeMode patternFreezeMode_;
    Krate::DSP::ReverseDelay reverseDelay_;
    Krate::DSP::ShimmerDelay shimmerDelay_;
    Krate::DSP::TapeDelay tapeDelay_;
    Krate::DSP::BBDDelay bbdDelay_;
    Krate::DSP::DigitalDelay digitalDelay_;
    Krate::DSP::PingPongDelay pingPongDelay_;
    Krate::DSP::MultiTapDelay multiTapDelay_;

    // ==========================================================================
    // MultiTap pattern change tracking (for morphing)
    // ==========================================================================
    int lastMultiTapPattern_ = -1;  // -1 = uninitialized (use loadTimingPattern first time)
    int lastMultiTapTapCount_ = -1;

    // ==========================================================================
    // MultiTap Tempo output (915): the tempo the controller draws the tap editor with
    // ==========================================================================
    static constexpr double kTempoSendThresholdBpm = 0.05;
    static constexpr double kTempoSendSpacingSeconds = 0.05;
    double lastSentTempo_ = -1.0;  // -1 = nothing sent since activation
    Steinberg::int64 samplesSinceTempoSend_ = 0;
};

} // namespace Iterum
