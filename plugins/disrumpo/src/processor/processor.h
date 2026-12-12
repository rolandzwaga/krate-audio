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
#include "public.sdk/source/vst/utility/dataexchange.h"
#include "dsp/output_safety_clipper.h"
#include "dsp/crossover_network.h"
#include "dsp/band_processor.h"
#include "dsp/band_state.h"
#include "dsp/sweep_processor.h"
#include "dsp/custom_curve.h"
#include "dsp/sweep_lfo.h"
#include "dsp/sweep_envelope.h"
#include "state/component_state.h"
#include "controller/spectrum_block.h"
#include "shared_display.h"
#include "processor/block_slicer.h"
#include "processor/process_bus.h"

#include <krate/dsp/primitives/delay_line.h>
#include <krate/dsp/primitives/one_pole_allpass.h>
#include <krate/dsp/primitives/smoother.h>
#include <krate/dsp/primitives/spectrum_fifo.h>
#include <krate/dsp/primitives/sweep_position_buffer.h>
#include <krate/dsp/systems/modulation_engine.h>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace Steinberg {
class IBStreamer;
}  // namespace Steinberg

namespace Disrumpo {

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
    /// FR-010: Accept stereo only, reject non-stereo arrangements
    Steinberg::tresult PLUGIN_API setBusArrangements(
        Steinberg::Vst::SpeakerArrangement* inputs, Steinberg::int32 numIns,
        Steinberg::Vst::SpeakerArrangement* outputs, Steinberg::int32 numOuts) override;

    /// Latency the processor delays its output by (D-026, T2.10): the worst case the
    /// current discrete settings allow (see the latency section below). Any thread.
    Steinberg::uint32 PLUGIN_API getLatencySamples() override;

    /// kInfiniteTail while a ringing type is active, else kNoTail (D-108). Any thread.
    Steinberg::uint32 PLUGIN_API getTailSamples() override;

    // ===========================================================================
    // IConnectionPoint (DataExchange lifecycle)
    // ===========================================================================

    Steinberg::tresult PLUGIN_API connect(
        Steinberg::Vst::IConnectionPoint* other) override;
    Steinberg::tresult PLUGIN_API disconnect(
        Steinberg::Vst::IConnectionPoint* other) override;

