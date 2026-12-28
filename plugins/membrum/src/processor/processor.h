#pragma once

// ==============================================================================
// Membrum Processor -- Phase 5
// ==============================================================================
// Cross-pad coupling (fix plan T4.1) is a receiver model: every pad the
// category matrix routes to rings at its OWN resting modes when other pads
// sound (PadReceiverBank, dsp/pad_receivers.h; Fletcher & Rossing §18.10,
// §18.13). Per-pad pre-pan voice outputs -> matrix -> receivers (a snare
// adds wire buzz) -> delay -> energy limiter -> add to L/R at each receiving
// pad's pan. Global Coupling, Snare Buzz, Tom Resonance, Coupling Delay
// (270-273) and the per-pad Coupling Amount set it.
// ==============================================================================

#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "public.sdk/source/vst/vstaudioeffect.h"

#include "dsp/drum_voice.h"
#include "dsp/pad_config.h"
#include "dsp/pad_category.h"
#include "dsp/coupling_matrix.h"
#include "dsp/pad_glow_publisher.h"
#include "dsp/pad_receivers.h"
#include "processor/coupling_energy_limiter.h"
#include "voice_pool/voice_pool.h"

// plugins/shared: the host-block slicer (block-rate design 2.4) and the bus view (2.6)
#include "processor/block_slicer.h"

#include <krate/dsp/core/block_context.h>
#include <krate/dsp/core/control_clock.h>
#include <krate/dsp/primitives/delay_line.h>
#include <krate/dsp/processors/true_peak_limiter.h>

#include "state/state_codec.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

// Forward-declare DataExchangeHandler so processor.h stays cheap to include.
namespace Steinberg::Vst { class DataExchangeHandler; }

namespace Membrum {

class Processor : public Steinberg::Vst::AudioEffect
{
public:
    Processor();
    ~Processor() override;

    static Steinberg::FUnknown* createInstance(void*)
    {
        return static_cast<Steinberg::Vst::IAudioProcessor*>(new Processor());
    }

    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override;
    Steinberg::tresult PLUGIN_API process(Steinberg::Vst::ProcessData& data) override;
    Steinberg::tresult PLUGIN_API setState(Steinberg::IBStream* state) override;
    Steinberg::tresult PLUGIN_API getState(Steinberg::IBStream* state) override;

    Steinberg::tresult PLUGIN_API activateBus(Steinberg::Vst::MediaType type,
                                              Steinberg::Vst::BusDirection dir,
                                              Steinberg::int32 index,
                                              Steinberg::TBool state) override;
    Steinberg::tresult PLUGIN_API setBusArrangements(
        Steinberg::Vst::SpeakerArrangement* inputs, Steinberg::int32 numIns,
        Steinberg::Vst::SpeakerArrangement* outputs, Steinberg::int32 numOuts) override;
    Steinberg::tresult PLUGIN_API setupProcessing(Steinberg::Vst::ProcessSetup& setup) override;
    Steinberg::tresult PLUGIN_API setActive(Steinberg::TBool state) override;
    Steinberg::tresult PLUGIN_API setProcessing(Steinberg::TBool state) override;

    /// T4.26 (MB-241): the main-bus limiter's look-ahead, 1 ms at the current
    /// rate (setupProcessing). Every output bus is delayed by it: the main bus
    /// in the limiter, the aux buses by their own delay lines.
    Steinberg::uint32 PLUGIN_API getLatencySamples() override;

    // Voices ring for up to about 35 s (decay clamp 5 s) and the coupling
    // resonators ring after them, so no finite tail is right. Idle detection is
    // the per-block silence flag set in Processor::process (T2.26).
    Steinberg::uint32 PLUGIN_API getTailSamples() override
    {
        return Steinberg::Vst::kInfiniteTail;
    }

    Steinberg::tresult PLUGIN_API connect(Steinberg::Vst::IConnectionPoint* other) override;
    Steinberg::tresult PLUGIN_API disconnect(Steinberg::Vst::IConnectionPoint* other) override;

