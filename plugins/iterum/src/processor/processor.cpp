// ==============================================================================
// Audio Processor Implementation
// ==============================================================================

#include "processor.h"
#include "plugin_ids.h"
#include "parameters/component_state.h"
#include "preset/preset_state_transport.h"
#include <krate/dsp/core/block_context.h>
#include <krate/dsp/core/scoped_denormal_mode.h>

#include "pluginterfaces/vst/ivstmessage.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "processor/process_bus.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace Iterum {

// ==============================================================================
// Constructor
// ==============================================================================

Processor::Processor() {
    // Set the controller class ID for host to create the correct controller
    // Constitution Principle I: Processor/Controller separation
    setControllerClass(kControllerUID);

    // The automation policies follow the controller's registration (block-rate design 2.3): the mode packs register
    // through the same functions the controller calls; Gain (continuous) and Mode (a ten-entry list) are registered in
    // controller.cpp itself.
    Steinberg::Vst::ParameterContainer registered;
    registerGranularParams(registered);
    registerSpectralParams(registered);
    registerFreezeParams(registered);
    registerReverseParams(registered);
    registerShimmerParams(registered);
    registerTapeParams(registered);
    registerBBDParams(registered);
    registerDigitalParams(registered);
    registerPingPongParams(registered);
    registerMultiTapParams(registered);
    for (Steinberg::int32 i = 0; i < registered.getParameterCount(); ++i) {
        const Steinberg::Vst::ParameterInfo& info = registered.getParameterByIndex(i)->getInfo();
        if (info.stepCount > 0 && info.id < kParamIdLimit) {
            steppedIds_.set(info.id);
        }
    }
    steppedIds_.set(kModeId);
}

// ==============================================================================
// IPluginBase
// ==============================================================================

Steinberg::tresult PLUGIN_API Processor::initialize(FUnknown* context) {
    // Always call parent first
    Steinberg::tresult result = AudioEffect::initialize(context);
    if (result != Steinberg::kResultTrue) {
        return result;
    }

    // Add audio I/O buses
    // Stereo input
    addAudioInput(STR16("Audio Input"), Steinberg::Vst::SpeakerArr::kStereo);
    // Stereo output
    addAudioOutput(STR16("Audio Output"), Steinberg::Vst::SpeakerArr::kStereo);

    return Steinberg::kResultTrue;
}

Steinberg::tresult PLUGIN_API Processor::terminate() {
    // Cleanup any resources allocated in initialize()
    return AudioEffect::terminate();
}

// ==============================================================================
// IAudioProcessor
// ==============================================================================

Steinberg::tresult PLUGIN_API Processor::setupProcessing(
    Steinberg::Vst::ProcessSetup& setup) {

    // Store processing parameters
    sampleRate_ = setup.sampleRate;

    // ==========================================================================
    // Constitution Principle II & VI: Pre-allocate ALL buffers HERE
    // ==========================================================================
    // Every engine and work buffer is prepared to the slice cap kMaxSlice, never to the host's declared maximum: the
    // slicer cuts every call on absolute multiples of kMaxSlice, so no render() sees more samples (BR-135, BR-008).

    // The shared slicer with the reference cell and the slice cap (block-rate design 2.4, 2.9, 3 "Iterum")
    cell_.prepare(Krate::DSP::ControlClock::referenceTime(512, sampleRate_));
    slicer_->prepare(sampleRate_, Krate::Plugins::SliceClocks{.cell = {.clock = &cell_}, .controller = {}, .maxSlice = kMaxSlice});
    // The input of a call whose input bus is missing or inactive (process_bus.h, resolveInputOrSilence)
    silence_.assign(kMaxSlice, 0.0f);

    // Prepare GranularDelay (spec 034)
    granularDelay_.prepare(sampleRate_);

    // Prepare SpectralDelay (spec 033): one engine per FFT Size, so the FFT Size parameter switches between prepared
    // engines while running
    for (size_t i = 0; i < kSpectralFftSizes.size(); ++i) {
        // Each engine runs one configured size: reserve storage for that size alone (at this rate's active size)
        spectralDelays_[i].setReservedFFTSizeRange(kSpectralFftSizes[i], kSpectralFftSizes[i]);
        spectralDelays_[i].setFFTSize(kSpectralFftSizes[i]);
        spectralDelays_[i].prepare(sampleRate_, kMaxSlice);
    }
    spectralActive_ = spectralIndexOf(spectralParams_.fftSize.load(std::memory_order_relaxed));
    spectralFadingOut_ = spectralActive_;
    spectralFadePos_ = 1.0f;
    spectralFadeL_.assign(kMaxSlice, 0.0f);
    spectralFadeR_.assign(kMaxSlice, 0.0f);

    // Prepare ShimmerDelay (spec 029)
    shimmerDelay_.prepare(sampleRate_, kMaxSlice, 5000.0f);

    // Prepare PatternFreezeMode (spec 069)
    patternFreezeMode_.prepare(sampleRate_, kMaxSlice, 5000.0f);

    // Prepare ReverseDelay (spec 030)
    reverseDelay_.prepare(sampleRate_, kMaxSlice, 2000.0f);

    // Prepare TapeDelay (spec 024)
    tapeDelay_.prepare(sampleRate_, kMaxSlice, 2000.0f);

    // Prepare BBDDelay (spec 025)
    bbdDelay_.prepare(sampleRate_, kMaxSlice, 1000.0f);

    // Prepare DigitalDelay (spec 026)
    digitalDelay_.prepare(sampleRate_, kMaxSlice, 10000.0f);

    // Prepare PingPongDelay (spec 027)
    pingPongDelay_.prepare(sampleRate_, kMaxSlice, 10000.0f);

    // Prepare MultiTapDelay (spec 028)
    multiTapDelay_.prepare(sampleRate_, kMaxSlice, 5000.0f);

    // ==========================================================================
    // Allocate Mode Crossfade Buffers (spec 041-mode-switch-clicks)
    // Constitution Principle II: Pre-allocate ALL buffers here
    // ==========================================================================

    // Allocate work buffers for crossfade (holds previous mode output)
    crossfadeBufferL_.resize(kMaxSlice);
    crossfadeBufferR_.resize(kMaxSlice);
    std::fill(crossfadeBufferL_.begin(), crossfadeBufferL_.end(), 0.0f);
    std::fill(crossfadeBufferR_.begin(), crossfadeBufferR_.end(), 0.0f);
    // A copy of the input for both modes of a crossfade (a host may process in place: input == output)
    crossfadeInputL_.assign(kMaxSlice, 0.0f);
    crossfadeInputR_.assign(kMaxSlice, 0.0f);

    // Calculate crossfade increment for 50ms transition
    crossfadeIncrement_ = Krate::DSP::crossfadeIncrement(kCrossfadeTimeMs, sampleRate_);

    // Initialize crossfade state as complete (no crossfade in progress)
    crossfadePosition_ = 1.0f;
    crossfadeActive_ = false;
    currentProcessingMode_ = mode_.load(std::memory_order_relaxed);
    previousMode_ = currentProcessingMode_;

    // The output-gain smoother in ms at this rate (ruling R3); snapToParameters stands it on the gain at activation
    gainSmoother_.configure(kOutputGainSmoothMs, static_cast<float>(sampleRate_));

    return AudioEffect::setupProcessing(setup);
}

