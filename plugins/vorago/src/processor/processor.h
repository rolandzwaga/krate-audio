#pragma once

// ==============================================================================
// Vorago - Audio Processor (audio thread)   Plan section 2.5.1
// ==============================================================================
// Constitution Principle I: VST3 Architecture Separation. This header includes
// NO controller header.
//
// The class declaration is FINAL (T005). The bodies in processor.cpp start as
// stubs and are replaced, in sequence, by T011-T016.
// ==============================================================================

#include "public.sdk/source/vst/vstaudioeffect.h"
#include "pluginterfaces/vst/ivstevents.h"  // Vst::Event (dispatchEvent signature)
#include "parameters/bloom_params.h"
#include "parameters/body_params.h"
#include "parameters/cloud_params.h"
#include "parameters/component_state.h"
#include "parameters/ecology_params.h"
#include "parameters/ecosystem_params.h"
#include "parameters/envelope_params.h"
#include "parameters/events_params.h"
#include "parameters/ghost_params.h"
#include "parameters/global_params.h"
#include "parameters/life_params.h"
#include "parameters/macro_params.h"
#include "parameters/noise_params.h"
#include "parameters/param_routes.h"
#include "parameters/resonance_params.h"
#include "parameters/smear_params.h"
#include "parameters/space_params.h"
#include "parameters/sub_params.h"
#include "processor/block_slicer.h"  // plugins/shared/src/processor (block-rate design 2.4)
#include "processor/ecosystem_frame.h"
#include "processor/sustain_latch.h"

#include <krate/dsp/core/block_context.h>
#include <krate/dsp/core/control_clock.h>
#include <krate/dsp/effects/cavern_verb.h>
#include <krate/dsp/primitives/smoother.h>
#include <krate/dsp/systems/ecosystem_engine.h>
#include <krate/dsp/systems/vorago_engine.h>
#include <krate/dsp/systems/vorago_macro_matrix.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>

// Phase 13 FR-021 (plan 4.1). Forward-declared (Membrum processor.h:33-34
// pattern) so this header stays cheap; dataexchange.h is included by
// processor.cpp alone. The unique_ptr member over this incomplete type is
// legal because ~Processor() is defined out of line in processor.cpp.
namespace Steinberg::Vst {
class DataExchangeHandler;
}  // namespace Steinberg::Vst

namespace Vorago {

namespace detail {
/// FR-053 test-only seam (SC-011 positive control (b)). Declared here, DEFINED only
/// in tests/integration/continuity_test.cpp; the shipped plugin never names it, so
/// masterGainSnapProbe_ stays false there. ODR sweep 2026-09-25: 0 hits.
struct VoragoMasterGainSmootherBypassProbe;
}  // namespace detail

class Processor : public Steinberg::Vst::AudioEffect {
public:
    /// Plan section 3.2: the events of one call sorted by offset (the shared
    /// slicer's kMaxSortedEvents); past it they are read in list order at
    /// non-decreasing offsets (block_event_cursor.h).
    static constexpr std::size_t kMaxEventsPerBlock = 1024;

    Processor();
    ~Processor() override;

    static Steinberg::FUnknown* createInstance(void*) {
        return static_cast<Steinberg::Vst::IAudioProcessor*>(new Processor());
    }

    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override;
    Steinberg::tresult PLUGIN_API terminate() override;
    Steinberg::tresult PLUGIN_API setBusArrangements(
        Steinberg::Vst::SpeakerArrangement* inputs, Steinberg::int32 numIns,
        Steinberg::Vst::SpeakerArrangement* outputs, Steinberg::int32 numOuts) override;
    Steinberg::tresult PLUGIN_API setupProcessing(Steinberg::Vst::ProcessSetup& setup) override;
    Steinberg::tresult PLUGIN_API setActive(Steinberg::TBool state) override;
    Steinberg::tresult PLUGIN_API process(Steinberg::Vst::ProcessData& data) override;
    Steinberg::uint32 PLUGIN_API getLatencySamples() override;
    Steinberg::tresult PLUGIN_API setState(Steinberg::IBStream* state) override;
    Steinberg::tresult PLUGIN_API getState(Steinberg::IBStream* state) override;
    /// Phase 14 FR-060: Rel + RT60_eff + G from the stored state (tail_estimate.h);
    /// kInfiniteTail while Freeze is On. Relaxed atomics only, allocation-free.
    Steinberg::uint32 PLUGIN_API getTailSamples() override;