    // Handles the controller's IMessages: "AuditionPad", "AuditionPadOff" and
    // the shared preset state messages (preset_state_transport.h: getState for
    // a save, the kit- and pad-preset saves and loads as kKitPresetKind /
    // kPadPresetKind). Any other ID goes to AudioEffect::notify.
    Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage* message) override;

    // Test-only accessors (Phase 4)
    VoicePool& voicePoolForTest() noexcept { return voicePool_; }
    const VoicePool& voicePoolForTest() const noexcept { return voicePool_; }
    void setSelectedPadIndexForTest(int idx) noexcept { selectedPadIndex_.store(idx); }
    int selectedPadIndexForTest() const noexcept { return selectedPadIndex_.load(); }
    /// Test only: the kit / pad preset the processor writes for a save
    /// (kKitPresetKind with the UI mode, kPadPresetKind with the pad).
    Steinberg::tresult writeSubPresetForTest(Steinberg::int64 kind, Steinberg::int64 arg, Steinberg::IBStream* out)
    {
        return writeSubPreset(kind, arg, out);
    }

    /// Test-only: a test that wrote pad configs straight through
    /// voicePoolForTest() (behind the audio thread's back) republishes them so
    /// getState sees the write. Call only while no process() call can run.
    void publishPadConfigsForTest() noexcept { publishPadConfigs(); }

    // Test-only accessors (Phase 5: coupling)
    PadReceiverBank& receiversForTest() noexcept { return receivers_; }
    /// Test-only (T4.1): the largest |sample| the coupling return added to
    /// the main bus (after the energy limiter) since the last reset.
    float couplingReturnPeakForTest() const noexcept { return couplingReturnPeak_; }
    void resetCouplingReturnPeakForTest() noexcept { couplingReturnPeak_ = 0.0f; }
    const CouplingMatrix& couplingMatrixForTest() const noexcept { return couplingMatrix_; }
    float energyEnvelopeForTest() const noexcept { return couplingLimiter_.envelope(); }
    float applyEnergyLimiterForTest(float x) noexcept { return couplingLimiter_.process(x); }
    /// Test-only: how many times recomputeCouplingMatrix() has run (MB-075).
    std::uint32_t couplingMatrixRecomputeCountForTest() const noexcept
    {
        return couplingMatrixRecomputeCount_;
    }

    // Test-only accessors (Phase 6: publishers)
    PadGlowPublisher& padGlowPublisherForTest() noexcept { return padGlowPublisher_; }

    /// Test-only (block-rate T3.13): how many times the post-voice stage ran
    /// the bus limiter (one call per rendered slice), and how many times it
    /// reset it (the NaN rail, the end of a kit-switch fade).
    std::uint32_t busLimiterCallsForTest() const noexcept { return busLimiterCalls_; }
    std::uint32_t busLimiterResetsForTest() const noexcept { return busLimiterResets_; }

    // ---- The slicer's handler (block-rate fix plan T3.12, step 1) ----------
    // slicer_.run() calls these from process() (flushPending from
    // setActive(false)); they are public because the slicer detects its
    // handler's members with concepts (block_slicer.h).