Steinberg::tresult PLUGIN_API Processor::setActive(Steinberg::TBool state) {
    if (state) {
        // Activating: reset any processing state
        granularDelay_.reset();
        for (auto& engine : spectralDelays_) {
            engine.reset();
        }
        spectralFadePos_ = 1.0f;
        patternFreezeMode_.reset();
        reverseDelay_.reset();
        shimmerDelay_.reset();
        tapeDelay_.reset();
        bbdDelay_.reset();
        digitalDelay_.reset();
        pingPongDelay_.reset();
        multiTapDelay_.reset();
        // Reset pattern tracking so next activation uses immediate load
        lastMultiTapPattern_ = -1;
        lastMultiTapTapCount_ = -1;
        // The first block after activation reports the tempo
        lastSentTempo_ = -1.0;
        samplesSinceTempoSend_ = 0;
        (*slicer_).reset();
        // The mode and the Spectral engine selection follow what is loaded, as setupProcessing does: an activation
        // never starts or resumes a mode or FFT-size crossfade after a setState while inactive (BR-132, B4)
        spectralActive_ = spectralIndexOf(spectralParams_.fftSize.load(std::memory_order_relaxed));
        spectralFadingOut_ = spectralActive_;
        crossfadePosition_ = 1.0f;
        crossfadeActive_ = false;
        currentProcessingMode_ = mode_.load(std::memory_order_relaxed);
        previousMode_ = currentProcessingMode_;
    } else {
        // No process() runs now: a value still pending for its cell tick reaches the parameters
        slicer_->flushPending(*this);
    }

    return AudioEffect::setActive(state);
}

Steinberg::tresult PLUGIN_API Processor::process(Steinberg::Vst::ProcessData& data) {
    // ==========================================================================
    // Constitution Principle II: REAL-TIME SAFETY CRITICAL
    // - NO memory allocation (new, malloc, vector resize, etc.)
    // - NO locks or mutexes
    // - NO file I/O or system calls
    // - NO exceptions (throw/catch)
    // - This function MUST complete within the buffer duration
    // ==========================================================================

    // FTZ / DAZ for this block on this thread, the caller's mode restored on return:
    // the feedback tails of every delay mode decay through the denormal range, which
    // the CPU computes slowly when the host leaves FTZ / DAZ off
    const Krate::DSP::ScopedDenormalMode denormalGuard;

    // Block-rate adoption step 1 (T3.25): the shared slicer (block_slicer.h) reads the parameter queues and the host
    // transport and calls the handler members below; a call is cut only on absolute multiples of kMaxSlice. The bus
    // view (process_bus.h): no usable stereo output = nothing rendered; a missing or inactive input renders from
    // silence, so the delay tails continue (BR-137).
    callOut_ = Krate::Plugins::resolveMainOut(data);
    callInL_ = Krate::Plugins::resolveInputOrSilence(data, 0, 0, silence_.data());
    callInR_ = Krate::Plugins::resolveInputOrSilence(data, 0, 1, silence_.data());
    const Steinberg::tresult result = slicer_->run(data, *this, Krate::Plugins::SliceOptions{});

    // Per-call publishing, when the call rendered
    if (data.numSamples > 0 && callOut_.valid) {
        const auto numSamples = static_cast<std::size_t>(data.numSamples);
        // The tempo reaches the controller as the hidden read-only output parameter 915, in every mode
        sendTempoOutput(data.outputParameterChanges, slicer_->transport().at(0, numSamples).tempoBPM,
                        data.numSamples);
        Krate::Plugins::writeSilenceFlags(data.outputs[0], callOut_.left, callOut_.right, numSamples);
    }
    callOut_ = {};
    callInL_ = nullptr;
    callInR_ = nullptr;
    return result;
}

Krate::Plugins::AutomationPolicy Processor::policyOf(Steinberg::Vst::ParamID id) const noexcept {
    // Step 3 (T3.26): lists, toggles, modes, patterns and tap counts step at their offset; gain, times, feedback, mix,
    // depths, rates and widths follow the host's curve on the reference cell
    return id < kParamIdLimit && steppedIds_.test(id) ? Krate::Plugins::AutomationPolicy::Discrete
                                                      : Krate::Plugins::AutomationPolicy::Continuous;
}

void Processor::onParamsDelivered(std::size_t /*offset*/) noexcept {
    // The gain smoother follows the gain store; a state load (setState) snaps it, so a loaded state never glides from
    // the previous gain
    const bool stateLoaded = stateLoaded_.exchange(false, std::memory_order_acq_rel);
    if (stateLoaded) {
        gainSmoother_.snapTo(gain_.load(std::memory_order_relaxed));
    } else {
        gainSmoother_.setTarget(gain_.load(std::memory_order_relaxed));
    }

    // ==========================================================================
    // Mode Crossfade Processing (spec 041-mode-switch-clicks)
    // Constitution Principle II: Real-Time Safety - no allocations, no locks
    // ==========================================================================
    // A Mode point is Discrete: the 50 ms crossfade starts at its own offset (BR-003)

    const int requestedMode = mode_.load(std::memory_order_relaxed);

    // Check for mode change and initiate crossfade if needed
    const bool modeChanged = requestedMode != currentProcessingMode_;
    if (modeChanged) {
        previousMode_ = currentProcessingMode_;
        currentProcessingMode_ = requestedMode;
        crossfadePosition_ = 0.0f;
        crossfadeActive_ = true;

        // Clear stale delay buffers in the NEW mode so dormant audio
        // from a previous session doesn't play back as "ghost" echoes.
        resetMode(currentProcessingMode_);
    }

    // The setters ran at this position already when it is a cell tick (onCell, after every delivery of the position);
    // only a new mode still needs its own. Off a tick (a Discrete point) the playing modes take the new values here.
    if (!cellApplied_) {
        applyModeParams(currentProcessingMode_);
        if (crossfadeActive_) {
            applyModeParams(previousMode_);
        }
    } else if (modeChanged) {
        applyModeParams(currentProcessingMode_);
    }
}

void Processor::onCell(std::size_t /*offset*/) noexcept {
    // The engine setters run once per reference cell, as they ran once per 512-sample block at 44.1 kHz (design 2.9):
    // setters with side effects keep that cadence at absolute positions, whatever the host block
    applyModeParams(currentProcessingMode_);
    if (crossfadeActive_) {
        applyModeParams(previousMode_);
    }
    cellApplied_ = true;
}

void Processor::snapToParameters() noexcept {
    gainSmoother_.snapTo(gain_.load(std::memory_order_relaxed));
}

