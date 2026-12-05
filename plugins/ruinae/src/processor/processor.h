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
// Ruinae is a SYNTHESIZER (Instrument):
// - Stereo sidechain aux input (EnvFollower / PitchFollower / Transient analysis)
// - MIDI event input bus
// - Stereo audio output bus
// ==============================================================================

#include "engine/ruinae_engine.h"
#include "parameters/global_params.h"
#include "parameters/osc_a_params.h"
#include "parameters/osc_b_params.h"
#include "parameters/mixer_params.h"
#include "parameters/filter_params.h"
#include "parameters/distortion_params.h"
#include "parameters/trance_gate_params.h"
#include "parameters/amp_env_params.h"
#include "parameters/filter_env_params.h"
#include "parameters/mod_env_params.h"
#include "parameters/lfo1_params.h"
#include "parameters/lfo2_params.h"
#include "parameters/chaos_mod_params.h"
#include "parameters/mod_matrix_params.h"
#include "parameters/global_filter_params.h"
#include "parameters/delay_params.h"
#include "parameters/reverb_params.h"
#include "parameters/phaser_params.h"
#include "parameters/flanger_params.h"
#include "parameters/chorus_params.h"
#include "parameters/harmonizer_params.h"
#include "parameters/mono_mode_params.h"
#include "parameters/macro_params.h"
#include "parameters/rungler_params.h"
#include "parameters/settings_params.h"
#include "parameters/env_follower_params.h"
#include "parameters/sample_hold_params.h"
#include "parameters/random_params.h"
#include "parameters/pitch_follower_params.h"
#include "parameters/transient_params.h"
#include "parameters/voice_lfo_params.h"
#include "parameters/arpeggiator_params.h"
#include "parameters/state_prefix_validator.h"
#include "parameters/state_packs.h"

#include <krate/dsp/core/block_context.h>
#include <krate/dsp/core/control_clock.h>
#include <krate/dsp/processors/arpeggiator_core.h>

#include "processor/block_slicer.h"
#include "processor/process_bus.h"

#include "ui/mod_matrix_types.h"

#include "public.sdk/source/vst/vstaudioeffect.h"
#include "public.sdk/source/vst/utility/rttransfer.h"
#include "pluginterfaces/vst/ivstmessage.h"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace Ruinae {

/// What the audio thread needs from a preset load, handed over by RTTransferT.
/// The stream was already parsed into the parameter atomics on the message
/// thread (Processor::loadStateBytes); the audio thread only resets (R-197).
struct PresetSnapshot {
    bool arpOnly{false};  ///< an "Arp" browser preset: only the arp was replaced
};

// ==============================================================================
// VoiceRouteTable — the 16 voice routes, published as one snapshot (R-007)
// ==============================================================================
// notify() and setState() (message thread) write the routes while process()
// (audio thread) reads them. A sequence counter guards the whole table: a
// writer makes it odd, stores the fields and makes it even again; a reader
// that sees it odd or changed discards what it read. Per-field atomics alone
// let process() apply a new destination with the old amount. The fields stay
// atomic, so a discarded racing read is not a data race either.

class VoiceRouteTable {
public:
    using Routes = std::array<Krate::Plugins::VoiceModRoute, Krate::Plugins::kMaxVoiceRoutes>;

    /// Reads the audio thread attempts per block before it keeps the routes it
    /// applied last block.
    static constexpr int kReadTries = 3;

    /// Replace one slot (message thread).
    void store(size_t slot, const Krate::Plugins::VoiceModRoute& route) noexcept {
        const uint32_t odd = beginWrite();
        slots_[slot].store(route);
        endWrite(odd);
    }

    /// Replace every slot at once (message thread).
    void storeAll(const Routes& routes) noexcept {
        const uint32_t odd = beginWrite();
        for (size_t i = 0; i < routes.size(); ++i) slots_[i].store(routes[i]);
        endWrite(odd);
    }