    /// The shared preset state messages (preset_state_transport.h): a save asks for getState's bytes; a
    /// preset-browser load takes the setState path (loadState, keeping this processor's instance ID), on the
    /// message thread like setState (R-204).
    Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage* message) override;

    // ===========================================================================
    // IComponent
    // ===========================================================================

    /// Save processor state (called by host for project save)
    /// FR-018: Serialize all parameters with version field first
    Steinberg::tresult PLUGIN_API getState(Steinberg::IBStream* state) override;

    /// Restore processor state (called by host for project load)
    /// FR-019, FR-021: Handle version migration and corrupted data
    Steinberg::tresult PLUGIN_API setState(Steinberg::IBStream* state) override;

    // ===========================================================================
    // Factory
    // ===========================================================================

    static FUnknown* createInstance(void*) {
        return static_cast<Steinberg::Vst::IAudioProcessor*>(new Processor());
    }

    /// Maps a node's normalized shape slots onto the type-specific DistortionParams
    /// fields of `type` (processor_params.cpp). Used by onParam; the
    /// state reader applies the same applyShapeSlots, so a host restore yields the same
    /// params as replaying the parameters.
    static void mapShapeSlotsToParams(DistortionType type, const float* slots,
                                      DistortionParams& p) noexcept;

    // Test accessors
    [[nodiscard]] const std::array<float, kMaxMorphNodes>& getMorphWeightsForBand(int band) const;
    [[nodiscard]] float getMorphCacheX(int band) const;
    [[nodiscard]] float getMorphCacheY(int band) const;
    [[nodiscard]] int getMorphCacheActiveNodes(int band) const;
    [[nodiscard]] const BandProcessor& getBandProcessor(int band) const { return bandProcessors_[band]; }
    [[nodiscard]] const SweepProcessor& getSweepProcessor() const { return sweepProcessor_; }
    /// Morph X the band was last handed (sweep link and mod offsets applied)
    [[nodiscard]] float debugMorphPositionX(int band) const { return bandProcessors_[band].getMorphTargetX(); }

    // ===========================================================================
    // The shared host-block slicer's handler (plugins/shared/src/processor/block_slicer.h;
    // block-rate adoption step 1, fix plan T3.27). process() hands each call to
    // slicer_->run(data, *this). Public: the slicer detects its optional members with
    // concepts, which see public members only.
    // ===========================================================================

    /// Slice cap, cut on absolute multiples (block-rate design 3 "Disrumpo"): the bands are
    /// prepared to it, so no slice is longer than a band block. Never the host's declared maximum.
    static constexpr std::size_t kMaxSlice = 2048;
    static_assert(kMaxSlice == BandProcessor::kMaxBlockSize);

    /// The modulation cell at 44.1 kHz (block-rate design 2.9, 2.14; T3.28, user ruling R4 (b)): the
    /// engine, the sweep and the lane requests run once per ControlClock::referenceTime(this, fs)
    /// samples, 1.45 ms at every rate (SuperCollider's and Pure Data's control block).
    static constexpr std::size_t kModCellSamplesAtReference = 64;

    /// At least every parameter the controller registers (asserted in
    /// host_transport_adoption_test.cpp), so every queue of a call is delivered at its start.
    static constexpr std::size_t kMaxParamQueues = 1024;

    /// Step 3 (T3.29): Discrete for the IDs the controller registers with steps, delivered at their offset;
    /// Continuous for the rest, delivered at the modulation cell's ticks (processor_params.cpp).
    [[nodiscard]] static Krate::Plugins::AutomationPolicy policyOf(Steinberg::Vst::ParamID id) noexcept;
    /// One delivered value, routed by ID (processor_params.cpp).
    void onParam(Steinberg::Vst::ParamID paramId, double value, Krate::Plugins::AutomationPolicy policy) noexcept;
    /// Once per position with deliveries (and after a state load): the bands whose morph nodes changed, pushed
    /// once each (D-006); latency and tail; the band-count / latency dip request and the alignment context; the
    /// contribution targets.
    void onParamsDelivered(std::size_t offset) noexcept;
    /// Disrumpo reads no events (a MIDI CC reaches it as a parameter through IMidiMapping, D-096).
    static void onEvent(const Steinberg::Vst::Event& /*event*/) noexcept {}
    /// No event cuts a slice: the render stays what it was when the events were ignored.
    [[nodiscard]] static bool cutsRender(const Steinberg::Vst::Event& /*event*/) noexcept { return false; }
    /// The plugin's own cut source (block_slicer.h step 7, T3.29): the offset in the call where the running
    /// band-count dip ramp ends, or where an alignment change waiting for the dry crossfade can apply; "none"
    /// (SIZE_MAX) else. Asked at a slice start p (due when it returns p) and with p + 1 (where the slice ends).
    [[nodiscard]] std::size_t nextCut(std::size_t from) const noexcept;
    /// At that offset: the dip ramp's end (at the bottom the topology switches, the joining bands take this
    /// cell's values) and a waiting alignment change.
    void onCut(std::size_t offset) noexcept;
    /// The first slice after activation (the slicer's reset()): the global gain, mix and contribution smoothers
    /// start on their targets (no ramp from a stale value).
    void snapToParameters() noexcept;
    /// Over [offset, offset + sliceSamples): the mod input and ModulationEngine::processCells (onModCell at a
    /// cell tick), the gain targets (per cell) and the band chunk loop.
    void render(std::size_t offset, std::size_t sliceSamples, const Krate::DSP::BlockContext& ctx) noexcept;
    /// The slicer's cell tick (block-rate design 2.4, 2.14; T3.28): the cell is the modulation engine's
    /// cellClock(), which processCells advances inside render(), so nothing runs here. Its presence and
    /// wantsCell() make the slicer cut every slice at a cell tick, so a slice that starts a cell is
    /// preceded, inside render(), by onModCell.
    static void onCell(std::size_t /*offset*/) noexcept {}
    [[nodiscard]] static bool wantsCell() noexcept { return true; }
    /// ModulationEngine::processCells' callback at a cell tick (`offset` in the call): the work that ran once
    /// per host block runs once per cell (design 2.9): the global modulated values, the sweep, the band
    /// gain, pan, drive, mix, tone and bias offsets, the morph link and positions (the oversampling lane
    /// requests) and the sweep intensities. Reads no audio of its own cell.
    void onModCell(std::size_t offset, const Krate::DSP::BlockContext& ctx) noexcept;

