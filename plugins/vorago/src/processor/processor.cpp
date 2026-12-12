// ==============================================================================
// Vorago - Audio Processor implementation
// ==============================================================================
// T005 STUB: every body below is behaviour-free (forwards to AudioEffect or
// returns a neutral value), so later test TUs compile and fail at run time.
// Owners of the real bodies, in sequence: T011 (buses), T012 (parameter latching
// + state), T013 (setupProcessing / latency / FR-030 guards), T014 (render loop),
// T015 (event ordering / slicing), T016 (setActive / allocation / convergence).
// ==============================================================================

#include "processor/processor.h"

#include "engine/vorago_engine_config.h"
#include "parameters/component_state.h"
#include "plugin_ids.h"
#include "processor/ecosystem_frame_builder.h"
#include "processor/tail_estimate.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include "preset/preset_state_transport.h"
// Phase 13 FR-021: DataExchangeHandler's definition (forward-declared in processor.h).
#include "public.sdk/source/vst/utility/dataexchange.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/vstspeaker.h"

#include <krate/dsp/core/scoped_denormal_mode.h>

#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <optional>

namespace Vorago {

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace {

// Plan 3.3 (FR-031): v > 0 maps to [1, 127], so a tiny velocity (0.003) is still a
// note-on and never the engine's velocity-0 note-off (vorago_engine.h:568-571).
[[nodiscard]] std::uint8_t quantiseVelocity(float v) noexcept {
    return static_cast<std::uint8_t>(std::clamp(v * 127.0f + 0.5f, 1.0f, 127.0f));
}

[[nodiscard]] bool isMidiPitch(int16 pitch) noexcept {
    return pitch >= 0 && pitch <= 127;
}

}  // namespace

Processor::Processor() {
    setControllerClass(kControllerUID);

    // MB route source table (plan 4.4): one pack atomic per kMbRoutes entry, in
    // table order, so pushMacroBases() needs no per-block switch.
    for (std::size_t i = 0; i < kMbRoutes.size(); ++i) {
        mbSources_[i] = mbSourceFor(kMbRoutes[i].id);
        assert(mbSources_[i] != nullptr && "every kMbRoutes ID must name a pack atomic");
    }
}

// The plain-valued atomic behind each MB-routed ID (param_routes.h kMbRoutes).
// Called only by the constructor. nullptr for any other ID.
const std::atomic<float>* Processor::mbSourceFor(ParamID id) const noexcept {
    switch (id) {
        case kOutputSaturationId: return &globalParams_.outputSaturation;
        case kCloudRichnessId: return &cloudParams_.richness;
        case kCloudTiltId: return &cloudParams_.tiltDb;
        case kCloudMutationId: return &cloudParams_.mutation;
        case kCloudInharmonicityId: return &cloudParams_.inharmonicity;
        case kCloudDriftDepthId: return &cloudParams_.driftCents;
        case kNoiseLevelId: return &noiseParams_.levelDb;
        case kNoiseWakeId: return &noiseParams_.wake;
        case kNoiseWanderRateId: return &noiseParams_.wanderRateHz;
        case kResonanceGravityId: return &resonanceParams_.gravity;
        case kResonanceMixId: return &resonanceParams_.mix;
        case kResonanceWanderRateId: return &resonanceParams_.wanderRateHz;
        case kEcologyMixId: return &ecologyParams_.mix;
        case kEcologyLoopGainId: return &ecologyParams_.loopGain;
        case kSubLevelOffsetId: return &subParams_.levelOffsetDb;
        case kSubTrackingId: return &subParams_.tracking;
        case kSmearAmountId: return &smearParams_.amount;
        case kSmearDecoherenceId: return &smearParams_.decoherence;
        case kSmearTiltId: return &smearParams_.tilt;
        case kEventsRateScaleId: return &eventsParams_.eventRateScale;
        case kEcosystemDepthId: return &ecosystemParams_.depth;
        case kBodyBlendId: return &bodyParams_.blend;
        case kBodyDampingId: return &bodyParams_.damping;
        case kBodyResonanceId: return &bodyParams_.resonance;
        case kBodyMixId: return &bodyParams_.mix;
        case kSpaceSizeId: return &spaceParams_.size;
        case kSpaceDarknessId: return &spaceParams_.darkness;
        case kSpaceDecayId: return &spaceParams_.decaySeconds;
        case kSpaceFogId: return &spaceParams_.fog;
        case kSpaceDamperDepthId: return &spaceParams_.damperDepth;
        case kSpaceMixId: return &spaceParams_.mix;
        case kSpaceWidthId: return &spaceParams_.width;
        case kBloomDepthId: return &bloomParams_.depth;
        case kBloomSpawnRateId: return &bloomParams_.spawnRateHz;
        case kGhostPeakLevelId: return &ghostParams_.peakLevel;
        case kGhostBlurId: return &ghostParams_.blur;
        case kLifeBreathingDepthId: return &lifeParams_.breathingDepth;
        case kLifeBreathingIrregularityId: return &lifeParams_.breathingIrregularity;
        case kLifeTidalDepthId: return &lifeParams_.tidalDepth;
        default: return nullptr;
    }
}

Processor::~Processor() = default;

// FR-020 / FR-022 (plan 2.5.2).
tresult PLUGIN_API Processor::initialize(FUnknown* context) {
    const tresult result = AudioEffect::initialize(context);
    if (result != kResultOk) {
        return result;
    }

    // FR-020: instrument shape - one event input, one stereo audio output.
    // Deliberately NO addAudioInput(): an input bus would also make the AU
    // wrapper create an IO element au-info.plist does not declare (-10875).
    // Model: plugins/seraphis/src/processor/processor.cpp:560-561.
    // Anti-model: plugins/ruinae/src/processor/processor.cpp:56.
    addEventInput(STR16("Event In"));
    addAudioOutput(STR16("Main Out"), SpeakerArr::kStereo);

    // FR-022: heap, non-RT, exactly once.
    engine_ = std::make_unique<Krate::DSP::VoragoEngine>();
    cavern_ = std::make_unique<Krate::DSP::CavernVerb>();

    return kResultOk;
}

tresult PLUGIN_API Processor::terminate() {
    // `= nullptr`, not `.reset()`: both pointees expose their own reset() member,
    // so `engine_.reset()` would read as "reset DSP state" when it DESTROYS the
    // object (readability-ambiguous-smartptr-reset-call).
    // Block-rate T3.5: the slicer reads the engine's clock; it lets go of it
    // before the engine is destroyed (a process() after terminate() renders
    // silence through the slicer).
    slicer_->prepare(processSetup.sampleRate, {.cell = {.clock = &cell_, .slicerAdvances = true},
                                               .controller = {},
                                               .maxSlice = kMaxBlockSamples});
    engine_ = nullptr;
    cavern_ = nullptr;
    prepared_ = false;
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

// FR-023 / FR-028 (plan 2.5.4), in FR-023 order. Not the audio thread: prepare()
// is the only allocating path of both components.
tresult PLUGIN_API Processor::setupProcessing(ProcessSetup& setup) {
    // 0. Out-of-order host calls (pluginval strictness 5): stay unprepared.
    if (engine_ == nullptr || cavern_ == nullptr) {
        return AudioEffect::setupProcessing(setup);
    }
    const double sr = setup.sampleRate;  // the engine floors a bad rate itself

    // B4 / design 2.20 (BR-224): a live re-setup starts from what a fresh instance has here. The engine's
    // FR-077 rule (prepare() keeps setter values) is for its own callers; the processor re-pushes every value below.
    // In place: the addresses stay (the tests hold engineForTest() / cavernForTest()), no stack temporary (FR-022).
    if (prepared_) {
        std::destroy_at(engine_.get());
        std::construct_at(engine_.get());
        std::destroy_at(cavern_.get());
        std::construct_at(cavern_.get());
        std::destroy_at(&macros_);
        std::construct_at(&macros_);
    }

    // 1. Both configs from the CONSTANT kMaxBlockSamples, never maxSamplesPerBlock.
    // 2. Seed BEFORE prepare, FROM THE PARAMETER (FR-023, plan 4.5 step 1):
    //    prepare derives every slot seed from it. Index 0 == kEngineSeed.
    const int seedIndex =
        std::clamp(globalParams_.seedIndex.load(std::memory_order_relaxed), 0, kNumSeeds - 1);
    engine_->setSeed(kVoragoSeedValues[static_cast<std::size_t>(seedIndex)]);
    // 3.
    engine_->prepare(sr, makeVoragoEngineConfig(kMaxBlockSamples));
    cavern_->prepare(sr, makeVoragoCavernConfig(kMaxBlockSamples, cavernSeedFor(seedIndex)));
    lastSeedIndex_ = seedIndex;  // prepare consumed it: no live reseed on the first push
    // Block-rate design 2.4 / 2.8 / 2.9 (T3.4, T3.5): the shared slicer, with
    // the reference cell, the engine's own 64-sample grid as the controller
    // clock (prepared just above; the engine advances it, the slicer only reads
    // it) and the cap the engine and the cavern were prepared with, cut on the
    // absolute position (never setup.maxSamplesPerBlock).
    cell_.prepare(Krate::DSP::ControlClock::referenceTime(512, sr));
    slicer_->prepare(sr, {.cell = {.clock = &cell_, .slicerAdvances = true},
                          .controller = {.clock = &engine_->controlClock(), .slicerAdvances = false},
                          .maxSlice = kMaxBlockSamples});

    // 4. Polyphony FROM THE PARAMETER (setState may precede this).
    const std::size_t poly =
        clampPolyphony(globalParams_.polyphony.load(std::memory_order_relaxed));
    engine_->setPolyphony(poly);
    ++setPolyphonyCalls_;
    lastPushedPolyphony_ = engine_->getPolyphony();

    // 5. Master gain: configure. The first-block snap is armed by the slicer's
    //    reset() at the end (snapToParameters).
    masterGain_.configure(kMasterGainSmoothMs, static_cast<float>(sr));

    // 5b. Plan 4.5 step 5 (FR-030): no note can sound across a re-prepare, so the
    //     sustain latch forgets everything without releasing.
    latch_.clearWithoutRelease();

    // 6. FR-022 (plan 4.5 step 6): VoragoVoice::prepare() just reset every VP
    //    field and envelope value to its default, and the cavern's own setters
    //    to theirs, while the trackers still hold the pre-prepare values.
    //    Invalidate every tracker; the push itself runs in the first call (6b),
    //    after a setState() that lands between here and setActive(), so the
    //    engine never takes the pre-load values first (B4, BR-224: a fresh
    //    instance pushes its parameter set once, in its first call). lastSeedIndex_
    //    was recorded above, so the seed is not live-reseeded.
    pushAllSurfaces(Scope::PresetLoad);
    // 6b. P-10 (R13 (a)): the re-prepared engine and cavern take every value,
    //     the macro vector, apply and the cavern targets from the push step,
    //     which runs once at the next call on this request (nothing pushes at a
    //     bare block start now).
    //     Then rewind the slicer and arm the first-block gain snap.
    slicer_->requestParamPush();
    (*slicer_).reset();  // dereferenced: readability-ambiguous-smartptr-reset-call

    // 7. No scratch to size. prepared_ last.
    prepared_ = true;
    return AudioEffect::setupProcessing(setup);
}

// FR-032 (plan 2.5.5). Not the audio thread. Activation re-arms the first-block
// gain snap and NOTHING ELSE (SC-026: zero allocations); deactivation clears
// every voice and the cavern tail. Both calls are allocation-free no-ops on an
// unprepared component (vorago_engine.h:447-450), so an out-of-order
// setActive(false) before setupProcessing is safe.
tresult PLUGIN_API Processor::setActive(TBool state) {
    if (state != 0) {
        // Block-rate design 2.4 (T3.4): rewind the slicer's clock and its
        // absolute position, drop every pending value, arm the first-block
        // gain snap (snapToParameters, T3.5). Dereferenced form:
        // `slicer_->reset()` reads like a smart-pointer reset
        // (readability-ambiguous-smartptr-reset-call).
        (*slicer_).reset();
        // Phase 13 FR-021 (plan 4.2): open the EcosystemFrame queue. Host thread,
        // audio stopped: the SDK fallback's allocations in onActivate
        // (dataexchange.cpp:76-105) never reach the audio thread. processSetup is
        // the AudioEffect member setupProcessing() filled.
        if (dataExchangeHandler_ != nullptr) {
            dataExchangeHandler_->onActivate(processSetup);
        }
    } else {
        // Phase 13 FR-021 (plan 4.2): close the queue BEFORE release/silence.
        if (dataExchangeHandler_ != nullptr) {
            dataExchangeHandler_->onDeactivate();
        }
        // Block-rate design 2.4 (T3.4): every value the slicer still holds goes
        // to the parameter packs before the latch release.
        slicer_->flushPending(*this);
        // FR-030 / plan 4.7: release every latched note BEFORE silencing (off the
        // render path; engine_->noteOff is a no-op on an unprepared engine).
        latch_.releaseAll([this](std::uint8_t n) noexcept { noteOffToEngine(n); });
        if (engine_ != nullptr) {
            engine_->silence();  // vorago_engine.h:447
        }
        if (cavern_ != nullptr) {
            // Dereference: the pointee's reset() clears the tail and keeps the object
            // (readability-ambiguous-smartptr-reset-call).
            (*cavern_).reset();  // cavern_verb.h:487
        }
    }
    return AudioEffect::setActive(state);
}

// Phase 13 FR-021 (plan 4.2). Shape copied from Seraphis processor.cpp:1194-1220.
// The handler is built here and released in disconnect(); setActive() opens and
// closes the queue. Host thread only.
tresult PLUGIN_API Processor::connect(IConnectionPoint* other) {
    const tresult result = AudioEffect::connect(other);
    if (result == kResultTrue) {
        auto configCallback = [](DataExchangeHandler::Config& config,
                                 const ProcessSetup& /*setup*/) {
            // The block size is sizeof(EcosystemFrame) rounded UP to the alignment:
            // the SDK's fallback handler allocates each block with
            // std::aligned_alloc(alignment, blockSize), and macOS returns null for
            // a size that is not a multiple of the alignment (1072 % 32 = 16). Every
            // block was null, every lockBlock() failed, and the macOS CI leg counted
            // one skipped fill per block (ecosystem_frame_test HandlerLifecycle).
            constexpr uint32 kAlignment = 32;
            constexpr uint32 kBlockSize =
                ((static_cast<uint32>(sizeof(EcosystemFrame)) + kAlignment - 1u) / kAlignment) *
                kAlignment;
            static_assert(kBlockSize % kAlignment == 0 && kBlockSize >= sizeof(EcosystemFrame));
            config.blockSize = kBlockSize;
            config.numBlocks = 4;
            config.alignment = kAlignment;
            config.userContextID = kEcosystemFrameUserContextId;
            return true;
        };
        dataExchangeHandler_ = std::make_unique<DataExchangeHandler>(this, configCallback);
        dataExchangeHandler_->onConnect(other, getHostContext());
        // C-2 trigger (iii): a (re)connected consumer gets a fill on the next call.
        frameResyncPending_.store(true, std::memory_order_relaxed);
    }
    return result;
}

tresult PLUGIN_API Processor::disconnect(IConnectionPoint* other) {
    if (dataExchangeHandler_ != nullptr) {
        dataExchangeHandler_->onDisconnect(other);
        // Released, not merely idled: the publish gate closes again.
        dataExchangeHandler_.reset();
    }
    return AudioEffect::disconnect(other);
}

// R-205 (fix plan T1.39), state-path-audit: the shared preset state messages. A
// preset-browser load hands over the whole component stream and setState loads
// it, so a browser load is a host load: the same parse and migration, the
// sustain / pressure reset, the latch release and the re-push. A preset save asks
// for getState's bytes. Message thread, like setState.
tresult PLUGIN_API Processor::notify(IMessage* message) {
    if (message == nullptr) {
        return kInvalidArgument;
    }
    tresult result = kResultFalse;
    if (Krate::Plugins::handlePresetStateMessage(*this, message, result)) {
        return result;
    }
    return AudioEffect::notify(message);
}

/// Plan 2.5.6. T012: denormal guard, parameter latch, FR-030 shape guards.
// Block-rate design 2.2 / 2.3 / 2.4 / 2.6 (T3.4, T3.6): the shared
// HostBlockSlicer reads every point of every queue (policyOf) and every event
// in EVERY call. resolveMainOut() is FR-030's guard order (outputs present,
// channelBuffers32 present, >= 2 channels, both pointers non-null). A call
// without a usable output or without samples renders nothing and is a
// zero-length call for the timeline: its steps, pedal transitions and notes
// apply at once (the notes through the sustain latch, design section 3 Vorago
// (4)), its curve values stay pending for the next rendering call, exactly as
// if they all arrived at offset 0 of that call.
tresult PLUGIN_API Processor::process(ProcessData& data) {
    const Krate::DSP::ScopedDenormalMode denormalGuard;  // FR-029, first statement

    out_ = Krate::Plugins::resolveMainOut(data);
    callRenders_ = out_.valid && data.numSamples > 0 && prepared_ && engine_ != nullptr &&
                   cavern_ != nullptr;

    // FR-030 / Q8 (a): setState() asked for every latched note to be released.
    // Consumed before this call's notes and pedal points reach the latch, in a
    // call that renders nothing too (its notes are dispatched since T3.6), and
    // before the re-push (plan 4.3). Needs a prepared engine, as onEvent.
    if (prepared_ && engine_ != nullptr &&
        latchReleasePending_.exchange(false, std::memory_order_acquire)) {
        latch_.releaseAll([this](std::uint8_t n) noexcept { noteOffToEngine(n); });
    }
    if (callRenders_) {
        lastSliceCount_ = 0;
    }

    const tresult result = slicer_->run(data, *this);

    if (callRenders_) {
        publishEcosystemFrame();  // Phase 13 FR-022: once per rendered block, after the last slice
        data.outputs[0].silenceFlags = 0;  // FR-024: every rendered block
    } else if (out_.valid && data.numSamples > 0) {
        // Not ready (process() before setupProcessing, or after terminate):
        // render() zero-filled the block, so both channels ARE silent.
        data.outputs[0].silenceFlags = 3;
    }
    return result;
}

// Block-rate adoption step 2 (T3.5), P-10 as ruled in R13 (a): the push block
// runs where the slicer delivered a parameter value (once per position, before
// the events of that position), and once after a request (setState's
// requestStateLoaded, setupProcessing's requestParamPush); never at a bare
// block start and never per event slice. It runs in a call that renders
// nothing too: the setters only store values the engine and the cavern apply
// on their own grids, so a value flushed in a zero-length call reaches the
// engine at the same position as when the next rendered call pushed it. Every
// matrix call writes stored bases that survive a mid-block note-on / steal /
// retrigger, and a repeated apply between control steps changes nothing
// (BR-221), so skipping the calls that pushed unchanged values changes nothing.
void Processor::onParamsDelivered(std::size_t /*offset*/) noexcept {
    if (!prepared_ || engine_ == nullptr || cavern_ == nullptr) {
        return;
    }

    // FR-022 (plan 4.3, D-P7): consumed only on a prepared engine, so the
    // request survives a process() that arrives before setupProcessing().
    if (forcePushPending_.exchange(false, std::memory_order_acquire)) {
        pushAllSurfaces(Scope::PresetLoad);
    }
    pushGlobalParams();
    pushEngParams();                                               // ENG (plan 4.4)
    pushCavernParams();                                            // CV (plan 4.4)
    pushVoiceParams();                                            // VP (plan 4.4)
    pushMacroBases();                                              // MB (plan 4.4)
    macros_.setMacros(buildMacroVector());                         // MAC (FR-021)
    macros_.apply(*engine_);                                       // vorago_macro_matrix.h:1041
    applyCavernTargets(*cavern_, macros_.computeCavernTargets());  // :1117 + FR-034a
    ++macroPushCount_;
}

// FR-024a.2: the first rendered slice after the slicer's reset() (setupProcessing,
// setActive(true)) starts at the stored master gain, never ramps up from 1.
void Processor::snapToParameters() noexcept {
    masterGain_.snapTo(globalParams_.masterGain.load(std::memory_order_relaxed));  // smoother.h:263
}

// Plan 3.2 / FR-025 / FR-026: the slicer hands each event over at the start of
// the slice at its (clamped) offset, in stable offset order. A call that renders
// nothing hands its events over at once (block-rate T3.6, BR-126): dispatchEvent
// is latch-aware, so a note-off (or a velocity-0 note-on) with the pedal down is
// latched, as if it arrived at offset 0 of the next call. Unprepared: dropped.
void Processor::onEvent(const Event& e) noexcept {
    if (prepared_ && engine_ != nullptr) {
        dispatchEvent(e);  // FR-031
    }
}

// One slice of the main output. The slicer ends a slice at every event offset,
// every pedal transition and every absolute multiple of kMaxBlockSamples.
void Processor::render(std::size_t offset, std::size_t n,
                       const Krate::DSP::BlockContext& /*ctx*/) noexcept {
    if (!prepared_ || engine_ == nullptr || cavern_ == nullptr) {
        // Not ready: silence (process() writes silenceFlags = 3 after run()).
        std::fill_n(out_.left + offset, n, 0.0f);
        std::fill_n(out_.right + offset, n, 0.0f);
        return;
    }
    renderSlice(out_.left + offset, out_.right + offset, n);
    ++lastSliceCount_;
}

// Phase 13 FR-022 - FR-027 (plan 4.3; the step order below is normative).
// Audio thread: no allocation, lock, exception, I/O or transcendental. Fills go
// through the builder functions and const getters only.
void Processor::publishEcosystemFrame() noexcept {
    // 0. GATE: no consumer and no seam -> nothing at all.
    if (dataExchangeHandler_ == nullptr && !frameForced_ && !frameEnabled_) {
        return;
    }
    // 1. C-2 clause 7, counter 1.
    ++frameProcessCalls_;

    // 2. FOCUS (C-2 clause 4), evaluated every call over every slot.
    using Krate::DSP::VoiceState;
    using Krate::DSP::VoragoEngine;
    const VoragoEngine& eng = *engine_;
    std::size_t best = VoragoEngine::kMaxVoices;  // none
    std::uint64_t bestSerial = 0;
    for (std::size_t v = 0; v < VoragoEngine::kMaxVoices; ++v) {
        if (eng.getVoiceState(v) != VoiceState::Idle) {
            const std::uint64_t serial = eng.getVoiceAllocationSerial(v);
            if (best == VoragoEngine::kMaxVoices || serial > bestSerial) {
                best = v;
                bestSerial = serial;
            }
        }
    }
    std::size_t focus = 0;
    char rule = 'c';
    if (best < VoragoEngine::kMaxVoices) {
        focus = best;
        rule = 'a';
    } else if (eng.getVoiceLevel(frameFocusVoice_) > kEcosystemFrameSilenceLevel) {
        focus = frameFocusVoice_;
        rule = 'b';
    }
    frameFocusVoice_ = focus;
    frameFocusRule_ = rule;

    // 3. HABITAT. Rule (c) uses sentinels: nothing is sounding.
    const Krate::DSP::EcosystemEngine& eco = eng.getVoice(focus).ecosystem();
    const std::size_t agentCount =
        (rule == 'c') ? std::size_t{0}
                      : std::min(eco.getAgentCount(), kMaxFrameAgents);
    const std::uint64_t step = (rule == 'c') ? std::uint64_t{0} : eco.getControlStepCount();

    // 4. TRIGGER (compare with !=: a reset / reseed rewinds the step count).
    const bool resync = frameResyncPending_.exchange(false, std::memory_order_relaxed);
    const bool fire = frameForced_ || resync || step != frameLastStep_
                      || focus != frameLastFilledFocus_ || agentCount != frameLastAgentCount_;
    if (!fire) {
        return;  // no fill, no queue write
    }

    // 5. Counter 2.
    ++framePublishAttempts_;
    frameLastStep_ = step;
    frameLastFilledFocus_ = focus;
    frameLastAgentCount_ = agentCount;

    // 6. FILL.
    EcosystemFrame& f = pendingFrame_;
    f.sequence = ++frameSequence_;
    f.activeVoices = static_cast<std::uint8_t>(std::min<std::size_t>(eng.getActiveVoiceCount(), 255u));
    f.focusVoice = static_cast<std::uint8_t>(focus);
    f.agentCount = static_cast<std::uint8_t>(agentCount);
    f.voiceLevel = sanitizeFrameFloat(static_cast<double>(eng.getVoiceLevel(focus)));
    const double budget = (agentCount > 0) ? eco.getEnergyBudget() : 0.0;
    for (std::size_t i = 0; i < agentCount; ++i) {
        f.agentX[i] = sanitizeFrameFloat(eco.getAgentPositionX(i));
        f.agentY[i] = sanitizeFrameFloat(eco.getAgentPositionY(i));
        f.agentGlow[i] = ecosystemEnergyGlow(eco.getAgentEnergy(i), agentCount, budget);
        f.agentKind[i] = static_cast<std::uint8_t>(eco.getAgentKind(i));
        f.agentDormant[i] = eco.isAgentDormant(i) ? std::uint8_t{1} : std::uint8_t{0};
    }
    for (std::size_t i = agentCount; i < kMaxFrameAgents; ++i) {
        f.agentX[i] = 0.0f;
        f.agentY[i] = 0.0f;
        f.agentGlow[i] = 0.0f;
        f.agentKind[i] = 0;
        f.agentDormant[i] = 0;
    }
    if (agentCount > 0) {
        selectStrongestLinks(eco, linkScratch_, f);
        f.linkFlowScale = sanitizeFrameFloat(budget / static_cast<double>(agentCount));
    } else {
        for (std::size_t l = 0; l < kMaxFrameLinks; ++l) {
            f.linkA[l] = 0;
            f.linkB[l] = 0;
            f.linkStrength[l] = 0.0f;
        }
        f.linkCount = 0;
        f.linkFlowScale = 0.0f;
    }

    // 7. TRANSPORT (Seraphis processor.cpp:4210-4225 shape).
    if (dataExchangeHandler_ == nullptr) {
        return;  // seam-only path: the frame stays in pendingFrame_
    }
    const DataExchangeBlock block = dataExchangeHandler_->getCurrentOrNewBlock();
    if (block.blockID == InvalidDataExchangeBlockID || block.data == nullptr
        || block.size < sizeof(EcosystemFrame)) {
        // Recorded, never retried or blocked on (C-2 clause 7).
        ++frameSkippedBlocks_;
        return;
    }
    std::memcpy(block.data, &pendingFrame_, sizeof(EcosystemFrame));
    dataExchangeHandler_->sendCurrentBlock();
}

// FR-033 (plan 2.5.9): smear + cavern diffusion = 3072 samples at 44.1 kHz after
// any prepare, 69.66 ms at every rate (block-rate ruling R14 (a): each stage
// reports referenceScaledSamples of its size at 44.1 kHz). No restartComponent:
// an AudioEffect has no route to IComponentHandler.
uint32 PLUGIN_API Processor::getLatencySamples() {
    if (engine_ == nullptr || cavern_ == nullptr) {
        return 0u;
    }
    return static_cast<uint32>(engine_->getLatencySamples() + cavern_->getLatencySamples());
}

// FR-045 / FR-046 (plan 2.5.10), Phase 12 C-7 / FR-040 (plan 4.9), Phase 14 FR-072:
// v3, 436 bytes (kStateV3Bytes), little-endian; v2 and v1 are strict prefixes.
// Writes atomics only, so it is safe beside process(); no prepare is reachable and
// NO DSP call is made (FR-022, FR-030): the re-push and the latch release are
// requested by release stores and done by the next process().
StatePacks Processor::statePacks() noexcept {
    return {.global = &globalParams_, .macro = &macroParams_, .cloud = &cloudParams_,
            .noise = &noiseParams_, .resonance = &resonanceParams_, .ecology = &ecologyParams_,
            .sub = &subParams_, .smear = &smearParams_, .events = &eventsParams_,
            .ecosystem = &ecosystemParams_, .body = &bodyParams_, .space = &spaceParams_,
            .envelope = &envelopeParams_, .bloom = &bloomParams_, .ghost = &ghostParams_,
            .life = &lifeParams_};
}

tresult PLUGIN_API Processor::setState(IBStream* state) {
    // The one reader (component_state.h), shared with the controller: the version
    // migration (C-7 / FR-040, FR-072); a field a short read or a non-finite float
    // leaves out loads its registered default (FR-045, user ruling 2026-12-01); a
    // future version loads nothing (FR-046). The stream is read into a fresh pack
    // set at the registered defaults, then copied into the processor's packs once.
    OwnedStatePacks loaded;
    const tresult result = readComponentState(state, loaded.refs());
    if (result != kResultOk) {
        return result;
    }
    copyComponentState(loaded.refs(), statePacks());
    // FR-045: the performance controllers are never persisted and restart at 0.
    globalParams_.sustainPedal.store(0.0f, std::memory_order_relaxed);
    globalParams_.channelPressure.store(0.0f, std::memory_order_relaxed);
    // FR-022 / FR-030: consumed by the next process(), never here. The slicer's
    // state-load request makes the push step run once in that call (P-10, R13
    // (a)); the tracker invalidation stays in onParamsDelivered (audio thread).
    forcePushPending_.store(true, std::memory_order_release);
    slicer_->requestStateLoaded();
    latchReleasePending_.store(true, std::memory_order_release);
    return kResultOk;
}

// Plan 4.9 write order: version, v1 block, v2 global extension, 14 packs in band order,
// then the Phase 14 FR-072 v3 ecosystem extension.
// Block-rate design 2.3 (T3.6): any thread. A Continuous value the slicer still
// holds (waiting for its cell tick, or flushed in a call with no audio) is part
// of the state: it is laid onto a LOCAL copy of the packs with the parameter's
// own taper (handleParamChange on the copy touches no live atomic and runs no
// processor handler). The performance controllers are never persisted (FR-045).
// The format is unchanged (v3, 436 bytes).
tresult PLUGIN_API Processor::getState(IBStream* state) {
    OwnedStatePacks image;
    copyComponentState(statePacks(), image.refs());
    slicer_->readPending([&image](ParamID id, double normalized) noexcept {
        if (id != kSustainPedalId && id != kChannelPressureId) {
            handleParamChange(image.refs(), id, normalized);
        }
    });
    return writeComponentState(image.refs(), state);
}

// Phase 14 FR-060 (plan 5.3): Freeze On -> infinite; else Rel + RT60_eff + G at the
// current rate. The macro vector is the stored KNOBS only (not buildMacroVector(),
// which adds channel pressure - a performance controller, not state). Relaxed
// atomics and a stack matrix only: allocation-free on any host thread.
uint32 PLUGIN_API Processor::getTailSamples() {
    constexpr auto kRelaxed = std::memory_order_relaxed;
    if (spaceParams_.freeze.load(kRelaxed) != 0) {
        return kInfiniteTail;
    }
    Krate::DSP::VoragoMacroValues knobs{};
    knobs.darkness = macroParams_.darkness.load(kRelaxed);
    knobs.age = macroParams_.age.load(kRelaxed);
    knobs.density = macroParams_.density.load(kRelaxed);
    knobs.movement = macroParams_.movement.load(kRelaxed);
    knobs.gravity = macroParams_.gravity.load(kRelaxed);
    knobs.entropy = macroParams_.entropy.load(kRelaxed);
    knobs.pressure = macroParams_.pressure.load(kRelaxed);
    knobs.weight = macroParams_.weight.load(kRelaxed);
    knobs.fog = macroParams_.fog.load(kRelaxed);
    knobs.life = macroParams_.life.load(kRelaxed);
    knobs.depth = macroParams_.depth.load(kRelaxed);
    knobs.mass = macroParams_.mass.load(kRelaxed);
    const float rt60 =
        effectiveCavernDecaySeconds(knobs, spaceParams_.decaySeconds.load(kRelaxed));
    const double seconds = tailSeconds(envelopeParams_.releaseMs.load(kRelaxed), rt60);
    // Block-rate design 2.6 (T3.4): the shared ceil(seconds x rate) rule.
    return Krate::Plugins::tailSamplesFromSeconds(seconds, processSetup.sampleRate, false);
}

/// FR-043 (plan 2.5.8), block-rate design 2.3 (T3.4, T3.6): the slicer delivers
// each value finite-checked and clamped to [0, 1] (FR-013 input hygiene, plan
// 4.2) by its policy (policyOf): a Continuous value at a reference-cell tick, a
// Discrete step at its offset, channel pressure at the engine's control tick.
// FR-013 / plan 4.2 (T036): every band dispatches to its owning pack.
// FR-030 / plan 4.2 (T043): the sustain pedal is the exception - its
// transitions arrive at their offsets (AutomationPolicy::Pedal), after the notes
// of the same offset (D-P6). The plain value is mirrored into
// globalParams_.sustainPedal (display only; Route::Local, nothing to dirty); the
// latch takes it only on a prepared engine (a pedal-up releases through
// engine_->noteOff, valid with no audio rendered). Unprepared: dropped.
void Processor::onParam(ParamID id, double normalized,
                        Krate::Plugins::AutomationPolicy /*policy*/) noexcept {
    if (id == kSustainPedalId) {
        handleGlobalParamChange(globalParams_, kSustainPedalId, normalized);
        if (prepared_ && engine_ != nullptr) {
            applyPedalPoint(normalized >= 0.5);
        }
        return;
    }
    handleParamChange(statePacks(), id, normalized);  // routed by ID band; an unowned id is ignored
    markDirty(id);
}

// Plan 4.7: one pedal transition; a down -> up releases every latched, unheld note.
void Processor::applyPedalPoint(bool down) noexcept {
    latch_.setPedal(down, [this](std::uint8_t n) noexcept { noteOffToEngine(n); });
}

void Processor::noteOffToEngine(std::uint8_t note) noexcept {
    if (engine_ != nullptr) {
        engine_->noteOff(note);  // vorago_engine.h:679, no-op when unprepared
    }
}

// Plan 4.2: after the pack stored the atomic. Only VP keeps a generation; every
// other route is compared against its own tracker in the push step. An
// unregistered ID has no route and bumps nothing.
void Processor::markDirty(ParamID id) noexcept {
    const std::optional<Route> route = routeOf(id);
    if (route.has_value() && *route == Route::VP) {
        ++voiceParamGeneration_;
    }
}

// FR-022 / plan 4.6: invalidate every route tracker so the next push re-sends
// every value. Two trackers are deliberately left alone (D-P2): the seed
// (prepare consumed it; forcing it would live-reseed an unchanged seed) and the
// polyphony edge detector (it compares against engine_->getPolyphony(), which
// survives prepare). Re-pushing an unchanged value is inert everywhere else.
void Processor::pushAllSurfaces(Scope scope) noexcept {
    mbValid_ = false;
    ++voiceParamGeneration_;
    lastAppliedVpGen_ = kGenerationSentinel;
    engValid_ = false;  // pushEngParams() compares the seed on its own tracker
    cvValid_ = false;
    if (scope == Scope::Reprepared) {
        pushEngParams();
        pushCavernParams();
        pushVoiceParams();
        pushMacroBases();
    }
}

// VP route (plan 4.4, FR-020): one applyVoiceParams() broadcast per changed
// generation, built from the pack atomics. Discrete atomics hold list indices
// (handlers and loaders clamp them); index == enum value for every VP list
// except noise type, which goes through kNoiseTypeByIndex (param_mapping.h).
void Processor::pushVoiceParams() noexcept {
    if (voiceParamGeneration_ == lastAppliedVpGen_) {
        return;
    }
    constexpr auto kRelaxed = std::memory_order_relaxed;
    using Krate::DSP::ContinuousBody;
    using Krate::DSP::FeedbackEcology;
    using Krate::DSP::NoiseOrganismModel;
    using Krate::DSP::ResonanceDriftNetwork;
    const auto clampedIndex = [](const std::atomic<int>& a, int count) noexcept {
        return std::clamp(a.load(std::memory_order_relaxed), 0, count - 1);
    };

    Krate::DSP::VoragoVoiceParams p{};
    p.stereoSpread = cloudParams_.stereoSpread.load(kRelaxed);
    p.cloudSpectralGravity = cloudParams_.spectralGravity.load(kRelaxed);
    p.bodyMaterialA = static_cast<ContinuousBody::BodyMaterial>(
        clampedIndex(bodyParams_.materialA, kNumBodyMaterialChoices));
    p.bodyMaterialB = static_cast<ContinuousBody::BodyMaterial>(
        clampedIndex(bodyParams_.materialB, kNumBodyMaterialChoices));
    for (std::size_t s = 0; s < Krate::DSP::VoragoVoiceParams::kNumNoiseSlots; ++s) {
        p.noiseModel[s] = static_cast<NoiseOrganismModel>(
            clampedIndex(noiseParams_.model[s], kNumNoiseModelChoices));
        p.noiseType[s] = kNoiseTypeByIndex[static_cast<std::size_t>(
            clampedIndex(noiseParams_.type[s], kNumNoiseTypeChoices))];
        p.noiseCombFundamentalHz[s] = noiseParams_.combFundamentalHz[s].load(kRelaxed);
        p.noiseCombSpread[s] = noiseParams_.combSpread[s].load(kRelaxed);
        p.noiseCombFeedback[s] = noiseParams_.combFeedback[s].load(kRelaxed);
    }
    p.resonanceAnchorMode = static_cast<ResonanceDriftNetwork::AnchorMode>(
        clampedIndex(resonanceParams_.anchorMode, kNumResonanceAnchorModes));
    for (std::size_t l = 0; l < Krate::DSP::VoragoVoiceParams::kNumLoops; ++l) {
        p.ecologyLoopFilterMode[l] = static_cast<FeedbackEcology::FilterMode>(
            clampedIndex(ecologyParams_.loopFilterMode[l], kEcologyNumFilterModes));
    }

    p.ecosystemSyncRate = ecosystemParams_.syncRate.load(kRelaxed);        // Phase 14 FR-072
    p.ecosystemSelfAffinity = ecosystemParams_.selfAffinity.load(kRelaxed);  // Phase 14 FR-072

    engine_->applyVoiceParams(p);  // vorago_engine.h:829, every slot < kMaxVoices
    lastAppliedVpGen_ = voiceParamGeneration_;
}

// FR-024a (plan 2.5.7). In the push step (P-10), never per slice (P-9). The
// first-block snap is snapToParameters (T3.5).
void Processor::pushGlobalParams() noexcept {
    const std::size_t poly =
        clampPolyphony(globalParams_.polyphony.load(std::memory_order_relaxed));
    if (poly != lastPushedPolyphony_) {  // EDGE-TRIGGERED (FR-024a.1)
        engine_->setPolyphony(poly);     // vorago_engine.h:507
        ++setPolyphonyCalls_;
        lastPushedPolyphony_ = engine_->getPolyphony();  // :523
    }
    const float gain = globalParams_.masterGain.load(std::memory_order_relaxed);
    masterGain_.setTarget(gain);  // smoother.h:170
    // FR-053: masterGainSnapProbe_ is set only by the SC-011 test probe.
    if (masterGainSnapProbe_) {
        masterGain_.snapTo(gain);  // smoother.h:263
    }
}

// ENG route (plan 4.4, FR-023): each direct engine setter is called only when
// its plain atomic changed (bit-exact float compare is the intent), or on the
// first push (engValid_ false). The seed is tracked apart from engValid_ (plan
// 4.6, D-P2): a changed index is a live reseed of the engine and the cavern
// (allocation-free, vorago_engine.h:597-603), an unchanged one never re-pushes.
void Processor::pushEngParams() noexcept {
    constexpr auto kRelaxed = std::memory_order_relaxed;

    const int seedIndex =
        std::clamp(globalParams_.seedIndex.load(kRelaxed), 0, kNumSeeds - 1);
    if (seedIndex != lastSeedIndex_) {
        // Spec B-4 (FR-023, SC-014 (4)): a live reseed is setSeed() PLUS the two
        // opt-in rewinds, so a silent instance reproduces a fresh one prepared
        // at that seed - the engine re-draws every idle slot's prepare-time
        // state, the cavern rebuilds its Dimensionality matrix endpoint. Both
        // are RT-safe and allocation-free (vorago_engine.h rewindIdleVoices,
        // aether_reverb.h rebuildMatrixFromSeed).
        engine_->setSeed(kVoragoSeedValues[static_cast<std::size_t>(seedIndex)]);
        engine_->rewindIdleVoices();
        cavern_->setSeed(cavernSeedFor(seedIndex));
        cavern_->rebuildMatrixFromSeed();
        lastSeedIndex_ = seedIndex;
    }

    const int envMode = std::clamp(envelopeParams_.mode.load(kRelaxed), 0, kNumEnvelopeModes - 1);
    if (!engValid_ || envMode != lastEnvMode_) {
        engine_->setEnvelopeMode(static_cast<Krate::DSP::VoragoVoice::EnvelopeMode>(envMode));
        lastEnvMode_ = envMode;
    }
    const std::array<float, 4> stageMs = {
        envelopeParams_.stage0TimeMs.load(kRelaxed), envelopeParams_.stage1TimeMs.load(kRelaxed),
        envelopeParams_.stage2TimeMs.load(kRelaxed), envelopeParams_.stage3TimeMs.load(kRelaxed)};
    for (std::size_t st = 0; st < stageMs.size(); ++st) {
        if (!engValid_ || stageMs[st] != lastStageMs_[st]) {
            engine_->setEnvelopeStageTimeMs(static_cast<int>(st), stageMs[st]);
            lastStageMs_[st] = stageMs[st];
        }
    }
    const float releaseMs = envelopeParams_.releaseMs.load(kRelaxed);
    if (!engValid_ || releaseMs != lastReleaseMs_) {
        engine_->setEnvelopeReleaseMs(releaseMs);
        lastReleaseMs_ = releaseMs;
    }
    const float growthS = envelopeParams_.growthDurationSeconds.load(kRelaxed);
    if (!engValid_ || growthS != lastGrowthS_) {
        engine_->setGrowthDurationSeconds(growthS);
        lastGrowthS_ = growthS;
    }

    // Tone order == SubharmonicEngine::kDefaultToneLevelDb order (-18, -24, -30).
    const std::array<float, 3> subToneDb = {subParams_.div2LevelDb.load(kRelaxed),
                                            subParams_.div4LevelDb.load(kRelaxed),
                                            subParams_.fifthBelowLevelDb.load(kRelaxed)};
    for (std::size_t t = 0; t < subToneDb.size(); ++t) {
        if (!engValid_ || subToneDb[t] != lastSubToneDb_[t]) {
            engine_->setSubToneLevelDb(t, subToneDb[t]);  // vorago_engine.h:884
            lastSubToneDb_[t] = subToneDb[t];
        }
    }

    const float ghostReverse = ghostParams_.reverseProbability.load(kRelaxed);
    if (!engValid_ || ghostReverse != lastGhostReverse_) {
        engine_->setGhostReverseProbability(ghostReverse);  // :959
        lastGhostReverse_ = ghostReverse;
    }
    const bool ghostTriggers = ghostParams_.eventTriggers.load(kRelaxed) != 0;
    if (!engValid_ || ghostTriggers != lastGhostTriggers_) {
        engine_->setGhostEventTriggers(ghostTriggers);  // :974
        lastGhostTriggers_ = ghostTriggers;
    }

    engValid_ = true;
}

// CV route (plan 4.4): the nine CavernVerb setters outside the matrix
// (cavern_verb.h:632-738), each called only when its plain atomic changed
// (bit-exact float compare is the intent) or on the first push (cvValid_ false).
// applyCavernTargets() writes only the seven matrix-owned targets, so nothing
// later in the push step overwrites these.
void Processor::pushCavernParams() noexcept {
    constexpr auto kRelaxed = std::memory_order_relaxed;
    using Setter = void (Krate::DSP::CavernVerb::*)(float) noexcept;
    static constexpr std::array<Setter, 8> kSetters = {
        &Krate::DSP::CavernVerb::setDensity,         &Krate::DSP::CavernVerb::setDimensionality,
        &Krate::DSP::CavernVerb::setBreath,          &Krate::DSP::CavernVerb::setEarlySizeMs,
        &Krate::DSP::CavernVerb::setEarlyLevel,      &Krate::DSP::CavernVerb::setEarlyAbsorption,
        &Krate::DSP::CavernVerb::setEarlySend,       &Krate::DSP::CavernVerb::setDamperRate};
    const std::array<float, 8> values = {
        spaceParams_.density.load(kRelaxed),         spaceParams_.dimensionality.load(kRelaxed),
        spaceParams_.breath.load(kRelaxed),          spaceParams_.earlySizeMs.load(kRelaxed),
        spaceParams_.earlyLevel.load(kRelaxed),      spaceParams_.earlyAbsorption.load(kRelaxed),
        spaceParams_.earlySend.load(kRelaxed),       spaceParams_.damperRate.load(kRelaxed)};
    static_assert(kSetters.size() == std::tuple_size_v<decltype(lastCv_)>);

    for (std::size_t k = 0; k < kSetters.size(); ++k) {
        if (!cvValid_ || values[k] != lastCv_[k]) {
            ((*cavern_).*kSetters[k])(values[k]);
            lastCv_[k] = values[k];
        }
    }
    const bool freeze = spaceParams_.freeze.load(kRelaxed) != 0;
    if (!cvValid_ || freeze != lastFreeze_) {
        cavern_->setFreeze(freeze);  // cavern_verb.h:735, idempotent at the engine
        lastFreeze_ = freeze;
    }
    cvValid_ = true;
}

// MB route (plan 4.4, FR-020): a base is handed to the matrix only when its
// plain atomic changed (bit-exact float compare is the intent: any change
// pushes, an unchanged value never re-pushes), or on the first push.
void Processor::pushMacroBases() noexcept {
    for (std::size_t i = 0; i < kMbRoutes.size(); ++i) {
        const float v = mbSources_[i]->load(std::memory_order_relaxed);
        if (!mbValid_ || v != lastPushedMb_[i]) {
            macros_.setTargetBase(kMbRoutes[i].target, v);
            lastPushedMb_[i] = v;
        }
    }
    mbValid_ = true;
}

// MAC route (FR-021, plan 4.8): the twelve knobs unmodified, except Pressure,
// which adds channel pressure (OQ-1 (a)). With pressure 0 the sum is exactly the
// knob, so the vector equals the atomics bit-for-bit.
Krate::DSP::VoragoMacroValues Processor::buildMacroVector() const noexcept {
    constexpr auto kRelaxed = std::memory_order_relaxed;
    Krate::DSP::VoragoMacroValues m{};
    m.darkness = macroParams_.darkness.load(kRelaxed);
    m.age = macroParams_.age.load(kRelaxed);
    m.density = macroParams_.density.load(kRelaxed);
    m.movement = macroParams_.movement.load(kRelaxed);
    m.gravity = macroParams_.gravity.load(kRelaxed);
    m.entropy = macroParams_.entropy.load(kRelaxed);
    m.pressure = std::clamp(macroParams_.pressure.load(kRelaxed) +
                                globalParams_.channelPressure.load(kRelaxed),
                            0.0f, 1.0f);
    m.weight = macroParams_.weight.load(kRelaxed);
    m.fog = macroParams_.fog.load(kRelaxed);
    m.life = macroParams_.life.load(kRelaxed);
    m.depth = macroParams_.depth.load(kRelaxed);
    m.mass = macroParams_.mass.load(kRelaxed);
    return m;
}

// FR-031 (plan 3.3). Pitch outside [0, 127] is dropped before the uint8_t cast;
// everything but note-on / note-off (CC64 included) is ignored.
void Processor::dispatchEvent(const Event& e) noexcept {
    switch (e.type) {
        case Event::kNoteOnEvent: {
            if (!isMidiPitch(e.noteOn.pitch)) {
                return;
            }
            const auto pitch = static_cast<std::uint8_t>(e.noteOn.pitch);
            if (e.noteOn.velocity > 0.0f) {
                latch_.noteOn(pitch);  // a re-strike clears the latch mark (plan 4.7)
                engine_->noteOn(pitch, quantiseVelocity(e.noteOn.velocity));  // vorago_engine.h:642
            } else if (latch_.noteOff(pitch)) {  // velocity 0 == note-off, through the latch
                engine_->noteOff(pitch);         // :679
            }
            return;
        }
        case Event::kNoteOffEvent: {
            if (!isMidiPitch(e.noteOff.pitch)) {
                return;
            }
            const auto pitch = static_cast<std::uint8_t>(e.noteOff.pitch);
            if (latch_.noteOff(pitch)) {  // false: pedal down, the note is latched (FR-030)
                engine_->noteOff(pitch);
            }
            return;
        }
        default:
            return;
    }
}

// Plan 2.5.6, steps 3-6, all in place on the host buffers (no scratch, FR-028).
// Step 2 is NOT here: it is the push step, onParamsDelivered (P-10). processOutputStage's
// internal 64-sample cadence is its own business and is not copied (FR-027).
void Processor::renderSlice(float* outL, float* outR, std::size_t n) noexcept {
    engine_->processStereoBlock(outL, outR, n);                // step 3, vorago_engine.h:891
    cavern_->processStereoBlock(outL, outR, outL, outR, n);    // step 4, cavern_verb.h:568
    renderGainAndOutputStage(outL, outR, n);                   // steps 5-6
}

// Steps 5-6 of FR-024, split out so SC-006's discrimination arm can measure the
// gain -> limiter order directly (ruling B-1, 2026-09-24).
void Processor::renderGainAndOutputStage(float* outL, float* outR, std::size_t n) noexcept {
    for (std::size_t s = 0; s < n; ++s) {                      // step 5, per sample
        const float g = masterGain_.process();                 // smoother.h:197
        outL[s] *= g;
        outR[s] *= g;
    }
    engine_->processOutputStage(outL, outR, n);                // step 6, limiter LAST (:1006)
}

}  // namespace Vorago