    /// Audio thread: at most kReadTries reads, never waits. On success `out`
    /// holds one consistent table; on failure it is left untouched.
    bool tryLoadAll(Routes& out) const noexcept {
        for (int t = 0; t < kReadTries; ++t)
            if (readOnce(out)) return true;
        return false;
    }

    /// Message thread: retries until it reads a consistent table (a writer
    /// never stops between beginWrite and endWrite).
    [[nodiscard]] Routes loadAll() const noexcept {
        Routes routes{};
        while (!readOnce(routes)) {}
        return routes;
    }

private:
    struct Slot {
        std::atomic<uint8_t> source{0};
        std::atomic<uint8_t> destination{0};
        std::atomic<float> amount{0.0f};
        std::atomic<uint8_t> curve{0};
        std::atomic<float> smoothMs{0.0f};
        std::atomic<uint8_t> scale{2};
        std::atomic<uint8_t> bypass{0};
        std::atomic<uint8_t> active{0};

        void store(const Krate::Plugins::VoiceModRoute& r) noexcept {
            source.store(r.source, std::memory_order_relaxed);
            destination.store(r.destination, std::memory_order_relaxed);
            amount.store(r.amount, std::memory_order_relaxed);
            curve.store(r.curve, std::memory_order_relaxed);
            smoothMs.store(r.smoothMs, std::memory_order_relaxed);
            scale.store(r.scale, std::memory_order_relaxed);
            bypass.store(r.bypass, std::memory_order_relaxed);
            active.store(r.active, std::memory_order_relaxed);
        }

        [[nodiscard]] Krate::Plugins::VoiceModRoute load() const noexcept {
            Krate::Plugins::VoiceModRoute r;
            r.source = source.load(std::memory_order_relaxed);
            r.destination = destination.load(std::memory_order_relaxed);
            r.amount = amount.load(std::memory_order_relaxed);
            r.curve = curve.load(std::memory_order_relaxed);
            r.smoothMs = smoothMs.load(std::memory_order_relaxed);
            r.scale = scale.load(std::memory_order_relaxed);
            r.bypass = bypass.load(std::memory_order_relaxed);
            r.active = active.load(std::memory_order_relaxed);
            return r;
        }
    };

    /// Take the counter from even to odd; a second writer waits its turn.
    uint32_t beginWrite() noexcept {
        uint32_t s = seq_.load(std::memory_order_relaxed);
        while ((s & 1u) != 0
               || !seq_.compare_exchange_weak(s, s + 1u, std::memory_order_acquire,
                                              std::memory_order_relaxed))
            s = seq_.load(std::memory_order_relaxed);
        // The field stores below must not become visible before the odd count.
        std::atomic_thread_fence(std::memory_order_release);
        return s + 1u;
    }

    void endWrite(uint32_t odd) noexcept { seq_.store(odd + 1u, std::memory_order_release); }

    bool readOnce(Routes& out) const noexcept {
        const uint32_t before = seq_.load(std::memory_order_acquire);
        if ((before & 1u) != 0) return false;
        Routes routes;
        for (size_t i = 0; i < routes.size(); ++i) routes[i] = slots_[i].load();
        // The field loads above must complete before the counter is re-read.
        std::atomic_thread_fence(std::memory_order_acquire);
        if (seq_.load(std::memory_order_relaxed) != before) return false;
        out = routes;
        return true;
    }