void Processor::render(std::size_t offset, std::size_t n, const Krate::DSP::BlockContext& ctx) noexcept {
    // n <= kMaxSlice for every slice: every copy below stays inside its buffer. The silent input is one slice long
    // and all zeros, so it is never offset.
    const float* inputL = callInL_ == silence_.data() ? callInL_ : callInL_ + offset;
    const float* inputR = callInR_ == silence_.data() ? callInR_ : callInR_ + offset;
    float* outputL = callOut_.left + offset;
    float* outputR = callOut_.right + offset;
    const size_t numSamples = n;

    if (crossfadeActive_) {
        // =======================================================================
        // Crossfade Active: Process both modes and blend (T022-T024)
        // =======================================================================

        // Both modes read a copy of the input: a host processing in place hands the same buffer as input and
        // output, and the new mode's output would otherwise become the old mode's input
        std::copy_n(inputL, numSamples, crossfadeInputL_.data());
        std::copy_n(inputR, numSamples, crossfadeInputR_.data());

        // Process the NEW mode into the output buffers
        processMode(currentProcessingMode_, crossfadeInputL_.data(), crossfadeInputR_.data(), outputL, outputR,
                    numSamples, ctx);

        // Process the OLD mode into the crossfade work buffers
        processMode(previousMode_, crossfadeInputL_.data(), crossfadeInputR_.data(),
                   crossfadeBufferL_.data(), crossfadeBufferR_.data(), numSamples, ctx);

        // Apply equal-power crossfade sample-by-sample
        for (size_t i = 0; i < numSamples; ++i) {
            float fadeOut;
            float fadeIn;
            Krate::DSP::equalPowerGains(crossfadePosition_, fadeOut, fadeIn);

            // Blend: old mode (fading out) + new mode (fading in)
            outputL[i] = crossfadeBufferL_[i] * fadeOut + outputL[i] * fadeIn;
            outputR[i] = crossfadeBufferR_[i] * fadeOut + outputR[i] * fadeIn;

            // Advance crossfade position
            crossfadePosition_ += crossfadeIncrement_;
            if (crossfadePosition_ >= 1.0f) {
                crossfadePosition_ = 1.0f;
                crossfadeActive_ = false;
                // Remaining samples in this block are processed without crossfade
                // (already in outputL/outputR from processMode)
            }
        }
    } else {
        // =======================================================================
        // No Crossfade: Process single mode directly
        // =======================================================================
        processMode(currentProcessingMode_, inputL, inputR, outputL, outputR, numSamples, ctx);
    }

    // Apply output gain through its per-sample smoother (BR-002)
    for (size_t i = 0; i < numSamples; ++i) {
        const float g = gainSmoother_.process();
        outputL[i] *= g;
        outputR[i] *= g;
    }
    cellApplied_ = false;
}

void Processor::sendTempoOutput(Steinberg::Vst::IParameterChanges* outputChanges, double tempoBPM,
                                Steinberg::int32 numSamples) noexcept {
    if (outputChanges == nullptr) {
        return;
    }
    samplesSinceTempoSend_ += numSamples;

    const double tempo = std::clamp(tempoBPM, kMultiTapTempoMinBpm, kMultiTapTempoMinBpm + kMultiTapTempoRangeBpm);
    const bool first = lastSentTempo_ < 0.0;
    const bool moved = std::abs(tempo - lastSentTempo_) >= kTempoSendThresholdBpm;
    const bool spaced = static_cast<double>(samplesSinceTempoSend_) >= kTempoSendSpacingSeconds * sampleRate_;
    if (!first && !(moved && spaced)) {
        return;
    }

    Steinberg::int32 queueIndex = 0;
    if (auto* queue = outputChanges->addParameterData(kMultiTapTempoId, queueIndex)) {
        Steinberg::int32 pointIndex = 0;
        if (queue->addPoint(0, multiTapTempoToNormalized(tempo), pointIndex) == Steinberg::kResultOk) {
            lastSentTempo_ = tempo;
            samplesSinceTempoSend_ = 0;
        }
    }
}

Steinberg::tresult PLUGIN_API Processor::setBusArrangements(
    Steinberg::Vst::SpeakerArrangement* inputs, Steinberg::int32 numIns,
    Steinberg::Vst::SpeakerArrangement* outputs, Steinberg::int32 numOuts) {

    // Accept only stereo in/out for this example
    if (numIns == 1 && numOuts == 1 &&
        inputs[0] == Steinberg::Vst::SpeakerArr::kStereo &&
        outputs[0] == Steinberg::Vst::SpeakerArr::kStereo) {
        return AudioEffect::setBusArrangements(inputs, numIns, outputs, numOuts);
    }

    return Steinberg::kResultFalse;
}

// ==============================================================================
// IComponent - State Management
// ==============================================================================

namespace {

/// One pending value onto one mode's saved fields: a local pack filled from them, the pack's own handler (its taper),
/// read back. Nothing outside the arguments is written.
template <class Pack, class State, class Apply, class Handle, class To>
void layOnPack(State& saved, Steinberg::Vst::ParamID id, double normalized, Apply apply, Handle handle, To to) {
    Pack pack;
    apply(saved, pack);
    handle(pack, id, normalized);
    saved = to(pack);
}

/// A pending host value (normalized) onto a ComponentState, with the routing and the tapers of Processor::onParam.
void layPendingValue(ComponentState& s, Steinberg::Vst::ParamID id, double normalized) {
    if (id == kGainId) {
        s.gain = static_cast<float>(normalized * 2.0);
    } else if (id == kModeId) {
        s.mode = static_cast<Steinberg::int32>(normalized * 9.0 + 0.5);
    } else if (id >= kGranularBaseId && id <= kGranularEndId) {
        layOnPack<GranularParams>(s.granular, id, normalized, applyGranularState, handleGranularParamChange,
                                  toGranularState);
    } else if (id >= kSpectralBaseId && id <= kSpectralEndId) {
        layOnPack<SpectralParams>(s.spectral, id, normalized, applySpectralState, handleSpectralParamChange,
                                  toSpectralState);
    } else if (id >= kShimmerBaseId && id <= kShimmerEndId) {
        layOnPack<ShimmerParams>(s.shimmer, id, normalized, applyShimmerState, handleShimmerParamChange,
                                 toShimmerState);
    } else if (id >= kTapeBaseId && id <= kTapeEndId) {
        layOnPack<TapeParams>(s.tape, id, normalized, applyTapeState, handleTapeParamChange, toTapeState);
    } else if (id >= kBBDBaseId && id <= kBBDEndId) {
        layOnPack<BBDParams>(s.bbd, id, normalized, applyBBDState, handleBBDParamChange, toBBDState);
    } else if (id >= kDigitalBaseId && id <= kDigitalEndId) {
        layOnPack<DigitalParams>(s.digital, id, normalized, applyDigitalState, handleDigitalParamChange,
                                 toDigitalState);
    } else if (id >= kPingPongBaseId && id <= kPingPongEndId) {
        layOnPack<PingPongParams>(s.pingPong, id, normalized, applyPingPongState, handlePingPongParamChange,
                                  toPingPongState);
    } else if (id >= kReverseBaseId && id <= kReverseEndId) {
        layOnPack<ReverseParams>(s.reverse, id, normalized, applyReverseState, handleReverseParamChange,
                                 toReverseState);
    } else if (id >= kMultiTapBaseId && id <= kMultiTapEndId) {
        layOnPack<MultiTapParams>(s.multiTap, id, normalized, applyMultiTapState, handleMultiTapParamChange,
                                  toMultiTapState);
    } else if (id >= kFreezeBaseId && id <= kFreezeEndId) {
        layOnPack<FreezeParams>(s.freeze, id, normalized, applyFreezeState, handleFreezeParamChange,
                                toFreezeState);
    }
}

}  // namespace

