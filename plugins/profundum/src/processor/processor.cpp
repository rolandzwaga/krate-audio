// ==============================================================================
// Profundum - Audio Processor implementation   Plan section 2.5
// ==============================================================================
// Wraps one Krate::DSP::ProfundumEngine unchanged (no DSP lives here): buses
// (T008), parameter latching (T009), the 36-byte state (T011), setupProcessing /
// latency / guards (T013), the render loop (T014) and sample-accurate event
// order (T015). Every body was written test-first against profundum_tests.
// ==============================================================================

#include "processor/processor.h"

#include "engine/profundum_engine_config.h"
#include "parameters/component_state.h"
#include "parameters/endpoint_names.h"
#include "parameters/sound_param_table.h"
#include "plugin_ids.h"

#include "pluginterfaces/vst/ivstattributes.h"

#include "preset/preset_state_transport.h"  // Phase 13 FR-031, state-path-audit: preset save / browser load
// Phase 12 T020 (plan 4.4): DataExchangeHandler's definition (forward-declared in processor.h).
#include "public.sdk/source/vst/utility/dataexchange.h"

#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/core/scoped_denormal_mode.h>
#include <krate/dsp/primitives/envelope_utils.h>
#include <krate/dsp/systems/morph_state.h>
#include <krate/dsp/systems/profundum_macro_matrix.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <memory>
#include <mutex>
#include <string_view>
#include <thread>
#include <utility>