    /// T3.14: Discrete for an ID registered with stepCount > 0, Continuous
    /// otherwise (design section 3).
    [[nodiscard]] static Krate::Plugins::AutomationPolicy policyOf(Steinberg::Vst::ParamID id) noexcept;
    /// One parameter value (normalized): the per-pad dispatch to VoicePool,
    /// or the global.
    void onParam(Steinberg::Vst::ParamID paramId, double value, Krate::Plugins::AutomationPolicy policy) noexcept;
    /// After the values delivered at one position: the coupling matrix and
    /// the receivers they changed (applyCouplingChanges).
    void onParamsDelivered(std::size_t offset) noexcept;
    /// A reference-cell tick while wantsCell(): applyCouplingChanges for a
    /// change no delivered value made (a kit load, setupProcessing, the end
    /// of a kit-switch fade).
    void onCell(std::size_t offset) noexcept;
    [[nodiscard]] bool wantsCell() const noexcept;
    /// One MIDI event, at its sample offset.
    void onEvent(const Steinberg::Vst::Event& event) noexcept;
    /// Renders [offset, offset + n) of the host block: the voices, then the
    /// post-voice stage for the same samples (T3.13).
    void render(std::size_t offset, std::size_t n, const Krate::DSP::BlockContext& ctx) noexcept;
    /// Block-rate T4.8 (BR-084): the call offset where the kit fade ends or
    /// the limiter reset falls due (max() when neither is in flight), so a
    /// slice starts on that sample at every block size.
    [[nodiscard]] std::size_t nextCut(std::size_t from) const noexcept;
    /// At that sample, after its events: the fade end arms the limiter reset,
    /// or the due reset runs, when nothing sounds.
    void onCut(std::size_t offset) noexcept;

private:
    /// The coupling matrix when a change dirtied it (MB-075), then the
    /// receivers whose pad, matrix or kit changed (T4.1).
    void applyCouplingChanges() noexcept;
    /// One note event, applied at the current render position (T1.14).
    void applyNoteEvent(const Steinberg::Vst::Event& event);
    /// Applies the queued editor audition events in order (T2.4). A pad-up
    /// for a pad whose pad-down was applied in the same call stays queued
    /// for the next call, so a click shorter than one block still sounds.
    void consumePendingAudition();

    /// The kit getState saves (session fields off): the current pads and
    /// globals, a pending load folded in, the pending Body Trim migration
    /// measured at the current rate (T4.36). getState and the kit- and
    /// pad-preset writers all save from it, so a preset holds exactly what a
    /// project would (state-path-audit T3).
    [[nodiscard]] State::KitSnapshot snapshotForSave();

    /// A kit-preset browser load (kKitPresetKind, R-202): the same parse and
    /// apply as setState, keeping the selected pad (FR-052).
    Steinberg::tresult loadKitPreset(Steinberg::IBStream* stream);

    /// A pad-preset browser load (kPadPresetKind, R-203) into @p pad.
    Steinberg::tresult loadPadPreset(Steinberg::int64 pad, Steinberg::IBStream* stream);

    /// A kit- or pad-preset save (state-path-audit T3): the kit getState saves
    /// with the session fields on and @p arg as the UI mode, or pad @p arg's
    /// sound as a pad preset.
    Steinberg::tresult writeSubPreset(Steinberg::int64 kind, Steinberg::int64 arg, Steinberg::IBStream* out);

    /// Applies a parsed kit: the one apply that setState and a kit-preset
    /// browser load (loadKitPreset, R-202) share. Fades the sounding
    /// voices and the coupling tail out over 5 ms, then flushes the coupling
    /// engine (T2.3); installs every pad and global. Runs only through consumePendingLoad (MB-001): on the audio
    /// thread, or while processing is stopped.
    void applyKitSnapshot(const State::KitSnapshot& kit);

    /// The kit itself, without the audio-state reset: polyphony and stealing,
    /// every pad, the choke table, the selected pad, the globals and master
    /// gain, the pad categories and the coupling matrix. applyKitSnapshot
    /// calls it; initialize installs the default kit through it alone (T2.7,
    /// MB-116), before any DSP is prepared.
    void installKit(const State::KitSnapshot& kit);

    /// Flushes the coupling receivers, the coupling delay and the energy
    /// envelope, then applies the stored Global Coupling (T1.19, MB-067,
    /// MB-115, MB-094). Runs after every coupling prepare, on activation and
    /// on a kit apply, so the stored amount is always the live one.
    void resetCouplingState() noexcept;

    /// T4.1: re-tunes (or disables) the coupling receiver of every pad in
    /// receiverDirtyMask_, from the pad's config with its macro offsets.
    /// Runs once at the top of process() (a kit load's ~160 edits re-tune
    /// each pad once), never per edit.
    void configureDirtyReceivers() noexcept;

    /// The category of what `pad` plays: classifyPad of its config with the
    /// macro offsets applied (T1.22).
    [[nodiscard]] PadCategory effectivePadCategory(int pad) const noexcept;