    std::atomic<uint32_t> seq_{0};
    std::array<Slot, Krate::Plugins::kMaxVoiceRoutes> slots_{};
};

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

    Steinberg::tresult PLUGIN_API initialize(FUnknown* context) override;
    Steinberg::tresult PLUGIN_API terminate() override;

    // ===========================================================================
    // IAudioProcessor
    // ===========================================================================

    Steinberg::tresult PLUGIN_API setupProcessing(
        Steinberg::Vst::ProcessSetup& setup) override;

    Steinberg::tresult PLUGIN_API setActive(Steinberg::TBool state) override;

    Steinberg::tresult PLUGIN_API process(
        Steinberg::Vst::ProcessData& data) override;

    Steinberg::tresult PLUGIN_API setBusArrangements(
        Steinberg::Vst::SpeakerArrangement* inputs, Steinberg::int32 numIns,
        Steinberg::Vst::SpeakerArrangement* outputs, Steinberg::int32 numOuts) override;

    /// kInfiniteTail with reverb Freeze or a delay at feedback >= 1; otherwise
    /// release + delay + reverb decay, in samples (R-190).
    Steinberg::uint32 PLUGIN_API getTailSamples() override;

    // ===========================================================================
    // IComponent
    // ===========================================================================

    Steinberg::tresult PLUGIN_API getState(Steinberg::IBStream* state) override;
    Steinberg::tresult PLUGIN_API setState(Steinberg::IBStream* state) override;

    // ===========================================================================
    // IMessage (Voice Route Communication, T085-T086)
    // ===========================================================================

    /// Receive messages from controller (VoiceModRouteUpdate, the shared preset state messages)
    Steinberg::tresult PLUGIN_API notify(
        Steinberg::Vst::IMessage* message) override;

    // ===========================================================================
    // Factory
    // ===========================================================================

    // --- MIDI Event Dispatcher Callbacks ---
    // Used by Krate::Plugins::dispatchMidiEvents (midi_event_dispatcher.h)
    void onNoteOn(int16_t pitch, float velocity);
    void onNoteOff(int16_t pitch);

    // --- MPE Callbacks (noteId-aware) ---
    void onNoteOn(int16_t pitch, float velocity, int32_t noteId);
    void onNoteOff(int16_t pitch, int32_t noteId);
    void onNoteExpression(int32_t noteId, uint32_t typeId, double value);
    void onPitchBend(float bipolar);

    // ---------------------------------------------------------------------------
    // Block-rate adoption step 1 (T3.15, specs/block-rate-audit/shared-design.md
    // 2.4 and section 4): the Krate::Plugins::HostBlockSlicer HANDLER. process()
    // hands every call to slicer_->run(data, *this), which reads the parameter
    // queues and the event list and calls these members. PUBLIC on purpose:
    // block_slicer.h detects the optional members (onCallStart) with concepts,
    // and a concept sees public members only. AUDIO THREAD ONLY.
    // ---------------------------------------------------------------------------

    /// The slice cap (design 2.4): a constant, a multiple of 512, never the host's
    /// declared maximum. The engine and the arp are prepared to it.
    static constexpr std::size_t kMaxSliceSamples = 2048;
    /// At least the parameters the controller registers: one queue per ID at most
    /// (slicer_wiring_test.cpp checks the count).
    static constexpr std::size_t kMaxParamQueues = 1024;

    /// Real policies (step 3, T3.20): the MIDI-mapped pitch bend, aftertouch and
    /// mod wheel Controller (each point a step, delivered at the engine's next
    /// modulation cell, R-006 / R-030) and the filter cutoff Controller too (the
    /// fine tick, ruling "T3.20 (2)"); the shared arp IDs by arpAutomationPolicy
    /// (design 2.7, Dice Trigger); every other ID Discrete when its registration
    /// has stepCount > 0, else Continuous (design 5.1). No ID is BlockStart.
    [[nodiscard]] static Krate::Plugins::AutomationPolicy policyOf(Steinberg::Vst::ParamID id) noexcept;
    /// One delivered value (finite, clamped to [0, 1]) into its pack, or, for the
    /// three controller IDs, into the engine at once.
    void onParam(Steinberg::Vst::ParamID paramId, double value, Krate::Plugins::AutomationPolicy policy) noexcept;
    /// Where values were delivered (or after a push request): a Dice point rolls,
    /// every parameter is applied to the engine and the arp operating-mode change
    /// takes effect at `offset` (step 2, T3.19).
    void onParamsDelivered(std::size_t offset) noexcept;
    /// Migration only (deleted by T7.1): empty since step 2 (T3.19) moved
    /// Processor::process:transport onto the delivery point and the slices.
    void onCallStart(std::size_t total, const Krate::DSP::BlockContext& ctx) noexcept;
    /// One host event at the slice start at or after its offset (the event's own
    /// sample for a note): the shared dispatcher hands it to the callbacks below,
    /// which act at once (notes) or store (controller data, R-006).
    void onEvent(const Steinberg::Vst::Event& event) noexcept;
    /// Note expression, poly pressure and legacy MIDI CC never cut the render by
    /// themselves (R-006): the expression and the legacy bend are stored.
    [[nodiscard]] static bool cutsRender(const Steinberg::Vst::Event& event) noexcept;
    /// The events Ruinae does nothing with (T3.44): note expression of a type
    /// other than Volume, Tuning and Brightness (R-036), poly pressure, and a
    /// legacy MIDI CC other than pitch bend. Never placed, never a cut.
    [[nodiscard]] static bool ignoresEvent(const Steinberg::Vst::Event& event) noexcept;
    /// The engine's 64-sample modulation cell tick: the stored controller data
    /// applies here (BR-034), then, while the arp runs and a global route targets
    /// an arp destination, the arp's modulated values of the cell the engine just
    /// finished (BR-175, T3.21).
    void onControlTick(std::size_t offset) noexcept;
    /// While stored controller data waits, or while the arp runs with a route to
    /// an arp destination, the next controller tick is a cut.
    [[nodiscard]] bool wantsControlTick() const noexcept {
        return storedExpressionCount_ > 0 || storedBendPending_ || (callArpOpMode_ != kArpOff && arpModRouted_);
    }
    /// One slice [offset, offset + n) of the call: with the arp running, the arp
    /// over the slice and the engine sub-sliced at its events (renderAtItems);
    /// otherwise the engine over the slice.
    void render(std::size_t offset, std::size_t n, const Krate::DSP::BlockContext& ctx) noexcept;

    static FUnknown* createInstance(void*) {
        return static_cast<Steinberg::Vst::IAudioProcessor*>(new Processor());
    }

    /// Test hook: voices the engine still holds (gated or releasing).
    [[nodiscard]] uint32_t engineActiveVoiceCountForTest() const noexcept {
        return engine_.getActiveVoiceCount();
    }

    /// Test hook: engine processBlock calls so far (one per render segment).
    [[nodiscard]] uint64_t engineRenderCallsForTest() const noexcept { return engineRenderCalls_; }