Steinberg::tresult PLUGIN_API Processor::getState(Steinberg::IBStream* state) {
    // Save processor state for project save
    // Constitution Principle I: This state will be sent to Controller
    // The one writer of the Iterum state layout (parameters/component_state.h)
    ComponentState snapshot;
    snapshot.gain = gain_.load(std::memory_order_relaxed);
    snapshot.mode = mode_.load(std::memory_order_relaxed);
    snapshot.granular = toGranularState(granularParams_);
    snapshot.spectral = toSpectralState(spectralParams_);
    snapshot.freeze = toFreezeState(freezeParams_);
    snapshot.reverse = toReverseState(reverseParams_);
    snapshot.shimmer = toShimmerState(shimmerParams_);
    snapshot.tape = toTapeState(tapeParams_);
    snapshot.bbd = toBBDState(bbdParams_);
    snapshot.digital = toDigitalState(digitalParams_);
    snapshot.pingPong = toPingPongState(pingPongParams_);
    snapshot.multiTap = toMultiTapState(multiTapParams_);

    // A host value the slicer holds for its cell tick is the newest value of its parameter: saved as it will be stored
    // (block-rate design 2.3). Laid onto this local snapshot with the parameter's own taper (a local pack, its own
    // handler); no processor member is written. A state loaded after it wins (the slicer drops it at its next call).
    if (!stateLoaded_.load(std::memory_order_acquire)) {
        slicer_->readPending([&snapshot](Steinberg::Vst::ParamID id, double normalized) {
            layPendingValue(snapshot, id, normalized);
        });
    }
    return writeComponentState(snapshot, state);
}

Steinberg::tresult PLUGIN_API Processor::setState(Steinberg::IBStream* state) {
    // Restore processor state for project load: the one reader of the Iterum state layout
    // (parameters/component_state.h), every layout and migration in it
    ComponentState loaded;
    if (readComponentState(state, loaded) != Steinberg::kResultTrue) {
        return Steinberg::kResultFalse;
    }
    gain_.store(loaded.gain, std::memory_order_relaxed);
    mode_.store(loaded.mode, std::memory_order_relaxed);
    applyGranularState(loaded.granular, granularParams_);
    applySpectralState(loaded.spectral, spectralParams_);
    applyFreezeState(loaded.freeze, freezeParams_);
    applyReverseState(loaded.reverse, reverseParams_);
    applyShimmerState(loaded.shimmer, shimmerParams_);
    applyTapeState(loaded.tape, tapeParams_);
    applyBBDState(loaded.bbd, bbdParams_);
    applyDigitalState(loaded.digital, digitalParams_);
    applyPingPongState(loaded.pingPong, pingPongParams_);
    applyMultiTapState(loaded.multiTap, multiTapParams_);

    // A host value still waiting for its cell tick never overwrites this load (block-rate design 2.3): the slicer drops
    // it at its next call and pushes once, where onParamsDelivered snaps the gain smoother to the loaded gain. The
    // flag is raised first, so the call that takes the request sees it.
    stateLoaded_.store(true, std::memory_order_release);
    slicer_->requestStateLoaded();

    return Steinberg::kResultTrue;
}

// ==============================================================================
// The shared preset state messages (specs/state-path-audit)
// ==============================================================================
// A preset save asks for getState's bytes; a preset-browser load hands over the
// whole component state, which takes the setState path, so a browser load
// applies exactly as a host load. Runs on the message thread, like setState.

Steinberg::tresult PLUGIN_API Processor::notify(Steinberg::Vst::IMessage* message) {
    Steinberg::tresult result = Steinberg::kResultFalse;
    if (Krate::Plugins::handlePresetStateMessage(*this, message, result)) {
        return result;
    }
    return AudioEffect::notify(message);
}

// ==============================================================================
// Parameter Handling
// ==============================================================================

void Processor::onParam(Steinberg::Vst::ParamID paramId, double value,
                        Krate::Plugins::AutomationPolicy /*policy*/) noexcept {
    // =======================================================================
    // Route parameter changes by ID range
    // Constitution Principle V: Values are normalized 0.0 to 1.0
    // =======================================================================

    if (paramId < kGranularBaseId) {
        // Global parameters (0-99)
        switch (paramId) {
            case kGainId:
                // Convert normalized to linear gain (0.0 to 2.0 range)
                gain_.store(static_cast<float>(value * 2.0),
                           std::memory_order_relaxed);
                gainSmoother_.setTarget(static_cast<float>(value * 2.0));
                break;

            // Note: kBypassId removed - DAWs provide their own bypass functionality

            case kModeId:
                // Convert normalized (0-1) to mode index (0-9)
                mode_.store(static_cast<int>(value * 9.0 + 0.5),
                           std::memory_order_relaxed);
                break;

            default:
                break;
        }
    }
    else if (paramId >= kGranularBaseId && paramId <= kGranularEndId) {
        // Granular Delay parameters (100-199) - spec 034
        handleGranularParamChange(granularParams_, paramId, value);
    }
    else if (paramId >= kSpectralBaseId && paramId <= kSpectralEndId) {
        // Spectral Delay parameters (200-299) - spec 033
        handleSpectralParamChange(spectralParams_, paramId, value);
    }
    else if (paramId >= kShimmerBaseId && paramId <= kShimmerEndId) {
        // Shimmer Delay parameters (300-399) - spec 029
        handleShimmerParamChange(shimmerParams_, paramId, value);
    }
    else if (paramId >= kTapeBaseId && paramId <= kTapeEndId) {
        // Tape Delay parameters (400-499) - spec 024
        handleTapeParamChange(tapeParams_, paramId, value);
    }
    else if (paramId >= kBBDBaseId && paramId <= kBBDEndId) {
        // BBD Delay parameters (500-599) - spec 025
        handleBBDParamChange(bbdParams_, paramId, value);
    }
    else if (paramId >= kDigitalBaseId && paramId <= kDigitalEndId) {
        // Digital Delay parameters (600-699) - spec 026
        handleDigitalParamChange(digitalParams_, paramId, value);
    }
    else if (paramId >= kPingPongBaseId && paramId <= kPingPongEndId) {
        // PingPong Delay parameters (700-799) - spec 027
        handlePingPongParamChange(pingPongParams_, paramId, value);
    }
    else if (paramId >= kReverseBaseId && paramId <= kReverseEndId) {
        // Reverse Delay parameters (800-899) - spec 030
        handleReverseParamChange(reverseParams_, paramId, value);
    }
    else if (paramId >= kMultiTapBaseId && paramId <= kMultiTapEndId) {
        // MultiTap Delay parameters (900-999) - spec 028
        handleMultiTapParamChange(multiTapParams_, paramId, value);
    }
    else if (paramId >= kFreezeBaseId && paramId <= kFreezeEndId) {
        // Freeze Mode parameters (1000-1099) - spec 031
        handleFreezeParamChange(freezeParams_, paramId, value);
    }
}