    /// Applies a parsed pad preset to one pad through
    /// State::applyPadPresetSnapshot (the one pad-preset apply, R-203), then
    /// refreshes the pad's category and the coupling matrix.
    void applyPadPresetSnapshot(int pad, const State::PadPresetSnapshot& preset);

    // ---- Preset-load hand-off (MB-001) ----------------------------------
    // The kit- and pad-preset loads (notify) and setState run on the
    // host's message thread. They never write the engine while processing is
    // active: each parses into pendingLoad_ and publishes it through
    // pendingSlot_; process() applies it at its top, before the block's
    // parameter changes. Contract: processor.cpp, "Preset-load hand-off".

    /// A parsed load not yet applied. Fixed size, allocated once in the
    /// constructor; the audio thread never allocates while applying it.
    struct PendingLoad
    {
        bool hasKit = false;
        State::KitSnapshot kit{};
        bool keepSelectedPad = false;  ///< kit message: FR-052 keeps the pad
        std::array<bool, kNumPads> hasPadPreset{};
        std::array<State::PadPresetSnapshot, kNumPads> padPresets{};
    };

    /// Slot states of pendingSlot_.
    static constexpr int kSlotIdle = 0;      ///< nothing pending
    static constexpr int kSlotWriting = 1;   ///< a host-thread call owns pendingLoad_
    static constexpr int kSlotReady = 2;     ///< published, not yet applied
    static constexpr int kSlotApplying = 3;  ///< being applied (audio thread, or processing stopped)

    /// Takes pendingSlot_ for a host-thread call (yields while it is being
    /// applied). Returns the state it held: kSlotIdle or kSlotReady.
    int acquireLoadSlot() noexcept;

    /// The one publish of the three load paths: takes lifecycleMutex_, lets
    /// `fill` write pendingLoad_ (`fill(load)`), then hands it to the audio
    /// thread, or applies it at once when processing is not active.
    template <typename Fill>
    void publishLoad(const Fill& fill);

    /// Applies a published pendingLoad_ if there is one: the kit first, then
    /// each pad preset in pad order. Audio thread at the top of process();
    /// setActive / setupProcessing / an inactive load while processing is
    /// stopped. Allocation-free and lock-free.
    void consumePendingLoad() noexcept;

    /// Copies the live pad configs into the triple buffer and publishes them
    /// for getState. Single writer: the audio thread while active, the
    /// lifecycle calls while inactive.
    void publishPadConfigs() noexcept;

    /// The newest published pad configs. Single reader: getState, under
    /// lifecycleMutex_.
    const std::array<PadConfig, kNumPads>& latestPublishedPadConfigs() noexcept;

    /// Phase 6 (US4): recompute the coupling matrix passing the current
    /// per-pad couplingAmount values so they are baked into effectiveGain
    /// (FR-014, FR-023); the audio path reads it through
    /// couplingMatrix_.effectiveGainArray() (the coupling return, T4.1).
    /// Called whenever a Tier 1 knob, pad category, or
    /// per-pad coupling amount changes. T4.1: the matrix routes the coupling
    /// receivers, so every receiver is marked for re-configuration.
    void recomputeCouplingMatrix() noexcept;

    // DSP
    VoicePool voicePool_;
    double sampleRate_ = 44100.0;

    // ---- Global-only parameters (not per-pad) ----
    std::atomic<int> maxPolyphony_{8};           // FR-111 -- [4, 16]
    std::atomic<int> voiceStealingPolicy_{0};    // FR-120 -- VoiceStealingPolicy int

    // ---- Editor audition events (T2.4, MB-006, MB-055) ----
    // "AuditionPad" (pad-down) and "AuditionPadOff" (pad-up, velocity 0) from
    // the controller. One word per event:
    //   bits 0..6  = MIDI pitch (0-127)
    //   bits 7..13 = velocity (0-127; 0 = pad-up)
    //   bit  14    = valid flag
    /// Lock-free single-producer single-consumer ring of audition words. The
    /// producer is notify() on the message thread, the consumer process().
    /// A full ring refuses the incoming event; an unread one is never
    /// overwritten.
    struct AuditionEventQueue
    {
        static constexpr std::uint32_t kCapacity = 16;  // power of two
        static constexpr std::uint32_t kMask = kCapacity - 1u;