private:
    // ==========================================================================
    // Processing State
    // ==========================================================================

    // Sample rate for DSP calculations
    double sampleRate_ = 44100.0;

    // ==========================================================================
    // Parameters (atomic for thread-safe access)
    // Constitution Principle VI: Use std::atomic for simple shared state
    // ==========================================================================

    std::atomic<float> inputGain_{0.5f};   // Default: 0 dB (normalized 0.5)
    std::atomic<float> outputGain_{0.5f};  // Default: 0 dB (normalized 0.5)
    std::atomic<float> globalMix_{1.0f};   // Default: 100% wet

    /// @brief Per-sample smoothing of the block-rate global targets (D-025): linear
    /// input gain, linear output gain, wet mix. Configured in setupProcessing; the
    /// first audio block after activation snaps them to their targets.
    static constexpr float kGlobalSmoothingMs = 15.0f;
    Krate::DSP::OnePoleSmoother inputGainSmoother_;
    Krate::DSP::OnePoleSmoother outputGainSmoother_;
    Krate::DSP::OnePoleSmoother wetMixSmoother_;
    /// Per-band gain into the band sum, 1 while the band contributes (solo / mute,
    /// shouldBandContribute) and 0 while not: a solo or mute change glides over
    /// kGlobalSmoothingMs instead of stepping on one sample (T6.07). Exactly 1 or 0 once
    /// settled, so a steady patch sums its bands bit for bit as before.
    std::array<Krate::DSP::OnePoleSmoother, kMaxBands> contributionSmoothers_{};

    // ==========================================================================
    // Band Management (spec 002-band-management)
    // FR-001b: Independent L/R channel processing
    // ==========================================================================

    /// @brief Current band count (1-4)
    std::atomic<int> bandCount_{kDefaultBands};

    /// @brief Crossover networks for L/R channels (FR-001b)
    CrossoverNetwork crossoverL_;
    CrossoverNetwork crossoverR_;

    /// @brief The crossover frequency last set per index (state load or parameter), including the ones the band
    /// count does not run (D-022). getState reports it for those: the network may hold an unused crossover where an
    /// earlier spacing pushed it, so its running value is not what was stored (state-path audit T4, ruling B).
    std::array<std::atomic<float>, kMaxBands - 1> storedCrossoverHz_{};
    std::array<std::atomic<bool>, kMaxBands - 1> storedCrossoverSet_{};

    /// @brief Per-band state (gain, pan, solo, bypass, mute)
    std::array<BandState, kMaxBands> bandStates_{};

    std::array<BandMorphCache, kMaxBands> bandMorphCache_{};

    /// @brief Per-band processors for gain/pan/mute
    std::array<BandProcessor, kMaxBands> bandProcessors_{};

    /// @brief Per-band block buffers: the crossover writes each band here, then each
    /// BandProcessor processes its buffer as a block (oversampling, bypass). Host
    /// blocks longer than BandProcessor::kMaxBlockSize are processed in chunks.
    using BandBlock = std::array<float, BandProcessor::kMaxBlockSize>;
    std::array<BandBlock, kMaxBands> bandBufL_{};
    std::array<BandBlock, kMaxBands> bandBufR_{};

    // ==========================================================================
    // Band-count change dip (D-023): bandCount_ is the requested count, the
    // crossovers run the current one. A change ramps the output (dry and wet) to
    // 0 over kBandCountFadeMs at the running topology, switches crossovers and
    // bands at the silent point, then ramps back to 1. Before any audio since
    // activation the switch happens at once. A change of the reported latency (T2.10)
    // takes the same dip: the compensation delays change at the silent point (a host
    // latency change cannot be crossfaded). Nothing else dips: oversampling factor and
    // alignment changes crossfade (follow-up 6). Audio thread only.
    // ==========================================================================

    static constexpr float kBandCountFadeMs = 5.0f;
    enum class BandCountFade : uint8_t { Idle, FadeOut, FadeIn };
    BandCountFade bandCountFade_ = BandCountFade::Idle;
    size_t bandCountFadePos_ = 0;      ///< samples into the current ramp
    size_t bandCountFadeSamples_ = 1;  ///< ramp length at the host rate
    bool processedSinceActivate_ = false;

    /// @brief Switch crossovers and bands to `bands`; bands that join start reset.
    void switchBandCount(int bands) noexcept;

    /// @brief A ramp completed: at the bottom switch, at the top finish or dip again.
    void advanceBandCountFade() noexcept;

    /// @brief A band-count or latency change is owed (the dip's reason to run).
    [[nodiscard]] bool topologyChangePending() const noexcept;

    /// @brief The contribution smoothers of the first @p bands bands to 1 (the band contributes) or 0;
    /// @p snap starts them there (T6.07).
    void setContributionTargets(int bands, bool snap) noexcept;

    /// @brief The per-band values of the current cell (onModCell) into bands [@p from, @p to): gain, pan,
    /// the drive / mix / tone / bias offsets, the morph position and the sweep intensity. onModCell pushes
    /// every band; a dip that switches the topology (onCut) pushes the bands that join.
    void pushCellBandValues(int from, int to) noexcept;

    /// @brief Where the current call is: the start of the slice being prepared or rendered (process() sets
    /// 0, render() the end of each slice); nextCut's origin.
    std::size_t callPos_ = 0;

    // ==========================================================================
    // Latency and tail (D-026, D-081, D-098, D-108, follow-up 5; fix plan T2.10)
    // The reported latency is the largest BandProcessor::getWorstCaseLatency() of
    // the requested bands: it depends on node types, Spectral FFT sizes, Oversample
    // Max and the band count, never on morph, sweep, modulation or drive. Every band
    // and the dry path are delayed to the applied latency. A change of the target
    // is applied at the silent bottom of the band-count dip (or at once before any
    // audio since activation), and process() writes it to kLatencyOutputId; the
    // controller answers with restartComponent(kLatencyChanged) on its thread.
    // ==========================================================================

    int targetLatency_ = 0;           ///< worst case of the current settings (audio thread)
    int appliedLatency_ = 0;          ///< what bands and dry path are delayed to (audio thread)
    int lastSignalledLatency_ = -1;   ///< last value written to kLatencyOutputId (audio thread)
    std::atomic<int> reportedLatency_{0};  ///< getLatencySamples()
    std::atomic<Steinberg::uint32> tailSamples_{Steinberg::Vst::kNoTail};  ///< getTailSamples()
    OutputSafetyClipper outClipL_;  ///< output safety clipper, left (user ruling 2026-11-10)
    OutputSafetyClipper outClipR_;  ///< output safety clipper, right
    Krate::DSP::DelayLine dryDelayL_;  ///< dry path, read at appliedLatency_
    Krate::DSP::DelayLine dryDelayR_;
    // The audio-driven modulation sources (envelope follower, transient, pitch) and the sweep
    // envelope read the input as late as the bands and the dry path hear it: the engine reads each
    // cell one cell late (processCells), so render() reads the delay max(appliedLatency_ - cell, 0)
    // samples late into modInL_/R_ (kMaxSlice, sized in setupProcessing), slice by slice
    Krate::DSP::DelayLine modDelayL_;
    Krate::DSP::DelayLine modDelayR_;
    std::vector<float> modInL_;
    std::vector<float> modInR_;
    /// The sweep envelope's input (the mono mod input) of the previous cell, indexed by the cell's phase:
    /// written slice by slice in render() after processCells, read whole at the tick by onModCell (one
    /// cell long, sized in setupProcessing). A buffer, not a second modulation driver (T3.28).
    std::vector<float> sweepEnvCell_;
    /// The sweep centre (Hz) onModCell computed last: process() reports it after run() (FR-047).
    float cellSweepFrequency_ = 1000.0f;
    /// onModCell ran: render() sets the gain and mix targets from its values before rendering.
    bool cellTargetsPending_ = false;

    // Minimax alignment context (follow-up 81, user rulings 2026-11-09): whether any requested
    // band can run at 4x (it selects the 2x bands' offset), and the reference shift every path
    // takes when a band's minimax target would need a negative wait (ADAA1 at 44.1 / 48 kHz).
    // Applied with the latency at the silent bottom of the dip when the latency changes too;
    // a context change alone is crossfaded (follow-up 6, user ruling 2026-11-09): the bands
    // crossfade their lanes and the dry path crossfades from its old fraction to the new one
    // over BandProcessor::kFactorCrossfadeMs.
    bool targetFourX_ = false;
    bool appliedFourX_ = false;
    double targetShift_ = 0.0;
    double appliedShift_ = 0.0;
    /// Dry path's fraction when the shift is above 0: dryActive_ runs; during a context
    /// crossfade the other one runs the new shift beside it
    std::array<Krate::DSP::OnePoleAllpass, 2> dryAllpassL_{};
    std::array<Krate::DSP::OnePoleAllpass, 2> dryAllpassR_{};
    int dryActive_ = 0;
    bool dryXfading_ = false;     ///< dry path crossfading from dryFromShift_ to appliedShift_
    double dryFromShift_ = 0.0;
    size_t dryXfadePos_ = 0;
    size_t dryXfadeSamples_ = 1;  ///< BandProcessor::kFactorCrossfadeMs at the host rate

    /// @brief Recompute targetLatency_, reportedLatency_ and tailSamples_ from the settings.
    void updateLatencyAndTail() noexcept;

    /// @brief Delay every band and the dry path to @p samples (and the alignment target) from
    /// now on, at once: for silent points (no audio yet, the bottom of the dip).
    void applyLatency(int samples) noexcept;

    /// @brief Apply a new alignment context at an unchanged latency through a crossfade: the
    /// bands crossfade their lanes from their next block, the dry path from this sample.
    void applyAlignmentContext() noexcept;

    /// @brief The reported latency differs from what is applied (the dip's reason to run).
    [[nodiscard]] bool latencyChangePending() const noexcept { return targetLatency_ != appliedLatency_; }

    /// @brief The alignment context differs from what is applied.
    [[nodiscard]] bool contextChangePending() const noexcept {
        return targetFourX_ != appliedFourX_ || targetShift_ != appliedShift_;
    }

    /// @brief An alignment change that crossfades now: the latency is unchanged (else the dip's bottom
    /// applies it), the dip is not fading out, and no dry crossfade runs.
    [[nodiscard]] bool alignmentChangeApplicable() const noexcept {
        return contextChangePending() && !latencyChangePending() && bandCountFade_ != BandCountFade::FadeOut &&
               !dryXfading_;
    }

    // ==========================================================================
    // Solo State Tracking
    // ==========================================================================

    /// @brief Track if any band has solo enabled
    /// @return true if any band's solo flag is set
    [[nodiscard]] bool isAnySoloed() const noexcept;

    /// @brief Check if a band should contribute to output
    /// FR-025: Solo silences non-soloed bands
    /// FR-025a: Mute overrides solo
    /// @param bandIndex Band to check (0-3)
    /// @return true if band should contribute to output
    [[nodiscard]] bool shouldBandContribute(int bandIndex) const noexcept;

    // ==========================================================================
    // Sweep System (spec 007-sweep-system)
    // FR-001 to FR-022: Frequency-focused distortion intensity
    // ==========================================================================

    /// @brief Sweep processor for per-band intensity calculation
    SweepProcessor sweepProcessor_;

    /// @brief Custom curve for Custom morph link mode, evaluated by the sweep -> morph
    /// link in process(). Restored from state, and rebuilt from the curve's host
    /// parameters (Curve Point Count, Curve P<i> X / Y) whenever one of them changes;
    /// the custom-curve editor view is still unregistered (D-069, T2.22).
    CustomCurve customCurve_;

    /// @brief The curve's host parameters as last received (point i of the count is
    /// P<i>, x then y), seeded from customCurve_ at initialize and on every state load,
    /// so a change of one point keeps the others
    std::array<std::pair<float, float>, 8> curvePoints_{};
    int curvePointCount_ = 2;

    /// @brief curvePoints_ / curvePointCount_ from customCurve_
    void syncCurvePointsFromCurve() noexcept;

    /// @brief customCurve_ from curvePoints_ / curvePointCount_: the first point at x = 0,
    /// the last at x = 1, the ones between inserted by x (as a state load builds it)
    void rebuildCustomCurve() noexcept;

    /// @brief Lock-free buffer for audio-UI sweep position synchronization (FR-046)
    Krate::DSP::SweepPositionBuffer sweepPositionBuffer_;

    /// @brief Current sample position for timing synchronization
    uint64_t samplePosition_ = 0;

    // ==========================================================================
    // Sweep Automation (spec 007-sweep-system, FR-024 to FR-029)
    // ==========================================================================

    /// @brief LFO for sweep frequency modulation (FR-024, FR-025)
    SweepLFO sweepLFO_;

    /// @brief Envelope follower for sweep frequency modulation (FR-026, FR-027)
    SweepEnvelope sweepEnvelope_;

    /// @brief Base sweep frequency before modulation (Hz)
    std::atomic<float> baseSweepFrequency_{1000.0f};

    /// @brief Base sweep width before modulation (normalized [0, 1])
    std::atomic<float> baseSweepWidthNorm_{kSweepWidthDefaultNorm};

    /// @brief Base sweep intensity before modulation (normalized [0, 1])
    std::atomic<float> baseSweepIntensityNorm_{0.25f};

    // ==========================================================================
    // Modulation System (spec 008-modulation-system)
    // ==========================================================================

    /// @brief Modulation engine for all modulation sources and routing
    Krate::DSP::ModulationEngine modulationEngine_;

    // ==========================================================================
    // Host-block slicer (block-rate adoption step 1, T3.27). The slicer reads the
    // parameter queues (policyOf: Discrete at each point's offset, Continuous at the
    // modulation cell's ticks, T3.29), the transport (HostTransport:
    // kTempoValid, finite and > 0, else the last valid tempo, 120 before any, BR-141)
    // and cuts the call on absolute multiples of kMaxSlice. Heap-allocated with the
    // object: about 300 KiB, too large for a Processor that lives on a stack (tests).
    // ==========================================================================

    using Slicer = Krate::Plugins::HostBlockSlicer<kMaxParamQueues>;
    std::unique_ptr<Slicer> slicer_ = std::make_unique<Slicer>();

    /// The call being processed, set in process() around slicer_->run() (output parameters).
    Steinberg::Vst::ProcessData* callData_ = nullptr;
    /// The call's buses (process_bus.h): a missing or inactive input channel is silentInput_ (BR-137).
    const float* callInL_ = nullptr;
    const float* callInR_ = nullptr;
    float* callOutL_ = nullptr;
    float* callOutR_ = nullptr;
    /// A zeroed input for a missing input bus, one slice long; never written.
    std::array<float, kMaxSlice> silentInput_{};
    /// render() ran in this call: process() publishes the meters and the spectrum after run().
    bool callRendered_ = false;
    /// The modulated global values onModCell computed for render()'s targets (normalized).
    float callModInputGain_ = 0.5f;
    float callModOutputGain_ = 0.5f;
    float callModGlobalMix_ = 1.0f;
    /// Level meters of the call, accumulated by render() and published after run().
    std::array<float, 2> callInPeak_{};
    std::array<float, 2> callInSumSq_{};
    std::array<float, 2> callPreClipPeak_{};
    /// Bands whose morph nodes changed in the delivered values: pushed once each in onParamsDelivered (D-006).
    std::array<bool, kMaxBands> morphNodesDirty_{};

    // ==========================================================================
    // Spectrum Analyzer DataExchange (audio -> UI data transfer)
    // ==========================================================================

    /// @brief DataExchange handler for sending audio samples to controller
    std::unique_ptr<Steinberg::Vst::DataExchangeHandler> dataExchange_;

    /// @brief The thread that connected the components: the host's main thread. The
    /// DataExchange queue is opened and closed only there (IDataExchangeHandler allows
    /// no other thread, and the SDK fallback drains the queue from a timer bound to the
    /// opening thread, which never fires on a thread without a message loop). A
    /// setActive on any other thread leaves the queue as it is.
    std::thread::id dataExchangeThread_{};

    /// @brief Pre-allocated buffer for building SpectrumBlock on audio thread
    SpectrumBlock spectrumBlockBuffer_{};

    /// @brief Throttle spectrum sends to ~30Hz to avoid queue overflow
    int spectrumSendIntervalSamples_ = 0;
    int spectrumSendAccumulatorSamples_ = 0;

    /// @brief Latest kSpectrumBlockMaxSamples mono samples, written every block, so
    /// a throttled send carries contiguous audio (D-133)
    static_assert((kSpectrumBlockMaxSamples & (kSpectrumBlockMaxSamples - 1u)) == 0u);
    static constexpr uint32_t kSpectrumRingMask = kSpectrumBlockMaxSamples - 1u;
    std::array<float, kSpectrumBlockMaxSamples> spectrumInputRing_{};
    std::array<float, kSpectrumBlockMaxSamples> spectrumOutputRing_{};
    uint32_t spectrumRingWritePos_ = 0;
    uint32_t spectrumRingFilled_ = 0;

    /// @brief Level meters accumulated since the last send (meter_window.h)
    MeterAccumulator meterAccum_{};
    static_assert(kMeterBands == kMaxBands);

    // ==========================================================================
    // SharedDisplayBridge (Tier 3 fallback for hosts without DataExchange)
    // ==========================================================================

    uint64_t instanceId_ = 0;
    Krate::DSP::SpectrumFIFO<8192> sharedInputFIFO_;
    Krate::DSP::SpectrumFIFO<8192> sharedOutputFIFO_;
    std::atomic<float> sharedSampleRate_{0.0f};
    /// @brief Level-meter windows for Tier 3 (published at each send point)
    SharedMeters sharedMeters_;
    /// @brief Modulation offsets for Tier 3's mod rings (published at each send point)
    std::array<std::atomic<float>, kSpectrumBlockModOffsets> sharedModOffsets_{};
    /// @brief Shared display data exposed to controller via SharedDisplayBridge
    SharedDisplay sharedDisplay_{};

    /// @brief Send current audio block to controller via DataExchange
    void sendSpectrumBlock(const float* inputL, const float* inputR,
                           const float* outputL, const float* outputR,
                           Steinberg::int32 numSamples);

    // ==========================================================================
    // State hand-off (D-003): setState never writes live DSP objects while
    // processing is active. It parses the stream into pendingState_ and the next
    // process() applies it. Threading contract: processor_state.cpp, top.
    // ==========================================================================

    /// @brief Slot states of pendingState_ (values of pendingSlot_)
    static constexpr int kSlotIdle = 0;      ///< nothing pending
    static constexpr int kSlotWriting = 1;   ///< a host-thread call owns pendingState_
    static constexpr int kSlotReady = 2;     ///< published, not yet applied
    static constexpr int kSlotApplying = 3;  ///< being applied (audio thread, or processing stopped)

    ComponentState pendingState_{};
    std::atomic<int> pendingSlot_{kSlotIdle};

    /// @brief True between setActive(true) and setActive(false): process() may run,
    /// so setState defers. Written and read on the host's UI thread.
    std::atomic<bool> active_{false};

    /// @brief Serialises setActive, setupProcessing, setState and getState (all
    /// non-realtime; never taken by process()). Some hosts call setActive or
    /// setupProcessing on their audio thread while setState runs on the main thread:
    /// without it setState could read "inactive", then go on writing the live DSP
    /// objects after setActive(true) returned and process() began, or write them while
    /// setupProcessing rebuilt them; getState could save a load half-applied.
    std::mutex lifecycleMutex_;

    /// @brief Live state -> snapshot (host thread; the reads getState always made)
    void captureState(ComponentState& s) const noexcept;

    /// @brief setState's whole load: readComponentState (the one reader), hand-off,
    /// apply. A host load adopts the state's instance ID (@p adoptInstanceId); a
    /// preset-browser load keeps this processor's own, since a preset names no
    /// instance and the controller stays linked to this processor's display by it.
    Steinberg::tresult loadState(Steinberg::IBStream* state, bool adoptInstanceId);

    /// @brief Take pendingSlot_ for a host-thread call (yields while it is being
    /// applied). @return the state it held: kSlotIdle or kSlotReady.
    int acquireStateSlot() noexcept;

    /// @brief Apply a published pendingState_ if there is one. Audio thread at the
    /// top of process(); setActive / setupProcessing while processing is stopped.
    void consumePendingState() noexcept;

    /// @brief pendingState_ -> live DSP objects. Allocation-free and lock-free.
    void applyPendingState() noexcept;
};

} // namespace Disrumpo