protected:
    // ==========================================================================
    // Parameter Handling
    // ==========================================================================

    /// Outside process() only (tests, fixture generators): the last point of each
    /// queue (the shared lastPointOf) into onParam. process() never calls it: there
    /// the shared slicer reads the queues.
    void processParameterChanges(Steinberg::Vst::IParameterChanges* changes);

    // --- Sample-accurate note timing ---
    // Host events reach the processor at their own sample through the shared
    // slicer (a note cuts the render there, onEvent). Controller data from events
    // (expression, legacy pitch bend) is stored and applies at the engine's next
    // 64-sample modulation cell tick (onControlTick) or before the next host note
    // event, so it never splits a segment by itself (R-006); the MIDI-mapped bend,
    // aftertouch and mod wheel parameters reach the engine at the same tick
    // through the slicer's Controller policy. The arp's output notes apply at
    // their own sample: the engine renders each slice sub-sliced at them (the
    // shared renderAtItems, renderArpSlice).
    /// Render the engine over the call's samples [start, start + length) into
    /// the call's output (nothing without a usable output). The BlockContext is
    /// the shared transport's at `start`.
    void renderEngineRange(size_t start, size_t length) noexcept;
    /// Roll the Dice once if a trigger is pending (FR-036).
    void consumeDiceTrigger() noexcept;

    /// Run the arp core over the slice [offset, offset + arpCtx.blockSize) of the
    /// call (its host keys were applied at the slice start, onEvent) and render
    /// the engine over it, sub-sliced at the arp's events (renderAtItems), each
    /// event applied at its own sample (applyArpEvent). Each core call's context
    /// is the shared transport's at its start, with the arp's own isPlaying and,
    /// without a host position, its free-running position (arpCtx at the slice
    /// start). Whenever the core's span fills (it reports fewer samples consumed
    /// than the slice holds) the slice continues from there with a fresh span, so
    /// no event and no time is lost (BR-030). `hostSync` re-aligns the step clock
    /// to the slice's musical position.
    void renderArpSlice(size_t offset, const Krate::DSP::BlockContext& arpCtx, bool hostSync, bool dispatchNotes,
                        bool modSource) noexcept;
    /// One arp event arpEvents_[index] of a core call that returned `count`
    /// events, at sample `at` of the process() call (FR-007): engine notes and
    /// MIDI out in the modes that dispatch notes, the Arp Pitch source (External0)
    /// at a NoteOn in the Mod modes (BR-029), the skip flag.
    void applyArpEvent(size_t index, size_t count, Steinberg::int32 at, bool dispatchNotes, bool modSource,
                       bool midiOut) noexcept;

    void applyParamsToEngine();

    /// The per-ID pack routing of one normalized value, without engine side
    /// effects: onParam for this processor's packs, getState for a scratch copy
    /// that takes the values still waiting for their delivery tick (T3.20).
    /// Defined in processor_params.cpp (instantiated there for the Processor and
    /// ScratchStatePacks).
    template <typename Packs>
    static void routeParamToPacks(Packs& packs, ArpeggiatorParams& arp, Steinberg::Vst::ParamID paramId,
                                  double value) noexcept;

    /// Stored controller data from events (BR-034, R-006): the latest value per
    /// (noteId, type) of the expressions the engine uses, and the latest legacy
    /// pitch bend. Applied at the controller tick, before a host note event, or
    /// at once after a host note event at the same sample (onEvent).
    struct StoredExpression {
        int32_t noteId{-1};
        uint32_t typeId{0};
        double value{0.0};
    };
    static constexpr size_t kMaxStoredExpressions = 256;
    void storeExpression(int32_t noteId, uint32_t typeId, double value) noexcept;
    void applyStoredControllerData() noexcept;

    // applyParamsToEngine() is split into one helper per parameter section,
    // mirroring the handle*ParamChange split on the other side. They are called
    // in a fixed order -- see the definition in processor_params.cpp.
    void applyVoiceAndOscParams();
    void applyFilterParams();
    void applyDistortionParams();
    void applyTranceGateParams();
    void applyEnvelopeParams();
    void applyModSourceParams();
    void applyModRoutingParams();
    void applyGlobalFilterAndFxEnableParams();
    void applyDelayParams();
    void applyReverbParams();
    void applyModulationEffectParams();
    void applyHarmonizerParams();
    void applyAuxModSourceParams();
    void applyArpParams();
    /// The values computed from the host tempo (synced delay time, synced Sample &
    /// Hold and Random rates): from applyParamsToEngine with the cached tempo and
    /// from render() when the transport's tempo changes (T3.19).
    void applyTempoDependentParams(double bpm);
    /// The arp destinations of the global modulation (rate, gate, octave, swing,
    /// spice) while the arp runs: where parameters are delivered, and at every
    /// controller tick while a global route targets an arp destination (T3.21).
    void applyArpModOffsets();

    // ==========================================================================
    // Pre-allocated IMessages (accessible to test subclass)
    // ==========================================================================

    /// Pre-allocated message for voice route state sync (Issue 1)
    Steinberg::IPtr<Steinberg::Vst::IMessage> voiceRouteSyncMsg_;

    /// Read-only engine access for tests that need to assert on DSP state
    /// rather than infer it from rendered audio.
    [[nodiscard]] const Krate::DSP::RuinaeEngine& engine() const noexcept { return engine_; }