        /// Producer only. False when the ring is full (the event is dropped).
        bool push(std::uint32_t word) noexcept
        {
            const std::uint32_t w = write_.load(std::memory_order_relaxed);
            const std::uint32_t r = read_.load(std::memory_order_acquire);
            if (w - r >= kCapacity)
                return false;
            slots_[w & kMask] = word;
            write_.store(w + 1u, std::memory_order_release);
            return true;
        }

        /// Consumer only. The oldest unread word, left in the ring.
        bool peek(std::uint32_t& word) const noexcept
        {
            const std::uint32_t r = read_.load(std::memory_order_relaxed);
            if (r == write_.load(std::memory_order_acquire))
                return false;
            word = slots_[r & kMask];
            return true;
        }

        /// Consumer only. Drops the word peek() returned.
        void pop() noexcept
        {
            read_.store(read_.load(std::memory_order_relaxed) + 1u,
                        std::memory_order_release);
        }

    private:
        std::array<std::uint32_t, kCapacity> slots_{};
        std::atomic<std::uint32_t> write_{0};
        std::atomic<std::uint32_t> read_{0};
    };
    AuditionEventQueue auditionQueue_;
    /// Set by setProcessing(false) / setActive(false): the next
    /// consumePendingAudition() drops every queued event, so a request posted
    /// while the host was not processing never fires on resume. Only the
    /// consumer clears the ring.
    std::atomic<bool> discardAudition_{false};

    // ---- Phase 4: per-pad parameters are stored in VoicePool::padConfigs_ ----
    // No individual atomic<float> fields for material/size/decay etc. anymore.
    // The processor dispatches per-pad parameter changes directly to VoicePool.

    // ---- Phase 4: bus activation tracking ----
    std::array<bool, kMaxOutputBuses> busActive_ = {true};  // bus 0 always active

    // ---- Phase 4: selected pad index ----
    // Saved in the kit blob (KitSnapshot::selectedPadIndex). The audio path
    // does not read it: the per-pad dispatch addresses a pad by its own
    // parameter IDs, and the global proxies are not routed through it.
    // Written by onParam (kSelectedPadId) and installKit;
    // read by getState and the kit-preset load (notify), which keeps it across a
    // kit-preset load. The atomic makes those cross-thread accesses safe.
    std::atomic<int> selectedPadIndex_{0};

    // ---- Preset-load hand-off (MB-001) ----
    std::unique_ptr<PendingLoad> pendingLoad_;
    std::atomic<int> pendingSlot_{kSlotIdle};

    /// True between setActive(true) and setActive(false): process() may run,
    /// so a load defers to it.
    std::atomic<bool> active_{false};

    /// Serialises setActive, setupProcessing, setState, the preset-load
    /// messages and getState. Never taken by process(). A host that calls
    /// setActive on one thread while setState runs on another cannot make
    /// the load read "inactive" and then write the engine after processing
    /// began; getState never saves a load half-applied.
    std::mutex lifecycleMutex_;

    // Published pad configs for getState (triple buffer: the writer owns
    // padCopyBack_, the reader padCopyFront_, padCopyMiddle_ holds the third
    // index plus kPadCopyFresh when it is newer than the reader's).
    static constexpr std::uint8_t kPadCopyIndexMask = 0x3u;
    static constexpr std::uint8_t kPadCopyFresh = 0x4u;
    std::unique_ptr<std::array<std::array<PadConfig, kNumPads>, 3>> padCopies_;
    std::atomic<std::uint8_t> padCopyMiddle_{1};
    std::uint8_t padCopyBack_ = 0;
    std::uint8_t padCopyFront_ = 2;

    /// A pad config changed in this block (parameter changes, a load apply):
    /// publish at the block's end. Audio thread (or a lifecycle call while
    /// inactive) only.
    bool padsDirty_ = false;