    // Phase 13 FR-021 (plan 4.2): the EcosystemFrame DataExchange lifecycle.
    Steinberg::tresult PLUGIN_API connect(Steinberg::Vst::IConnectionPoint* other) override;
    Steinberg::tresult PLUGIN_API disconnect(Steinberg::Vst::IConnectionPoint* other) override;
    /// The shared preset state messages (preset_state_transport.h): a browser load
    /// runs setState on the bytes (R-205), a save gets getState's. Message thread.
    Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage* message) override;

    // -------------------------------------------------------------------------
    // Block-rate adoption steps 1 to 3 (T3.4, T3.5, T3.6;
    // specs/block-rate-audit/shared-design.md 2.3, 2.4 and section 4): the
    // Krate::Plugins::HostBlockSlicer HANDLER. process() hands the call to
    // slicer_->run(data, *this), which reads the parameter queues and the event
    // list and calls these members. PUBLIC on purpose: block_slicer.h detects
    // the optional members (snapToParameters) with concepts, and a concept sees
    // public members only. AUDIO THREAD ONLY (flushPending runs onParam /
    // onParamsDelivered from setActive(false), with no process() running).
    // -------------------------------------------------------------------------
    /// Design section 3 Vorago (2): sustain is Pedal (transitions at their
    /// offsets, after the notes of the same offset: D-P6); channel pressure is
    /// Controller (each point a step, taken at the engine's 64-sample tick);
    /// every ID the controller registers with stepCount > 0 is Discrete (a
    /// step at its own offset); every other ID is Continuous (the host curve,
    /// delivered at the reference-cell ticks). Vorago_PolicyFollowsStepCount
    /// checks the table against the controller.
    [[nodiscard]] static Krate::Plugins::AutomationPolicy policyOf(
        Steinberg::Vst::ParamID id) noexcept {
        using Krate::Plugins::AutomationPolicy;
        if (id == kSustainPedalId) {
            return AutomationPolicy::Pedal;
        }
        if (id == kChannelPressureId) {
            return AutomationPolicy::Controller;
        }
        return std::ranges::binary_search(kDiscreteIds, id) ? AutomationPolicy::Discrete
                                                            : AutomationPolicy::Continuous;
    }
    /// One delivered value (finite, clamped to [0, 1]) into its pack, or a
    /// sustain transition into the latch.
    void onParam(Steinberg::Vst::ParamID id, double normalized,
                 Krate::Plugins::AutomationPolicy policy) noexcept;
    /// The P-10 push block (R13 (a)): once per position where the slicer
    /// delivered a value, and once after a request (a state load, a
    /// re-prepare); never at a bare block start. Needs a prepared engine.
    void onParamsDelivered(std::size_t offset) noexcept;
    /// The FR-024a.2 master-gain snap, on the first rendered slice after the
    /// slicer's reset() (setupProcessing, setActive(true)).
    void snapToParameters() noexcept;
    /// An event due at the current slice start; in a call that renders nothing,
    /// at once (through the sustain latch, design section 3 Vorago (4)).
    void onEvent(const Steinberg::Vst::Event& e) noexcept;
    /// One slice [offset, offset + n) of the main output.
    void render(std::size_t offset, std::size_t n, const Krate::DSP::BlockContext& ctx) noexcept;

    // ---- Phase 13 test seams (plan 4.1). Shipping logic branches only on the
    // two gates; everything else is read-only. ----
    /// FR-026: opens the gate AND forces the trigger (a full fill every call).
    void setEcosystemFrameForcedForTest(bool on) noexcept { frameForced_ = on; }
    /// Plan D-2: opens the gate only; the natural trigger still decides fills.
    void setEcosystemFrameEnabledForTest(bool on) noexcept { frameEnabled_ = on; }
    [[nodiscard]] const EcosystemFrame& lastPublishedFrameForTest() const noexcept {
        return pendingFrame_;
    }
    [[nodiscard]] std::uint64_t ecosystemFrameProcessCallCountForTest() const noexcept {
        return frameProcessCalls_;
    }
    [[nodiscard]] std::uint64_t ecosystemFramePublishAttemptCountForTest() const noexcept {
        return framePublishAttempts_;
    }
    [[nodiscard]] std::uint64_t ecosystemFrameSkippedBlockCountForTest() const noexcept {
        return frameSkippedBlocks_;
    }
    [[nodiscard]] char ecosystemFocusRuleForTest() const noexcept { return frameFocusRule_; }