// ==============================================================================
// Mode Processing Helper (spec 041-mode-switch-clicks)
// ==============================================================================

void Processor::applyModeParams(int mode) noexcept {
    // The host tempo of the call (Tape's synced motor speed); every other setter reads only the parameter atomics
    const double tempoBPM = slicer_->transport().at(0, 0).tempoBPM;

    switch (static_cast<DelayMode>(mode)) {
        case DelayMode::Granular:
            // Update Granular parameters
            granularDelay_.setGrainSize(granularParams_.grainSize.load(std::memory_order_relaxed));
            granularDelay_.setDensity(granularParams_.density.load(std::memory_order_relaxed));
            granularDelay_.setDelayTime(granularParams_.delayTime.load(std::memory_order_relaxed));
            granularDelay_.setPitch(granularParams_.pitch.load(std::memory_order_relaxed));
            granularDelay_.setPitchSpray(granularParams_.pitchSpray.load(std::memory_order_relaxed));
            granularDelay_.setPositionSpray(granularParams_.positionSpray.load(std::memory_order_relaxed));
            granularDelay_.setPanSpray(granularParams_.panSpray.load(std::memory_order_relaxed));
            granularDelay_.setReverseProbability(granularParams_.reverseProb.load(std::memory_order_relaxed));
            granularDelay_.setFreeze(granularParams_.freeze.load(std::memory_order_relaxed));
            granularDelay_.setFeedback(granularParams_.feedback.load(std::memory_order_relaxed));
            granularDelay_.setDryWet(granularParams_.dryWet.load(std::memory_order_relaxed));
            granularDelay_.setEnvelopeType(static_cast<Krate::DSP::GrainEnvelopeType>(
                granularParams_.envelopeType.load(std::memory_order_relaxed)));
            // Tempo sync parameters (spec 038)
            granularDelay_.setTimeMode(granularParams_.timeMode.load(std::memory_order_relaxed));
            granularDelay_.setNoteValue(granularParams_.noteValue.load(std::memory_order_relaxed));
            // Phase 2 parameters
            granularDelay_.setJitter(granularParams_.jitter.load(std::memory_order_relaxed));
            granularDelay_.setPitchQuantMode(static_cast<Krate::DSP::PitchQuantMode>(
                granularParams_.pitchQuantMode.load(std::memory_order_relaxed)));
            granularDelay_.setTexture(granularParams_.texture.load(std::memory_order_relaxed));
            granularDelay_.setStereoWidth(granularParams_.stereoWidth.load(std::memory_order_relaxed));
            break;

        case DelayMode::Spectral: {
            // FFT Size picks one of the prepared engines; a change crossfades from the old one to the new one
            const size_t wanted = spectralIndexOf(spectralParams_.fftSize.load(std::memory_order_relaxed));
            if (wanted != spectralActive_) {
                spectralFadingOut_ = spectralActive_;
                spectralActive_ = wanted;
                spectralDelays_[spectralActive_].reset();
                spectralFadePos_ = 0.0f;
            }
            applySpectralParams(spectralDelays_[spectralActive_]);
            if (spectralFadePos_ < 1.0f) {
                applySpectralParams(spectralDelays_[spectralFadingOut_]);
            }
            break;
        }

        case DelayMode::Shimmer:
            // Update Shimmer parameters
            shimmerDelay_.setDelayTimeMs(shimmerParams_.delayTime.load(std::memory_order_relaxed));
            shimmerDelay_.setTimeMode(static_cast<Krate::DSP::TimeMode>(
                shimmerParams_.timeMode.load(std::memory_order_relaxed)));
            {
                const int noteIdx = shimmerParams_.noteValue.load(std::memory_order_relaxed);
                const auto noteMapping = Krate::DSP::getNoteValueFromDropdown(noteIdx);
                shimmerDelay_.setNoteValue(noteMapping.note, noteMapping.modifier);
            }
            shimmerDelay_.setPitchSemitones(shimmerParams_.pitchSemitones.load(std::memory_order_relaxed));
            shimmerDelay_.setPitchCents(shimmerParams_.pitchCents.load(std::memory_order_relaxed));
            shimmerDelay_.setShimmerMix(shimmerParams_.shimmerMix.load(std::memory_order_relaxed) * 100.0f);
            shimmerDelay_.setFeedbackAmount(shimmerParams_.feedback.load(std::memory_order_relaxed));
            // Note: diffusionAmount removed - diffusion is always 100%
            shimmerDelay_.setDiffusionSize(shimmerParams_.diffusionSize.load(std::memory_order_relaxed));
            shimmerDelay_.setFilterEnabled(shimmerParams_.filterEnabled.load(std::memory_order_relaxed));
            shimmerDelay_.setFilterCutoff(shimmerParams_.filterCutoff.load(std::memory_order_relaxed));
            shimmerDelay_.setDryWetMix(shimmerParams_.dryWet.load(std::memory_order_relaxed) * 100.0f);
            break;

        case DelayMode::Tape:
            // Update Tape parameters
            tapeDelay_.setMotorSpeed(tapeDelayTimeMs(tapeParams_, tempoBPM));
            tapeDelay_.setMotorInertia(tapeParams_.motorInertia.load(std::memory_order_relaxed));
            tapeDelay_.setWear(tapeParams_.wear.load(std::memory_order_relaxed));
            tapeDelay_.setSaturation(tapeParams_.saturation.load(std::memory_order_relaxed));
            tapeDelay_.setAge(tapeParams_.age.load(std::memory_order_relaxed));
            tapeDelay_.setSpliceEnabled(tapeParams_.spliceEnabled.load(std::memory_order_relaxed));
            tapeDelay_.setSpliceIntensity(tapeParams_.spliceIntensity.load(std::memory_order_relaxed));
            tapeDelay_.setFeedback(tapeParams_.feedback.load(std::memory_order_relaxed));
            tapeDelay_.setMix(tapeParams_.mix.load(std::memory_order_relaxed));
            tapeDelay_.setHeadEnabled(0, tapeParams_.head1Enabled.load(std::memory_order_relaxed));
            tapeDelay_.setHeadEnabled(1, tapeParams_.head2Enabled.load(std::memory_order_relaxed));
            tapeDelay_.setHeadEnabled(2, tapeParams_.head3Enabled.load(std::memory_order_relaxed));
            {
                float linearGain = tapeParams_.head1Level.load(std::memory_order_relaxed);
                float dB = (linearGain <= 0.0f) ? -96.0f : 20.0f * std::log10(linearGain);
                tapeDelay_.setHeadLevel(0, dB);
            }
            {
                float linearGain = tapeParams_.head2Level.load(std::memory_order_relaxed);
                float dB = (linearGain <= 0.0f) ? -96.0f : 20.0f * std::log10(linearGain);
                tapeDelay_.setHeadLevel(1, dB);
            }
            {
                float linearGain = tapeParams_.head3Level.load(std::memory_order_relaxed);
                float dB = (linearGain <= 0.0f) ? -96.0f : 20.0f * std::log10(linearGain);
                tapeDelay_.setHeadLevel(2, dB);
            }
            tapeDelay_.setHeadPan(0, tapeParams_.head1Pan.load(std::memory_order_relaxed) * 100.0f);
            tapeDelay_.setHeadPan(1, tapeParams_.head2Pan.load(std::memory_order_relaxed) * 100.0f);
            tapeDelay_.setHeadPan(2, tapeParams_.head3Pan.load(std::memory_order_relaxed) * 100.0f);
            break;

        case DelayMode::BBD:
            // Update BBD parameters
            bbdDelay_.setTime(bbdParams_.delayTime.load(std::memory_order_relaxed));
            bbdDelay_.setTimeMode(static_cast<Krate::DSP::TimeMode>(
                bbdParams_.timeMode.load(std::memory_order_relaxed)));
            {
                const int noteIdx = bbdParams_.noteValue.load(std::memory_order_relaxed);
                const auto noteMapping = Krate::DSP::getNoteValueFromDropdown(noteIdx);
                bbdDelay_.setNoteValue(noteMapping.note, noteMapping.modifier);
            }
            bbdDelay_.setFeedback(bbdParams_.feedback.load(std::memory_order_relaxed));
            bbdDelay_.setModulation(bbdParams_.modulationDepth.load(std::memory_order_relaxed));
            bbdDelay_.setModulationRate(bbdParams_.modulationRate.load(std::memory_order_relaxed));
            bbdDelay_.setAge(bbdParams_.age.load(std::memory_order_relaxed));
            bbdDelay_.setEra(Parameters::getBBDEraFromDropdown(
                bbdParams_.era.load(std::memory_order_relaxed)));
            bbdDelay_.setMix(bbdParams_.mix.load(std::memory_order_relaxed));
            break;

        case DelayMode::Digital:
            // Update Digital parameters
            digitalDelay_.setTime(digitalParams_.delayTime.load(std::memory_order_relaxed));
            digitalDelay_.setTimeMode(static_cast<Krate::DSP::TimeMode>(
                digitalParams_.timeMode.load(std::memory_order_relaxed)));
            {
                const int noteIdx = digitalParams_.noteValue.load(std::memory_order_relaxed);
                const auto noteMapping = Krate::DSP::getNoteValueFromDropdown(noteIdx);
                digitalDelay_.setNoteValue(noteMapping.note, noteMapping.modifier);
            }
            digitalDelay_.setFeedback(digitalParams_.feedback.load(std::memory_order_relaxed));
            digitalDelay_.setLimiterCharacter(static_cast<Krate::DSP::LimiterCharacter>(
                digitalParams_.limiterCharacter.load(std::memory_order_relaxed)));
            digitalDelay_.setEra(static_cast<Krate::DSP::DigitalEra>(
                digitalParams_.era.load(std::memory_order_relaxed)));
            digitalDelay_.setAge(digitalParams_.age.load(std::memory_order_relaxed));
            digitalDelay_.setModulationDepth(digitalParams_.modulationDepth.load(std::memory_order_relaxed));
            digitalDelay_.setModulationRate(digitalParams_.modulationRate.load(std::memory_order_relaxed));
            digitalDelay_.setModulationWaveform(static_cast<Krate::DSP::Waveform>(
                digitalParams_.modulationWaveform.load(std::memory_order_relaxed)));
            digitalDelay_.setMix(digitalParams_.mix.load(std::memory_order_relaxed));
            digitalDelay_.setWidth(digitalParams_.width.load(std::memory_order_relaxed));
            digitalDelay_.setWavefoldAmount(digitalParams_.wavefoldAmount.load(std::memory_order_relaxed));
            digitalDelay_.setWavefoldModel(static_cast<Krate::DSP::WavefolderModel>(
                digitalParams_.wavefoldType.load(std::memory_order_relaxed)));
            digitalDelay_.setWavefoldSymmetry(digitalParams_.wavefoldSymmetry.load(std::memory_order_relaxed));
            break;

        case DelayMode::PingPong:
            // Update PingPong parameters
            pingPongDelay_.setDelayTimeMs(pingPongParams_.delayTime.load(std::memory_order_relaxed));
            pingPongDelay_.setTimeMode(static_cast<Krate::DSP::TimeMode>(
                pingPongParams_.timeMode.load(std::memory_order_relaxed)));
            {
                const int noteIdx = pingPongParams_.noteValue.load(std::memory_order_relaxed);
                const auto noteMapping = Krate::DSP::getNoteValueFromDropdown(noteIdx);
                pingPongDelay_.setNoteValue(noteMapping.note, noteMapping.modifier);
            }
            pingPongDelay_.setLRRatio(Parameters::getLRRatioFromDropdown(
                pingPongParams_.lrRatio.load(std::memory_order_relaxed)));
            pingPongDelay_.setFeedback(pingPongParams_.feedback.load(std::memory_order_relaxed));
            pingPongDelay_.setCrossFeedback(pingPongParams_.crossFeedback.load(std::memory_order_relaxed));
            pingPongDelay_.setWidth(pingPongParams_.width.load(std::memory_order_relaxed));
            pingPongDelay_.setModulationDepth(pingPongParams_.modulationDepth.load(std::memory_order_relaxed));
            pingPongDelay_.setModulationRate(pingPongParams_.modulationRate.load(std::memory_order_relaxed));
            pingPongDelay_.setMix(pingPongParams_.mix.load(std::memory_order_relaxed));
            break;

        case DelayMode::Reverse:
            // Update Reverse parameters
            reverseDelay_.setChunkSizeMs(reverseParams_.chunkSize.load(std::memory_order_relaxed));
            reverseDelay_.setTimeMode(static_cast<Krate::DSP::TimeMode>(
                reverseParams_.timeMode.load(std::memory_order_relaxed)));
            {
                const int noteIdx = reverseParams_.noteValue.load(std::memory_order_relaxed);
                const auto noteMapping = Krate::DSP::getNoteValueFromDropdown(noteIdx);
                reverseDelay_.setNoteValue(noteMapping.note, noteMapping.modifier);
            }
            reverseDelay_.setCrossfadePercent(reverseParams_.crossfade.load(std::memory_order_relaxed));
            reverseDelay_.setPlaybackMode(static_cast<Krate::DSP::PlaybackMode>(
                reverseParams_.playbackMode.load(std::memory_order_relaxed)));
            reverseDelay_.setFeedbackAmount(reverseParams_.feedback.load(std::memory_order_relaxed));
            reverseDelay_.setFilterEnabled(reverseParams_.filterEnabled.load(std::memory_order_relaxed));
            reverseDelay_.setFilterCutoff(reverseParams_.filterCutoff.load(std::memory_order_relaxed));
            reverseDelay_.setFilterType(static_cast<Krate::DSP::FilterType>(
                reverseParams_.filterType.load(std::memory_order_relaxed)));
            reverseDelay_.setDryWetMix(reverseParams_.dryWet.load(std::memory_order_relaxed) * 100.0f);
            break;

        case DelayMode::MultiTap:
            // Update MultiTap parameters (simplified design)
            // Note Value for mathematical patterns (host tempo used directly from ctx)
            {
                // Map dropdown indices to DSP enum values (one table, shared with the Copy calculator)
                const auto mapping = multiTapNoteValueFromDropdown(
                    multiTapParams_.noteValue.load(std::memory_order_relaxed),
                    multiTapParams_.noteModifier.load(std::memory_order_relaxed));
                multiTapDelay_.setNoteValue(mapping.note, mapping.modifier);
            }
            // Custom pattern wiring (spec 046, specs/iterum-tap-editor/design.md 2.5): push the 16 time ratios, the
            // 16 levels and the Length in every block, whatever the pattern, BEFORE the pattern-change detection,
            // so morphToPattern(Custom) and loadTimingPattern(Custom, n) read the current values. The setters only
            // store; the DSP applies the Custom pattern once per block in process().
            for (size_t i = 0; i < kCustomPatternMaxTaps; ++i) {
                multiTapDelay_.setCustomTimeRatio(i,
                    multiTapParams_.customTimeRatios[i].load(std::memory_order_relaxed));
                multiTapDelay_.setCustomLevelRatio(i,
                    multiTapParams_.customLevels[i].load(std::memory_order_relaxed));
            }
            multiTapDelay_.setCustomLength(static_cast<Krate::DSP::CustomLength>(
                multiTapParams_.customLength.load(std::memory_order_relaxed)));

            // Pattern morphing: detect pattern/tap count changes and morph smoothly
            {
                const int currentPattern = multiTapParams_.timingPattern.load(std::memory_order_relaxed);
                const int currentTapCount = multiTapParams_.tapCount.load(std::memory_order_relaxed);
                const float morphTime = multiTapParams_.morphTime.load(std::memory_order_relaxed);

                // Set morph time before checking for changes (used by morphToPattern)
                multiTapDelay_.setMorphTime(morphTime);

                const bool patternChanged = (currentPattern != lastMultiTapPattern_);
                const bool tapCountChanged = (currentTapCount != lastMultiTapTapCount_);

                if (lastMultiTapPattern_ < 0 || tapCountChanged) {
                    // First call OR tap count changed: use immediate load
                    // (morphing only works for pattern changes with same tap count)
                    multiTapDelay_.loadTimingPattern(
                        Parameters::getTimingPatternFromDropdown(currentPattern),
                        static_cast<size_t>(currentTapCount));
                    lastMultiTapPattern_ = currentPattern;
                    lastMultiTapTapCount_ = currentTapCount;
                } else if (patternChanged) {
                    // Only pattern changed (same tap count): use smooth morph transition
                    multiTapDelay_.morphToPattern(
                        Parameters::getTimingPatternFromDropdown(currentPattern),
                        morphTime);
                    lastMultiTapPattern_ = currentPattern;
                }
                // else: no change, let any in-progress morph continue
            }
            multiTapDelay_.applySpatialPattern(Parameters::getSpatialPatternFromDropdown(
                multiTapParams_.spatialPattern.load(std::memory_order_relaxed)));

            // Note: baseTimeMs is derived from Note Value + host tempo in process() for mathematical patterns
            // Rhythmic patterns derive timing from pattern name + host tempo directly
            multiTapDelay_.setFeedbackAmount(multiTapParams_.feedback.load(std::memory_order_relaxed));
            multiTapDelay_.setFeedbackLPCutoff(multiTapParams_.feedbackLPCutoff.load(std::memory_order_relaxed));
            multiTapDelay_.setFeedbackHPCutoff(multiTapParams_.feedbackHPCutoff.load(std::memory_order_relaxed));
            multiTapDelay_.setDryWetMix(multiTapParams_.dryWet.load(std::memory_order_relaxed) * 100.0f);
            break;

        case DelayMode::Freeze:
            patternFreezeMode_.setPatternType(static_cast<Krate::DSP::PatternType>(
                freezeParams_.patternType.load(std::memory_order_relaxed)));

            // Slice parameters
            patternFreezeMode_.setSliceLengthMs(freezeParams_.sliceLengthMs.load(std::memory_order_relaxed));
            patternFreezeMode_.setSliceMode(static_cast<Krate::DSP::SliceMode>(
                freezeParams_.sliceMode.load(std::memory_order_relaxed)));

            // Euclidean parameters
            patternFreezeMode_.setEuclideanSteps(freezeParams_.euclideanSteps.load(std::memory_order_relaxed));
            patternFreezeMode_.setEuclideanHits(freezeParams_.euclideanHits.load(std::memory_order_relaxed));
            patternFreezeMode_.setEuclideanRotation(freezeParams_.euclideanRotation.load(std::memory_order_relaxed));
            {
                const int patternRateIdx = freezeParams_.patternRate.load(std::memory_order_relaxed);
                const auto noteMapping = Krate::DSP::getNoteValueFromDropdown(patternRateIdx);
                patternFreezeMode_.setNoteValue(noteMapping.note);
                patternFreezeMode_.setNoteModifier(noteMapping.modifier);
            }

            // Granular Scatter parameters
            patternFreezeMode_.setGranularDensity(freezeParams_.granularDensity.load(std::memory_order_relaxed));
            patternFreezeMode_.setGranularPositionJitter(freezeParams_.granularPositionJitter.load(std::memory_order_relaxed));
            patternFreezeMode_.setGranularSizeJitter(freezeParams_.granularSizeJitter.load(std::memory_order_relaxed));
            patternFreezeMode_.setGranularGrainSize(freezeParams_.granularGrainSize.load(std::memory_order_relaxed));

            // Harmonic Drones parameters
            patternFreezeMode_.setDroneVoiceCount(freezeParams_.droneVoiceCount.load(std::memory_order_relaxed));
            patternFreezeMode_.setDroneInterval(static_cast<Krate::DSP::PitchInterval>(
                freezeParams_.droneInterval.load(std::memory_order_relaxed)));
            patternFreezeMode_.setDroneDrift(freezeParams_.droneDrift.load(std::memory_order_relaxed));
            patternFreezeMode_.setDroneDriftRate(freezeParams_.droneDriftRate.load(std::memory_order_relaxed));

            // Noise Bursts parameters
            patternFreezeMode_.setNoiseColor(static_cast<Krate::DSP::NoiseColor>(
                freezeParams_.noiseColor.load(std::memory_order_relaxed)));
            {
                const int burstRateIdx = freezeParams_.noiseBurstRate.load(std::memory_order_relaxed);
                const auto noteMapping = Krate::DSP::getNoteValueFromDropdown(burstRateIdx);
                patternFreezeMode_.setNoiseBurstRate(noteMapping.note, noteMapping.modifier);
            }
            patternFreezeMode_.setNoiseFilterType(static_cast<Krate::DSP::FilterType>(
                freezeParams_.noiseFilterType.load(std::memory_order_relaxed)));
            patternFreezeMode_.setNoiseFilterCutoff(freezeParams_.noiseFilterCutoff.load(std::memory_order_relaxed));
            patternFreezeMode_.setNoiseFilterSweep(freezeParams_.noiseFilterSweep.load(std::memory_order_relaxed));

            // Envelope parameters
            patternFreezeMode_.setEnvelopeAttackMs(freezeParams_.envelopeAttackMs.load(std::memory_order_relaxed));
            patternFreezeMode_.setEnvelopeReleaseMs(freezeParams_.envelopeReleaseMs.load(std::memory_order_relaxed));
            patternFreezeMode_.setEnvelopeShape(static_cast<Krate::DSP::EnvelopeShape>(
                freezeParams_.envelopeShape.load(std::memory_order_relaxed)));

            // Capture parameters (specs/iterum-freeze/design.md 3.1)
            patternFreezeMode_.setHold(freezeParams_.hold.load(std::memory_order_relaxed) != 0);
            patternFreezeMode_.setCaptureLength(static_cast<Krate::DSP::CaptureLength>(
                freezeParams_.captureLength.load(std::memory_order_relaxed)));
            patternFreezeMode_.setDryMode(static_cast<Krate::DSP::DryMode>(
                freezeParams_.dryMode.load(std::memory_order_relaxed)));

            // Mix parameter
            patternFreezeMode_.setDryWetMix(freezeParams_.dryWet.load(std::memory_order_relaxed) * 100.0f);
            break;

        default:
            // Unknown mode - nothing to set
            break;
    }
}