    // ---- Fix plan T4.36 (MB-284): Body Trim migration ----
    // A state saved before the strike ceiling (State::KitSnapshot::
    // savedBeforeCeiling) gets, per pad, the trim that keeps its old body
    // level, measured at the host's sample rate (user ruling 2026-11-26): in
    // the load call when setupProcessing has given the rate, else at the next
    // setupProcessing. Never on the audio thread, never again after a rate
    // change. The trims go to the controller as "BodyTrimMigrated".

    /// Pads waiting for the host rate. Lifecycle calls only, under
    /// lifecycleMutex_.
    struct BodyTrimMigrationPending
    {
        std::array<PadConfig, kNumPads> played{};  ///< what each pad plays
        std::uint32_t mask = 0;                    ///< bit p: pad p waits
        std::uint64_t key = 0;                     ///< State::bodyTrimMigrationKey of the newest such load
    };
    /// Migrated trims for the controller (mask 0: nothing to send).
    struct BodyTrimReport
    {
        std::uint64_t key = 0;
        std::uint32_t mask = 0;
        std::array<double, kNumPads> trims{};
    };
    std::unique_ptr<BodyTrimMigrationPending> trimMigration_;
    /// setupProcessing has given the host rate (sampleRate_). Under
    /// lifecycleMutex_.
    bool rateKnown_ = false;

    /// A parsed kit: clears every pending pad, and for a kit saved before the
    /// ceiling writes each pad's migrated trim into `kit` (rate known) or
    /// leaves every pad pending. Under lifecycleMutex_.
    [[nodiscard]] BodyTrimReport migrateKitBodyTrims(State::KitSnapshot& kit);
    /// The same for one pad preset loaded onto `pad`.
    [[nodiscard]] BodyTrimReport migratePadPresetBodyTrim(int pad, State::PadPresetSnapshot& preset);
    /// Measures every pending pad at sampleRate_ and writes its trim into the
    /// pad config (setupProcessing; processing is stopped). Under
    /// lifecycleMutex_.
    [[nodiscard]] BodyTrimReport resolvePendingBodyTrims();
    /// Sends "BodyTrimMigrated" (key, mask, 32 trims) to the controller.
    /// Message thread, outside lifecycleMutex_.
    void sendBodyTrimReport(const BodyTrimReport& report);

    // ---- Cross-pad coupling: receivers (T4.1) ----
    PadReceiverBank                   receivers_;
    /// Pads whose receiver needs re-configuring (bit = pad). Audio thread
    /// (or a lifecycle call while processing is stopped) only.
    std::uint32_t                     receiverDirtyMask_ = 0xFFFFFFFFu;
    /// The receivers' stereo output for one slice of at most
    /// kVoicePoolMaxBlock samples (setupProcessing). T3.12 (BR-135): a
    /// constant, never the host's declared maximum.
    std::unique_ptr<float[]>          couplingScratchL_;
    std::unique_ptr<float[]>          couplingScratchR_;
    float                             couplingReturnPeak_ = 0.0f;  ///< test observation
    /// The 0.5-2 ms air path delays the receivers' output, per channel.
    Krate::DSP::DelayLine             couplingDelay_;
    Krate::DSP::DelayLine             couplingDelayR_;
    // Main-bus true-peak brickwall limiter (gain-staging Step 1). Bounds the
    // summed voice + coupling output to -1 dBTP before the master gain so the
    // per-voice path can run linear (no per-voice softClip gain stage).
    Krate::DSP::TruePeakLimiter       busLimiter_;