    // ---- test-access seams: const, allocation-free, never called by process() ----
    [[nodiscard]] const Krate::DSP::VoragoEngine* engineForTest() const noexcept {  // FR-026a
        return engine_.get();
    }
    [[nodiscard]] const Krate::DSP::CavernVerb* cavernForTest() const noexcept {  // SC-013
        return cavern_.get();
    }
    [[nodiscard]] std::uint32_t setPolyphonyCallCountForTest() const noexcept {  // FR-024a.1
        return setPolyphonyCalls_;
    }
    [[nodiscard]] std::uint32_t lastSliceCountForTest() const noexcept {  // FR-026
        return lastSliceCount_;
    }
    [[nodiscard]] float masterGainValueForTest() const noexcept {  // P-2
        return masterGain_.getCurrentValue();
    }
    [[nodiscard]] const GlobalParams& globalParamsForTest() const noexcept {  // SC-009
        return globalParams_;
    }
    [[nodiscard]] const MacroParams& macroParamsForTest() const noexcept {  // SC-009
        return macroParams_;
    }
    /// SC-007: +1 per push step (setMacros / apply / applyCavernTargets, once
    /// each): one per delivery position and one per request (P-10, R13 (a)).
    [[nodiscard]] std::uint64_t macroPushCountForTest() const noexcept {
        return macroPushCount_;
    }
    [[nodiscard]] const Krate::DSP::VoragoMacroMatrix& macrosForTest() const noexcept {  // SC-004/5
        return macros_;
    }
    [[nodiscard]] const SustainLatch& latchForTest() const noexcept {  // SC-012 (plan 4.7)
        return latch_;
    }

    /// Const references to every parameter pack (T036, SC-010), band order. A
    /// short-lived view returned by value; reference members are the point.
    // NOLINTBEGIN(cppcoreguidelines-avoid-const-or-ref-data-members)
    struct PacksForTest {
        const GlobalParams& global;
        const MacroParams& macro;
        const CloudParams& cloud;
        const NoiseParams& noise;
        const ResonanceParams& resonance;
        const EcologyParams& ecology;
        const SubParams& sub;
        const SmearParams& smear;
        const EventsParams& events;
        const EcosystemParams& ecosystem;
        const BodyParams& body;
        const SpaceParams& space;
        const EnvelopeParams& envelope;
        const BloomParams& bloom;
        const GhostParams& ghost;
        const LifeParams& life;
    };
    // NOLINTEND(cppcoreguidelines-avoid-const-or-ref-data-members)
    [[nodiscard]] PacksForTest packsForTest() const noexcept {  // SC-010
        return PacksForTest{.global = globalParams_,    .macro = macroParams_,     .cloud = cloudParams_,  .noise = noiseParams_,
                            .resonance = resonanceParams_, .ecology = ecologyParams_,   .sub = subParams_,    .smear = smearParams_,
                            .events = eventsParams_,    .ecosystem = ecosystemParams_, .body = bodyParams_,   .space = spaceParams_,
                            .envelope = envelopeParams_,  .bloom = bloomParams_,     .ghost = ghostParams_,  .life = lifeParams_};
    }

    // FR-024 steps 5-6 (master gain, then the engine's output stage with the
    // limiter LAST), in place. renderSlice() calls it after the engine and the
    // cavern; it is public so SC-006's discrimination arm (ruling B-1,
    // 2026-09-24) can drive it with a signal of known level, which the six-voice
    // render cannot supply (its unity peak is ~0.24). Audio thread only.
    void renderGainAndOutputStage(float* outL, float* outR, std::size_t n) noexcept;

private:
    friend struct detail::VoragoMasterGainSmootherBypassProbe;  // FR-053

    /// Block-rate T3.6: the IDs the controller registers with stepCount > 0 (the
    /// StringListParameters of src/parameters/), sorted for policyOf's binary
    /// search. Kept here so the processor needs no controller header.
    static constexpr std::array<Steinberg::Vst::ParamID, 22> kDiscreteIds = {
        kPolyphonyId,              kSeedId,
        kNoiseSlot0ModelId,        kNoiseSlot1ModelId,        kNoiseSlot2ModelId,
        kNoiseSlot3ModelId,        kNoiseSlot0TypeId,         kNoiseSlot1TypeId,
        kNoiseSlot2TypeId,         kNoiseSlot3TypeId,         kResonanceAnchorModeId,
        kEcologyLoop0FilterModeId, kEcologyLoop1FilterModeId, kEcologyLoop2FilterModeId,
        kEcologyLoop3FilterModeId, kEcologyLoop4FilterModeId, kEcologyLoop5FilterModeId,
        kBodyMaterialAId,          kBodyMaterialBId,          kSpaceFreezeId,
        kEnvelopeModeId,           kGhostEventTriggersId};
    static_assert(std::ranges::is_sorted(kDiscreteIds), "policyOf binary-searches kDiscreteIds");