namespace Profundum {

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace {

// FR-060 (plan 4.5.7): the ampEnv.releaseMs leaf, pinned at compile time against the law table.
constexpr std::uint8_t kLeafAmpReleaseMs = 21;
static_assert(std::string_view(Krate::DSP::BassMorphEngine::kLawTable[kLeafAmpReleaseMs].name) == "ampEnv.releaseMs",
              "getTailSamples reads leaf 21 as the amp release (morph_state.h:210)");

// Plan 3.2 (V-proc:58-60, FR-026): v > 0 maps to [1, 127], so a tiny velocity
// (0.003) is still a note-on and never the engine's velocity-0 note-off
// (engine.h:264-270).
[[nodiscard]] std::uint8_t quantiseVelocity(float v) noexcept {
    return static_cast<std::uint8_t>(std::clamp(v * 127.0f + 0.5f, 1.0f, 127.0f));
}

[[nodiscard]] bool isMidiPitch(int16 pitch) noexcept {
    return pitch >= 0 && pitch <= 127;
}

// Block-rate T3.3 (design section 3 Profundum (3)): every ID the controller registers with stepCount > 0 (the
// StringListParameters, the toggles and Pitch Bend Range), sorted: AutomationPolicy::Discrete. The processor includes
// no controller code, so the list is restated here; Profundum_BlockRate_Policy_registered fails on any mismatch.
constexpr std::array<ParamID, 29> kSteppedParamIds{
    kVoiceModeId,          kPolyphonyId,          kAnchorWaveformId,      kAnchorModeId,           kNoteMonoPriorityId,
    kNoteLegatoId,         kNotePortamentoModeId, kNoteGlideModeId,       kNoteMemoryId,           kNoteRetriggerId,
    kNotePitchBendRangeId, kCharacterId,          kFieldImageModeId,      kFieldMotionSourceId,    kFieldSyncId,
    kFieldSyncRateId,      kMotionSourceId,       kMotionTargetId,        kMotionCycleShapeId,     kMotionCycleSyncId,
    kMotionCycleSyncRateId, kMotionCycleRetriggerId, kMotionPolarityId,   kMorphAnchorModeId,      kMorphEditTargetId,
    kMorphModSourceId,     kMorphModCycleShapeId, kMorphModCycleSyncId,   kMorphModCycleSyncRateId};
static_assert(std::is_sorted(kSteppedParamIds.begin(), kSteppedParamIds.end()), "binary_search needs a sorted table");

// The stepped E-parameters (Sound routes among kSteppedParamIds): heldSoundSteps_ holds one value per such ID.
[[nodiscard]] constexpr std::size_t countSteppedSoundRoutes() noexcept {
    std::size_t n = 0;
    for (const ParamID id : kSteppedParamIds) {
        n += (id < static_cast<ParamID>(kNumRoutedIds) && kParamRoutes[id].kind == RouteKind::Sound) ? 1u : 0u;
    }
    return n;
}

using EndpointBlob = std::array<std::byte, Krate::DSP::kMorphStateBytes>;

// FR-025 / FR-040: one endpoint slot as its 209-byte serializeMorphState blob (the endpoint sync message) (201 before Phase 15). Every slot word is written through a
// leaf law, so the assembled state is always valid (plan 1.1 consequence); should serialisation ever fail, the
// MorphState{} blob is written instead so the layout stays fixed.
[[nodiscard]] EndpointBlob serializeSlot(const EndpointParams& slot) noexcept {
    EndpointBlob buf{};
    if (Krate::DSP::serializeMorphState(morphStateFromLeafBits(slot.load()), buf.data(), buf.size()) != buf.size()) {
        static_cast<void>(Krate::DSP::serializeMorphState(MorphState{}, buf.data(), buf.size()));
    }
    return buf;
}

// Phase 12 FR-047 (plan 4.5): names_ index 0 / 1 -> Endpoint A / B.
[[nodiscard]] constexpr Krate::DSP::BassMorphEngine::Endpoint endpointOfIndex(std::size_t e) noexcept {
    return e == 1u ? Krate::DSP::BassMorphEngine::Endpoint::B : Krate::DSP::BassMorphEngine::Endpoint::A;
}

// Block-rate T3.3 (design 2.3 "getState"): one pending (id, normalized) pair laid onto the state image getState built
// from the atomics, with the parameter's own taper: the image's block round-trips through a LOCAL pack and the handler
// the audio thread uses, so no live atomic is written and no endpoint is marked dirty. A Sound value goes to the
// endpoint @p editTarget selects (a pending value is delivered before any Edit Target step, so the target in force is
// the one it was made for). Performance IDs (4-7) are never persisted. Any thread.
void applyPendingToSnapshot(ComponentState& snapshot, std::size_t editTarget, ParamID id, double value) noexcept {
    if (id >= static_cast<ParamID>(kNumRoutedIds)) {
        return;
    }
    switch (kParamRoutes[id].kind) {
        case RouteKind::Global: {
            GlobalParams local;
            applyGlobalState(snapshot.global, local);
            handleGlobalParamChange(local, id, value);
            snapshot.global = toGlobalState(local);
            return;
        }
        case RouteKind::Macro: {
            MacroParams local;
            applyMacroState(snapshot.macro, local);
            handleMacroParamChange(local, id, value);
            snapshot.macro = toMacroState(local);
            return;
        }
        case RouteKind::Note: {
            NoteParams local;
            applyNoteState(snapshot.note, local);
            handleNoteParamChange(local, id, value);
            snapshot.note = toNoteState(local);
            return;
        }
        case RouteKind::MorphControl: {
            MorphControlParams local;
            applyMorphControlState(snapshot.morph, local);
            static_cast<void>(handleMorphControlParamChange(local, id, value));
            snapshot.morph = toMorphControlState(local);
            return;
        }
        case RouteKind::MorphMod: {
            MorphModParams local;
            applyMorphModState(snapshot.morphMod, local);
            static_cast<void>(handleMorphModParamChange(local, id, value));
            snapshot.morphMod = toMorphModState(local);
            return;
        }
        case RouteKind::Sound: {
            EndpointParams local;
            local.store(leafBitsOf(snapshot.endpoints[editTarget]));
            static_cast<void>(handleSoundParamChange(local, id, value));
            snapshot.endpoints[editTarget] = morphStateFromLeafBits(local.load());
            return;
        }
        case RouteKind::Performance:
        case RouteKind::None:
            return;
    }
}

// Plan 4.5: "an empty result means the caller uses the default name".
[[nodiscard]] EndpointName nameOrDefault(const EndpointName& name, Krate::DSP::BassMorphEngine::Endpoint e) noexcept {
    return name.length == 0u ? defaultEndpointName(e) : name;
}

}  // namespace

// T014's endpoint_names.h keeps its own constants so it stays independent of plugin_ids.h; T019 ties them here.
static_assert(kEndpointNameBytes == kEndpointNameMaxBytes, "endpoint_names.h and plugin_ids.h agree on 31 bytes");
static_assert(kEndpointNameBlock == kEndpointNameBlockBytes, "endpoint_names.h and plugin_ids.h agree on 32 bytes");
static_assert(countSteppedSoundRoutes() <= Processor::kMaxHeldSoundSteps, "heldSoundSteps_ holds one value per ID");

Processor::Processor() : slicer_(std::make_unique<Slicer>()) {  // control thread (createInstance)
    setControllerClass(kControllerUID);
}

Processor::~Processor() {
    if (syncTimer_.get() != nullptr) {
        syncTimer_->stop();  // terminate() was skipped: never leave a timer pointing at a destroyed callback
    }
}

// FR-020 / FR-022 (plan 2.5.2).
tresult PLUGIN_API Processor::initialize(FUnknown* context) {
    const tresult result = AudioEffect::initialize(context);
    if (result != kResultOk) {
        return result;
    }

    // FR-020: instrument shape - one event input, one stereo audio output.
    // Deliberately NO addAudioInput(): an input bus would also make the AU
    // wrapper create an IO element au-info.plist does not declare (-10875).
    addEventInput(STR16("Event In"));
    addAudioOutput(STR16("Main Out"), SpeakerArr::kStereo);

    // FR-022: heap, non-RT, exactly once. No setObserver() call.
    engine_ = std::make_unique<Krate::DSP::ProfundumEngine>();

    // FR-025 (plan 4.5.4): the 50 ms sender timer. Timer::create returns nullptr on Linux without an injected
    // factory (base/source/timer.cpp:346-351); there the next notify / setState / getState / setActive flushes.
    if (syncTimer_.get() == nullptr) {
        syncTimer_ = owned(Steinberg::Timer::create(this, kSyncTimerIntervalMs));
    }

    return kResultOk;
}

tresult PLUGIN_API Processor::terminate() {
    if (syncTimer_.get() != nullptr) {  // FR-025: released here, so no callback outlives the component
        syncTimer_->stop();
        syncTimer_ = nullptr;
    }
    // `= nullptr`, not `.reset()`: the engine exposes its own reset() member,
    // so `engine_.reset()` would read as "reset DSP state" when it DESTROYS the
    // object (readability-ambiguous-smartptr-reset-call).
    engine_ = nullptr;
    prepared_ = false;
    tailSampleRate_.store(0.0, std::memory_order_release);  // FR-060: no stale rate reports a tail
    return AudioEffect::terminate();
}

// FR-021 (plan 2.5.3). The base accepts whatever the host proposes, so reject:
//   (a) any audio input arrangement - no input bus exists;
//   (b) anything but exactly one output bus;
//   (c) a non-stereo output - the render path reads channelBuffers32[0] and [1].
// The rejection is NOT the guard: process() carries its own numChannels < 2
// early-out (FR-030).
tresult PLUGIN_API Processor::setBusArrangements(SpeakerArrangement* /*inputs*/, int32 numIns,
                                                 SpeakerArrangement* outputs, int32 numOuts) {
    if (numIns != 0) {
        return kResultFalse;
    }
    if (numOuts != 1) {
        return kResultFalse;
    }
    if (outputs == nullptr || outputs[0] != SpeakerArr::kStereo) {
        return kResultFalse;
    }
    return kResultTrue;
}

// FR-023 (plan 2.5.4, Q6, P-12). Refuse, never clamp: a refused rate or sample
// size leaves the processor unprepared and does NOT call the base class, so
// processSetup keeps the last accepted setup and process() takes guard 7.
tresult PLUGIN_API Processor::setupProcessing(ProcessSetup& setup) {
    // 1. Out-of-order host call: no engine -> stay unprepared.
    if (engine_ == nullptr) {
        prepared_ = false;
        return AudioEffect::setupProcessing(setup);
    }
    // 2. Q6: db_utils.h:125 (double overload) is fast-math immune; engine.h:118-119.
    const double sr = setup.sampleRate;
    if (!Krate::DSP::detail::isFinite(sr) || sr < Krate::DSP::ProfundumEngine::kMinSampleRate ||
        sr > Krate::DSP::ProfundumEngine::kMaxSampleRate) {
        prepared_ = false;
        return kResultFalse;  // the engine is NOT prepared by this call
    }
    // 2b. P-12: the base class overwrites processSetup BEFORE it refuses a size
    //     (vstaudioeffect.cpp:151-156), and guard 3 cannot catch a 64-bit block
    //     (channelBuffers32/64 share a union, ivstaudioprocessor.h:209-213).
    if (canProcessSampleSize(setup.symbolicSampleSize) != kResultTrue) {  // vstaudioeffect.cpp:170-172
        prepared_ = false;
        return kResultFalse;
    }
    // 3. engine.h:147; allocates (control thread). FR-043: the persisted seed is in force from prepare on
    //    (setSeed only stores it, engine.h:373; prepare ends in reset(), which derives the drift seeds).
    engine_->setSeed(seed_.load(std::memory_order_relaxed));
    // Block-rate T3.3 (design 2.3): no process() runs here. The curve values a parameter-only call left pending (FR-043:
    // a host may flush parameters before setup) reach the store now, before step 3a pushes it and reset() below
    // clears what the slicer holds.
    slicer_->flushPending(*this);
    // 3a. FR-064 (SC-018 AT-11): setState() may have run first. The endpoint slots and the engine setters go in
    //     BEFORE prepare: prepare resolves its initial state (voices, Mass law, dynamics, field, post stages) from
    //     the endpoints and position the engine holds (engine.h:147-196), so the first block renders the loaded
    //     state with no glide from the engine defaults. prepare keeps every pending setter, the endpoints and the
    //     target (engine.h:144-146). The runtime blob stays with process() step 9 (FR-042).
    applyEndpoints();
    pushParamsToEngine(static_cast<CompareMode>(compareMode_.load(std::memory_order_relaxed)));
    // Phase 13 P-11: the test seams ride on the shipping config; with the default member it is unchanged.
    Krate::DSP::ProfundumEngineConfig cfg = makeProfundumEngineConfig();
    cfg.seams = engineSeamsForTest_;
    engine_->prepare(sr, cfg);
    lastPushedCmp_ = static_cast<CompareMode>(compareMode_.load(std::memory_order_relaxed));  // step 3a's push
    // Block-rate T3.1 (design 2.4, 2.9): the reference cell and the slicer. No maxSlice: the engine splits on its
    // own 32-sample grid (engine.h:420-440). T3.2 (design 2.8): the engine's grid is the controller clock; the engine
    // advances it inside processBlock, the slicer only reads it. The engine lives from initialize() to terminate(),
    // so the pointer outlives every process() call.
    cell_.prepare(Krate::DSP::ControlClock::referenceTime(512, sr));
    slicer_->prepare(sr, Krate::Plugins::SliceClocks{.cell = {.clock = &cell_, .slicerAdvances = true},
                                                     .controller = {.clock = &engine_->controlClock(),
                                                                    .slicerAdvances = false},
                                                     .maxSlice = 0});
    spectrum_.prepare(sr);  // Phase 12 FR-073 (plan 4.4): control thread; every later frame carries this rate
    // 3b. FR-052 (Vorago processor.cpp:214): no note sounds across a re-prepare, so the sustain latch forgets
    //     everything without releasing.
    latch_.clearWithoutRelease();
    // 4. smoother.h:160
    outputGain_.configure(kOutputGainSmoothMs, static_cast<float>(sr));
    // 5. (step 3a applied the endpoint slots and the setters before prepare.)
    // 6.
    prepared_ = true;
    // Block-rate T3.2: arms the slicer's activation snap (snapToParameters) for the first rendered slice.
    (*slicer_).reset();
    tailSampleRate_.store(sr, std::memory_order_release);  // FR-060 (plan 4.5.7)
    return AudioEffect::setupProcessing(setup);
}

// FR-031 (plan 2.5.5, P-3). Phase 11 (plan 4.5.6): setActive(false) resets the compare to A.B (FR-033); the reset
// mode is reported to the controller when the mode actually changed, so a deactivation at A.B sends nothing. Both
// branches end in flushControllerSync() (FR-025), which allocates nothing while nothing is pending or no host
// context exists (SC-017.7).
tresult PLUGIN_API Processor::setActive(TBool state) {
    if (state != 0) {
        // Block-rate T3.1: rewinds the cell, clears pending values and the transport; T3.2: arms the activation snap
        // (snapToParameters, the output gain). No allocation (SC-017.7). T3.3: no process() runs, so the curve values
        // a parameter-only call left pending are delivered first, never cleared.
        slicer_->flushPending(*this);
        (*slicer_).reset();
        // Phase 12 FR-071 / FR-076 (plan 4.4): open the spectrum queue. Host thread, audio stopped: the SDK
        // fallback's allocations in onActivate (dataexchange.cpp:76-105) never reach the audio thread. processSetup
        // is the AudioEffect member setupProcessing() filled. The first process() probes whether it opened.
        if (dataExchangeHandler_ != nullptr) {
            dataExchangeHandler_->onActivate(processSetup);
        }
        spectrum_.reset();
        lastFrame_ = ProfundumSpectrumFrame{};
        framesPublished_ = 0;
        maxFramesPerCall_ = 0;
        skippedBlocks_ = 0;
        queueState_.store(dataExchangeHandler_ != nullptr ? SpectrumQueueState::ProbePending
                                                          : SpectrumQueueState::Closed,
                          std::memory_order_release);
    } else {
        // Phase 12 (plan 4.4): close the spectrum queue BEFORE the release and the reset.
        queueState_.store(SpectrumQueueState::Closed, std::memory_order_release);
        if (dataExchangeHandler_ != nullptr) {
            dataExchangeHandler_->onDeactivate();
        }
        // Block-rate T3.1 / T3.3: no process() runs; every pending curve value is delivered and pushed once.
        slicer_->flushPending(*this);
        // FR-052 (plan 4.5.6; Vorago processor.cpp:250): release every latched note before the reset. Processing has
        // stopped, so the engine's event queue is safe to write here.
        latch_.releaseAll([this](std::uint8_t n) noexcept {
            if (engine_ != nullptr) {
                engine_->noteOff(n);
            }
        });
        const auto ab = static_cast<std::uint8_t>(CompareMode::AB);
        if (compareMode_.exchange(ab, std::memory_order_relaxed) != ab) {
            compareSyncPending_.store(true, std::memory_order_relaxed);
        }
        if (engine_ != nullptr && prepared_) {
            engine_->setSeed(seed_.load(std::memory_order_relaxed));  // FR-043: a loaded seed takes effect here
            (*engine_).reset();  // engine.h:199-201: control thread, bounded (the engine's reset, not the unique_ptr's)
        }
    }
    const tresult result = AudioEffect::setActive(state);
    flushControllerSync();
    return result;
}

// Phase 12 FR-071 / FR-076 (plan 4.4). Shape copied from Vorago processor.cpp:262-303. The handler is built here and
// released in disconnect(); setActive() opens and closes the queue. Host thread only.
tresult PLUGIN_API Processor::connect(IConnectionPoint* other) {
    const tresult result = AudioEffect::connect(other);
    if (result == kResultTrue) {
        auto configCallback = [](DataExchangeHandler::Config& config, const ProcessSetup& /*setup*/) {
            // sizeof(ProfundumSpectrumFrame) rounded UP to the alignment: the SDK fallback allocates each block with
            // aligned_alloc(alignment, blockSize), and macOS returns null for a size that is not a multiple of it.
            constexpr uint32 kAlignment = 32;
            constexpr uint32 kBlockSize =
                ((static_cast<uint32>(sizeof(ProfundumSpectrumFrame)) + kAlignment - 1u) / kAlignment) * kAlignment;
            static_assert(kBlockSize % kAlignment == 0 && kBlockSize >= sizeof(ProfundumSpectrumFrame));
            static_assert(kBlockSize == 320u, "SC-023 / SC-030: the handler block is the 320-byte frame");
            config.blockSize = kBlockSize;
            config.numBlocks = 4;
            config.alignment = kAlignment;
            config.userContextID = kProfundumFrameUserContextId;
            return true;
        };
        dataExchangeHandler_ = std::make_unique<DataExchangeHandler>(this, configCallback);
        dataExchangeHandler_->onConnect(other, getHostContext());
    }
    return result;
}

tresult PLUGIN_API Processor::disconnect(IConnectionPoint* other) {
    // Plan 4.4: the publish gate closes first, then the handler is released, not merely idled.
    queueState_.store(SpectrumQueueState::Closed, std::memory_order_release);
    if (dataExchangeHandler_ != nullptr) {
        dataExchangeHandler_->onDisconnect(other);
        dataExchangeHandler_.reset();
    }
    return AudioEffect::disconnect(other);
}

// FR-024, FR-025, FR-029, FR-030 (plan 2.5.6, 3.2). Block-rate T3.1 (design section 4, step 1): the thread
// hand-offs stay before the shared slicer's run(); the parameter read, the event order, the slice loop, the bus
// guards and the tempo are the slicer's (block_slicer.h); the rendering is render(), the per-call publishing stays
// after run(). T3.2 (design section 4, step 2): the pushes run where a value is delivered (onParamsDelivered) or
// once after a request, and the restore hand-off is consumed before run().
tresult PLUGIN_API Processor::process(ProcessData& data) {
    const Krate::DSP::ScopedDenormalMode denormalGuard;  // FIRST statement (FR-024.1)
    // Plan 4.5.1 step 1: the compare mode is read ONCE per call (FR-032).
    cmp_ = static_cast<CompareMode>(compareMode_.load(std::memory_order_relaxed));
    // Block-rate T3.2 (design section 3 Profundum (4)): the push runs where a value is delivered, so a compare mode
    // that differs from the one last pushed (a kMsgCompare, the reset to A.B in setActive(false) or setState) asks
    // for one push in this call. Taken here, after the once-per-call read (FR-032), never in notify.
    if (cmp_ != lastPushedCmp_) {
        slicer_->requestParamPush();
    }
    applyPendingCopy();  // step 2, FR-030: before the parameters, so a same-block edit lands on top of the copy
    out_ = Krate::Plugins::resolveMainOut(data);  // FR-030 guards 2-4 and 6 (process_bus.h)
    callRenders_ = out_.valid && data.numSamples > 0 && prepared_ && engine_ != nullptr;
    // Plan 4.5.1 step 6 (FR-052): setState asked for the latch to forget everything without releasing. Block-rate T3.3:
    // taken before every call that can dispatch events (a zero-length call dispatches them too, BR-126).
    if (prepared_ && engine_ != nullptr && clearLatchPending_.exchange(false, std::memory_order_acquire)) {
        latch_.clearWithoutRelease();
    }
    if (callRenders_) {
        // Phase 12 FR-071 (plan 4.4): the one-time queue probe. The SDK gives the processor no open / closed signal
        // (onActivate returns void), so the first process() after activation asks for a block, once, on the audio
        // thread ("call only in process call", dataexchange.h:90). Nothing was sent in this activation and
        // numBlocks = 4, so an invalid block means the queue did not open; a valid one stays locked as the current
        // block until the first publish sends it (lockBlock, dataexchange.cpp:249-250). ProbePending implies a
        // handler exists.
        if (queueState_.load(std::memory_order_acquire) == SpectrumQueueState::ProbePending) {
            const Steinberg::Vst::DataExchangeBlock block = dataExchangeHandler_->getCurrentOrNewBlock();
            const bool open = block.blockID != Steinberg::Vst::InvalidDataExchangeBlockID && block.data != nullptr &&
                              block.size >= sizeof(ProfundumSpectrumFrame);
            queueState_.store(open ? SpectrumQueueState::Open : SpectrumQueueState::Closed,
                              std::memory_order_release);
        }
        spectrumOn_ = queueState_.load(std::memory_order_relaxed) == SpectrumQueueState::Open || spectrumForced_;
        lastSliceCount_ = 0;
        // Block-rate T3.2 (BR-244, design section 3 Profundum (5)): the restore hand-off is consumed BEFORE the
        // block's parameter points. The endpoints and morph fields the state loaded reach the engine first, so a
        // restore's re-snap (restoreMorphRuntime -> resetDependents) lands on the LOADED state; this call's t = 0
        // automation then arrives through onParamsDelivered and slews as in an instance without setState (plan
        // 4.5.1 step 9: endpoints, then the explicit morph fields, then the runtime blob).
        if (restorePending()) {
            applyEndpoints();
            pushParamsToEngine(cmp_);
            applyPendingRestore();
        }
    }

    // FR-024.2 / FR-025 / FR-052: every parameter point and event of the call, a call without samples or output
    // included (onParam / onEvent decide what such a call applies).
    const tresult result = slicer_->run(data, *this, Krate::Plugins::SliceOptions{.needsAudioOut = true});
    // Block-rate T3.3 (FR-024.2, FR-043): an unprepared processor has no reference cell, so no tick would ever deliver
    // a curve value; they reach the store at once, as setupProcessing would deliver them.
    if (!prepared_ || engine_ == nullptr) {
        slicer_->flushPending(*this);
    }

    if (callRenders_) {
        // Plan 4.5.1 step 12 (FR-041, FR-032): publish the runtime blob of every rendered block, on the cmp read
        // once at the top of this call, and freeze the publication while the compare is A or B.
        // FR-042: the consumed restore sequence is marked applied only AFTER the publication, so getState keeps
        // writing the loaded blob until the restored engine's own blob has been published (plan 4.5.2 precedence
        // 1).
        if (cmp_ == CompareMode::AB) {
            publishRuntime();
            restoreAppliedSeq_.store(restoreSeenSeq_, std::memory_order_release);
        }
        publishSpectrumFrame();  // Phase 12 FR-071 (plan 4.4): at most one frame per call, after the slice loop
        data.outputs[0].silenceFlags = 0;  // FR-024.6: every rendered block
    } else if (out_.valid && data.numSamples > 0) {
        data.outputs[0].silenceFlags = 3;  // guard 7, the not-ready path: render() wrote zeros
    }
    return result;
}

// ---- Block-rate T3.1: the HostBlockSlicer handler ----

// Block-rate T3.3 (design section 3 Profundum (3), 2.3): the MIDI-mapped Pitch Bend, Mod Wheel and Channel Pressure are
// Controller (every point a step, delivered at the engine's 32-sample tick); Sustain is a Pedal (transitions at their
// offsets, after the notes at the same offset, FR-052); every ID the controller registers with stepCount > 0 is
// Discrete (at its offset); every other ID is Continuous (the host's curve on the reference cell).
// Profundum_BlockRate_Policy_registered holds the table to the controller's registration.
Krate::Plugins::AutomationPolicy Processor::policyOf(ParamID id) noexcept {
    using Krate::Plugins::AutomationPolicy;
    if (id == kSustainPedalId) {
        return AutomationPolicy::Pedal;
    }
    if (id == kPitchBendId || id == kModWheelId || id == kChannelPressureId) {
        return AutomationPolicy::Controller;
    }
    return std::binary_search(kSteppedParamIds.begin(), kSteppedParamIds.end(), id) ? AutomationPolicy::Discrete
                                                                                     : AutomationPolicy::Continuous;
}

// Block-rate T3.43 (ruling 2026-12-04, row "T3.42 (c)"): an Edit Target step re-targets every E-parameter, the IDs
// whose kParamRoutes kind is RouteKind::Sound (onParam routes them to the endpoint the Edit Target in force selects), so
// such an ID's next curve value is delivered again when equal: Mass 0 on A, Edit Target B, Mass 0 writes B
// (Profundum_MassPerformanceOffset). No other step re-targets anything; every other ID stays change-only.
bool Processor::retargets(ParamID stepId, ParamID id) noexcept {
    return stepId == kMorphEditTargetId && id < static_cast<ParamID>(kNumRoutedIds) &&
           kParamRoutes[id].kind == RouteKind::Sound;
}

// FR-010 / FR-011 (plan 4.5.1 step 3). The value arrives finite and clamped to [0, 1] (block_automation.h).
//   Edit Target: applied at its offset. An Edit Target change alone writes nothing else (SC-009 #2);
//   a continuous E-parameter (a Sound route): written at once to the slot of the Edit Target in force when it is
//     delivered. The slicer delivers every pending curve value before a step (design 2.3), so an edit made before
//     an Edit Target point reaches the endpoint it was made for;
//   a stepped E-parameter (a Sound route, Discrete): a step of the same position as an Edit Target point, delivered
//     in queue order, so it is held until onParamsDelivered routes it to the slot the position's final Edit Target
//     selects, whatever the queue order (FR-010 pass 2);
//   Sustain Pedal (FR-052): the display mirror, then the latch, only on a prepared engine; an unprepared call drops
//     the transition (Vorago processor.cpp:839-846);
//   everything else: routed by kParamRoutes at once (the slot argument is read only for Sound routes).
void Processor::onParam(ParamID id, double value, Krate::Plugins::AutomationPolicy /*policy*/) noexcept {
    if (id == kSustainPedalId) {
        static_cast<void>(handlePerformanceParamChange(perfParams_, kSustainPedalId, value));
        if (prepared_ && engine_ != nullptr) {
            applyPedalPoint(value >= 0.5);
        }
        return;
    }
    if (id == kMorphEditTargetId) {
        static_cast<void>(handleMorphControlParamChange(morphParams_, kMorphEditTargetId, value));
        return;
    }
    if (id < static_cast<ParamID>(kNumRoutedIds) && kParamRoutes[id].kind == RouteKind::Sound &&
        policyOf(id) == Krate::Plugins::AutomationPolicy::Discrete) {
        for (std::size_t k = 0; k < numHeldSoundSteps_; ++k) {
            if (heldSoundSteps_[k].first == id) {
                heldSoundSteps_[k].second = value;  // the last point of an ID at this position wins
                return;
            }
        }
        heldSoundSteps_[numHeldSoundSteps_++] = {id, value};  // countSteppedSoundRoutes() static_assert
        return;
    }
    routeParamChange(endpoints_[morphParams_.editTarget.load(std::memory_order_relaxed) == 1 ? 1u : 0u], id, value);
}

// Block-rate T3.2 (design 2.4, section 3 Profundum (4)): once per position with deliveries, and once after a request
// (setState, a copy, a compare change), also in a call with no samples. The setters are pending stores the engine
// latches at its next grid point, so a value flushed in a zero-length call takes effect at the same engine position
// as when the next rendered call pushed it. T3.3: it runs at a cell tick when a Continuous value moved, at the engine's
// tick when a controller value arrived, at each Discrete step's offset, and once after a request.
void Processor::onParamsDelivered(std::size_t /*offset*/) noexcept {
    // FR-010 pass 2, prepared or not (FR-024.2): the stepped E-parameter values of this position to the slot the
    // position's final Edit Target selects.
    EndpointParams& slot = endpoints_[morphParams_.editTarget.load(std::memory_order_relaxed) == 1 ? 1u : 0u];
    for (std::size_t k = 0; k < numHeldSoundSteps_; ++k) {
        routeParamChange(slot, heldSoundSteps_[k].first, heldSoundSteps_[k].second);
    }
    numHeldSoundSteps_ = 0;
    if (!prepared_ || engine_ == nullptr) {
        return;
    }
    applyEndpoints();          // plan 4.5.1 step 7 (FR-013, FR-055)
    pushParamsToEngine(cmp_);  // step 8, FR-024.4 (change-only no-ops in the engine)
    outputGain_.setTarget(globalParams_.outputGain.load(std::memory_order_relaxed));  // smoother.h:170
    lastPushedCmp_ = cmp_;
}

// Block-rate T3.2 (design 2.4): the first slice after slicer_->reset() (setActive(true), setupProcessing). The output
// gain starts at its target, with no glide from the previous activation's value.
void Processor::snapToParameters() noexcept {
    outputGain_.setTarget(globalParams_.outputGain.load(std::memory_order_relaxed));  // smoother.h:170
    outputGain_.snapTo(outputGain_.getTarget());                                     // smoother.h:263
}

// FR-026 / FR-052, block-rate T3.3 (BR-126, design 2.4 zero-length rule): every event reaches the engine at its offset,
// also in a call with no samples or no output, where it acts as an event at offset 0 of the next call. The dispatch is
// latch-aware, so a pedal-held note-off stays latched.
void Processor::onEvent(const Event& e) noexcept {
    if (prepared_ && engine_ != nullptr) {
        dispatchEvent(e);
    }
}

// One slice [offset, offset + n) of the call. No slice cap: the engine splits on its own 32-sample grid
// (engine.h:420-440).
void Processor::render(std::size_t offset, std::size_t n, const Krate::DSP::BlockContext& ctx) noexcept {
    float* const outL = out_.left + offset;
    float* const outR = out_.right + offset;
    if (!prepared_ || engine_ == nullptr) {  // guard 7: the not-ready path
        std::fill_n(outL, n, 0.0f);
        std::fill_n(outR, n, 0.0f);
        return;
    }
    // FR-027 (HostTransport): the last valid tempo (kTempoValid, finite, above 0), 120 before any. One tempo per host
    // block (R15) and every block start is a slice start, so the engine sees it from the same sample in every cut.
    engine_->setTempoBpm(static_cast<float>(ctx.tempoBPM));
    if (spectrumOn_) {
        // Phase 12 FR-072 (plan 4.4, 5.1): sub-slice at the engine's own grid points only, where processBlock
        // already splits, so the gridStep / renderChunk sequence (and every float operation) is unchanged.
        // After each completed interval the producer reads the focus voice through const accessors.
        // Block-rate T3.2 (design section 3 Profundum (6)): the grid is the engine's ControlClock.
        const Krate::DSP::ControlClock& clk = engine_->controlClock();
        std::size_t done = 0;
        while (done < n) {
            const std::size_t toGrid = clk.interval() - clk.phase();
            const std::size_t m = std::min(n - done, toGrid);
            engine_->processBlock(outL + done, outR + done, m);
            if (clk.atTick()) {
                spectrum_.onInterval(*engine_);
            }
            done += m;
        }
    } else {
        engine_->processBlock(outL, outR, n);  // engine.h:422; no scratch (FR-029)
    }
    applyOutputGain(outL, outR, n);
    ++lastSliceCount_;
}

// FR-032 (plan 2.5.9, Q5) as amended by R9 (a) (block-rate T5.47): the limiter look-ahead, 1.4512 ms, in samples at
// the last rate setupProcessing accepted (64 before any, the 44.1 kHz value); constant regardless of prepared_ at
// one rate. Never engine_->latencySamples(), which reads 0 until prepare. No restartComponent, no IMessage and no
// kLatencyChanged (SC-014): the rate changes only through setupProcessing, while the plug-in is inactive.
uint32 PLUGIN_API Processor::getLatencySamples() {
    if (engine_ == nullptr) {
        return 0u;
    }
    const double fs = tailSampleRate_.load(std::memory_order_acquire);
    return static_cast<uint32>(Krate::DSP::ProfundumEngine::limiterLookaheadSamplesAt(fs > 0.0 ? fs : 44100.0));
}

// FR-060 (plan 4.5.7): ceil((R_eff + 1250) * fs / 1000) + the look-ahead. R = max of the two endpoint slots' amp release
// (leaf 21); R_eff applies the Tight <-> Loose contribution with apply()'s law (profundum_macro_matrix.h:245, :260-267):
// skipped at +-0, else clamp(R * 2^c) in float. The 1250 ms term is Phase 10 ruling D-1's exact-zero reading of the
// DC blocker after voice silence; the last term is the limiter look-ahead at fs (R9 (a): 1.4512 ms, 64 samples at
// 44.1 kHz; ProfundumEngine::limiterLookaheadSamplesAt). Atomics and a
// stack-local matrix only: valid on any thread, allocation-free.
uint32 PLUGIN_API Processor::getTailSamples() {
    const double fs = tailSampleRate_.load(std::memory_order_acquire);
    if (!(fs > 0.0)) {
        return 0u;  // before setupProcessing, or after terminate
    }
    const float r = std::max(
        std::bit_cast<float>(endpoints_[0].leaf[kLeafAmpReleaseMs].load(std::memory_order_relaxed)),
        std::bit_cast<float>(endpoints_[1].leaf[kLeafAmpReleaseMs].load(std::memory_order_relaxed)));
    Krate::DSP::ProfundumMacroMatrix m;
    m.setMacros(macroValues(macroParams_));
    const float c = m.contributions()[static_cast<std::size_t>(Krate::DSP::ProfundumMacroTarget::AmpReleaseOct)];
    float rEff = r;
    if ((std::bit_cast<std::uint32_t>(c) & 0x7FFFFFFFu) != 0u) {  // apply()'s +-0 skip (isNonZero)
        const float v = r * std::exp2(c);                          // float, as scaleTimeClamped
        if (Krate::DSP::detail::isFinite(v)) {
            rEff = std::clamp(v, Krate::DSP::kMinEnvelopeTimeMs, Krate::DSP::kMaxEnvelopeTimeMs);
        }
    }
    // Block-rate T3.1 / T3.35: the exact millisecond ceiling of process_bus.h (fast-math safe).
    return Krate::Plugins::tailSamplesFromMilliseconds(static_cast<double>(rEff) + 1250.0, fs, false) +
           static_cast<uint32>(Krate::DSP::ProfundumEngine::limiterLookaheadSamplesAt(fs));
}

// FR-040 / FR-042 / FR-044 / FR-046 (plan 4.5.3). Touches the atomics only: NO engine call. The next
// process() (or setupProcessing) applies the loaded values. The one reader (parameters/component_state.h) refuses a
// future version before any field is read, and gives every field the stream does not carry (a v1 stream's Phase 11
// fields, a v2 stream's names and Morph Modulation block, anything after a cut) its default.
tresult PLUGIN_API Processor::setState(IBStream* state) {
    ComponentState loaded;
    if (readComponentState(state, loaded) != kResultTrue) {
        return kResultFalse;
    }
    applyGlobalState(loaded.global, globalParams_);
    applyMacroState(loaded.macro, macroParams_);
    applyNoteState(loaded.note, noteParams_);
    applyMorphControlState(loaded.morph, morphParams_);
    applyMorphModState(loaded.morphMod, morphModParams_);
    seed_.store(loaded.seed, std::memory_order_relaxed);
    for (std::size_t e = 0; e < endpoints_.size(); ++e) {
        endpoints_[e].store(leafBitsOf(loaded.endpoints[e]));
        endpoints_[e].dirty.store(true, std::memory_order_relaxed);
    }
    // FR-042: the loaded blob is handed to the audio thread; a stream that did not carry it whole cancels instead
    // (five zero words: version byte 0, never passed to the engine).
    publishRestore(loaded.runtimeLoaded ? loaded.runtime : RuntimeBlob{});
    {
        const std::scoped_lock lock(namesMutex_);
        names_ = loaded.names;
    }
    // Always, for both versions (FR-033, FR-046, FR-052, FR-025): the compare resets to A.B, and both endpoints
    // and the compare mode are reported to the controller.
    compareMode_.store(static_cast<std::uint8_t>(CompareMode::AB), std::memory_order_relaxed);
    compareSyncPending_.store(true, std::memory_order_relaxed);
    resetPerformanceParams(perfParams_);
    clearLatchPending_.store(true, std::memory_order_relaxed);
    for (EndpointParams& slot : endpoints_) {
        slot.syncPending.store(true, std::memory_order_relaxed);
    }
    // Block-rate T3.2 (design 2.4): the loaded values reach the engine through one push at the next call (an atomic;
    // no engine member is written here). Pending curve values of the old state are dropped there.
    slicer_->requestStateLoaded();
    flushControllerSync();
    return kResultOk;
}

// FR-040 / FR-041 (plan 4.5.3): the v2 body, little-endian, then (Phase 12, plan 4.5) the two name blocks: the
// 574-byte v3 layout; Phase 14 appends the Morph Modulation block (610 bytes). The endpoints come from the slots, never
// from the engine, so the bytes depend neither on the audio thread nor on Mod Wheel / Channel Pressure (FR-056).
tresult PLUGIN_API Processor::getState(IBStream* state) {
    if (state == nullptr) {
        return kResultFalse;
    }
    ComponentState snapshot;
    snapshot.global = toGlobalState(globalParams_);
    snapshot.macro = toMacroState(macroParams_);
    snapshot.note = toNoteState(noteParams_);
    snapshot.morph = toMorphControlState(morphParams_);
    snapshot.morphMod = toMorphModState(morphModParams_);
    snapshot.seed = seed_.load(std::memory_order_relaxed);
    // FR-040: the endpoints come from the slots, never from the engine.
    for (std::size_t e = 0; e < endpoints_.size(); ++e) {
        snapshot.endpoints[e] = morphStateFromLeafBits(endpoints_[e].load());
    }
    // Block-rate T3.3 (design 2.3, THREADING): the values the slicer holds for their tick (a host that flushed a
    // parameter while no audio ran) are laid onto the image, never through a handler and never into an atomic.
    const std::size_t editTarget = morphParams_.editTarget.load(std::memory_order_relaxed) == 1 ? 1u : 0u;
    slicer_->readPending([&snapshot, editTarget](ParamID id, double v) noexcept {
        applyPendingToSnapshot(snapshot, editTarget, id, v);
    });
    // Plan 4.5.2 precedence 1 -> 2 -> 3: a loaded blob the audio thread has not yet applied and published
    // (so load-then-save is byte-stable), else the last blob published while the compare was A.B, else the
    // synthesized blob of the registered morph-control values.
    RuntimeBlob blob{};
    if (!readPendingRestore(blob) && !readPublishedRuntime(blob)) {
        blob = synthesizedRuntimeBlob(snapshot.morph);
    }
    snapshot.runtime = blob;
    {
        const std::scoped_lock lock(namesMutex_);
        snapshot.names = names_;
    }
    // The one writer of the Profundum state layout (parameters/component_state.h)
    if (writeComponentState(snapshot, state) != kResultTrue) {
        return kResultFalse;
    }
    flushControllerSync();  // FR-025: a flush point (the Linux path has no timer)
    return kResultOk;
}

// FR-030 / FR-031 / FR-025 (plan 4.5.5). Non-audio thread. The request is stored in an atomic (copy, compare) or
// marks every report pending (sync pull); either way the sender runs at once, so the reply carries the compare
// mode the processor now holds. An out-of-range attribute stores nothing. Every other message -> the base class.
tresult PLUGIN_API Processor::notify(IMessage* message) {
    if (message == nullptr) {
        return kInvalidArgument;
    }
    // Phase 13 FR-031, state-path-audit: the shared preset state messages. A browser load hands over the whole
    // component stream and setState applies it (the restore hand-off, the names, the compare reset and
    // flushControllerSync), its result returned as is; a save asks for getState's bytes. Non-audio thread.
    {
        tresult result = kResultFalse;
        if (Krate::Plugins::handlePresetStateMessage(*this, message, result)) {
            return result;
        }
    }
    const FIDString id = message->getMessageID();
    IAttributeList* attrs = message->getAttributes();
    if (FIDStringsEqual(id, kMsgCopyEndpoint)) {
        int64 from = -1;
        if (attrs != nullptr && attrs->getInt("from", from) == kResultOk && (from == 0 || from == 1)) {
            copyRequest_.store(static_cast<std::int32_t>(from), std::memory_order_release);
        }
    } else if (FIDStringsEqual(id, kMsgCompare)) {
        int64 mode = -1;
        if (attrs != nullptr && attrs->getInt("mode", mode) == kResultOk && mode >= 0 &&
            mode <= static_cast<int64>(CompareMode::B)) {
            compareMode_.store(static_cast<std::uint8_t>(mode), std::memory_order_relaxed);
            compareSyncPending_.store(true, std::memory_order_relaxed);
        }
    } else if (FIDStringsEqual(id, kMsgRequestSync)) {
        for (EndpointParams& slot : endpoints_) {
            slot.syncPending.store(true, std::memory_order_relaxed);
        }
        compareSyncPending_.store(true, std::memory_order_relaxed);
    } else if (FIDStringsEqual(id, kMsgEndpointName)) {
        // Phase 12 FR-047 / R-13 (plan 4.5): validate the endpoint, sanitise the bytes, store under the mutex.
        // An empty result stores the default name. Nothing is reported back, so no flushControllerSync.
        int64 endpoint = -1;
        const void* data = nullptr;
        uint32 size = 0;
        if (attrs != nullptr && attrs->getInt("endpoint", endpoint) == kResultOk && (endpoint == 0 || endpoint == 1) &&
            attrs->getBinary("name", data, size) == kResultOk) {
            const std::string_view raw =
                (data != nullptr) ? std::string_view(static_cast<const char*>(data), size) : std::string_view{};
            const auto e = static_cast<std::size_t>(endpoint);
            const EndpointName name = nameOrDefault(sanitizeEndpointName(raw), endpointOfIndex(e));
            const std::scoped_lock lock(namesMutex_);
            names_[e] = name;
        }
        return kResultOk;
    } else {
        return AudioEffect::notify(message);
    }
    flushControllerSync();
    return kResultOk;
}

// Phase 12 FR-047: the processor's copy of one endpoint name, taken under the mutex (non-audio threads).
EndpointName Processor::endpointNameForTest(Krate::DSP::BassMorphEngine::Endpoint e) const {
    const std::scoped_lock lock(namesMutex_);
    return names_[e == Krate::DSP::BassMorphEngine::Endpoint::B ? 1u : 0u];
}

// FR-025: the 50 ms SDK timer (Windows / macOS), on the thread that created it; never the audio thread.
void Processor::onTimer(Steinberg::Timer* /*timer*/) {
    flushControllerSync();
}

// FR-025 sender (plan 4.5.4). Non-audio threads only: it allocates IMessages, and no path from process() reaches
// it. Each flag is taken with exchange(acq_rel) BEFORE its slots are read, so an audio-thread edit made during the
// send sets the flag again and is reported by the next call. A message that cannot be allocated (no host context)
// leaves its flag set. flushBusy_ makes a concurrent or re-entrant call return at once; its flags stay set. The
// blobs carry the persisted slots, never the Mass performance offset (FR-056).
void Processor::flushControllerSync() noexcept {
    if (flushBusy_.test_and_set(std::memory_order_acquire)) {
        return;
    }
    for (std::size_t e = 0; e < endpoints_.size(); ++e) {
        EndpointParams& slot = endpoints_[e];
        if (!slot.syncPending.exchange(false, std::memory_order_acq_rel)) {
            continue;
        }
        const EndpointBlob blob = serializeSlot(slot);
        IPtr<IMessage> msg = owned(allocateMessage());
        IAttributeList* attrs = (msg.get() != nullptr) ? msg->getAttributes() : nullptr;
        if (attrs == nullptr) {
            slot.syncPending.store(true, std::memory_order_relaxed);
            continue;
        }
        msg->setMessageID(kMsgEndpoint);
        attrs->setInt("endpoint", static_cast<int64>(e));
        attrs->setBinary("blob", blob.data(), static_cast<uint32>(blob.size()));
        static_cast<void>(sendMessage(msg));
    }
    if (compareSyncPending_.exchange(false, std::memory_order_acq_rel)) {
        IPtr<IMessage> msg = owned(allocateMessage());
        IAttributeList* attrs = (msg.get() != nullptr) ? msg->getAttributes() : nullptr;
        if (attrs == nullptr) {
            compareSyncPending_.store(true, std::memory_order_relaxed);
        } else {
            msg->setMessageID(kMsgCompareMode);
            attrs->setInt("mode", static_cast<int64>(compareMode_.load(std::memory_order_relaxed)));
            static_cast<void>(sendMessage(msg));
        }
    }
    flushBusy_.clear(std::memory_order_release);
}

// ---- private helpers (T004 STUBS: empty) ----

// FR-030 (plan 4.5.1 step 2), audio thread: a pending Copy request copies the 62 source slot words into the
// destination and marks it dirty (the engine endpoint) and syncPending (the controller report). Atomic loads and
// stores only.
void Processor::applyPendingCopy() noexcept {
    const std::int32_t from = copyRequest_.exchange(-1, std::memory_order_acq_rel);
    if (from != 0 && from != 1) {
        return;
    }
    const EndpointParams& src = endpoints_[static_cast<std::size_t>(from)];
    EndpointParams& dst = endpoints_[static_cast<std::size_t>(1 - from)];
    dst.store(src.load());
    dst.dirty.store(true, std::memory_order_release);
    dst.syncPending.store(true, std::memory_order_release);
    // Block-rate T3.2: the copied endpoint reaches the engine through one push in this call. Requested here, after the
    // copy, never in notify: a push taken before the copy is applied would miss it.
    slicer_->requestParamPush();
}

// FR-010 (plan 4.3 route table). id >= kNumRoutedIds or a None route: ignored.
// ID 5 (Sustain Pedal) never arrives here: onParam hands its transitions to applyPedalPoint (FR-052).
void Processor::routeParamChange(EndpointParams& slot, ParamID id, double value) noexcept {
    if (id >= static_cast<ParamID>(kNumRoutedIds)) {
        return;
    }
    switch (kParamRoutes[id].kind) {
        case RouteKind::Global:
            handleGlobalParamChange(globalParams_, id, value);
            return;
        case RouteKind::Macro:
            handleMacroParamChange(macroParams_, id, value);
            return;
        case RouteKind::Performance:
            static_cast<void>(handlePerformanceParamChange(perfParams_, id, value));
            return;
        case RouteKind::Sound:
            static_cast<void>(handleSoundParamChange(slot, id, value));
            return;
        case RouteKind::Note:
            handleNoteParamChange(noteParams_, id, value);
            return;
        case RouteKind::MorphControl:
            static_cast<void>(handleMorphControlParamChange(morphParams_, id, value));
            return;
        case RouteKind::MorphMod:  // Phase 14 FR-020
            static_cast<void>(handleMorphModParamChange(morphModParams_, id, value));
            return;
        case RouteKind::None:
            return;
    }
}

// FR-013 / FR-055 (plan 4.5.1 step 7, plan 5). c = clamp(Mod Wheel + Channel
// Pressure, 0, 1); a change of its bits marks both endpoints dirty. A dirty slot
// is assembled into a MorphState; when c != 0 its Mass is offset by c * (hi - lo)
// and clamped to the Mass row of kLawTable (the slot itself is never written).
// When c == 0 the add is skipped, so the assembled leaf is bit-identical to the
// slot. A rejected state is counted (FR-067).
// Phase 14 C-7 / FR-022: with Source = Mod Wheel and Amount != 0 the wheel drives Morph only, so c drops the wheel
// term; every other case keeps today's expression and operand order, so its endpoints are bit-identical. A hand-over
// change flips c's bits and re-sends both endpoints through the dirty path below.
void Processor::applyEndpoints() noexcept {
    const float cp = perfParams_.channelPressure.load(std::memory_order_relaxed);
    const float c = morphModHandsWheelToMorph(morphModParams_)
                        ? std::clamp(cp, 0.0f, 1.0f)
                        : std::clamp(perfParams_.modWheel.load(std::memory_order_relaxed) + cp, 0.0f, 1.0f);
    if (std::bit_cast<std::uint32_t>(c) != std::bit_cast<std::uint32_t>(lastPerfOffsetC_)) {
        lastPerfOffsetC_ = c;
        endpoints_[0].dirty.store(true, std::memory_order_relaxed);
        endpoints_[1].dirty.store(true, std::memory_order_relaxed);
    }
    const FieldInfo& massLaw = lawOf(kMassLeaf);
    for (std::size_t e = 0; e < endpoints_.size(); ++e) {
        if (!endpoints_[e].dirty.exchange(false, std::memory_order_acq_rel)) {
            continue;
        }
        MorphState s = morphStateFromLeafBits(endpoints_[e].load());
        if (c != 0.0f) {
            s.mass = std::clamp(s.mass + c * (massLaw.hi - massLaw.lo), massLaw.lo, massLaw.hi);
        }
        const auto which =
            (e == 1u) ? Krate::DSP::BassMorphEngine::Endpoint::B : Krate::DSP::BassMorphEngine::Endpoint::A;
        if (!engine_->setEndpoint(which, s)) {
            endpointRejections_.fetch_add(1u, std::memory_order_relaxed);
        }
    }
}

// FR-023.5, FR-024.4, FR-014 (plan 4.5.1 step 8): O(1) pending stores, no
// allocation. A value equal to the applied one changes nothing at the next grid
// point. The morph position is compare-aware on the caller's cmp: A -> 0,
// B -> 1, AB -> the registered (sanitised) position.
void Processor::pushParamsToEngine(CompareMode cmp) noexcept {
    using Engine = Krate::DSP::ProfundumEngine;
    const int mode = globalParams_.voiceMode.load(std::memory_order_relaxed);
    engine_->setVoiceMode(mode == 1 ? Engine::VoiceMode::Poly : Engine::VoiceMode::Mono);  // engine.h:326
    engine_->setPolyphony(static_cast<std::size_t>(
        clampPolyphony(globalParams_.polyphony.load(std::memory_order_relaxed))));  // engine.h:330
    engine_->setOutputCeilingDb(globalParams_.outputCeilingDb.load(std::memory_order_relaxed));  // engine.h:364
    engine_->setMacros(macroValues(macroParams_));  // engine.h:371

    pushNoteParams(noteParams_, *engine_);  // note_params.h: the eight change-only setters
    engine_->setPitchBend(2.0f * perfParams_.pitchBendNorm.load(std::memory_order_relaxed) - 1.0f);  // FR-051
    engine_->setMorphRampMs(morphParams_.rampMs.load(std::memory_order_relaxed));
    const int anchorMode = morphParams_.anchorMorphMode.load(std::memory_order_relaxed);
    if (anchorMode >= 0 && anchorMode < kNumAnchorMorphModes) {
        engine_->setAnchorMorphMode(static_cast<Krate::DSP::BassMorphEngine::AnchorMorphMode>(anchorMode));
    }
    float position = morphParams_.position.load(std::memory_order_relaxed);
    if (cmp == CompareMode::A) {
        position = 0.0f;
    } else if (cmp == CompareMode::B) {
        position = 1.0f;
    }
    engine_->setMorphPosition(position);
    // Phase 14 FR-021: the modulation config, the Mod Wheel (C-7) and the Compare A / B bypass (C-8) on every push.
    engine_->setMorphModulation(morphModConfigOf(morphModParams_));
    engine_->setMorphModWheel(perfParams_.modWheel.load(std::memory_order_relaxed));
    engine_->setMorphModBypass(cmp != CompareMode::AB);
}

// FR-026 / FR-052 (plan 3.2, 4.5.1; Vorago processor.cpp:1131-1153). A pitch
// outside [0, 127] is dropped before the uint8_t cast; every other event type is
// ignored. Latch-aware: a note-on marks the key held (a re-strike clears its latch
// mark), and a note-off - or a velocity-0 note-on - reaches the engine only when
// the latch does not defer it (pedal down).
void Processor::dispatchEvent(const Event& e) noexcept {
    switch (e.type) {
        case Event::kNoteOnEvent: {
            if (!isMidiPitch(e.noteOn.pitch)) {
                return;
            }
            const auto pitch = static_cast<std::uint8_t>(e.noteOn.pitch);
            if (e.noteOn.velocity > 0.0f) {
                latch_.noteOn(pitch);
                spectrum_.noteOnArrived(pitch);  // Phase 12 FR-074 (plan 4.3.2): the focus rule's arrival order
                engine_->noteOn(pitch, quantiseVelocity(e.noteOn.velocity));  // engine.h:264
            } else if (latch_.noteOff(pitch)) {  // velocity 0 == note-off, through the latch
                engine_->noteOff(pitch);         // engine.h:280
            }
            return;
        }
        case Event::kNoteOffEvent: {
            if (!isMidiPitch(e.noteOff.pitch)) {
                return;
            }
            const auto pitch = static_cast<std::uint8_t>(e.noteOff.pitch);
            if (latch_.noteOff(pitch)) {  // false: the pedal is down, the note is latched (FR-052)
                engine_->noteOff(pitch);  // engine.h:280
            }
            return;
        }
        default:
            return;
    }
}

// FR-052: one pedal transition; a down -> up releases every latched note whose key is not held, ascending.
void Processor::applyPedalPoint(bool down) noexcept {
    latch_.setPedal(down, [this](std::uint8_t n) noexcept { engine_->noteOff(n); });
}

// FR-028 (plan 2.5.6, 3.1): one smoother step per output sample, in place, after
// the limiter. g is in [0, 1], so |out| <= the ceiling still holds.
// Phase 12 FR-071 (plan 4.4), audio thread, end of process(): takes the newest staged frame (the producer keeps only
// one, so at most one per call), counts it, and sends it when the queue is open. A call that finds no usable block
// skips the frame and never retries it (Vorago processor.cpp:556-561). Allocation-free: the fallback's blocks were
// allocated in onActivate, and sendCurrentBlock only moves a locked block.
void Processor::publishSpectrumFrame() noexcept {
    if (!spectrum_.takeFrame(lastFrame_)) {
        return;
    }
    ++framesPublished_;
    constexpr std::uint32_t kFramesThisCall = 1;
    maxFramesPerCall_ = std::max(maxFramesPerCall_, kFramesThisCall);
    if (queueState_.load(std::memory_order_relaxed) != SpectrumQueueState::Open) {
        return;  // the seam arm, or a closed queue
    }
    const DataExchangeBlock block = dataExchangeHandler_->getCurrentOrNewBlock();
    if (block.blockID == InvalidDataExchangeBlockID || block.data == nullptr ||
        block.size < sizeof(ProfundumSpectrumFrame)) {
        ++skippedBlocks_;
        return;
    }
    std::memcpy(block.data, &lastFrame_, sizeof(ProfundumSpectrumFrame));
    static_cast<void>(dataExchangeHandler_->sendCurrentBlock());
}

void Processor::applyOutputGain(float* outL, float* outR, std::size_t n) noexcept {
    for (std::size_t s = 0; s < n; ++s) {
        const float g = outputGain_.process();  // smoother.h:197
        outL[s] *= g;
        outR[s] *= g;
    }
}

// FR-041 (plan 4.5.2) writer, audio thread only, once per rendered block while the compare is A.B. A Boehm
// seqlock: the sequence goes odd, the words are stored, the sequence goes even. Lock-free, never waits.
void Processor::publishRuntime() noexcept {
    RuntimeBlob buf{};
    if (engine_->serializeMorphRuntime(buf.data(), buf.size()) != buf.size()) {
        return;  // cannot happen for a 20-byte buffer (bass_morph_engine.h:234); publish nothing rather than garbage
    }
    std::array<std::uint32_t, kRuntimeWords> w{};
    std::memcpy(w.data(), buf.data(), buf.size());
    const std::uint32_t seq = rtSeq_.load(std::memory_order_relaxed);
    rtSeq_.store(seq + 1u, std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_release);
    for (std::size_t i = 0; i < kRuntimeWords; ++i) {
        rtWords_[i].store(w[i], std::memory_order_relaxed);
    }
    rtSeq_.store(seq + 2u, std::memory_order_release);
    rtPublished_.store(true, std::memory_order_release);
}

// FR-041 (plan 4.5.2) reader, any non-audio thread (getState). Up to kRuntimeReadTries tries; false if nothing
// was ever published or every try overlapped a write (the caller then writes the synthesized blob).
bool Processor::readPublishedRuntime(RuntimeBlob& out) const noexcept {
    if (!rtPublished_.load(std::memory_order_acquire)) {
        return false;
    }
    for (int attempt = 0; attempt < kRuntimeReadTries; ++attempt) {
        const std::uint32_t s1 = rtSeq_.load(std::memory_order_acquire);
        if ((s1 & 1u) != 0u) {
            continue;  // a write is in progress
        }
        std::array<std::uint32_t, kRuntimeWords> w{};
        for (std::size_t i = 0; i < kRuntimeWords; ++i) {
            w[i] = rtWords_[i].load(std::memory_order_relaxed);
        }
        std::atomic_thread_fence(std::memory_order_acquire);
        const std::uint32_t s2 = rtSeq_.load(std::memory_order_relaxed);
        if (s1 == s2) {
            std::memcpy(out.data(), w.data(), out.size());
            return true;
        }
    }
    return false;
}

// FR-041 (ruling 2026-10-22): the blob of the registered morph-control values before any publication:
// target = p = position, p_a = BassMorphEngine::curve(mode, position) (bass_morph_engine.h:188), every selection
// A. The offsets are the plugin's re-statement of the engine's private layout (plugin_ids.h kRt*Offset).
// Block-rate T3.3: @p morph is getState's image of those values, pending ones laid on, so the blob agrees with the
// Morph Position the same state stores.
Processor::RuntimeBlob Processor::synthesizedRuntimeBlob(const MorphControlState& morph) noexcept {
    using Krate::DSP::BassMorphEngine;
    const float position = morph.position;
    const float rampMs = morph.rampMs;
    int modeIndex = morph.anchorMorphMode;
    if (modeIndex < 0 || modeIndex >= kNumAnchorMorphModes) {
        modeIndex = kDefaultAnchorMorphModeIndex;  // unreachable: every store is range-checked
    }
    const auto mode = static_cast<BassMorphEngine::AnchorMorphMode>(modeIndex);
    const float anchorPosition = BassMorphEngine::curve(mode, position);

    RuntimeBlob b{};
    const auto putFloat = [&b](std::size_t at, float v) noexcept { std::memcpy(b.data() + at, &v, sizeof(float)); };
    b[kRtVersionOffset] = static_cast<std::byte>(BassMorphEngine::kMorphRuntimeFormatVersion);
    putFloat(kRtTargetOffset, position);
    putFloat(kRtPositionOffset, position);
    putFloat(kRtAnchorPositionOffset, anchorPosition);
    b[kRtModeOffset] = static_cast<std::byte>(modeIndex);
    putFloat(kRtRampOffset, rampMs);
    b[kRtMainMaskOffset] = std::byte{0};         // every main group on A
    b[kRtAnchorSelectionOffset] = std::byte{0};  // Anchor on A
    return b;
}

// FR-042 (plan 4.5.2 "Restore hand-off") writer, setState only, never the audio thread. A Boehm seqlock whose
// writers are serialised by restoreWriterBusy_: the spin is on the non-audio side and contends only with another
// setState. A cancel is five zero words (version byte 0 is never handed to the engine).
void Processor::publishRestore(const RuntimeBlob& blob) noexcept {
    std::array<std::uint32_t, kRuntimeWords> w{};
    std::memcpy(w.data(), blob.data(), blob.size());
    while (restoreWriterBusy_.test_and_set(std::memory_order_acquire)) {
        std::this_thread::yield();
    }
    const std::uint32_t seq = restoreSeq_.load(std::memory_order_relaxed);
    restoreSeq_.store(seq + 1u, std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_release);
    for (std::size_t i = 0; i < kRuntimeWords; ++i) {
        restoreWords_[i].store(w[i], std::memory_order_relaxed);
    }
    restoreSeq_.store(seq + 2u, std::memory_order_release);
    restoreWriterBusy_.clear(std::memory_order_release);
}

// Block-rate T3.2: true while a stable restore sequence waits that applyPendingRestore has not consumed (the test at
// its top, read without consuming). Audio thread.
bool Processor::restorePending() const noexcept {
    const std::uint32_t s = restoreSeq_.load(std::memory_order_acquire);
    return (s & 1u) == 0u && s != restoreSeenSeq_;
}

// FR-042 (plan 4.5.1 step 9) reader, audio thread: ONE seqlock read try per block, never a spin. Nothing is
// pending if the sequence is odd or already consumed; a torn read does nothing and is retried next block. The
// audio thread consumes a SEQUENCE, not a flag, so a second setState after a clean read is installed by the next
// block. A clean read of a version-1 blob whose target, mode and ramp equal the registered morph-control values
// BITWISE goes to restoreMorphRuntime, which re-validates it against the current endpoints.
void Processor::applyPendingRestore() noexcept {
    const std::uint32_t s1 = restoreSeq_.load(std::memory_order_acquire);
    if ((s1 & 1u) != 0u || s1 == restoreSeenSeq_) {
        return;
    }
    std::array<std::uint32_t, kRuntimeWords> w{};
    for (std::size_t i = 0; i < kRuntimeWords; ++i) {
        w[i] = restoreWords_[i].load(std::memory_order_relaxed);
    }
    std::atomic_thread_fence(std::memory_order_acquire);
    const std::uint32_t s2 = restoreSeq_.load(std::memory_order_relaxed);
    if (s1 != s2) {
        return;  // torn: a setState wrote meanwhile; the next block tries again
    }
    restoreSeenSeq_ = s1;

    RuntimeBlob blob{};
    std::memcpy(blob.data(), w.data(), blob.size());
    if (blob[kRtVersionOffset] != static_cast<std::byte>(Krate::DSP::BassMorphEngine::kMorphRuntimeFormatVersion)) {
        return;  // a cancel (version 0) or a foreign version
    }
    const auto bitsAt = [&blob](std::size_t at) noexcept {
        std::uint32_t v = 0;
        std::memcpy(&v, blob.data() + at, sizeof(v));
        return v;
    };
    const float position = morphParams_.position.load(std::memory_order_relaxed);
    const float rampMs = morphParams_.rampMs.load(std::memory_order_relaxed);
    const int mode = morphParams_.anchorMorphMode.load(std::memory_order_relaxed);
    if (bitsAt(kRtTargetOffset) != std::bit_cast<std::uint32_t>(position) ||
        bitsAt(kRtRampOffset) != std::bit_cast<std::uint32_t>(rampMs) || mode < 0 ||
        mode >= kNumAnchorMorphModes || blob[kRtModeOffset] != static_cast<std::byte>(mode)) {
        return;  // the blob does not belong to the explicit morph fields now in force
    }
    if (!engine_->restoreMorphRuntime(blob.data(), blob.size())) {
        return;
    }
    lastRestoreBlob_ = blob;
    ++restoreApplyCount_;
}

// FR-041 precedence 1 (plan 4.5.2), getState on a non-audio thread: a bounded seqlock read of the hand-off. True
// only when a version-1 loaded blob is pending, i.e. its sequence is not yet marked applied by the audio thread.
// Every try overlapping a write -> false (the rule is skipped).
bool Processor::readPendingRestore(RuntimeBlob& out) const noexcept {
    for (int attempt = 0; attempt < kRuntimeReadTries; ++attempt) {
        const std::uint32_t s1 = restoreSeq_.load(std::memory_order_acquire);
        if ((s1 & 1u) != 0u) {
            continue;  // a write is in progress
        }
        std::array<std::uint32_t, kRuntimeWords> w{};
        for (std::size_t i = 0; i < kRuntimeWords; ++i) {
            w[i] = restoreWords_[i].load(std::memory_order_relaxed);
        }
        std::atomic_thread_fence(std::memory_order_acquire);
        const std::uint32_t s2 = restoreSeq_.load(std::memory_order_relaxed);
        if (s1 != s2) {
            continue;
        }
        if (s1 == restoreAppliedSeq_.load(std::memory_order_acquire)) {
            return false;  // nothing loaded since the last applied-and-published sequence
        }
        RuntimeBlob blob{};
        std::memcpy(blob.data(), w.data(), blob.size());
        if (blob[kRtVersionOffset] !=
            static_cast<std::byte>(Krate::DSP::BassMorphEngine::kMorphRuntimeFormatVersion)) {
            return false;  // a cancel
        }
        out = blob;
        return true;
    }
    return false;
}

}  // namespace Profundum