    // ---- T4.26 (MB-241): bus limiter look-ahead and aux-bus alignment ----
    /// The limiter's look-ahead in samples, reported as latency. 1 ms at the
    /// default 44.1 kHz until setupProcessing sets it for the host rate.
    std::atomic<int> reportedLatency_{44};
    /// One stereo delay line of auxDelayLength_ samples per output bus (bus 0
    /// unused), [bus][channel][sample], sized in setupProcessing. The aux
    /// buses never pass the limiter; this delay keeps them sample-aligned with
    /// the main bus. Audio thread only (or a lifecycle call while stopped).
    std::vector<float> auxDelay_;
    std::array<int, kMaxOutputBuses> auxDelayPos_{};
    int auxDelayLength_ = 0;
    /// Delays one aux bus block in place by auxDelayLength_ samples.
    void delayAuxBus(int bus, float* left, float* right, int numSamples) noexcept;
    /// Clears every aux delay line (no reallocation).
    void resetAuxDelays() noexcept;

    CouplingMatrix                    couplingMatrix_;
    std::uint32_t couplingMatrixRecomputeCount_ = 0;  ///< test-only rebuild counter

    // Global coupling parameters (atomics for thread-safe parameter updates)
    std::atomic<float> globalCoupling_{0.0f};
    std::atomic<float> snareBuzz_{0.0f};
    std::atomic<float> tomResonance_{0.0f};
    std::atomic<float> couplingDelayMs_{1.0f};

    // Phase 9: global master output gain. Stored as normalized [0..1] mapping
    // linearly to [-24..+12] dB. Default 0.5 -> -6 dB to give the kit a -6 dB
    // headroom margin out-of-the-box (templates run hot at +0 dB master).
    std::atomic<float> masterGainNorm_{0.5f};

    // Cached pad categories (recomputed on pad config changes)
    std::array<PadCategory, kNumPads> padCategories_{};

    // Energy limiter on the coupling return (FR-014, SC-007; T7.2)
    CouplingEnergyLimiter couplingLimiter_;

    // ---- T2.3 (MB-054, MB-091): kit-switch fades. Audio thread only (or a
    // lifecycle call while processing is stopped). ----
    /// Length of a kit-switch fade in samples: the voices' 5 ms fast release
    /// (kFastReleaseSecs) at the current rate, plus two samples of margin.
    int   kitFadeSamples_ = 0;
    /// Samples left in the coupling-return fade; at 0 the engine is flushed
    /// and the new kit's Global Coupling applied (finishCouplingFade).
    int   couplingFadeRemaining_ = 0;
    /// Samples until the old kit's voices have faded; then the bus limiter
    /// is reset when nothing sounds, so the new kit starts at unity gain.
    int   kitFadeRemaining_ = 0;
    /// T4.26: samples until that reset may run, once the fade's tail has left
    /// the limiter's look-ahead delay (-1 = no reset pending).
    int   limiterResetRemaining_ = -1;
    /// Samples until the last fade that had something to fade has left the
    /// bus limiter's look-ahead. While it runs a kit load does not snap the
    /// master gain, although no voice sounds any more.
    int   kitTailRemaining_ = 0;
    /// Master gain applied to the last rendered sample. T2.10 (MB-059): a new
    /// target starts a geometric ramp of kMasterGainRampSeconds (equal dB per
    /// sample) from this value, carried across block boundaries, so the gain
    /// curve does not depend on the host block size.
    float masterGainApplied_ = 1.0f;
    /// The gain the ramp ends on (the last target read from masterGainNorm_).
    float masterGainTarget_ = 1.0f;
    /// Per-sample gain ratio of the ramp in flight.
    float masterGainRatio_ = 1.0f;
    /// Samples left in the ramp; at 0 the gain is set to the target exactly.
    int   masterGainRampRemaining_ = 0;
    /// Ramp length in samples at the current rate (setupProcessing).
    int   masterGainRampSamples_ = 0;

    /// Applies `gain` at once, ending any ramp (activation, a rate change, a
    /// kit load with nothing sounding).
    void snapMasterGain(float gain) noexcept;

    /// The coupling fade has ended: flush the receivers (resetCouplingState,
    /// which applies the stored Global Coupling).
    void finishCouplingFade() noexcept;

    /// T3.13: the kit-fade and limiter-reset countdowns over n more samples
    /// (per slice in render, or a call that rendered no slice); resets the
    /// bus limiter once the fade has left its look-ahead and nothing sounds.
    void advanceKitFade(Steinberg::int32 n) noexcept;