void Processor::processMode(int mode, const float* inputL, const float* inputR,
                           float* outputL, float* outputR, size_t numSamples,
                           const Krate::DSP::BlockContext& ctx) {
    // Copy input to output first (most modes process in-place)
    std::copy_n(inputL, numSamples, outputL);
    std::copy_n(inputR, numSamples, outputR);

    // The setters ran in applyModeParams (at the cell tick or the Discrete delivery before this slice)
    switch (static_cast<DelayMode>(mode)) {
        case DelayMode::Granular:
            // GranularDelay takes separate input/output buffers
            granularDelay_.process(inputL, inputR, outputL, outputR, numSamples, ctx);
            break;

        case DelayMode::Spectral: {
            const bool fading = spectralFadePos_ < 1.0f;
            if (fading) {
                // outputL/R hold the input here (processMode copied it); the fading engine gets its own copy
                std::copy_n(outputL, numSamples, spectralFadeL_.data());
                std::copy_n(outputR, numSamples, spectralFadeR_.data());
            }
            spectralDelays_[spectralActive_].process(outputL, outputR, numSamples, ctx);
            if (fading) {
                spectralDelays_[spectralFadingOut_].process(spectralFadeL_.data(), spectralFadeR_.data(), numSamples,
                                                            ctx);
                for (size_t i = 0; i < numSamples; ++i) {
                    float fadeOut = 0.0f;
                    float fadeIn = 1.0f;
                    if (spectralFadePos_ < 1.0f) {
                        Krate::DSP::equalPowerGains(spectralFadePos_, fadeOut, fadeIn);
                        spectralFadePos_ = std::min(1.0f, spectralFadePos_ + crossfadeIncrement_);
                    }
                    outputL[i] = spectralFadeL_[i] * fadeOut + outputL[i] * fadeIn;
                    outputR[i] = spectralFadeR_[i] * fadeOut + outputR[i] * fadeIn;
                }
            }
            break;
        }

        case DelayMode::Shimmer:
            shimmerDelay_.process(outputL, outputR, numSamples, ctx);
            break;

        case DelayMode::Tape:
            tapeDelay_.process(outputL, outputR, numSamples);
            break;

        case DelayMode::BBD:
            bbdDelay_.process(outputL, outputR, numSamples, ctx);
            break;

        case DelayMode::Digital:
            digitalDelay_.process(outputL, outputR, numSamples, ctx);
            break;

        case DelayMode::PingPong:
            pingPongDelay_.process(outputL, outputR, numSamples, ctx);
            break;

        case DelayMode::Reverse:
            reverseDelay_.process(outputL, outputR, numSamples, ctx);
            break;

        case DelayMode::MultiTap:
            multiTapDelay_.process(outputL, outputR, numSamples, ctx);
            break;

        case DelayMode::Freeze:
            patternFreezeMode_.process(outputL, outputR, numSamples, ctx);
            break;

        default:
            // Unknown mode - output is already a copy of input
            break;
    }
}

