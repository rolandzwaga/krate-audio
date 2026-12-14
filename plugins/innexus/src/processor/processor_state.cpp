// ==============================================================================
// Processor State Management (getState / setState)
// ==============================================================================

#include "processor.h"
#include "parameters/state_ranges.h"
#include "state/component_state.h"

#include "pluginterfaces/base/ibstream.h"
#include "display/shared_display_bridge.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <mutex>
#include <thread>

namespace Innexus {

namespace {

/// A normalized parameter value laid onto a state image in the state's units: the conversions of Processor::onParam
/// (processor_params.cpp), on the image only. Pure: it touches no atomic and calls no DSP (block-rate design 2.3).
void applyNormalizedToState(ComponentState& s, Steinberg::Vst::ParamID id, double normalized) noexcept
{
    const auto v = static_cast<float>(normalized);
    const float v01 = std::clamp(v, 0.0f, 1.0f);
    const float flag = v > 0.5f ? 1.0f : 0.0f;
    // ADSR times: logarithmic 1-5000 ms
    const auto adsrMs = [v]() noexcept {
        constexpr float kMin = 1.0f;
        constexpr float kMax = 5000.0f;
        return std::clamp(kMin * std::pow(kMax / kMin, v), kMin, kMax);
    };
    switch (id)
    {
    case kBypassId: s.bypass = v; break;
    case kMasterGainId: s.masterGain = v; break;
    case kReleaseTimeId:
    {
        constexpr float kMinMs = 20.0f;
        constexpr float kMaxMs = 5000.0f;
        s.releaseTimeMs = std::clamp(kMinMs * std::pow(kMaxMs / kMinMs, v), kMinMs, kMaxMs);
        break;
    }
    case kInharmonicityAmountId: s.inharmonicityAmount = v01; break;
    case kPartialCountId: s.partialCount = v; break;
    case kHarmonicLevelId: s.harmonicLevel = v01; break;
    case kResidualLevelId: s.residualLevel = v01; break;
    case kResidualBrightnessId: s.residualBrightness = v01; break;
    case kTransientEmphasisId: s.transientEmphasis = v01; break;
    case kInputSourceId: s.inputSource = v > 0.5f ? 1 : 0; break;
    case kLatencyModeId: s.latencyMode = v > 0.5f ? 1 : 0; break;
    case kFreezeId: s.freeze = v > 0.5f ? std::int8_t{1} : std::int8_t{0}; break;
    case kMorphPositionId: s.morphPosition = v01; break;
    case kHarmonicFilterTypeId: s.harmonicFilterType = static_cast<std::int32_t>(std::round(v * 4.0f)); break;
    case kResponsivenessId: s.responsiveness = v01; break;
    case kMemorySlotId: s.selectedSlot = std::clamp(static_cast<int>(std::round(v01 * 7.0f)), 0, 7); break;
    case kStereoSpreadId: s.stereoSpread = v01; break;
    case kEvolutionEnableId: s.evolutionEnable = flag; break;
    case kEvolutionSpeedId: s.evolutionSpeed = v01; break;
    case kEvolutionDepthId: s.evolutionDepth = v01; break;
    case kEvolutionModeId: s.evolutionMode = v; break;
    case kMod1EnableId: s.mod1Enable = flag; break;
    case kMod1WaveformId: s.mod1Waveform = v; break;
    case kMod1RateId: s.mod1Rate = v01; break;
    case kMod1DepthId: s.mod1Depth = v01; break;
    case kMod1RangeStartId: s.mod1RangeStart = v01; break;
    case kMod1RangeEndId: s.mod1RangeEnd = v01; break;
    case kMod1TargetId: s.mod1Target = v; break;
    case kMod1RateSyncId: s.mod1RateSync = flag; break;
    case kMod1NoteValueId: s.mod1NoteValue = v01; break;
    case kMod2EnableId: s.mod2Enable = flag; break;
    case kMod2WaveformId: s.mod2Waveform = v; break;
    case kMod2RateId: s.mod2Rate = v01; break;
    case kMod2DepthId: s.mod2Depth = v01; break;
    case kMod2RangeStartId: s.mod2RangeStart = v01; break;
    case kMod2RangeEndId: s.mod2RangeEnd = v01; break;
    case kMod2TargetId: s.mod2Target = v; break;
    case kMod2RateSyncId: s.mod2RateSync = flag; break;
    case kMod2NoteValueId: s.mod2NoteValue = v01; break;
    case kDetuneSpreadId: s.detuneSpread = v01; break;
    case kBlendEnableId: s.blendEnable = flag; break;
    case kBlendSlotWeight1Id:
    case kBlendSlotWeight2Id:
    case kBlendSlotWeight3Id:
    case kBlendSlotWeight4Id:
    case kBlendSlotWeight5Id:
    case kBlendSlotWeight6Id:
    case kBlendSlotWeight7Id:
    case kBlendSlotWeight8Id: s.blendSlotWeights[id - kBlendSlotWeight1Id] = v01; break;
    case kBlendLiveWeightId: s.blendLiveWeight = v01; break;
    case kWarmthId: s.warmth = v01; break;
    case kCouplingId: s.coupling = v01; break;
    case kStabilityId: s.stability = v01; break;
    case kEntropyId: s.entropy = v01; break;
    case kAnalysisFeedbackId: s.feedbackAmount = v01; break;
    case kAnalysisFeedbackDecayId: s.feedbackDecay = v01; break;
    case kAdsrAttackId: s.adsrAttackMs = adsrMs(); break;
    case kAdsrDecayId: s.adsrDecayMs = adsrMs(); break;
    case kAdsrSustainId: s.adsrSustainLevel = v01; break;
    case kAdsrReleaseId: s.adsrReleaseMs = adsrMs(); break;
    case kAdsrAmountId: s.adsrAmount = v01; break;
    case kAdsrTimeScaleId: s.adsrTimeScale = std::clamp(0.25f + v * (4.0f - 0.25f), 0.25f, 4.0f); break;
    case kAdsrAttackCurveId: s.adsrAttackCurve = std::clamp(-1.0f + v * 2.0f, -1.0f, 1.0f); break;
    case kAdsrDecayCurveId: s.adsrDecayCurve = std::clamp(-1.0f + v * 2.0f, -1.0f, 1.0f); break;
    case kAdsrReleaseCurveId: s.adsrReleaseCurve = std::clamp(-1.0f + v * 2.0f, -1.0f, 1.0f); break;
    case kVoiceModeId: s.voiceMode = v01; break;
    case kPhysModelMixId: s.physModelMix = v01; break;
    case kResonanceDecayId: s.resonanceDecay = std::clamp(ResonanceDecayRange::toSeconds(v), 0.01f, 5.0f); break;
    case kResonanceBrightnessId: s.resonanceBrightness = v01; break;
    case kResonanceStretchId: s.resonanceStretch = v01; break;
    case kResonanceScatterId: s.resonanceScatter = v01; break;
    case kResonanceTypeId: s.resonanceType = v01; break;
    case kWaveguideStiffnessId: s.waveguideStiffness = v01; break;
    case kWaveguidePickPositionId: s.waveguidePickPosition = v01; break;
    case kBowPressureId: s.bowPressure = v01; break;
    case kBowSpeedId: s.bowSpeed = v01; break;
    case kBowPositionId: s.bowPosition = v01; break;
    case kBowOversamplingId: s.bowOversampling = flag; break;
    case kExciterTypeId: s.exciterType = v01; break;
    case kImpactHardnessId: s.impactHardness = v01; break;
    case kImpactMassId: s.impactMass = v01; break;
    case kImpactBrightnessId: s.impactBrightness = v01; break;
    case kImpactPositionId: s.impactPosition = v01; break;
    case kBodySizeId: s.bodySize = v01; break;
    case kBodyMaterialId: s.bodyMaterial = v01; break;
    case kBodyMixId: s.bodyMix = v01; break;
    case kSympatheticAmountId: s.sympatheticAmount = v01; break;
    case kSympatheticDecayId: s.sympatheticDecay = v01; break;
    default: break;  // the memory triggers and kAnalysisModeId are not part of the state
    }
}

} // namespace

// ==============================================================================
// State Management (T083: FR-056, SC-009)
// ==============================================================================
Steinberg::tresult PLUGIN_API Processor::getState(Steinberg::IBStream* state)
{
    if (!state)
        return Steinberg::kResultFalse;

    // The snapshot holds the 8 memory slots (about 12 KB): off the stack
    auto s = std::make_unique<ComponentState>();
    std::uint64_t instanceId = 0;
    {
        // A load, setActive or setupProcessing on another thread finishes first; process() never waits.
        const std::scoped_lock lifecycle(lifecycleMutex_);
        // A load the audio thread has not applied yet is the newest state: held, so it cannot be applied while this
        // reads it.
        const int held = acquirePendingLoad();
        captureState(*s, held == kLoadReady ? pendingLoad_.get() : nullptr);
        pendingLoadState_.store(held, std::memory_order_release);
        // A curve value the host sent that has not reached its reference-cell tick yet (a parameter flushed while no
        // audio runs, block-rate design 2.3) is part of the state: laid onto the image, never through a parameter
        // handler.
        slicer_->readPending([&s](Steinberg::Vst::ParamID id, double normalized) {
            applyNormalizedToState(*s, id, normalized);
        });
        instanceId = instanceId_;
    }
    // The one writer of the Innexus state layout (state/component_state.h)
    return writeComponentState(*s, instanceId, state);
}

// ==============================================================================
// State-load hand-off (BR-129)
// ==============================================================================
// setState and the slot import (notify) run on a host thread while process() may run on the audio thread, so neither
// writes an object process() reads and writes: the memory slots, the evolution waypoints, the blender weights, the
// voices' bow exciters, the analysis.
//
// - pendingLoad_ (PendingLoad, allocated with the Processor) holds those parts of the load. Only the thread that
//   moved pendingLoadState_ to kLoadWriting (a host-thread call) writes or reads it; only the thread that moved it to
//   kLoadApplying (process() on the audio thread, or a host-thread call while processing is stopped) applies it.
// - pendingLoadState_ hands it over:
//     Idle/Ready -> Writing   host thread, CAS, acquire
//     Writing    -> Ready     host thread, store, release (publishes the load)
//     Ready      -> Applying  consumer, CAS, acquire
//     Applying   -> Idle      consumer, store, release
//   The audio thread never waits: a load held for Writing is applied a call later. The host thread yields while a
//   load is Applying.
// - A state replaces every slot of a load not yet applied; an import keeps a pending state and replaces one slot's
//   snapshot in it.
// - A state's residual frames travel as a whole analysis (built here, on the host thread). The apply swaps it in and
//   leaves the analysis it replaced in pendingLoad_; the next host-thread call that takes pendingLoad_ frees it.
// - The parameter atomics are stored at once, as before.
// - While processing is not active (active_ false) the load applies at once on its own thread. setState, getState,
//   the load messages, setActive and setupProcessing hold lifecycleMutex_ (process() never does).
// - getState reads the memory slots from a copy the writer publishes after every change (triple buffer, never the
//   live slots), and returns a load that is still pending as if it were applied.
// ==============================================================================

int Processor::acquirePendingLoad() noexcept
{
    for (;;)
    {
        int held = pendingLoadState_.load(std::memory_order_acquire);
        if ((held == kLoadIdle || held == kLoadReady) &&
            pendingLoadState_.compare_exchange_weak(held, kLoadWriting, std::memory_order_acquire,
                                                    std::memory_order_relaxed))
        {
            if (held == kLoadIdle)
            {
                // The analysis the last apply replaced: freed here, never on the audio thread
                delete pendingLoad_->analysis;
                pendingLoad_->analysis = nullptr;
            }
            return held;
        }
        std::this_thread::yield();  // being applied: wait for it
    }
}

void Processor::publishPendingLoad() noexcept
{
    pendingLoadState_.store(kLoadReady, std::memory_order_release);

    // Processing is stopped: no audio thread can exist, apply it now.
    if (!active_.load(std::memory_order_acquire))
        applyPendingLoadNow();
}

void Processor::applyPendingLoadNow() noexcept
{
    consumePendingLoad();
    // Idle now: taking it frees the analysis the apply replaced
    pendingLoadState_.store(acquirePendingLoad(), std::memory_order_release);
}

void Processor::consumePendingLoad() noexcept
{
    int expected = kLoadReady;
    if (!pendingLoadState_.compare_exchange_strong(expected, kLoadApplying, std::memory_order_acquire,
                                                   std::memory_order_relaxed))
        return;  // nothing published, or a host-thread call holds it

    PendingLoad& load = *pendingLoad_;
    for (std::size_t i = 0; i < memorySlots_.size(); ++i)
    {
        const auto bit = static_cast<std::uint8_t>(1u << i);
        if ((load.slotMask & bit) == 0u)
            continue;
        if ((load.snapshotOnlyMask & bit) != 0u)
        {
            // An import: the snapshot; the slot keeps its ADSR values
            memorySlots_[i].snapshot = load.slots[i].snapshot;
            memorySlots_[i].occupied = true;
        }
        else
        {
            memorySlots_[i] = load.slots[i];
        }
    }

    if (load.wholeState)
    {
        // Evolution waypoints and blender weights follow the loaded slots and weights
        evolutionEngine_.updateWaypoints(memorySlots_);
        for (int i = 0; i < 8; ++i)
            harmonicBlender_.setSlotWeight(i, blendSlotWeights_[static_cast<size_t>(i)].load(std::memory_order_relaxed));
        harmonicBlender_.setLiveWeight(blendLiveWeight_.load(std::memory_order_relaxed));
        // The parameter path (kBowOversamplingId) applies the switch to every voice's bow; a load must too.
        const bool oversampled = bowOversampling_.load(std::memory_order_relaxed) > 0.5f;
        for (auto& v : voices_)
            v.bowExciter.setOversamplingEnabled(oversampled);
    }

    // The state's analysis in, the one it replaces back to the host thread. No voice is touched here: the voices were
    // prepared in setActive() for the only sizes a state can carry (state/component_state.h admits kShortWindowConfig
    // only); syncResidualGeometry() applies the per-analysis geometry right after this, in process().
    if (load.analysis != nullptr)
        load.analysis = currentAnalysis_.exchange(load.analysis, std::memory_order_acq_rel);

    // Published before the load reads Idle, so a getState that sees Idle sees the loaded slots
    if (load.slotMask != 0u)
        publishMemorySlots();
    load.slotMask = 0;
    load.snapshotOnlyMask = 0;
    load.wholeState = false;
    pendingLoadState_.store(kLoadIdle, std::memory_order_release);
}

void Processor::publishMemorySlots() noexcept
{
    (*slotCopies_)[slotCopyBack_] = memorySlots_;
    slotCopyBack_ = static_cast<std::uint8_t>(
        slotCopyMiddle_.exchange(static_cast<std::uint8_t>(slotCopyBack_ | kSlotCopyFresh), std::memory_order_acq_rel) &
        kSlotCopyIndexMask);
}

const std::array<Krate::DSP::MemorySlot, 8>& Processor::latestPublishedMemorySlots() noexcept
{
    if ((slotCopyMiddle_.load(std::memory_order_acquire) & kSlotCopyFresh) != 0u)
    {
        slotCopyFront_ = static_cast<std::uint8_t>(
            slotCopyMiddle_.exchange(slotCopyFront_, std::memory_order_acq_rel) & kSlotCopyIndexMask);
    }
    return (*slotCopies_)[slotCopyFront_];
}

void Processor::captureState(ComponentState& s, const PendingLoad* pending)
{
    constexpr auto kRelaxed = std::memory_order_relaxed;

    // --- M1 parameters ---
    s.releaseTimeMs = releaseTimeMs_.load(kRelaxed);
    s.inharmonicityAmount = inharmonicityAmount_.load(kRelaxed);
    s.masterGain = masterGain_.load(kRelaxed);
    s.bypass = bypass_.load(kRelaxed);
    s.filePath = loadedFilePath_;  // FR-056

    // --- M2 parameters (FR-027): normalized, as held (state version 3: one unit per field) ---
    s.harmonicLevel = harmonicLevel_.load(kRelaxed);
    s.residualLevel = residualLevel_.load(kRelaxed);
    s.residualBrightness = residualBrightness_.load(kRelaxed);
    s.transientEmphasis = transientEmphasis_.load(kRelaxed);

    // --- M2 residual frames (FR-027): a pending state's analysis is the one the next process() call installs ---
    const SampleAnalysis* analysis = (pending != nullptr && pending->analysis != nullptr)
        ? pending->analysis
        : currentAnalysis_.load(std::memory_order_acquire);
    if (analysis && !analysis->residualFrames.empty())
    {
        s.residualFrames = analysis->residualFrames;
        s.analysisFFTSize = static_cast<std::int32_t>(analysis->analysisFFTSize);
        s.analysisHopSize = static_cast<std::int32_t>(analysis->analysisHopSize);
    }
    else
    {
        s.residualFrames.clear();
        s.analysisFFTSize = 0;
        s.analysisHopSize = 0;
    }

    // --- M3 parameters (sidechain) ---
    s.inputSource = inputSource_.load(kRelaxed) > 0.5f ? 1 : 0;
    s.latencyMode = latencyMode_.load(kRelaxed) > 0.5f ? 1 : 0;

    // --- M4 parameters (musical control) ---
    s.freeze = freeze_.load(kRelaxed) > 0.5f ? std::int8_t{1} : std::int8_t{0};
    s.morphPosition = morphPosition_.load(kRelaxed);
    s.harmonicFilterType = static_cast<std::int32_t>(std::round(harmonicFilterType_.load(kRelaxed) * 4.0f));
    s.responsiveness = responsiveness_.load(kRelaxed);

    // --- M5 parameters (harmonic memory) ---
    s.selectedSlot = std::clamp(static_cast<int>(std::round(memorySlot_.load(kRelaxed) * 7.0f)), 0, 7);
    // FR-020b: the published copy (the audio thread writes the live slots), then a pending load as its apply leaves them
    s.memorySlots = latestPublishedMemorySlots();
    if (pending != nullptr)
    {
        for (std::size_t i = 0; i < s.memorySlots.size(); ++i)
        {
            const auto bit = static_cast<std::uint8_t>(1u << i);
            if ((pending->slotMask & bit) == 0u)
                continue;
            if ((pending->snapshotOnlyMask & bit) != 0u)
            {
                s.memorySlots[i].snapshot = pending->slots[i].snapshot;
                s.memorySlots[i].occupied = true;
            }
            else
            {
                s.memorySlots[i] = pending->slots[i];
            }
        }
    }

    // --- M6 parameters (creative extensions) ---
    s.stereoSpread = stereoSpread_.load(kRelaxed);
    s.evolutionEnable = evolutionEnable_.load(kRelaxed);
    s.evolutionSpeed = evolutionSpeed_.load(kRelaxed);
    s.evolutionDepth = evolutionDepth_.load(kRelaxed);
    s.evolutionMode = evolutionMode_.load(kRelaxed);
    s.mod1Enable = mod1Enable_.load(kRelaxed);
    s.mod1Waveform = mod1Waveform_.load(kRelaxed);
    s.mod1Rate = mod1Rate_.load(kRelaxed);
    s.mod1Depth = mod1Depth_.load(kRelaxed);
    s.mod1RangeStart = mod1RangeStart_.load(kRelaxed);
    s.mod1RangeEnd = mod1RangeEnd_.load(kRelaxed);
    s.mod1Target = mod1Target_.load(kRelaxed);
    s.mod2Enable = mod2Enable_.load(kRelaxed);
    s.mod2Waveform = mod2Waveform_.load(kRelaxed);
    s.mod2Rate = mod2Rate_.load(kRelaxed);
    s.mod2Depth = mod2Depth_.load(kRelaxed);
    s.mod2RangeStart = mod2RangeStart_.load(kRelaxed);
    s.mod2RangeEnd = mod2RangeEnd_.load(kRelaxed);
    s.mod2Target = mod2Target_.load(kRelaxed);
    s.detuneSpread = detuneSpread_.load(kRelaxed);
    s.blendEnable = blendEnable_.load(kRelaxed);
    for (size_t i = 0; i < s.blendSlotWeights.size(); ++i)
        s.blendSlotWeights[i] = blendSlotWeights_[i].load(kRelaxed);
    s.blendLiveWeight = blendLiveWeight_.load(kRelaxed);

    // --- Harmonic Physics parameters ---
    s.warmth = warmth_.load(kRelaxed);
    s.coupling = coupling_.load(kRelaxed);
    s.stability = stability_.load(kRelaxed);
    s.entropy = entropy_.load(kRelaxed);

    // --- Analysis Feedback Loop parameters ---
    s.feedbackAmount = feedbackAmount_.load(kRelaxed);
    s.feedbackDecay = feedbackDecay_.load(kRelaxed);

    // --- ADSR Envelope Detection parameters ---
    s.adsrAttackMs = adsrAttackMs_.load(kRelaxed);
    s.adsrDecayMs = adsrDecayMs_.load(kRelaxed);
    s.adsrSustainLevel = adsrSustainLevel_.load(kRelaxed);
    s.adsrReleaseMs = adsrReleaseMs_.load(kRelaxed);
    s.adsrAmount = adsrAmount_.load(kRelaxed);
    s.adsrTimeScale = adsrTimeScale_.load(kRelaxed);
    s.adsrAttackCurve = adsrAttackCurve_.load(kRelaxed);
    s.adsrDecayCurve = adsrDecayCurve_.load(kRelaxed);
    s.adsrReleaseCurve = adsrReleaseCurve_.load(kRelaxed);

    // --- Partial Count, Modulator Tempo Sync, Voice Mode ---
    s.partialCount = partialCount_.load(kRelaxed);
    s.mod1RateSync = mod1RateSync_.load(kRelaxed);
    s.mod1NoteValue = mod1NoteValue_.load(kRelaxed);
    s.mod2RateSync = mod2RateSync_.load(kRelaxed);
    s.mod2NoteValue = mod2NoteValue_.load(kRelaxed);
    s.voiceMode = voiceMode_.load(kRelaxed);

    // --- Physical Modelling parameters (Spec 127-132) ---
    s.physModelMix = physModelMix_.load(kRelaxed);
    s.resonanceDecay = resonanceDecay_.load(kRelaxed);
    s.resonanceBrightness = resonanceBrightness_.load(kRelaxed);
    s.resonanceStretch = resonanceStretch_.load(kRelaxed);
    s.resonanceScatter = resonanceScatter_.load(kRelaxed);
    s.exciterType = exciterType_.load(kRelaxed);
    s.impactHardness = impactHardness_.load(kRelaxed);
    s.impactMass = impactMass_.load(kRelaxed);
    s.impactBrightness = impactBrightness_.load(kRelaxed);
    s.impactPosition = impactPosition_.load(kRelaxed);
    s.resonanceType = resonanceType_.load(kRelaxed);
    s.waveguideStiffness = waveguideStiffness_.load(kRelaxed);
    s.waveguidePickPosition = waveguidePickPosition_.load(kRelaxed);
    s.bowPressure = bowPressure_.load(kRelaxed);
    s.bowSpeed = bowSpeed_.load(kRelaxed);
    s.bowPosition = bowPosition_.load(kRelaxed);
    s.bowOversampling = bowOversampling_.load(kRelaxed);
    s.bodySize = bodySize_.load(kRelaxed);
    s.bodyMaterial = bodyMaterial_.load(kRelaxed);
    s.bodyMix = bodyMix_.load(kRelaxed);
    s.sympatheticAmount = sympatheticAmount_.load(kRelaxed);
    s.sympatheticDecay = sympatheticDecay_.load(kRelaxed);
}


Steinberg::tresult PLUGIN_API Processor::setState(Steinberg::IBStream* state)
{
    // The one reader of the Innexus state layout (state/component_state.h): every version, every migration.
    // The snapshot holds the 8 memory slots (about 12 KB): off the stack
    auto loaded = std::make_unique<ComponentState>();
    if (readComponentState(state, *loaded) != Steinberg::kResultOk)
        return Steinberg::kResultFalse;
    // A save, another load, setActive or setupProcessing on another thread finishes first; process() never waits.
    const std::scoped_lock lifecycle(lifecycleMutex_);
    applyState(*loaded);
    return Steinberg::kResultOk;
}

void Processor::applyState(const ComponentState& s)
{
    // --- M1 parameters ---
    releaseTimeMs_.store(s.releaseTimeMs);
    inharmonicityAmount_.store(s.inharmonicityAmount);
    masterGain_.store(s.masterGain);
    bypass_.store(s.bypass);

    // Sample file path (FR-056)
    if (!s.filePath.empty())
        loadSample(s.filePath);
    else
        loadedFilePath_.clear();

    // --- M2 parameters (FR-027) ---
    harmonicLevel_.store(s.harmonicLevel);
    residualLevel_.store(s.residualLevel);
    residualBrightness_.store(s.residualBrightness);
    transientEmphasis_.store(s.transientEmphasis);

    // The residual frames travel with the hand-off at the end of this function (BR-129)

    // --- M3 parameters (sidechain) ---
    inputSource_.store(s.inputSource > 0 ? 1.0f : 0.0f);
    // The live analysis takes the mode at the next process() call (BR-129)
    latencyMode_.store(s.latencyMode > 0 ? 1.0f : 0.0f);

    // --- M4 parameters (musical control) ---
    freeze_.store(s.freeze != 0 ? 1.0f : 0.0f);
    morphPosition_.store(s.morphPosition);
    harmonicFilterType_.store(static_cast<float>(s.harmonicFilterType) / 4.0f);
    responsiveness_.store(s.responsiveness);

    // --- M5 parameters (harmonic memory) ---
    memorySlot_.store(static_cast<float>(s.selectedSlot) / 7.0f, std::memory_order_relaxed);
    // The slots themselves travel with the hand-off at the end of this function (BR-129)

    // --- M6 parameters (creative extensions) ---
    stereoSpread_.store(s.stereoSpread);
    evolutionEnable_.store(s.evolutionEnable);
    evolutionSpeed_.store(s.evolutionSpeed);
    evolutionDepth_.store(s.evolutionDepth);
    evolutionMode_.store(s.evolutionMode);
    mod1Enable_.store(s.mod1Enable);
    mod1Waveform_.store(s.mod1Waveform);
    mod1Rate_.store(s.mod1Rate);
    mod1Depth_.store(s.mod1Depth);
    mod1RangeStart_.store(s.mod1RangeStart);
    mod1RangeEnd_.store(s.mod1RangeEnd);
    mod1Target_.store(s.mod1Target);
    mod2Enable_.store(s.mod2Enable);
    mod2Waveform_.store(s.mod2Waveform);
    mod2Rate_.store(s.mod2Rate);
    mod2Depth_.store(s.mod2Depth);
    mod2RangeStart_.store(s.mod2RangeStart);
    mod2RangeEnd_.store(s.mod2RangeEnd);
    mod2Target_.store(s.mod2Target);
    detuneSpread_.store(s.detuneSpread);
    blendEnable_.store(s.blendEnable);
    for (size_t i = 0; i < s.blendSlotWeights.size(); ++i)
        blendSlotWeights_[i].store(s.blendSlotWeights[i]);
    blendLiveWeight_.store(s.blendLiveWeight);
    // The evolution waypoints and the blender weights follow in the hand-off (consumePendingLoad)

    // --- Harmonic Physics, Analysis Feedback Loop ---
    warmth_.store(s.warmth);
    coupling_.store(s.coupling);
    stability_.store(s.stability);
    entropy_.store(s.entropy);
    feedbackAmount_.store(s.feedbackAmount);
    feedbackDecay_.store(s.feedbackDecay);

    // --- ADSR Envelope Detection (the per-slot ADSR came with memorySlots_) ---
    adsrAttackMs_.store(s.adsrAttackMs);
    adsrDecayMs_.store(s.adsrDecayMs);
    adsrSustainLevel_.store(s.adsrSustainLevel);
    adsrReleaseMs_.store(s.adsrReleaseMs);
    adsrAmount_.store(s.adsrAmount);
    adsrTimeScale_.store(s.adsrTimeScale);
    adsrAttackCurve_.store(s.adsrAttackCurve);
    adsrDecayCurve_.store(s.adsrDecayCurve);
    adsrReleaseCurve_.store(s.adsrReleaseCurve);

    // --- Partial count, modulator tempo sync, voice mode ---
    partialCount_.store(s.partialCount);
    mod1RateSync_.store(s.mod1RateSync);
    mod1NoteValue_.store(s.mod1NoteValue);
    mod2RateSync_.store(s.mod2RateSync);
    mod2NoteValue_.store(s.mod2NoteValue);
    voiceMode_.store(s.voiceMode);

    // --- Physical modelling (Spec 127-132) ---
    physModelMix_.store(s.physModelMix);
    resonanceDecay_.store(s.resonanceDecay);
    resonanceBrightness_.store(s.resonanceBrightness);
    resonanceStretch_.store(s.resonanceStretch);
    resonanceScatter_.store(s.resonanceScatter);
    exciterType_.store(s.exciterType);
    impactHardness_.store(s.impactHardness);
    impactMass_.store(s.impactMass);
    impactBrightness_.store(s.impactBrightness);
    impactPosition_.store(s.impactPosition);
    resonanceType_.store(s.resonanceType);
    waveguideStiffness_.store(s.waveguideStiffness);
    waveguidePickPosition_.store(s.waveguidePickPosition);
    bowPressure_.store(s.bowPressure);
    bowSpeed_.store(s.bowSpeed);
    bowPosition_.store(s.bowPosition);
    bowOversampling_.store(s.bowOversampling);  // the voices' bows take it in the hand-off (consumePendingLoad)
    bodySize_.store(s.bodySize);
    bodyMaterial_.store(s.bodyMaterial);
    bodyMix_.store(s.bodyMix);
    sympatheticAmount_.store(s.sympatheticAmount);
    sympatheticDecay_.store(s.sympatheticDecay);

    // SharedDisplayBridge: the instance ID the state ended with
    if (s.hasInstanceId)
    {
        Krate::Plugins::SharedDisplayBridge::instance().unregisterInstance(instanceId_);
        instanceId_ = s.instanceId;
        Krate::Plugins::SharedDisplayBridge::instance().registerInstance(instanceId_, &sharedDisplay_);
    }

    // --- The parts process() reads and writes: handed to the audio thread (BR-129, "State-load hand-off" above) ---
    (void)acquirePendingLoad();
    PendingLoad& load = *pendingLoad_;
    load.slots = s.memorySlots;
    load.slotMask = 0xFF;
    load.snapshotOnlyMask = 0;
    load.wholeState = true;
    // Residual frames: a new analysis that carries them, built on the one a still-pending state left, else on the
    // current one. A state without residual frames leaves the analysis as it is.
    if (!s.residualFrames.empty())
    {
        const SampleAnalysis* base =
            load.analysis != nullptr ? load.analysis : currentAnalysis_.load(std::memory_order_acquire);
        auto newAnalysis = base ? std::make_unique<SampleAnalysis>(*base) : std::make_unique<SampleAnalysis>();
        newAnalysis->analysisFFTSize = static_cast<size_t>(s.analysisFFTSize);
        newAnalysis->analysisHopSize = static_cast<size_t>(s.analysisHopSize);
        newAnalysis->residualFrames = s.residualFrames;
        delete load.analysis;  // a pending state's, which no process() call took
        load.analysis = newAnalysis.release();
    }
    // A host curve value still waiting for its reference-cell tick never overwrites this load (design 2.3): the slicer
    // drops it at its next call (an atomic request). Raised before the load reads Ready, so the call that applies the
    // load has the request too.
    slicer_->requestStateLoaded();
    publishPendingLoad();
}

} // namespace Innexus