    // ---- Phase 6: publishers, meters DataExchange, editor state ----
    PadGlowPublisher         padGlowPublisher_;
    std::unique_ptr<Steinberg::Vst::DataExchangeHandler> dataExchangeHandler_;

    /// Phase 6 (T045): EWMA-smoothed CPU usage (per-mille) measured as the
    /// ratio of process() work time to block budget. Updated every block from
    /// the audio thread and read back into MetersBlock. `steady_clock::now()`
    /// is allocation-free on all supported platforms.
    float cpuPermilleEwma_ = 0.0f;

    /// T2.31 (MB-065): main-bus peaks and pad-glow buckets folded (max) over
    /// every block since the last MetersBlock that was sent. A block the
    /// DataExchange queue cannot take keeps its peak here for the next send.
    /// Audio thread only; cleared on each successful send and in setActive.
    float metersPeakAccL_ = 0.0f;
    float metersPeakAccR_ = 0.0f;
    std::array<std::uint8_t, kNumPads> metersGlowAcc_{};

    /// T2.26 (MB-064, MB-182): samples for which no voice and no coupling
    /// resonator has been active. The coupling loop stops once this reaches
    /// couplingIdleHoldSamples_ (the 2 ms maximum coupling delay plus a
    /// 100 ms hold, set in setupProcessing). Audio thread only.
    int couplingIdleSamples_ = 0;
    int couplingIdleHoldSamples_ = 0;

    // ---- T3.12: the shared host-block slicer (block_slicer.h) ----
    /// At least every parameter the controller registers: the globals below
    /// kPadBaseId and the active per-pad offsets of every pad.
    static constexpr std::size_t kSlicerMaxQueues = 4096;
    static_assert(kSlicerMaxQueues >= static_cast<std::size_t>(kPadBaseId)
                                          + static_cast<std::size_t>(kNumPads)
                                                * static_cast<std::size_t>(kPadActiveParamCountV16),
                  "one automation queue per registered parameter");
    /// Parameters, events and slices of every process() call. Prepared in
    /// setupProcessing, reset in setActive(true); its cap is kVoicePoolMaxBlock.
    /// Allocated once in the constructor: several hundred KiB, too large for
    /// a Processor that lives on a stack (tests, tools).
    using Slicer = Krate::Plugins::HostBlockSlicer<kSlicerMaxQueues>;
    std::unique_ptr<Slicer> slicer_;
    /// The reference cell (design 2.9): 512 samples at 44.1 kHz in time. No
    /// handler member wants its ticks yet.
    Krate::DSP::ControlClock cellClock_;
    /// A parameter delivered in this call touched an input of the coupling
    /// matrix (MB-075): applyCouplingChanges rebuilds it once.
    bool couplingMatrixDirty_ = false;
    /// The call's bus view, set in process() before slicer_.run(): render()
    /// writes the main bus and the aux buses through it.
    float* callOutL_ = nullptr;
    float* callOutR_ = nullptr;
    int callNumOutputBuses_ = 0;
    std::array<float*, kMaxOutputBuses> callAuxL_{};
    std::array<float*, kMaxOutputBuses> callAuxR_{};
    /// Test observation (T3.13): bus limiter calls and resets of the
    /// post-voice stage. Audio thread only.
    std::uint32_t busLimiterCalls_ = 0;
    std::uint32_t busLimiterResets_ = 0;
    /// T3.13: no voice and no coupling resonator was active after the voices
    /// of the last slice render() ran; the main bus silence check after
    /// slicer_.run() reads it. Audio thread only.
    bool lastSliceIdle_ = false;
    /// Block-rate T4.8 (BR-084): the kit fade reached 0 at the end of the last
    /// rendered samples; onCut runs its end at the next slice start.
    bool kitFadeEndDue_ = false;
    /// T4.8: the call offset the kit-fade countdowns count from (the start of
    /// the next slice). Audio thread only.
    std::size_t kitCutBase_ = 0;
};

} // namespace Membrum