    /// Plan 4.6: who asked for a full re-push. Reprepared runs the pushes at
    /// once (setupProcessing, audio stopped); PresetLoad only invalidates and
    /// lets the push step of the same process() call do the work.
    enum class Scope : std::uint8_t { Reprepared, PresetLoad };

    void pushAllSurfaces(Scope scope) noexcept;
    void pushGlobalParams() noexcept;
    void pushEngParams() noexcept;
    void pushCavernParams() noexcept;
    void pushVoiceParams() noexcept;
    void pushMacroBases() noexcept;
    void markDirty(Steinberg::Vst::ParamID id) noexcept;
    /// The processor's packs as the component state (component_state.h).
    [[nodiscard]] StatePacks statePacks() noexcept;
    void applyPedalPoint(bool down) noexcept;
    void noteOffToEngine(std::uint8_t note) noexcept;
    [[nodiscard]] Krate::DSP::VoragoMacroValues buildMacroVector() const noexcept;
    [[nodiscard]] const std::atomic<float>* mbSourceFor(Steinberg::Vst::ParamID id) const noexcept;
    void dispatchEvent(const Steinberg::Vst::Event& e) noexcept;
    void renderSlice(float* outL, float* outR, std::size_t n) noexcept;
    /// Phase 13 FR-022 - FR-027 (plan 4.3). Called exactly once per rendered
    /// process() block, after the slice loop. Audio thread, allocation-free.
    void publishEcosystemFrame() noexcept;

    std::unique_ptr<Krate::DSP::VoragoEngine> engine_;  // FR-022: NEVER by value / stack
    std::unique_ptr<Krate::DSP::CavernVerb> cavern_;    // FR-022
    // FR-022: by value. Written by the push step (FR-020/FR-021, P-10): MB
    // bases, then the macro vector, then apply + applyCavernTargets.
    Krate::DSP::VoragoMacroMatrix macros_{};

    GlobalParams globalParams_{};
    MacroParams macroParams_{};  // MAC route (FR-021)
    // Phase 12 packs (T036): stored by onParam; their MB fields
    // are pushed by pushMacroBases() (T037), the rest by later routes.
    CloudParams cloudParams_{};
    NoiseParams noiseParams_{};
    ResonanceParams resonanceParams_{};
    EcologyParams ecologyParams_{};
    SubParams subParams_{};
    SmearParams smearParams_{};
    EventsParams eventsParams_{};
    EcosystemParams ecosystemParams_{};
    BodyParams bodyParams_{};
    SpaceParams spaceParams_{};
    EnvelopeParams envelopeParams_{};
    BloomParams bloomParams_{};
    GhostParams ghostParams_{};
    LifeParams lifeParams_{};

    // P-2: constructed at 1.0f on purpose. FR-024a.2's first-block snap is the
    // slicer's activation snap (snapToParameters).
    Krate::DSP::OnePoleSmoother masterGain_{1.0f};
    bool masterGainSnapProbe_ = false;  // FR-053: set only by the test probe; false when shipped
    bool prepared_ = false;
    std::size_t lastPushedPolyphony_ = 0;
    std::uint32_t setPolyphonyCalls_ = 0;  // written only on the setup/process thread
    std::uint32_t lastSliceCount_ = 0;  // render() calls of the last rendering process()

    // MB route (plan 4.4): kMbRoutes[i] reads mbSources_[i] (built once by the
    // constructor, no per-block switch); lastPushedMb_[i] is the plain value last
    // handed to setTargetBase. mbValid_ false forces every base on the next push.
    std::array<const std::atomic<float>*, kMbRoutes.size()> mbSources_{};
    std::array<float, kMbRoutes.size()> lastPushedMb_{};
    bool mbValid_ = false;
    std::uint64_t macroPushCount_ = 0;  // SC-007 seam; only incremented, never branched on

    // VP route (plan 4.2, 4.4): markDirty() bumps voiceParamGeneration_ for every
    // stored VP change; pushVoiceParams() broadcasts applyVoiceParams() once when
    // it differs from lastAppliedVpGen_. The sentinel start forces the first push.
    static constexpr std::uint64_t kGenerationSentinel = ~std::uint64_t{0};
    std::uint64_t voiceParamGeneration_ = 0;
    std::uint64_t lastAppliedVpGen_ = kGenerationSentinel;

