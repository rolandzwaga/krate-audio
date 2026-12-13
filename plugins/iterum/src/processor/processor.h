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
#include "processor/block_slicer.h"
#include <krate/dsp/core/block_context.h>
#include <krate/dsp/core/control_clock.h>
#include <krate/dsp/core/crossfade_utils.h>
#include <krate/dsp/core/dsp_utils.h>
#include <krate/dsp/primitives/smoother.h>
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

#include <algorithm>
#include <array>
#include <atomic>
#include <bitset>
#include <cstddef>
#include <memory>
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

    /// Test seam (read-only): the samples the mode-crossfade and spectral-fade work buffers hold, the smallest of them
    [[nodiscard]] size_t renderCapacityForTest() const noexcept {
        return std::min({crossfadeInputL_.size(), crossfadeBufferL_.size(), spectralFadeL_.size()});
    }

    /// Test access (read-only) to Spectral engine @p i, the one for the i-th FFT Size (512, 1024, 2048, 4096)
    [[nodiscard]] const Krate::DSP::SpectralDelay& spectralEngineForTest(std::size_t i) const noexcept {
        return spectralDelays_[i];
    }

    /// The slicer's parameter-queue capacity: at least every parameter the controller registers (asserted in
    /// host_block_above_maximum_test.cpp)
    static constexpr std::size_t kMaxQueues = 1024;

    /// The slice cap (block-rate design 3 "Iterum"): no slice is longer, cut on absolute multiples of it, whatever
    /// maximum the host declared. Every engine and work buffer a slice renders into is prepared to it.
    static constexpr std::size_t kMaxSlice = 2048;

    // --- The shared host-block slicer's handler (block_slicer.h; block-rate adoption steps 1 to 3, T3.25, T3.26) ---
    /// Discrete for every ID the controller registers with stepCount > 0 (at its offset), Continuous for the rest (at
    /// the reference-cell ticks; design 2.3, ruling R1 (a)).
    [[nodiscard]] Krate::Plugins::AutomationPolicy policyOf(Steinberg::Vst::ParamID id) const noexcept;
    /// One delivered value, routed by ID range (normalized 0.0 to 1.0).
    void onParam(Steinberg::Vst::ParamID id, double value, Krate::Plugins::AutomationPolicy policy) noexcept;
    /// After the values of one position: the mode-change detection (the 50 ms crossfade starts here), and the engine
    /// setters when the position is not a cell tick (a Discrete delivery) or the mode changed.
    void onParamsDelivered(std::size_t offset) noexcept;
    /// Every reference-cell tick: the engine setters of the playing mode(s), once per cell (design 2.9).
    void onCell(std::size_t offset) noexcept;
    /// The first slice after activation: the output-gain smoother stands on the gain (ruling R3).
    void snapToParameters() noexcept;
    /// Iterum has no event input: nothing to do with an event.
    void onEvent(const Steinberg::Vst::Event& /*e*/) noexcept {}
    /// The mode (or the mode crossfade) and the smoothed output gain for the samples [offset, offset + n).
    void render(std::size_t offset, std::size_t n, const Krate::DSP::BlockContext& ctx) noexcept;

protected:
    // ==========================================================================
    // Parameter Handling
    // ==========================================================================

    /// Every engine setter of one mode (and, for Spectral, the FFT Size switch), from the parameter atomics. Runs at
    /// each cell tick and at a Discrete delivery off a tick (block-rate T3.26), never per slice.
    void applyModeParams(int mode) noexcept;

    /// Process a single mode's output into the given buffers (the engine's process call; applyModeParams set it up)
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

    // ==========================================================================
    // The shared host-block slicer (T3.25)
    // ==========================================================================
    // Heap-allocated with the object: about 300 KiB, too large for a Processor that lives on a stack (tests, tools).
    using Slicer = Krate::Plugins::HostBlockSlicer<kMaxQueues>;
    std::unique_ptr<Slicer> slicer_ = std::make_unique<Slicer>();

    /// The reference cell (block-rate design 2.9), handed to the slicer: Continuous delivery and onCell.
    Krate::DSP::ControlClock cell_;

    /// Bounds of the IDs Iterum registers (plugin_ids.h: the Freeze range is the last).
    static constexpr std::size_t kParamIdLimit = static_cast<std::size_t>(kFreezeEndId) + 1;
    /// The IDs the controller registers with stepCount > 0 (Discrete), filled in the constructor from the same
    /// registration code the controller runs (parameters/*_params.h).
    std::bitset<kParamIdLimit> steppedIds_;

    /// True from onCell at a tick to the end of that slice's render(): onParamsDelivered at the same position does not
    /// run the setters a second time.
    bool cellApplied_ = false;

    /// Output gain smoother (block-rate design 2.12, ruling R3: 20 ms, the output-gain time of Profundum and Seraphis).
    static constexpr float kOutputGainSmoothMs = 20.0f;
    Krate::DSP::OnePoleSmoother gainSmoother_{1.0f};

    /// Raised by setState (message thread) before the slicer's state-load request; the audio thread takes it in
    /// onParamsDelivered and snaps the gain smoother to the loaded gain. While it stands, getState lays no pending
    /// host value onto the loaded state (the slicer drops them at its next call).
    std::atomic<bool> stateLoaded_{false};

    /// kMaxSlice zeros, allocated in setupProcessing: the input of a call whose input bus is missing or inactive.
    std::vector<float> silence_;

    /// The call being rendered, resolved in process() around slicer_->run() for render().
    Krate::Plugins::StereoOut callOut_{};
    const float* callInL_ = nullptr;
    const float* callInR_ = nullptr;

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
    // These are the configured sizes, the 44.1 kHz frame (the FFT Size parameter's list and every preset mean them);
    // each engine's active size follows the rate (SpectralDelay: 1x at 44.1 / 48 kHz, 2x at 88.2 / 96, 4x at 176.4 /
    // 192) and each reserves storage for its own size only. The echo is late by the 44.1 kHz frame length in ms at
    // every rate, on purpose: no latency is reported and the dry path is not delayed (block-rate ruling R14 (c)).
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
