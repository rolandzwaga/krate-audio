// ==============================================================================
// Audio Processor Implementation
// ==============================================================================

#include "processor.h"
#include "plugin_ids.h"
#include "state_codec.h"

#include "dsp/sweep_morph_link.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstevents.h"

#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/core/note_value.h>
#include <krate/dsp/core/scoped_denormal_mode.h>

#include "display/shared_display_bridge.h"
#include "display/display_bridge_log.h"

#include <algorithm>  // for std::max, std::min
#include <cmath>      // for std::log10, std::pow
#include <cstring>    // for memcpy
#include <random>     // for instance ID generation

namespace Disrumpo {

// ==============================================================================
// Processor: lifecycle, audio process, bus, morph cache, solo/band helpers
// ==============================================================================


// ==============================================================================
// Constructor
// ==============================================================================

Processor::Processor() {
    // Set the controller class ID for host to create the correct controller
    // Constitution Principle I: Processor/Controller separation
    setControllerClass(kControllerUID);

    // Generate unique instance ID for SharedDisplayBridge
    std::random_device rd;
    std::mt19937_64 gen(rd());
    instanceId_ = gen();

    // Wire shared display pointers
    sharedDisplay_.inputFIFO = &sharedInputFIFO_;
    sharedDisplay_.outputFIFO = &sharedOutputFIFO_;
    sharedDisplay_.sampleRate = &sharedSampleRate_;
    sharedDisplay_.meters = &sharedMeters_;
    sharedDisplay_.modOffsets = &sharedModOffsets_;

    // Morph cache defaults matching Controller defaults: BandMorphCache's own (defaultMorphNodes(),
    // processor/component_state.h). Set once at construction, never in setupProcessing, so a restored
    // patch survives re-preparation (D-046).

    // Rungler Rate starts on its registered default (osc 2 at 1.5x, as the parameter sets it). The
    // Rungler's own 200 Hz lies outside the parameter's 0.1-50 Hz, so a fresh instance's state stored
    // it as 4.0 normalized, which no parameter edit can carry (T1.38)
    const float runglerHz = kRunglerRateHzRange.toPlain(kRunglerRateDefaultNorm);
    modulationEngine_.setRunglerOsc1Freq(runglerHz);
    modulationEngine_.setRunglerOsc2Freq(runglerHz * 1.5f);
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
    // FR-009: Stereo input/output bus configuration
    addAudioInput(STR16("Audio Input"), Steinberg::Vst::SpeakerArr::kStereo);
    addAudioOutput(STR16("Audio Output"), Steinberg::Vst::SpeakerArr::kStereo);

    // MIDI CC reaches the plugin only through an event input: the host maps it to
    // a parameter with the controller's IMidiMapping and reports it to IMidiLearn (D-096)
    addEventInput(STR16("MIDI In"), 16);

    // The custom curve's host parameters start from the curve itself
    syncCurvePointsFromCurve();

    // Register in SharedDisplayBridge (Tier 3 fallback)
    Krate::Plugins::SharedDisplayBridge::instance().registerInstance(
        instanceId_, &sharedDisplay_);

    KRATE_BRIDGE_LOG("Disrumpo::Processor::initialize() — id=0x%llx",
        static_cast<unsigned long long>(instanceId_));

    return Steinberg::kResultTrue;
}

Steinberg::tresult PLUGIN_API Processor::terminate() {
    KRATE_BRIDGE_LOG("Disrumpo::Processor::terminate() — id=0x%llx",
        static_cast<unsigned long long>(instanceId_));
    Krate::Plugins::SharedDisplayBridge::instance().unregisterInstance(instanceId_, &sharedDisplay_);
    return AudioEffect::terminate();
}

// ==============================================================================
// IAudioProcessor
// ==============================================================================

Steinberg::tresult PLUGIN_API Processor::setupProcessing(
    Steinberg::Vst::ProcessSetup& setup) {
    // A setState or setActive on another thread finishes first (lifecycleMutex_); process() never waits
    const std::scoped_lock lifecycle(lifecycleMutex_);

    // Processing is stopped here: apply a load setState left pending (D-003)
    consumePendingState();

    // Store processing parameters
    // FR-011: Store sample rate for DSP calculations
    sampleRate_ = setup.sampleRate;
    spectrumSendIntervalSamples_ = 0; // recompute on next send

    // Constitution Principle II: Pre-allocate ALL buffers HERE

    // Initialize crossover networks for both channels (FR-001b)
    const int numBands = bandCount_.load(std::memory_order_relaxed);
    if (crossoverL_.isPrepared()) {
        // A band-count change still owed (its dip did not finish) redistributes
        // first; prepare() alone sets the count without redistributing (D-023)
        crossoverL_.setBandCount(numBands);
        crossoverR_.setBandCount(numBands);
    }
    crossoverL_.prepare(sampleRate_, numBands);
    crossoverR_.prepare(sampleRate_, numBands);

    // Band-count dip length; the crossovers now run the requested count (D-023)
    bandCountFadeSamples_ = std::max<size_t>(
        1, static_cast<size_t>(std::lround(kBandCountFadeMs * 0.001 * sampleRate_)));
    bandCountFade_ = BandCountFade::Idle;
    bandCountFadePos_ = 0;
    processedSinceActivate_ = false;
    // Dry path's alignment crossfade: the bands' crossfade length (follow-up 6)
    dryXfadeSamples_ = std::max<size_t>(
        1, static_cast<size_t>(std::lround(BandProcessor::kFactorCrossfadeMs * 0.001 * sampleRate_)));

    // Global gain/mix smoothing (D-025)
    const auto srFloat = static_cast<float>(sampleRate_);
    inputGainSmoother_.configure(kGlobalSmoothingMs, srFloat);
    outputGainSmoother_.configure(kGlobalSmoothingMs, srFloat);
    wetMixSmoother_.configure(kGlobalSmoothingMs, srFloat);
    for (auto& s : contributionSmoothers_) s.configure(kGlobalSmoothingMs, srFloat);

    // Initialize band processors, to the slice cap: no slice is longer (T3.27)
    for (int i = 0; i < kMaxBands; ++i) {
        bandProcessors_[i].prepare(sampleRate_, kMaxSlice);
        bandProcessors_[i].setGainDb(bandStates_[i].gainDb);
        bandProcessors_[i].setPan(bandStates_[i].pan);
        bandProcessors_[i].setMute(bandStates_[i].mute);

        // Re-push the patch held in the morph cache: prepare() recreated the
        // MorphEngine, and setState may have run before the first prepare
        // (D-046). The cache is initialised once, in the constructor.
        const auto& cache = bandMorphCache_[i];
        bandProcessors_[i].setMorphEnabled(true);
        bandProcessors_[i].setMorphNodes(cache.nodes, cache.activeNodeCount);
        bandProcessors_[i].setMorphPosition(cache.morphX, cache.morphY);
        bandProcessors_[i].setMorphMode(cache.morphMode);
        bandProcessors_[i].setMorphSmoothingTime(cache.morphSmoothingMs);
    }

    // Dry-path latency compensation (D-026): sized for the largest latency. DelayLine sizes
    // in seconds x rate; a rate of 1 makes the seconds samples. No audio yet: apply at once.
    static_assert(kMaxReportedLatencySamples == BandProcessor::kMaxLatencySamples);
    dryDelayL_.prepare(1.0, static_cast<float>(kMaxReportedLatencySamples));
    dryDelayR_.prepare(1.0, static_cast<float>(kMaxReportedLatencySamples));
    modDelayL_.prepare(1.0, static_cast<float>(kMaxReportedLatencySamples));
    modDelayR_.prepare(1.0, static_cast<float>(kMaxReportedLatencySamples));
    // The mod input of one slice: render() reads it per slice, never longer than kMaxSlice (T3.28)
    modInL_.assign(kMaxSlice, 0.0f);
    modInR_.assign(kMaxSlice, 0.0f);
    updateLatencyAndTail();
    applyLatency(targetLatency_);

    // Output safety clipper (user ruling 2026-11-10): its DC servo's corner at this rate
    outClipL_.prepare(sampleRate_);
    outClipR_.prepare(sampleRate_);

    // Initialize sweep processor (spec 007-sweep-system)
    sweepProcessor_.prepare(sampleRate_, static_cast<int>(kMaxSlice));
    sweepProcessor_.setCustomCurve(&customCurve_);

    // Initialize sweep LFO and envelope (FR-024 to FR-027)
    sweepLFO_.prepare(sampleRate_);
    sweepEnvelope_.prepare(sampleRate_, kMaxSlice);

    // Initialize modulation engine (spec 008-modulation-system), on the modulation cell (block-rate
    // design 2.9, 2.14; T3.28, ruling R4 (b)): 64 samples at 44.1 kHz, the same time at every rate.
    // prepareCells sizes the engine's analysis ring here; the sweep envelope's cell buffer is one
    // cell long too.
    modulationEngine_.prepare(sampleRate_, kMaxSlice);
    modulationEngine_.prepareCells(
        Krate::DSP::ControlClock::referenceTime(kModCellSamplesAtReference, sampleRate_));
    sweepEnvCell_.assign(modulationEngine_.cellClock().interval(), 0.0f);

    // The shared host-block slicer (block-rate design 2.4): the cell is the engine's clock (the engine
    // advances it in render), and the constant cap kMaxSlice is cut on absolute multiples
    slicer_->prepare(sampleRate_,
                     Krate::Plugins::SliceClocks{
                         .cell = {.clock = &modulationEngine_.cellClock(), .slicerAdvances = false},
                         .controller = {},
                         .maxSlice = kMaxSlice});

    return AudioEffect::setupProcessing(setup);
}

Steinberg::tresult PLUGIN_API Processor::setActive(Steinberg::TBool state) {
    KRATE_BRIDGE_LOG("Disrumpo::Processor::setActive(%s)",
        state ? "true" : "false");
    // A setState on another thread finishes first (lifecycleMutex_); process() never waits
    const std::scoped_lock lifecycle(lifecycleMutex_);
    // Processing is stopped on both edges: setState applies at once from now on
    // (until the end of an activation), and a load left pending is applied here (D-003)
    if (!state) {
        active_.store(false, std::memory_order_release);
    }
    consumePendingState();
    if (state) {
        // Activating: the crossovers take the requested band count at once (no
        // audio to dip, D-023), then reset processing state
        crossoverL_.setBandCount(bandCount_.load(std::memory_order_relaxed));
        crossoverR_.setBandCount(bandCount_.load(std::memory_order_relaxed));
        bandCountFade_ = BandCountFade::Idle;
        bandCountFadePos_ = 0;
        processedSinceActivate_ = false;
        spectrumRingWritePos_ = 0;  // no stale audio joins the new activation's (D-133)
        spectrumRingFilled_ = 0;
        meterAccum_.reset();
        crossoverL_.reset();
        crossoverR_.reset();
        for (auto& proc : bandProcessors_) {
            proc.reset();
        }
        // The latency the current settings need applies at once (no audio to dip, D-026);
        // the first block tells the controller again
        updateLatencyAndTail();
        applyLatency(targetLatency_);
        dryDelayL_.reset();
        dryDelayR_.reset();
        modDelayL_.reset();
        modDelayR_.reset();
        outClipL_.reset();
        outClipR_.reset();
        for (auto& allpass : dryAllpassL_) allpass.reset();
        for (auto& allpass : dryAllpassR_) allpass.reset();
        lastSignalledLatency_ = -1;
        // Reset sweep processor
        sweepProcessor_.reset();
        sweepPositionBuffer_.clear();
        samplePosition_ = 0;

        // Reset sweep LFO and envelope
        sweepLFO_.reset();
        sweepEnvelope_.reset();
        std::fill(sweepEnvCell_.begin(), sweepEnvCell_.end(), 0.0f);  // as the engine's ring (resetSources)

        // Reset modulation sources only: routings and macros are user state (D-047)
        modulationEngine_.resetSources();

        // The slicer's absolute grid and the transport's last valid tempo start again (T3.27).
        // Dereferenced: slicer_->reset() reads as unique_ptr's own reset()
        (*slicer_).reset();

        // DataExchange: open queue for spectrum data transfer, on the main thread only:
        // activated on another thread, the queue stays as it is (dataExchangeThread_)
        if (dataExchange_ && std::this_thread::get_id() == dataExchangeThread_)
            dataExchange_->onActivate(processSetup);

        // process() may run from now on: setState hands its state over (D-003)
        active_.store(true, std::memory_order_release);
    } else {
        // No process() runs: a value the slicer holds is applied now (T3.27)
        slicer_->flushPending(*this);

        // DataExchange: close queue before deactivation, on the main thread only: a host that
        // toggles activation on another thread keeps the queue the main thread drains
        if (dataExchange_ && std::this_thread::get_id() == dataExchangeThread_)
            dataExchange_->onDeactivate();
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
    // silence tails (Tube's DC blocker, feedback and allpass loops) decay through the
    // denormal range, which ran 1.4x slower when the host leaves FTZ / DAZ off (T6.09)
    const Krate::DSP::ScopedDenormalMode denormalGuard;

    // A state setState handed over (D-003), then this block's parameter changes (the
    // slicer reads them in run()). A hand-over raises the slicer's state-load request
    // (an atomic flag): a slot that was ready here is either applied now or being
    // rewritten by a newer load, a state load either way.
    const bool stateHandedOver = pendingSlot_.load(std::memory_order_acquire) == kSlotReady;
    consumePendingState();
    if (stateHandedOver) {
        slicer_->requestStateLoaded();
    }

    // The bus view (block-rate design 2.6): the main output as a stereo pair (the slicer
    // renders nothing without it); a missing or inactive input reads as silence, so the
    // bands' tails and the dry delay keep running (BR-137)
    const Krate::Plugins::StereoOut out = Krate::Plugins::resolveMainOut(data);
    callOutL_ = out.left;
    callOutR_ = out.right;
    callInL_ = Krate::Plugins::resolveInputOrSilence(data, 0, 0, silentInput_.data());
    callInR_ = Krate::Plugins::resolveInputOrSilence(data, 0, 1, silentInput_.data());
    callData_ = &data;
    callRendered_ = false;

    // The parameters (BlockStart: the last point of each queue), onCallStart, then
    // render() per slice (one slice per call unless it crosses a multiple of kMaxSlice)
    slicer_->run(data, *this, Krate::Plugins::SliceOptions{});
    callData_ = nullptr;

    if (!callRendered_) {
        return Steinberg::kResultTrue;
    }

    const float* inputL = callInL_;
    const float* inputR = callInR_;
    float* outputL = callOutL_;
    float* outputR = callOutR_;
    const auto totalSamples = static_cast<size_t>(data.numSamples);

    // Sweep position (FR-046) and modulated sweep centre (FR-047, FR-049) for the UI, once per call:
    // the values of the last cell onModCell evaluated
    if (sweepProcessor_.isEnabled()) {
        auto positionData = sweepProcessor_.getPositionData(samplePosition_);
        sweepPositionBuffer_.push(positionData);
    }
    if (data.outputParameterChanges) {
        Steinberg::int32 index = 0;
        auto* queue = data.outputParameterChanges->addParameterData(
            kSweepModulatedFrequencyOutputId, index);
        if (queue) {
            float normalizedFreq = normalizeSweepFrequency(cellSweepFrequency_);
            queue->addPoint(0, static_cast<Steinberg::Vst::ParamValue>(normalizedFreq), index);
        }
    }

    // Level meters: output as the host receives it (after Mix, Output Gain, the
    // dry-path latency compensation and the band-count dip)
    {
        float outPeakL = meterAccum_.outPeak[0];
        float outPeakR = meterAccum_.outPeak[1];
        float outSumSqL = 0.0f;
        float outSumSqR = 0.0f;
        for (size_t n = 0; n < totalSamples; ++n) {
            const float l = outputL[n];
            const float r = outputR[n];
            outPeakL = std::max(outPeakL, std::abs(l));
            outPeakR = std::max(outPeakR, std::abs(r));
            outSumSqL += l * l;
            outSumSqR += r * r;
        }
        meterAccum_.inPeak[0] = callInPeak_[0];
        meterAccum_.inPeak[1] = callInPeak_[1];
        meterAccum_.inSumSq[0] += callInSumSq_[0];
        meterAccum_.inSumSq[1] += callInSumSq_[1];
        meterAccum_.outPeak[0] = outPeakL;
        meterAccum_.outPeak[1] = outPeakR;
        meterAccum_.outPreClipPeak[0] = callPreClipPeak_[0];
        meterAccum_.outPreClipPeak[1] = callPreClipPeak_[1];
        meterAccum_.outSumSq[0] += outSumSqL;
        meterAccum_.outSumSq[1] += outSumSqR;
        meterAccum_.numSamples += static_cast<uint32_t>(totalSamples);
    }

    // ==========================================================================
    // Spectrum Analyzer: Send pre+post distortion samples via DataExchange
    // ==========================================================================
    sendSpectrumBlock(inputL, inputR, outputL, outputR, data.numSamples);

    // Update sample position for timing synchronization
    samplePosition_ += static_cast<uint64_t>(data.numSamples);

    // The host's silence flags, replaced (BR-137)
    Krate::Plugins::writeSilenceFlags(data.outputs[0], outputL, outputR, totalSamples);

    return Steinberg::kResultTrue;
}

// Block-rate adoption step 1 (T3.27): the once-per-call work of the old process(),
// moved verbatim. The slicer runs it in every call, after the parameters and before
// the first slice; `total` is 0 for a call without samples or without a usable output.
void Processor::onCallStart(std::size_t total, const Krate::DSP::BlockContext& /*ctxAtStart*/) noexcept {
    Steinberg::Vst::ProcessData& data = *callData_;

    // Latency and tail of the settings this block runs with (D-026, D-108). A new
    // latency goes to the controller through the output parameter; the controller
    // calls restartComponent(kLatencyChanged) on its own thread.
    updateLatencyAndTail();
    if (data.outputParameterChanges && targetLatency_ != lastSignalledLatency_) {
        Steinberg::int32 index = 0;
        if (auto* queue = data.outputParameterChanges->addParameterData(kLatencyOutputId, index)) {
            queue->addPoint(0, static_cast<Steinberg::Vst::ParamValue>(targetLatency_) / kMaxReportedLatencySamples,
                            index);
            lastSignalledLatency_ = targetLatency_;
        }
    }

    // A band-count or latency change (parameter or load) before any audio since
    // activation applies at once; later ones go through the output dip below (D-023)
    if (!processedSinceActivate_) {
        const int requested = bandCount_.load(std::memory_order_relaxed);
        if (requested != crossoverL_.getBandCount()) {
            switchBandCount(requested);
        }
        if (latencyChangePending() || contextChangePending()) {
            applyLatency(targetLatency_);
        }
    }

    // Check if we have audio to process (no samples, or no usable output: the slicer's zero-length rule)
    if (total == 0) {
        return;
    }

    // A missing input (the bus view's silent scratch, one slice long) reads as 0 in the
    // whole-call read below
    const float* inputL = callInL_ != silentInput_.data() ? callInL_ : nullptr;
    const float* inputR = callInR_ != silentInput_.data() ? callInR_ : nullptr;
    const auto sampleAt = [](const float* channel, size_t i) noexcept {
        return channel != nullptr ? channel[i] : 0.0f;
    };

    firstAudioBlock_ = !processedSinceActivate_;
    processedSinceActivate_ = true;
    callRendered_ = true;
    callTargetsPending_ = true;
    callInPeak_ = {meterAccum_.inPeak[0], meterAccum_.inPeak[1]};
    callInSumSq_ = {0.0f, 0.0f};
    callPreClipPeak_ = {meterAccum_.outPreClipPeak[0], meterAccum_.outPreClipPeak[1]};

    // ==========================================================================
    // Spectrum Analyzer: Prepare pre-distortion mono mixdown for DataExchange
    // ==========================================================================
    {
        // The block's LAST samples: they join the next block's without a gap (D-133)
        const auto totalSamples = static_cast<uint32_t>(std::max(data.numSamples, 0));
        const auto blockSamples = std::min(totalSamples, kSpectrumBlockMaxSamples);
        const uint32_t offset = totalSamples - blockSamples;
        for (uint32_t i = 0; i < blockSamples; ++i) {
            spectrumBlockBuffer_.inputSamples[i] =
                (sampleAt(inputL, offset + i) + sampleAt(inputR, offset + i)) * 0.5f;
        }
    }

    // ==========================================================================
    // Topology and alignment requests: they follow the parameters, once per call. The
    // modulation offsets (FR-063, FR-064) are applied per cell, in onModCell (T3.28).
    // ==========================================================================

    // The running topology; a requested change starts (or reverses) the dip (D-023)
    {
        const bool pending = topologyChangePending();
        if (bandCountFade_ == BandCountFade::Idle && pending) {
            bandCountFade_ = BandCountFade::FadeOut;
            bandCountFadePos_ = 0;
        } else if (bandCountFade_ == BandCountFade::FadeOut && !pending) {
            // Back to the running count and latency: ramp up again from the current gain
            bandCountFade_ = BandCountFade::FadeIn;
            bandCountFadePos_ = bandCountFadeSamples_ - bandCountFadePos_;
        }
        // During FadeIn a new request is picked up when the ramp completes
    }
    // An alignment context change at an unchanged latency crossfades instead of dipping
    // (follow-up 6); with a latency change, or while the dip fades out, the dip's bottom
    // applies it. One dry crossfade at a time: a later change waits for the running one.
    if (contextChangePending() && !latencyChangePending() && bandCountFade_ != BandCountFade::FadeOut &&
        !dryXfading_) {
        applyAlignmentContext();
    }
}

// Block-rate adoption step 2 (T3.28): the modulation work that ran once per host block, now once per
// reference cell (design 2.9, 2.14). ModulationEngine::processCells calls it from render() at a cell tick,
// after evaluating the cell from the previous cell's analysis signal and before the slice renders.
void Processor::onModCell(std::size_t /*offset*/, const Krate::DSP::BlockContext& ctx) noexcept {
    const int numBands = crossoverL_.getBandCount();
    cellTargetsPending_ = true;

    // --- Global parameters (their targets are set in render(), D-025) ---
    callModInputGain_ = modulationEngine_.getModulatedValue(
        ModDest::kInputGain, inputGain_.load(std::memory_order_relaxed));
    callModOutputGain_ = modulationEngine_.getModulatedValue(
        ModDest::kOutputGain, outputGain_.load(std::memory_order_relaxed));
    callModGlobalMix_ = modulationEngine_.getModulatedValue(
        ModDest::kGlobalMix, globalMix_.load(std::memory_order_relaxed));

    // --- Sweep parameters (modulation shifts the base, sweep LFO/env stack on top) ---
    float baseFreq = baseSweepFrequency_.load(std::memory_order_relaxed);
    {
        const float baseFreqNorm = normalizeSweepFrequency(baseFreq);
        const float modFreqNorm = modulationEngine_.getModulatedValue(
            ModDest::kSweepFrequency, baseFreqNorm);
        baseFreq = denormalizeSweepFrequency(modFreqNorm);
    }

    {
        const float baseWidthNorm = baseSweepWidthNorm_.load(std::memory_order_relaxed);
        const float modWidthNorm = modulationEngine_.getModulatedValue(
            ModDest::kSweepWidth, baseWidthNorm);
        sweepProcessor_.setWidth(kSweepWidthOctRange.toPlain(modWidthNorm));
    }

    {
        const float baseIntNorm = baseSweepIntensityNorm_.load(std::memory_order_relaxed);
        const float modIntNorm = modulationEngine_.getModulatedValue(
            ModDest::kSweepIntensity, baseIntNorm);
        sweepProcessor_.setIntensity(kSweepIntensityRange.toPlain(modIntNorm));
    }

    // --- Per-band parameters (gain, pan, morphX/Y, drive/mix) ---
    for (int b = 0; b < numBands; ++b) {
        const auto bandIdx = static_cast<uint8_t>(b);

        // Band Gain: normalize to [0,1], apply offset, denormalize to dB
        const float baseGainNorm = (bandStates_[b].gainDb - kMinBandGainDb) /
                                   (kMaxBandGainDb - kMinBandGainDb);
        const float modGainNorm = modulationEngine_.getModulatedValue(
            ModDest::bandParam(bandIdx, ModDest::kBandGain), baseGainNorm);
        bandProcessors_[b].setGainDb(kMinBandGainDb + modGainNorm * (kMaxBandGainDb - kMinBandGainDb));

        // Band Pan: normalize [-1,+1] to [0,1], apply offset, denormalize back
        const float basePanNorm = (bandStates_[b].pan + 1.0f) * 0.5f;
        const float modPanNorm = modulationEngine_.getModulatedValue(
            ModDest::bandParam(bandIdx, ModDest::kBandPan), basePanNorm);
        bandProcessors_[b].setPan(modPanNorm * 2.0f - 1.0f);

        // Band MorphX/Y: set after the sweep below (the sweep link sets their base)

        // Band Drive/Mix/Tone/Bias: pass raw offsets to BandProcessor/MorphEngine
        // For morph path: MorphEngine applies per-sample after interpolation
        // For non-morph path: BandProcessor applies at block rate in processBlock()
        const float driveOffset = modulationEngine_.getModulationOffset(
            ModDest::bandParam(bandIdx, ModDest::kBandDrive));
        const float mixOffset = modulationEngine_.getModulationOffset(
            ModDest::bandParam(bandIdx, ModDest::kBandMix));
        const float toneOffset = modulationEngine_.getModulationOffset(
            ModDest::bandParam(bandIdx, ModDest::kBandTone));
        const float biasOffset = modulationEngine_.getModulationOffset(
            ModDest::bandParam(bandIdx, ModDest::kBandBias));
        bandProcessors_[b].setDriveMixModOffset(driveOffset, mixOffset);
        bandProcessors_[b].setToneBiasModOffset(toneOffset, biasOffset);
    }

    // ==========================================================================
    // Sweep Processing (spec 007-sweep-system)
    // FR-007: Process sweep smoother for the entire cell, at its start (as it ran
    // through the block): the link and the intensities read the cell-end centre.
    // Sweep LFO/envelope modulate on top of the (possibly modulated) base freq.
    // ==========================================================================

    // Synced sweep LFO follows the host tempo (FR-024) through the transport's one rule,
    // as the modulation LFOs do (HostTransport, BR-141): a missing, non-finite or
    // non-positive tempo keeps the last valid one (120 BPM before any).
    sweepLFO_.setTempo(static_cast<float>(ctx.tempoBPM));

    // Clamp to sweep frequency range (20Hz - 20kHz)
    constexpr float kMinSweepFreq = 20.0f;
    constexpr float kMaxSweepFreq = 20000.0f;
    float modulatedFreq = std::clamp(baseFreq, kMinSweepFreq, kMaxSweepFreq);
    const std::size_t cellSamples = sweepEnvCell_.size();  // the cell's length (setupProcessing)

    if (sweepLFO_.isEnabled() || sweepEnvelope_.isEnabled()) {
        // The sweep LFO and envelope follower advance once per sample, and the
        // centre smoother follows their per-sample target. LFO: +/- 2 octaves at
        // full depth; envelope: 0 to +2 octaves; summed in log2 space. The LFO runs
        // free through this cell; the envelope (audio-driven) reads the previous
        // cell's mod input, as the modulation engine's sources do (R4)
        constexpr float kMaxOctaveShift = 2.0f;
        const bool lfoOn = sweepLFO_.isEnabled();
        const bool envOn = sweepEnvelope_.isEnabled();
        const float log2Base = std::log2(modulatedFreq);
        for (std::size_t n = 0; n < cellSamples; ++n) {
            float octaveShift = 0.0f;
            if (lfoOn) {
                octaveShift += sweepLFO_.process() * kMaxOctaveShift;
            }
            if (envOn) {
                (void)sweepEnvelope_.processSample(sweepEnvCell_[n]);
                octaveShift += sweepEnvelope_.getModulationAmount() * kMaxOctaveShift;
            }
            modulatedFreq = std::exp2(std::clamp(log2Base + octaveShift, kLog2MinFreq, kLog2MaxFreq));
            sweepProcessor_.setCenterFrequency(modulatedFreq);
            sweepProcessor_.process();
        }
    } else {
        sweepProcessor_.setCenterFrequency(modulatedFreq);
        sweepProcessor_.processBlock(static_cast<int>(cellSamples));
    }
    // process() reports it after run() (FR-047, FR-049)
    cellSweepFrequency_ = modulatedFreq;

    // ==========================================================================
    // Sweep -> Morph Link (FR-032, FR-033, D-137) and Band MorphX/Y modulation
    // Once per cell from the smoothed sweep centre (base, mod matrix, sweep LFO
    // and envelope): a linked axis takes the link curve as its base, None keeps
    // the manual position. The global Sweep Morph Link drives X of every band
    // whose own X link is None. Mod-matrix offsets go on top.
    // ==========================================================================
    {
        const float sweepNorm = normalizeSweepFrequency(sweepProcessor_.getSmoothedFrequency());
        const bool sweepNormValid = Krate::DSP::detail::isFinite(sweepNorm);
        const MorphLinkMode globalLink = sweepProcessor_.getMorphLinkMode();
        const auto linked = [&](MorphLinkMode mode, float manual) noexcept {
            if (mode == MorphLinkMode::None || !sweepNormValid) return manual;
            const float y = (mode == MorphLinkMode::Custom) ? customCurve_.evaluate(sweepNorm)
                                                            : applyMorphLinkCurve(mode, sweepNorm);
            return std::clamp(y, 0.0f, 1.0f);
        };
        for (int b = 0; b < numBands; ++b) {
            const auto bandIdx = static_cast<uint8_t>(b);
            const MorphLinkMode xLink =
                (bandStates_[b].xLink != MorphLinkMode::None) ? bandStates_[b].xLink : globalLink;
            const float baseX = linked(xLink, bandMorphCache_[b].morphX);
            const float baseY = linked(bandStates_[b].yLink, bandMorphCache_[b].morphY);
            const float modMorphX = modulationEngine_.getModulatedValue(
                ModDest::bandParam(bandIdx, ModDest::kBandMorphX), baseX);
            const float modMorphY = modulationEngine_.getModulatedValue(
                ModDest::bandParam(bandIdx, ModDest::kBandMorphY), baseY);
            bandProcessors_[b].setMorphPosition(modMorphX, modMorphY);
        }
    }

    // ==========================================================================
    // Per-Band Sweep Intensity (FR-SWEEP-001, D-019, D-037)
    // Once per cell; each band smooths it and scales its shaper's drive with it.
    // A band's distance from the sweep centre is measured from the geometric
    // centre of its actual crossover edges (20 Hz / 20 kHz outside). The single
    // full-range band of 1-band mode always holds the sweep centre.
    // ==========================================================================

    if (sweepProcessor_.isEnabled()) {
        std::array<float, kMaxBands> sweepIntensities{};
        if (numBands <= 1) {
            sweepIntensities[0] = sweepProcessor_.getIntensity();
        } else {
            std::array<float, kMaxBands> bandCentres{};
            for (int b = 0; b < numBands; ++b) {
                const float lo = (b == 0) ? kMinCrossoverHz : crossoverL_.getCrossoverFrequency(b - 1);
                const float hi = (b == numBands - 1) ? kMaxCrossoverHz : crossoverL_.getCrossoverFrequency(b);
                bandCentres[b] = std::sqrt(lo * hi);  // crossovers are clamped to >= 20 Hz
            }
            sweepProcessor_.calculateAllBandIntensities(
                bandCentres.data(), numBands, sweepIntensities.data());
        }
        for (int b = 0; b < numBands; ++b) {
            bandProcessors_[b].setSweepIntensity(sweepIntensities[b]);
            bandProcessors_[b].latchCellModulation();
        }
    } else {
        // Sweep disabled: every band's drive as set
        for (int b = 0; b < numBands; ++b) {
            bandProcessors_[b].setSweepIntensity(0.0f);
            bandProcessors_[b].latchCellModulation();
        }
    }
}

// Block-rate adoption step 1 (T3.27): the band rendering of the old process(), moved
// verbatim, over the samples [offset, offset + sliceSamples) of the call. The slicer never hands
// it more than kMaxSlice samples, the length the bands are prepared to.
void Processor::render(std::size_t offset, std::size_t sliceSamples,
                       const Krate::DSP::BlockContext& ctx) noexcept {
    // A missing input is the silent scratch, one slice long: never offset into it
    const float* inputL = callInL_ == silentInput_.data() ? callInL_ : callInL_ + offset;
    const float* inputR = callInR_ == silentInput_.data() ? callInR_ : callInR_ + offset;
    float* outputL = callOutL_ + offset;
    float* outputR = callOutR_ + offset;

    // ==========================================================================
    // Modulation input, slice by slice (T3.28): every band and the dry path run
    // appliedLatency_ samples behind the input (D-026), so the audio-driven sources and
    // the sweep envelope read the input that late too, or their modulation lands ahead
    // of the audio it shapes. The engine reads each cell one cell late (processCells),
    // so the delay is read max(appliedLatency_ - cell, 0) samples late: the total lag
    // is max(appliedLatency_, cell). Input Gain, which acts before the latency, is the
    // one destination this delays. The slicer cuts at every cell tick, so the slice
    // lies inside one cell.
    // ==========================================================================
    {
        const std::size_t cell = modulationEngine_.cellClock().interval();
        const auto latency = static_cast<std::size_t>(std::max(appliedLatency_, 0));
        const std::size_t analysisLag = latency > cell ? latency - cell : 0;
        for (std::size_t i = 0; i < sliceSamples; ++i) {
            modDelayL_.write(inputL[i]);
            modDelayR_.write(inputR[i]);
            modInL_[i] = modDelayL_.read(analysisLag);
            modInR_[i] = modDelayR_.read(analysisLag);
        }
        // Where this slice starts a cell, the engine evaluates the cell from the previous one's
        // analysis signal and onModCell pushes its values, before the bands render the slice
        const std::size_t phase = modulationEngine_.cellClock().phase();
        modulationEngine_.processCells(ctx, modInL_.data(), modInR_.data(), sliceSamples,
                                       [this, offset, &ctx](std::size_t at) { onModCell(offset + at, ctx); });
        // The sweep envelope's input for the next cell, at this slice's phase in the cell
        if (!sweepEnvCell_.empty()) {
            std::size_t at = phase % sweepEnvCell_.size();
            for (std::size_t i = 0; i < sliceSamples; ++i) {
                sweepEnvCell_[at] = (modInL_[i] + modInR_[i]) * 0.5f;
                if (++at == sweepEnvCell_.size()) at = 0;
            }
        }
    }

    // The running topology (onCallStart, or a dip that switched it in an earlier slice)
    int numBands = crossoverL_.getBandCount();

    // ==========================================================================
    // Band Processing: per-sample crossover, per-band blocks, per-sample sum
    // ==========================================================================

    // Solo/mute logic (FR-025, FR-025a): band states only change in
    // onParam, so this holds for the whole block
    // A change glides through contributionSmoothers_ (T6.07); the first block after
    // activation starts on the targets
    const auto setContributionTargets = [this](int bands, bool snap) {
        for (int b = 0; b < bands; ++b) {
            const float target = shouldBandContribute(b) ? 1.0f : 0.0f;
            if (snap) {
                contributionSmoothers_[b].snapTo(target);
            } else {
                contributionSmoothers_[b].setTarget(target);
            }
        }
    };

    // The gain and mix targets are set at each cell tick, from the cell's modulated values (onModCell);
    // the first slice after activation is a tick, and the first audio block snaps them once
    if (cellTargetsPending_) {
        cellTargetsPending_ = false;

        // Denormalize global gain/mix parameters
        // Input/Output Gain: normalized [0,1] → dB [-24,+24] → linear
        const float inputGainDb = kGainDbRange.toPlain(callModInputGain_);
        const float outputGainDb = kGainDbRange.toPlain(callModOutputGain_);
        // Block-rate targets, smoothed per sample below (D-025); the first audio block
        // after activation starts at them (no ramp from a stale value)
        const float inputGainTarget = Krate::DSP::dbToGain(inputGainDb);
        const float outputGainTarget = Krate::DSP::dbToGain(outputGainDb);
        // Mix: normalized [0,1] maps directly to the wet fraction
        const float wetMixTarget = callModGlobalMix_;
        if (firstAudioBlock_) {
            inputGainSmoother_.snapTo(inputGainTarget);
            outputGainSmoother_.snapTo(outputGainTarget);
            wetMixSmoother_.snapTo(wetMixTarget);
        } else {
            inputGainSmoother_.setTarget(inputGainTarget);
            outputGainSmoother_.setTarget(outputGainTarget);
            wetMixSmoother_.setTarget(wetMixTarget);
        }
    }
    // The contribution targets are set once per call, at its first slice (a call cut by the cap sets them once)
    if (callTargetsPending_) {
        callTargetsPending_ = false;
        setContributionTargets(numBands, firstAudioBlock_);
    }
    firstAudioBlock_ = false;  // the snaps above happen once, at the first slice after activation

    std::array<float, kMaxBands> bandsL{};
    std::array<float, kMaxBands> bandsR{};

    const size_t totalSamples = sliceSamples;
    const float fadeInv = 1.0f / static_cast<float>(bandCountFadeSamples_);
    // Level meters (meter_window.h): input after Input Gain, accumulated per sample over
    // the call (process() publishes them after the last slice)
    float inPeakL = callInPeak_[0];
    float inPeakR = callInPeak_[1];
    float inSumSqL = callInSumSq_[0];
    float inSumSqR = callInSumSq_[1];
    // Output before the safety clipper: the output clip bits read it
    float preClipPeakL = callPreClipPeak_[0];
    float preClipPeakR = callPreClipPeak_[1];
    size_t chunkStart = 0;
    while (chunkStart < totalSamples) {
        size_t chunkLen = std::min(totalSamples - chunkStart, BandProcessor::kMaxBlockSize);
        // A band-count dip ramp ends on a chunk boundary, so the topology switches
        // exactly where the output gain reaches 0 (D-023)
        const bool fading = bandCountFade_ != BandCountFade::Idle;
        if (fading) {
            chunkLen = std::min(chunkLen, bandCountFadeSamples_ - bandCountFadePos_);
        }
        const bool fadeOut = bandCountFade_ == BandCountFade::FadeOut;
        const float* inL = inputL + chunkStart;
        const float* inR = inputR + chunkStart;

        // Split input through crossover networks into per-band block buffers
        // (FR-001b: independent L/R; input gain before the crossover)
        for (size_t n = 0; n < chunkLen; ++n) {
            const float inputGain = inputGainSmoother_.process();
            const float gainedL = inL[n] * inputGain;
            const float gainedR = inR[n] * inputGain;
            inPeakL = std::max(inPeakL, std::abs(gainedL));
            inPeakR = std::max(inPeakR, std::abs(gainedR));
            inSumSqL += gainedL * gainedL;
            inSumSqR += gainedR * gainedR;
            crossoverL_.process(gainedL, bandsL);
            crossoverR_.process(gainedR, bandsR);
            for (int b = 0; b < numBands; ++b) {
                bandBufL_[b][n] = bandsL[b];
                bandBufR_[b][n] = bandsR[b];
            }
        }

        // Each band as a block: oversampling, bypass, block-rate modulation
        // (processBlock brackets begin/endBlockModulation itself). Non-contributing
        // bands are processed too, to keep their smoothers running. The band meter
        // reads the result: after the band's gain/pan/mute, before summation.
        for (int b = 0; b < numBands; ++b) {
            bandProcessors_[b].processBlock(bandBufL_[b].data(), bandBufR_[b].data(), chunkLen);
            float bandPeak = meterAccum_.bandPeak[b];
            for (size_t n = 0; n < chunkLen; ++n)
                bandPeak = std::max({bandPeak, std::abs(bandBufL_[b][n]), std::abs(bandBufR_[b][n])});
            meterAccum_.bandPeak[b] = bandPeak;
        }

        // Sum contributing bands (FR-013), dry/wet mix, then output gain on the
        // mix (D-025: post-mix, so it trims the dry path too).
        // The dry term runs through the crossovers' allpass chain so it has the
        // phase of the clean band sum: no notches at intermediate mix (D-018), then the
        // delay every band is compensated to (D-026)
        float* outL = outputL + chunkStart;
        float* outR = outputR + chunkStart;
        // The dry path waits the applied latency plus the reference shift (an allpass fraction
        // with its delay in [1, 1.5) when the shift is above 0, follow-up 81); during a context
        // crossfade it also reads the previous shift's path and moves to the new one linearly
        const bool dryFraction = appliedShift_ > 0.0 && appliedLatency_ >= 1;
        const auto dryDelay = static_cast<size_t>(dryFraction ? appliedLatency_ - 1 : appliedLatency_);
        const bool fromFraction = dryFromShift_ > 0.0 && appliedLatency_ >= 1;
        const auto fromDelay = static_cast<size_t>(fromFraction ? appliedLatency_ - 1 : appliedLatency_);
        const float dryXfadeInv = 1.0f / static_cast<float>(dryXfadeSamples_);
        for (size_t n = 0; n < chunkLen; ++n) {
            float sumL = 0.0f;
            float sumR = 0.0f;
            for (int b = 0; b < numBands; ++b) {
                const float contribution = contributionSmoothers_[b].process();
                if (contribution == 1.0f) {
                    sumL += bandBufL_[b][n];
                    sumR += bandBufR_[b][n];
                } else if (contribution > 0.0f) {
                    sumL += bandBufL_[b][n] * contribution;
                    sumR += bandBufR_[b][n] * contribution;
                }
            }
            const float wetMix = wetMixSmoother_.process();
            const float dryMix = 1.0f - wetMix;
            const float outputGain = outputGainSmoother_.process();
            dryDelayL_.write(crossoverL_.processDryCompensation(inL[n]));
            dryDelayR_.write(crossoverR_.processDryCompensation(inR[n]));
            const auto newAllpass = static_cast<size_t>(dryXfading_ ? 1 - dryActive_ : dryActive_);
            float dryL = dryDelayL_.read(dryDelay);
            float dryR = dryDelayR_.read(dryDelay);
            if (dryFraction) {
                dryL = dryAllpassL_[newAllpass].process(dryL);
                dryR = dryAllpassR_[newAllpass].process(dryR);
            }
            if (dryXfading_) {
                float fromL = dryDelayL_.read(fromDelay);
                float fromR = dryDelayR_.read(fromDelay);
                if (fromFraction) {
                    fromL = dryAllpassL_[static_cast<size_t>(dryActive_)].process(fromL);
                    fromR = dryAllpassR_[static_cast<size_t>(dryActive_)].process(fromR);
                }
                ++dryXfadePos_;
                const float g = static_cast<float>(dryXfadePos_) * dryXfadeInv;
                dryL = fromL + g * (dryL - fromL);
                dryR = fromR + g * (dryR - fromR);
                if (dryXfadePos_ >= dryXfadeSamples_) {
                    dryActive_ = static_cast<int>(newAllpass);
                    dryXfading_ = false;
                }
            }
            outL[n] = (dryL * dryMix + sumL * wetMix) * outputGain;
            outR[n] = (dryR * dryMix + sumR * wetMix) * outputGain;
            if (fading) {
                ++bandCountFadePos_;
                const float ramp = static_cast<float>(bandCountFadePos_) * fadeInv;
                const float fadeGain = fadeOut ? 1.0f - ramp : ramp;
                outL[n] *= fadeGain;
                outR[n] *= fadeGain;
            }
            // Output safety clipper (user ruling 2026-11-10): exact below -6 dBFS. The clip
            // light reads the signal before it (user ruling 2026-11-10), so it shows when the
            // clipper is catching overs
            preClipPeakL = std::max(preClipPeakL, std::abs(outL[n]));
            preClipPeakR = std::max(preClipPeakR, std::abs(outR[n]));
            outL[n] = outClipL_.process(outL[n]);
            outR[n] = outClipR_.process(outR[n]);
        }

        chunkStart += chunkLen;
        if (fading && bandCountFadePos_ >= bandCountFadeSamples_) {
            advanceBandCountFade();
            numBands = crossoverL_.getBandCount();
            // The topology switches where the dip holds the output at 0: start on the targets
            setContributionTargets(numBands, true);
        }
    }

    callInPeak_ = {inPeakL, inPeakR};
    callInSumSq_ = {inSumSqL, inSumSqR};
    callPreClipPeak_ = {preClipPeakL, preClipPeakR};
}

Steinberg::tresult PLUGIN_API Processor::setBusArrangements(
    Steinberg::Vst::SpeakerArrangement* inputs, Steinberg::int32 numIns,
    Steinberg::Vst::SpeakerArrangement* outputs, Steinberg::int32 numOuts) {

    // FR-010: Accept stereo only, reject non-stereo arrangements
    if (numIns == 1 && numOuts == 1 &&
        inputs[0] == Steinberg::Vst::SpeakerArr::kStereo &&
        outputs[0] == Steinberg::Vst::SpeakerArr::kStereo) {
        return AudioEffect::setBusArrangements(inputs, numIns, outputs, numOuts);
    }

    // Non-stereo arrangement: return kResultFalse
    // Host will fall back to the default stereo arrangement
    return Steinberg::kResultFalse;
}

// ==============================================================================
// Parameter Handling
// ==============================================================================

const std::array<float, kMaxMorphNodes>& Processor::getMorphWeightsForBand(int band) const {
    return bandProcessors_[band].getMorphWeights();
}
float Processor::getMorphCacheX(int band) const { return bandMorphCache_[band].morphX; }
float Processor::getMorphCacheY(int band) const { return bandMorphCache_[band].morphY; }
int Processor::getMorphCacheActiveNodes(int band) const { return bandMorphCache_[band].activeNodeCount; }

// ==============================================================================
// Solo/Mute Logic (FR-025, FR-025a)
// ==============================================================================

bool Processor::isAnySoloed() const noexcept {
    const int numBands = crossoverL_.getBandCount();  // the running topology (D-023)
    for (int b = 0; b < numBands; ++b) {
        if (bandStates_[b].solo) {
            return true;
        }
    }
    return false;
}

bool Processor::shouldBandContribute(int bandIndex) const noexcept {
    // FR-025a: Mute always takes priority
    if (bandStates_[bandIndex].mute) {
        return false;
    }

    // FR-025: If any band is soloed, only soloed bands contribute
    if (isAnySoloed()) {
        return bandStates_[bandIndex].solo;
    }

    // No solo active - all non-muted bands contribute
    return true;
}

// ==============================================================================
// Band-count change (D-023)
// ==============================================================================

void Processor::switchBandCount(int bands) noexcept {
    const int previous = crossoverL_.getBandCount();
    crossoverL_.setBandCount(bands);
    crossoverR_.setBandCount(bands);
    const int running = crossoverL_.getBandCount();
    for (int b = previous; b < running; ++b) {
        bandProcessors_[b].reset();
    }
}

void Processor::advanceBandCountFade() noexcept {
    bandCountFadePos_ = 0;
    const int requested = bandCount_.load(std::memory_order_relaxed);
    if (bandCountFade_ == BandCountFade::FadeOut) {
        if (requested != crossoverL_.getBandCount()) {
            const int previous = crossoverL_.getBandCount();
            switchBandCount(requested);
            // Joining bands start behind an empty compensation delay: their input fades
            // in when it emerges, after the dip's own fade-in for a long delay (D-026)
            for (int b = previous; b < crossoverL_.getBandCount(); ++b) {
                bandProcessors_[b].armCompensationFadeIn();
            }
        }
        // The compensation delays change on the silent sample (D-026)
        if (latencyChangePending() || contextChangePending()) {
            applyLatency(targetLatency_);
        }
        bandCountFade_ = BandCountFade::FadeIn;
    } else {
        bandCountFade_ = topologyChangePending() ? BandCountFade::FadeOut : BandCountFade::Idle;
    }
}

bool Processor::topologyChangePending() const noexcept {
    return bandCount_.load(std::memory_order_relaxed) != crossoverL_.getBandCount() ||
           latencyChangePending();
}

// ==============================================================================
// Latency and tail (D-026, D-081, D-098, D-108, follow-up 5)
// ==============================================================================

void Processor::updateLatencyAndTail() noexcept {
    const int bands = std::clamp(bandCount_.load(std::memory_order_relaxed), 1, kMaxBands);
    int latency = 0;
    bool ringing = false;
    for (int b = 0; b < bands; ++b) {
        latency = std::max(latency, bandProcessors_[b].getWorstCaseLatency());
        const auto& cache = bandMorphCache_[b];
        const int nodes = std::clamp(cache.activeNodeCount, 0, kMaxMorphNodes);
        for (int n = 0; n < nodes; ++n) {
            const auto& node = cache.nodes[static_cast<size_t>(n)];
            switch (node.type) {
                case DistortionType::FeedbackDist:
                    ringing = ringing || node.params.feedback > 0.0f;
                    break;
                case DistortionType::AllpassResonant:
                    ringing = ringing || node.params.allpassFeedback > 0.0f;
                    break;
                case DistortionType::Granular:
                case DistortionType::Spectral:
                    ringing = true;
                    break;
                default:
                    break;
            }
        }
    }
    targetLatency_ = latency;
    reportedLatency_.store(latency, std::memory_order_relaxed);
    // Minimax alignment context (follow-up 81): 4x reachable anywhere, then the shift that keeps
    // every band's wait at or above 0
    bool fourX = false;
    for (int b = 0; b < bands; ++b) fourX = fourX || bandProcessors_[b].canReach4x();
    double shift = 0.0;
    for (int b = 0; b < bands; ++b) shift = std::max(shift, bandProcessors_[b].requiredReferenceShift(latency, fourX));
    targetFourX_ = fourX;
    targetShift_ = shift;
    tailSamples_.store(ringing ? Steinberg::Vst::kInfiniteTail : Steinberg::Vst::kNoTail,
                       std::memory_order_relaxed);
}

void Processor::applyLatency(int samples) noexcept {
    appliedLatency_ = samples;
    // A running dry crossfade ends on its new path (the output is silent here)
    if (dryXfading_) {
        dryActive_ = 1 - dryActive_;
        dryXfading_ = false;
    }
    if (targetShift_ != appliedShift_ && targetShift_ > 0.0) {
        // the dry fraction 1 + shift (dryFraction in process())
        const double d = 1.0 + targetShift_;
        const auto a = static_cast<float>((1.0 - d) / (1.0 + d));
        dryAllpassL_[static_cast<size_t>(dryActive_)].setCoefficient(a);
        dryAllpassR_[static_cast<size_t>(dryActive_)].setCoefficient(a);
    }
    appliedFourX_ = targetFourX_;
    appliedShift_ = targetShift_;
    dryFromShift_ = appliedShift_;
    for (auto& band : bandProcessors_) {
        band.setLatencyTarget(samples);
        band.setAlignmentContext(appliedFourX_, appliedShift_);
        // Silent point: the running lane takes the new target and factor at once
        band.settleTransitionAtSilence();
    }
}

void Processor::applyAlignmentContext() noexcept {
    const double fromShift = appliedShift_;
    appliedFourX_ = targetFourX_;
    appliedShift_ = targetShift_;
    for (auto& band : bandProcessors_) {
        band.setAlignmentContext(appliedFourX_, appliedShift_);
    }
    if (fromShift == appliedShift_) {
        return;
    }
    // The dry path crossfades from the old fraction to the new one, its allpass cleared
    const auto incoming = static_cast<size_t>(1 - dryActive_);
    if (appliedShift_ > 0.0) {
        const double d = 1.0 + appliedShift_;
        const auto a = static_cast<float>((1.0 - d) / (1.0 + d));
        dryAllpassL_[incoming].setCoefficient(a);
        dryAllpassR_[incoming].setCoefficient(a);
    }
    dryAllpassL_[incoming].reset();
    dryAllpassR_[incoming].reset();
    dryFromShift_ = fromShift;
    dryXfading_ = true;
    dryXfadePos_ = 0;
}

Steinberg::uint32 PLUGIN_API Processor::getLatencySamples() {
    return static_cast<Steinberg::uint32>(reportedLatency_.load(std::memory_order_relaxed));
}

Steinberg::uint32 PLUGIN_API Processor::getTailSamples() {
    return tailSamples_.load(std::memory_order_relaxed);
}

// ==============================================================================
// Custom sweep curve <-> its host parameters
// ==============================================================================

void Processor::syncCurvePointsFromCurve() noexcept {
    curvePointCount_ = std::clamp(customCurve_.getBreakpointCount(), 2, 8);
    for (int i = 0; i < curvePointCount_; ++i) {
        const Breakpoint bp = customCurve_.getBreakpoint(i);
        curvePoints_[static_cast<size_t>(i)] = {bp.x, bp.y};
    }
}

void Processor::rebuildCustomCurve() noexcept {
    // The same order a state load builds the curve in (processor_state.cpp): the endpoints are fixed at x = 0 and
    // x = 1, the points between are inserted by x
    CustomCurve curve;
    curve.reset();
    const int count = std::clamp(curvePointCount_, 2, 8);
    curve.setBreakpoint(0, 0.0f, curvePoints_[0].second);
    for (int i = 1; i < count - 1; ++i) {
        const auto& p = curvePoints_[static_cast<size_t>(i)];
        curve.addBreakpoint(p.first, p.second);
    }
    curve.setBreakpoint(curve.getBreakpointCount() - 1, 1.0f, curvePoints_[static_cast<size_t>(count - 1)].second);
    customCurve_ = curve;  // fixed-size value type; sweepProcessor_ keeps its pointer to customCurve_
}
} // namespace Disrumpo