    // ENG route (plan 4.4, FR-023): one tracker per direct engine setter, holding
    // the PLAIN value last pushed. engValid_ false forces every ENG value on the
    // next push EXCEPT the seed, which is compared on its own (plan 4.6, D-P2):
    // setupProcessing() seeds before prepare and records lastSeedIndex_.
    int lastSeedIndex_ = 0;
    int lastEnvMode_ = 0;
    std::array<float, 4> lastStageMs_{};
    float lastReleaseMs_ = 0.0f;
    float lastGrowthS_ = 0.0f;
    std::array<float, 3> lastSubToneDb_{};
    float lastGhostReverse_ = 0.0f;
    bool lastGhostTriggers_ = false;
    bool engValid_ = false;

    // CV route (plan 4.4): the PLAIN value last handed to each of the eight float
    // CavernVerb setters (pushCavernParams() order: density, dimensionality,
    // breath, early size, early level, early absorption, early send, damper
    // rate) plus freeze. cvValid_ false forces every CV value on the next push.
    std::array<float, 8> lastCv_{};
    bool lastFreeze_ = false;
    bool cvValid_ = false;

    // FR-022 / plan 4.3 (D-P7): a full re-push requested from outside the audio
    // thread (setState, T042, beside the slicer's requestStateLoaded). Consumed
    // by onParamsDelivered on a prepared engine only, so a process() issued
    // before setupProcessing() cannot swallow it.
    std::atomic<bool> forcePushPending_{false};
    // FR-030 / C-9 (Q8 ruled (a)): setState() raises it (release store) and makes
    // no DSP call; the next process() releases every latched note (consumed in T043).
    std::atomic<bool> latchReleasePending_{false};

    // FR-030 / C-9 (plan 4.7): audio-thread sustain latch. The slicer delivers
    // every sustain transition at its offset (AutomationPolicy::Pedal), after
    // the notes of the same offset; onParam() applies it.
    SustainLatch latch_{};

    // --- Block-rate adoption step 1 (T3.4): the shared slicer's state. ---------
    // At least the 110 IDs the controller registers: one queue per ID at most.
    static constexpr std::size_t kMaxParamQueues = 128;
    using Slicer = Krate::Plugins::HostBlockSlicer<kMaxParamQueues, 4096, kMaxEventsPerBlock>;
    // On the HEAP, built with the object (process() may legally precede
    // initialize()): the slicer is ~200 KiB, and FR-064's static_assert below
    // keeps the Processor itself a stack-safe size.
    std::unique_ptr<Slicer> slicer_ = std::make_unique<Slicer>();
    // The reference cell (design 2.9), advanced by the slicer; no work rides it
    // yet. The controller clock is the engine's own grid
    // (engine_->controlClock(), read only by the slicer; T3.5).
    Krate::DSP::ControlClock cell_;
    // Per call, set in process() before run(): the main output and whether this
    // call renders (valid output, samples, prepared).
    Krate::Plugins::StereoOut out_{};
    bool callRenders_ = false;

    // Phase 13 EcosystemFrame producer (plan 4.1). The handler is built in
    // connect() and released in disconnect(); setActive() opens/closes its queue.
    std::unique_ptr<Steinberg::Vst::DataExchangeHandler> dataExchangeHandler_;
    EcosystemFrame pendingFrame_{};  // 1072 B, filled in place
    std::array<std::uint16_t, Krate::DSP::EcosystemEngine::kMaxPairs> linkScratch_{};  // 2256 B
    std::uint32_t frameSequence_ = 0;
    std::uint64_t frameLastStep_ = 0;
    std::size_t frameFocusVoice_ = 0;       // last EVALUATED focus (rule (b) reads it)
    std::size_t frameLastFilledFocus_ = 0;  // focus at the last FILL (trigger (ii))
    std::size_t frameLastAgentCount_ = 0;   // agentCount at the last FILL (trigger (ii))
    // Trigger (iii): connect() (host thread) sets it; publishEcosystemFrame() consumes it.
    std::atomic<bool> frameResyncPending_{true};
    char frameFocusRule_ = 'c';
    bool frameForced_ = false;
    bool frameEnabled_ = false;
    std::uint64_t frameProcessCalls_ = 0;     // C-2 clause 7 counter 1
    std::uint64_t framePublishAttempts_ = 0;  // counter 2
    std::uint64_t frameSkippedBlocks_ = 0;    // counter 3
    static constexpr float kEcosystemFrameSilenceLevel = 1.0e-4f;  // Seraphis kCloudFrameSilenceLevel
};

// FR-064: unique_ptr ownership keeps the object small; tests still heap-allocate it.
static_assert(sizeof(Processor) < std::size_t{64} * 1024u, "FR-064: the 808 KB engine must live on the heap");

}  // namespace Vorago