private:
    // ==========================================================================
    // Processing State
    // ==========================================================================

    double sampleRate_ = 44100.0;
    /// Last valid host tempo. Atomic because getTailSamples() may run on any thread.
    std::atomic<double> tempoBPM_{120.0};

    // ==========================================================================
    // Parameter Packs (atomic for thread-safe access)
    // ==========================================================================

    GlobalParams globalParams_;
    OscAParams oscAParams_;
    OscBParams oscBParams_;
    MixerParams mixerParams_;
    RuinaeFilterParams filterParams_;
    RuinaeDistortionParams distortionParams_;
    RuinaeTranceGateParams tranceGateParams_;
    AmpEnvParams ampEnvParams_;
    FilterEnvParams filterEnvParams_;
    ModEnvParams modEnvParams_;
    LFO1Params lfo1Params_;
    LFO2Params lfo2Params_;
    ChaosModParams chaosModParams_;
    ModMatrixParams modMatrixParams_;
    GlobalFilterParams globalFilterParams_;
    // FX Enable (1500-1502)
    std::atomic<bool> delayEnabled_{false};
    std::atomic<bool> reverbEnabled_{false};
    std::atomic<int> modulationType_{0};  // ModulationType: 0=None, 1=Phaser, 2=Flanger, 3=Chorus
    std::atomic<bool> harmonizerEnabled_{false};

    RuinaeDelayParams delayParams_;
    RuinaeReverbParams reverbParams_;
    RuinaePhaserParams phaserParams_;
    RuinaeFlangerParams flangerParams_;
    RuinaeChorusParams chorusParams_;
    RuinaeHarmonizerParams harmonizerParams_;
    MonoModeParams monoModeParams_;
    MacroParams macroParams_;
    RunglerParams runglerParams_;
    SettingsParams settingsParams_;
    EnvFollowerParams envFollowerParams_;
    SampleHoldParams sampleHoldParams_;
    RandomParams randomParams_;
    PitchFollowerParams pitchFollowerParams_;
    TransientParams transientParams_;
    VoiceLfoParams voiceLfoParams_;
    ArpeggiatorParams arpParams_;

    // ==========================================================================
    // Arpeggiator Engine (FR-010)
    // ==========================================================================

    Krate::DSP::ArpeggiatorCore arpCore_;
    std::array<Krate::DSP::ArpEvent, 128> arpEvents_{};
    std::array<bool, 128> slideBatchNotes_{};  ///< the pitches of the Slide batch being applied
    /// A global route targets an arp destination (applyModRoutingParams): the
    /// running arp reads its offsets at every controller tick.
    bool arpModRouted_ = false;
    uint64_t engineRenderCalls_ = 0;    ///< engine_.processBlock calls (test hook)

    // Stored controller data (BR-034): applied at the engine's modulation cell tick.
    std::array<StoredExpression, kMaxStoredExpressions> storedExpressions_{};
    size_t storedExpressionCount_ = 0;
    float storedBend_ = 0.0f;
    bool storedBendPending_ = false;
    static constexpr size_t kNoPosition = static_cast<size_t>(-1);
    size_t slicePos_ = 0;                  ///< the current slice start (events arrive here)
    size_t noteEventPos_ = kNoPosition;    ///< where a host note event was applied in this call

    // --- Block-rate adoption step 1 (T3.15): the shared slicer's state ---------
    using Slicer = Krate::Plugins::HostBlockSlicer<kMaxParamQueues>;
    /// On the heap, built with the object: the slicer is a few hundred KiB and
    /// tests construct the Processor on the stack.
    std::unique_ptr<Slicer> slicer_ = std::make_unique<Slicer>();
    /// The reference cell (design 2.9), advanced by the slicer: the Continuous
    /// values are delivered at its ticks. The controller tick is the engine's
    /// own 64-sample modulation grid (RuinaeEngine::modCellClock()), advanced by
    /// the engine and only read by the slicer.
    Krate::DSP::ControlClock cellClock_;
    /// The call being processed (set in process() around slicer_->run()).
    Steinberg::Vst::ProcessData* callData_ = nullptr;
    Krate::Plugins::StereoOut out_{};    ///< the call's main output (resolveMainOut)
    size_t callTotal_ = 0;               ///< the call's samples (0: a zero-length call)
    bool callRenders_ = false;           ///< valid output and samples: the engine renders
    int callArpOpMode_ = kArpOff;        ///< the arp operating mode applied last (onParamsDelivered)
    double lastAppliedTempo_ = -1.0;     ///< the tempo applyTempoDependentParams used last (T3.19)
    bool callArpSkipped_ = false;        ///< a routed arp event of this call was a skip (published at its last slice)
    const float* sidechainL_ = nullptr;  ///< the call's sidechain (render at its first slice)
    const float* sidechainR_ = nullptr;
    // The mod wheel (kMidiModWheelId) drives Macro 1. The last writer wins: the
    // wheel holds Macro 1 until the Macro 1 knob changes or a full reset
    // (activation, preset load) hands it back to the knob (R-042).
    float modWheelValue_ = 0.0f;
    bool modWheelOwnsMacro1_ = false;
    float lastSidechainActive_ = -1.0f;  ///< Tracks sidechain state for output param changes
    bool hostSupportsTransport_{false}; ///< True once host reports kPlaying
    /// The arp's transport position when the host gives no musical time, or the
    /// transport is stopped (R-068, BR-139): samples since activation or since
    /// the arp started running, advanced by each slice the arp runs.
    int64_t arpFreeRunSamples_{0};

    // Previous arp param values -- only call setters that reset internal state
    // (step index, swing counter) when the value actually changes.
    Krate::DSP::ArpMode prevArpMode_{Krate::DSP::ArpMode::Up};
    int prevArpOctaveRange_{1};
    Krate::DSP::OctaveMode prevArpOctaveMode_{Krate::DSP::OctaveMode::Sequential};
    int prevArpNoteValue_{10};  // kNoteValueDefaultIndex
    Krate::DSP::LatchMode prevArpLatchMode_{Krate::DSP::LatchMode::Off};
    Krate::DSP::ArpRetriggerMode prevArpRetrigger_{Krate::DSP::ArpRetriggerMode::Off};

    // Note ownership (R-029, R-064, R-065). A note-off goes wherever its
    // note-on went, whatever the operating mode is by then. Open-note counts
    // per pitch, so two notes on one pitch (MPE) each get their note-off.
    std::array<uint8_t, 128> engineDirectOpen_{};  ///< host notes queued straight to the engine
    std::array<uint8_t, 128> arpCoreKeysOpen_{};   ///< host notes fed to arpCore_
    std::array<uint8_t, 128> arpEngineOpen_{};     ///< arp NoteOns queued to the engine
    std::array<uint8_t, 128> arpMidiOutOpen_{};    ///< arp NoteOns added to the MIDI output
    int prevArpOpMode_{kArpOff};  ///< operating mode of the previous block
    /// The arp core was reset (setupProcessing, setActive(true), preset load)
    /// and forgot the notes it put on the MIDI output; the next process() with
    /// an output list sends their NoteOffs from arpMidiOutOpen_ (R-070, R-136).
    bool pendingArpMidiOutFlush_{false};

    /// Release every arp note still open on the engine and the MIDI output, at
    /// `offset`, and zero both ledgers. With `out` null the MIDI-out ledger is
    /// kept for a later flush.
    void flushArpLedger(Steinberg::Vst::IEventList* out, Steinberg::int32 offset) noexcept;

    /// Route one NoteOn of an arp Slide step (R-028, R-113) at sample `at`: the
    /// step is the run of legato NoteOns around arpEvents_[index] (of `count`).
    /// Each goes to the engine as a legato note of one batch and to the MIDI
    /// output; at the batch's last NoteOn every arp note still open that is not
    /// in the batch is released on both sinks, and External0 takes its pitch.
    void routeArpSlideBatch(size_t index, size_t count, Steinberg::int32 at, bool midiOut, bool modSource) noexcept;

    // ==========================================================================
    // DSP Engine
    // ==========================================================================

    Krate::DSP::RuinaeEngine engine_;

    // ==========================================================================
    // Scratch Buffers (pre-allocated in setupProcessing)
    // ==========================================================================


    // ==========================================================================
    // Display data for the controller (R-005)
    // ==========================================================================

    /// Write the trance-gate step, transport flag, envelope playback state of the
    /// most recently triggered voice and the modulated morph X/Y as output
    /// parameters (kTranceGatePlaybackStepId ... kMorphPadModYId). Audio thread,
    /// once per rendered block. `playing`: the shared transport's kPlaying.
    void publishDisplayData(Steinberg::Vst::IParameterChanges& out, bool playing);


    // ==========================================================================
    // Voice Route State (communicated via IMessage, T085-T086)
    // ==========================================================================
    // Written by notify() and setState() (message thread), read by process()
    // (audio thread) as one snapshot. See VoiceRouteTable above.

    VoiceRouteTable voiceRoutes_;

    /// The routes applied last block (audio thread only): kept when a block's
    /// read of voiceRoutes_ races a write (R-007).
    VoiceRouteTable::Routes appliedVoiceRoutes_{};

    /// Send authoritative voice route state to controller
    void sendVoiceModRouteState();

    // ==========================================================================
    // Arp Skip Highlight State (Phase 11c - FR-012, R-069)
    // ==========================================================================

    /// Whether the editor is open (gating the skip-highlight output parameters)
    std::atomic<bool> editorOpen_{false};

    /// Counts published skips; its low two bits go into kArpSkipLane*Id so a
    /// repeated step still changes the parameter value (audio thread only)
    uint32_t skipPublishSeq_{0};

    // ==========================================================================
    // Crash-Proof Preset Loading (RTTransferT)
    // ==========================================================================

    /// Lock-free triple-buffer handing a preset load to the audio thread
    Steinberg::Vst::RTTransferT<PresetSnapshot> stateTransfer_;

    /// setState's stream reading, shared with the arp-only preset load (the
    /// shared KratePresetLoadState with kPresetLoadArpOnlyKind)
    Steinberg::tresult loadStateStream(Steinberg::IBStream* state, bool arpOnly);

    /// The one preset-load path (R-196): setState and the controller's preset
    /// load (KratePresetLoadState) both reach it. Parses a whole component state
    /// into the parameter atomics and the voice routes, then hands the reset to
    /// the audio thread. With `arpOnly` only the arp pack is stored; the rest
    /// is parsed into scratch and dropped. Message thread only (allocates).
    Steinberg::tresult loadStateBytes(std::vector<char> bytes, bool arpOnly);

    /// The one reader (parameters/component_state.h) stores into this processor's packs
    template <typename Packs>
    friend bool readComponentStateFields(Packs& packs, ArpeggiatorParams& arp,
                                         Steinberg::IBStreamer& streamer, Steinberg::int32 version);

    /// Reads the required prefix into this processor's packs (R-076)
    template <typename Packs>
    friend bool readRequiredStatePrefix(Packs& packs, Steinberg::IBStreamer& streamer,
                                        Steinberg::int32 version);

    /// Writes this processor's packs (getState)
    template <typename Packs>
    friend void writeStatePacks(const Packs& packs, const ArpeggiatorParams& arp,
                                Steinberg::IBStreamer& streamer);

    /// Apply a preset load on the audio thread: resets only, no stream (R-197)
    void applyPresetSnapshot(const PresetSnapshot& snapshot);

    /// Drop what is playing (R-198): with `engineToo` the engine and the arp
    /// (activation, full preset load), otherwise the arp alone (arp-only
    /// preset load). The arp's MIDI-out notes are sent their NoteOffs by the
    /// next process() with an output list.
    void resetPlayingState(bool engineToo) noexcept;
};

} // namespace Ruinae