// ==============================================================================
// Spectral engines (one per FFT Size)
// ==============================================================================

void Processor::applySpectralParams(Krate::DSP::SpectralDelay& engine) {
    engine.setBaseDelayMs(spectralParams_.baseDelay.load(std::memory_order_relaxed));
    engine.setSpreadMs(spectralParams_.spread.load(std::memory_order_relaxed));
    engine.setSpreadDirection(static_cast<Krate::DSP::SpreadDirection>(
        spectralParams_.spreadDirection.load(std::memory_order_relaxed)));
    engine.setFeedback(spectralParams_.feedback.load(std::memory_order_relaxed));
    engine.setFeedbackTilt(spectralParams_.feedbackTilt.load(std::memory_order_relaxed));
    engine.setFreezeEnabled(spectralParams_.freeze.load(std::memory_order_relaxed));
    engine.setDiffusion(spectralParams_.diffusion.load(std::memory_order_relaxed));
    engine.setDryWetMix(spectralParams_.dryWet.load(std::memory_order_relaxed));
    engine.setSpreadCurve(static_cast<Krate::DSP::SpreadCurve>(
        spectralParams_.spreadCurve.load(std::memory_order_relaxed)));
    engine.setStereoWidth(spectralParams_.stereoWidth.load(std::memory_order_relaxed));
    // Tempo Sync (spec 041)
    engine.setTimeMode(spectralParams_.timeMode.load(std::memory_order_relaxed));
    engine.setNoteValue(spectralParams_.noteValue.load(std::memory_order_relaxed));
}

size_t Processor::spectralIndexOf(int fftSize) noexcept {
    for (size_t i = 0; i < kSpectralFftSizes.size(); ++i) {
        if (std::cmp_less_equal(fftSize, kSpectralFftSizes[i])) {
            return i;
        }
    }
    return kSpectralFftSizes.size() - 1;
}

// ==============================================================================
// Mode Reset Helper
// ==============================================================================

void Processor::resetMode(int mode) noexcept {
    switch (static_cast<DelayMode>(mode)) {
        case DelayMode::Granular:  granularDelay_.reset();      break;
        case DelayMode::Spectral:
            spectralDelays_[spectralActive_].reset();
            spectralFadePos_ = 1.0f;
            break;
        case DelayMode::Shimmer:   shimmerDelay_.reset();        break;
        case DelayMode::Tape:      tapeDelay_.reset();           break;
        case DelayMode::BBD:       bbdDelay_.reset();            break;
        case DelayMode::Digital:   digitalDelay_.reset();        break;
        case DelayMode::PingPong:  pingPongDelay_.reset();       break;
        case DelayMode::Reverse:   reverseDelay_.reset();        break;
        case DelayMode::MultiTap:  multiTapDelay_.reset();       break;
        case DelayMode::Freeze:    patternFreezeMode_.reset();   break;
        default: break;
    }
}

} // namespace Iterum
