// ==============================================================================
// Membrum Processor -- Phase 4
// ==============================================================================
// Per-pad parameter dispatch: parameter IDs in the per-pad range
// [kPadBaseId, kPadBaseId + kNumPads * kPadParamStride) are dispatched to
// VoicePool::setPadConfigField / setPadConfigSelector. The selected-pad proxy
// IDs (100-252, except kSelectedPadId) are controller-only binding targets
// that onParam does not handle (the controller sends a
// gesture on the selected pad's per-pad ID instead). kSelectedPadId sets
// selectedPadIndex_.
// ==============================================================================

#include "processor.h"
#include "plugin_ids.h"
#include "preset/preset_state_transport.h"
#include "dsp/exciter_type.h"
#include "dsp/body_model_type.h"
#include "dsp/macro_offsets.h"
#include "dsp/pad_category.h"
#include "dsp/pad_field_table.h"
#include "dsp/tone_shaper.h"
#include "voice_pool/choke_group_table.h"
#include "voice_pool/voice_stealing_policy.h"
#include "processor/meters_block.h"
#include "state/default_kit_snapshot.h"
#include "state/state_codec.h"

#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/utility/dataexchange.h"

// FTZ/DAZ for denormal prevention (SC-007). Included UNCONDITIONALLY: the
// header does its own per-architecture handling and compiles to an empty,
// zero-cost object off x86. Wrapping it in an arch #if breaks the arm64 build,
// because process() names Krate::DSP::ScopedDenormalMode unconditionally.
#include <krate/dsp/core/scoped_denormal_mode.h>
#include <krate/dsp/core/db_utils.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

namespace Membrum {

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace {

/// Phase 9: master gain, norm 0..1 -> dB -24..+12 -> linear.
float masterGainFromNorm(float norm) noexcept
{
    const float dB = -24.0f + 36.0f * norm;
    return std::pow(10.0f, dB * 0.05f);
}

/// T2.10 (MB-059): length of the master gain ramp.
constexpr double kMasterGainRampSeconds = 0.010;

// T3.14: the parameters the controller registers with stepCount > 0
// (controller.cpp, pad_param_specs.h, proxy_mappings.h), which policyOf
// delivers as Discrete steps. Kept here so the processor needs no controller
// header; Membrum_PolicyFollowsStepCount checks it against the controller.
/// Per-pad offsets: the two selectors, the lists and toggles, choke and bus.
constexpr std::array<int, 11> kSteppedPadOffsets{
    kPadExciterType, kPadBodyModel, kPadTSFilterType, kPadMorphEnabled, kPadMorphCurve,
    kPadChokeGroup, kPadOutputBus, kPadSecondaryEnabled, kPadEnabled,
    kPadTSPitchEnvKneeEnabled, kPadNoiseCloud};
/// Globals: polyphony, stealing, selected pad, UI mode and the stepped
/// selected-pad proxies.
constexpr std::array<ParamID, 15> kSteppedGlobalIds{
    kExciterTypeId, kBodyModelId, kToneShaperFilterTypeId, kMorphEnabledId, kMorphCurveId,
    kMaxPolyphonyId, kVoiceStealingId, kChokeGroupId, kSelectedPadId, kUiModeId,
    kOutputBusId, kSecondaryEnabledId, kPadEnabledId, kPitchEnvKneeEnabledId, kNoiseCloudId};

/// Coupling Delay: norm 0..1 -> 0.5..2 ms.
float couplingDelayMsFromNorm(float norm) noexcept
{
    return 0.5f + std::clamp(norm, 0.0f, 1.0f) * 1.5f;
}

/// T3.14: one value the slicer still holds (a Continuous point waiting for its
/// tick) laid onto a saved kit with the parameter's own mapping: what onParam
/// and VoicePool::setPadConfigField would store once it is delivered. Writes
/// only `kit`. Only Continuous IDs are ever pending (policyOf), so the stepped
/// fields and the selectors are not mapped here.
void layPendingValue(State::KitSnapshot& kit, ParamID id, double normalized) noexcept
{
    const float v = static_cast<float>(normalized);
    const int padIdx = padIndexFromParamId(static_cast<int>(id));
    const int padOff = padOffsetFromParamId(static_cast<int>(id));
    if (padIdx >= 0 && padOff >= 0)
    {
        const PadFieldDesc* field = padFieldForOffset(padOff);
        if (field == nullptr)
            return;
        auto& pad = kit.pads[static_cast<std::size_t>(padIdx)];
        const auto stored = static_cast<double>(clampPadField(*field, v));
        switch (field->storage)
        {
        case PadFieldStorage::Sound:
            pad.sound[static_cast<std::size_t>(field->soundSlot)] = stored;
            break;
        case PadFieldStorage::CouplingAmount:
            pad.couplingAmount = stored;
            break;
        case PadFieldStorage::Macro:
            pad.macros[static_cast<std::size_t>(field->macroIndex)] = stored;
            break;
        case PadFieldStorage::ChokeMirror:
        case PadFieldStorage::BusMirror:
            break;
        }
        return;
    }
    const auto clamped = static_cast<double>(std::clamp(v, 0.0f, 1.0f));
    switch (id)
    {
    case kGlobalCouplingId: kit.globalCoupling = clamped; break;
    case kSnareBuzzId:      kit.snareBuzz = clamped; break;
    case kTomResonanceId:   kit.tomResonance = clamped; break;
    case kCouplingDelayId:  kit.couplingDelayMs = static_cast<double>(couplingDelayMsFromNorm(v)); break;
    case kMasterGainId:     kit.masterGainNorm = clamped; break;
    default: break;
    }
}

} // namespace

Processor::Processor()
    : pendingLoad_(std::make_unique<PendingLoad>())
    , padCopies_(std::make_unique<std::array<std::array<PadConfig, kNumPads>, 3>>())
    , trimMigration_(std::make_unique<BodyTrimMigrationPending>())
    , slicer_(std::make_unique<Slicer>())
{
    setControllerClass(kControllerUID);
}

Processor::~Processor() = default;

// T1.22: a pad's category follows what it plays (its macro offsets applied).
PadCategory Processor::effectivePadCategory(int pad) const noexcept
{
    return classifyPad(applyMacroOffsets(voicePool_.padConfig(pad)));
}

tresult PLUGIN_API Processor::initialize(FUnknown* context)
{
    auto result = AudioEffect::initialize(context);
    if (result != kResultOk)
        return result;

    addEventInput(STR16("Event In"));

    // FR-040: 1 main + 15 auxiliary stereo output buses
    addAudioOutput(STR16("Main Out"), SpeakerArr::kStereo);
    for (int i = 1; i < kMaxOutputBuses; ++i)
    {
        char narrowName[32];
        std::snprintf(narrowName, sizeof(narrowName), "Aux %d", i);
        Steinberg::Vst::String128 wideName;
        for (int c = 0; c < 31 && narrowName[c] != '\0'; ++c)
            wideName[c] = static_cast<Steinberg::char16>(narrowName[c]);
        wideName[std::strlen(narrowName)] = 0;
        addAudioOutput(wideName, SpeakerArr::kStereo, BusTypes::kAux, 0);
    }

    // FR-030: Initialize all 32 pads with GM-inspired default templates.
    // This is overwritten by setState() if a saved state is loaded. T2.7
    // (MB-116): through the kit install every other kit load uses, so the
    // choke table, the pad categories and the coupling matrix follow the kit.
    // No audio thread exists yet and nothing is prepared, so only the kit is
    // installed; setupProcessing / setActive reset the audio state.
    installKit(State::makeDefaultKitSnapshot());
    publishPadConfigs();

    return kResultOk;
}

// ==============================================================================
// onParam (the slicer handler) -- Phase 4 per-pad dispatch
// ==============================================================================

// Phase 6 (US4 / FR-014, FR-023): rebuild effectiveGain using the current
// Tier 1 knobs, pad categories, and per-pad coupling amounts (T1.22: the
// effective amount, with the Complexity macro's offset applied).
void Processor::recomputeCouplingMatrix() noexcept
{
    ++couplingMatrixRecomputeCount_;
    std::array<float, kNumPads> amounts{};
    for (int pad = 0; pad < kNumPads; ++pad)
        amounts[static_cast<size_t>(pad)] =
            applyMacroOffsets(voicePool_.padConfig(pad)).couplingAmount;

    couplingMatrix_.recomputeFromTier1(
        snareBuzz_.load(std::memory_order_relaxed),
        tomResonance_.load(std::memory_order_relaxed),
        padCategories_.data(),
        amounts.data());
    // T4.1: the matrix decides which pads receive; re-tune them once, at the
    // next block (configureDirtyReceivers).
    receiverDirtyMask_ = 0xFFFFFFFFu;
}

// T4.1 (MB-232, MB-258, MB-233): a pad receives when the category matrix
// routes any source to it (a non-zero column: Snare Buzz on Kick -> Snare,
// Tom Resonance on Tom -> Tom, scaled by both Coupling Amounts) and it is
// enabled. Its receiver rings at the pad's own resting modes (the config it
// plays: macro offsets applied) at the pad's own pan.
void Processor::configureDirtyReceivers() noexcept
{
    // A kit-switch fade (T2.3) plays the prior kit's receivers out as they
    // are; re-tuning a ringing resonator would step its output. The new kit's
    // receivers are configured once the fade has flushed them.
    if (receiverDirtyMask_ == 0u || !receivers_.isPrepared() || couplingFadeRemaining_ > 0)
        return;
    const auto& gain = couplingMatrix_.effectiveGainArray();
    for (int pad = 0; pad < kNumPads; ++pad)
    {
        if ((receiverDirtyMask_ & (1u << static_cast<unsigned>(pad))) == 0u)
            continue;
        bool routed = false;
        for (int src = 0; src < kNumPads && !routed; ++src)
            routed = gain[src][pad] > 0.0f;
        const PadConfig cfg = applyMacroOffsets(voicePool_.padConfig(pad));
        if (routed && cfg.enabled >= 0.5f)
        {
            float panL = 1.0f;
            float panR = 1.0f;
            VoicePool::equalPowerPanGains(std::clamp(cfg.pan, 0.0f, 1.0f), panL, panR);
            receivers_.configurePad(pad, cfg, padCategories_[static_cast<std::size_t>(pad)],
                                    panL, panR);
        }
        else
        {
            receivers_.disablePad(pad);
        }
    }
    receiverDirtyMask_ = 0u;
}

// T3.14 (block-rate step 3, design section 3): the class follows the step
// count the controller registers. stepCount > 0 (lists, toggles, steps) is
// Discrete: every point a step at its own offset, before the events of that
// sample. stepCount 0 is Continuous: the host's curve, delivered at the
// reference-cell ticks; a strike-latched field gives each note the curve's
// value at the last tick before it, in every partition of the host stream.
// Membrum has no MIDI-mapped controller, trigger or pedal.
Krate::Plugins::AutomationPolicy Processor::policyOf(ParamID id) noexcept
{
    const int padOff = padOffsetFromParamId(static_cast<int>(id));
    const bool stepped =
        padIndexFromParamId(static_cast<int>(id)) >= 0 && padOff >= 0
            ? std::ranges::find(kSteppedPadOffsets, padOff) != kSteppedPadOffsets.end()
            : std::ranges::find(kSteppedGlobalIds, id) != kSteppedGlobalIds.end();
    return stepped ? Krate::Plugins::AutomationPolicy::Discrete
                   : Krate::Plugins::AutomationPolicy::Continuous;
}

void Processor::onParam(ParamID paramId, double value, Krate::Plugins::AutomationPolicy /*policy*/) noexcept
{
    // Per-pad IDs (the macros among them) write pad configs: republish them
    // for getState at the end of this block.
    padsDirty_ = true;

    const float fValue = static_cast<float>(value);

    // ------------------------------------------------------------------
    // 1. Check if paramId is in per-pad range [kPadBaseId, kPadBaseId + 32*128)
    // ------------------------------------------------------------------
    const int padIdx = padIndexFromParamId(static_cast<int>(paramId));
    const int padOff = padOffsetFromParamId(static_cast<int>(paramId));
    if (padIdx >= 0 && padOff >= 0)
    {
        // T4.1: the pad's coupling receiver follows its config (modes,
        // damping, pan, wire band): re-tune it once this position's values
        // are delivered (onParamsDelivered).
        receiverDirtyMask_ |= 1u << static_cast<unsigned>(padIdx);
        // Dispatch to per-pad config in VoicePool
        if (padOff == kPadExciterType)
        {
            const int idx = std::clamp(
                static_cast<int>(value * static_cast<double>(ExciterType::kCount)),
                0, static_cast<int>(ExciterType::kCount) - 1);
            voicePool_.setPadConfigSelector(padIdx, padOff, idx);
            // Phase 5: exciter type change can affect pad category
            padCategories_[static_cast<size_t>(padIdx)] =
                effectivePadCategory(padIdx);
            couplingMatrixDirty_ = true;
        }
        else if (padOff == kPadBodyModel)
        {
            const int idx = std::clamp(
                static_cast<int>(value * static_cast<double>(BodyModelType::kCount)),
                0, static_cast<int>(BodyModelType::kCount) - 1);
            voicePool_.setPadConfigSelector(padIdx, padOff, idx);
            // Phase 5: body model change can affect pad category
            padCategories_[static_cast<size_t>(padIdx)] =
                effectivePadCategory(padIdx);
            couplingMatrixDirty_ = true;
        }
        else if (padOff == kPadTSPitchEnvTime || padOff == kPadTSPitchEnvEnd ||
                 padOff == kPadWireCoupling)
        {
            voicePool_.setPadConfigField(padIdx, padOff, fValue);
            // Phase 5 / T3.3 (MB-183): classifyPad reads the pitch-env time
            // and end (Kick) and the wire coupling (Snare).
            padCategories_[static_cast<size_t>(padIdx)] =
                effectivePadCategory(padIdx);
            couplingMatrixDirty_ = true;
        }
        else if (padOff == kPadCouplingAmount)
        {
            // Phase 6 (US4 / FR-014, FR-023, FR-034): per-pad coupling
            // amount feeds the effectiveGain formula. Bake amounts into
            // the matrix so a pad with amount = 0 is fully excluded as
            // both source and receiver.
            voicePool_.setPadConfigField(padIdx, padOff, fValue);
            couplingMatrixDirty_ = true;
        }
        else if (padOff >= kPadMacroTightness && padOff <= kPadMacroComplexity)
        {
            // T1.22 (MB-073, MB-173): a macro is an offset on the stored
            // base fields, applied where the engine reads the pad
            // (dsp/macro_offsets.h). Only the macro value is stored.
            const bool changed =
                padOff == kPadMacroComplexity &&
                voicePool_.padConfig(padIdx).macroComplexity != fValue;
            voicePool_.setPadConfigField(padIdx, padOff, fValue);
            // Complexity drives the effective couplingAmount.
            if (changed)
                couplingMatrixDirty_ = true;
        }
        else
        {
            voicePool_.setPadConfigField(padIdx, padOff, fValue);
        }
        return;
    }

    // ------------------------------------------------------------------
    // 2. Global-only params
    // ------------------------------------------------------------------
    switch (paramId)
    {
    case kMaxPolyphonyId:
    {
        const int nClamped = 4 + stepFromNormalized(static_cast<double>(fValue), 12);
        maxPolyphony_.store(nClamped);
        voicePool_.setMaxPolyphony(nClamped);
        break;
    }
    case kVoiceStealingId:
    {
        const float clamped = std::clamp(fValue, 0.0f, 1.0f);
        const int idx = std::clamp(static_cast<int>(clamped * 3.0f), 0, 2);
        voiceStealingPolicy_.store(idx);
        voicePool_.setVoiceStealingPolicy(
            static_cast<VoiceStealingPolicy>(idx));
        break;
    }

    // ------------------------------------------------------------------
    // 3. The selected-pad proxy IDs (Material, Body, the tone shaper,
    //    ...) are UI-only binding targets (MB-072, MB-163): the controller
    //    sends a proxy gesture on the selected pad's per-pad ID, so they
    //    are not handled here and fall to default. The per-pad route above
    //    is the only way a pad field changes (MB-131, MB-117).
    // ------------------------------------------------------------------
    case kSelectedPadId:
    {
        selectedPadIndex_ = stepFromNormalized(static_cast<double>(fValue), 31);
        break;
    }

    // ---- Phase 5: Coupling parameters ----
    case kGlobalCouplingId:
    {
        const float clamped = std::clamp(fValue, 0.0f, 1.0f);
        globalCoupling_.store(clamped, std::memory_order_relaxed);
        receivers_.setGlobalAmount(clamped);
        break;
    }
    case kSnareBuzzId:
    {
        const float clamped = std::clamp(fValue, 0.0f, 1.0f);
        snareBuzz_.store(clamped, std::memory_order_relaxed);
        couplingMatrixDirty_ = true;
        break;
    }
    case kTomResonanceId:
    {
        const float clamped = std::clamp(fValue, 0.0f, 1.0f);
        tomResonance_.store(clamped, std::memory_order_relaxed);
        couplingMatrixDirty_ = true;
        break;
    }
    case kCouplingDelayId:
    {
        // Denormalize from [0, 1] to [0.5, 2.0] ms
        couplingDelayMs_.store(couplingDelayMsFromNorm(fValue), std::memory_order_relaxed);
        break;
    }

    // ---- Phase 9: global master output gain ----
    case kMasterGainId:
    {
        const float clamped = std::clamp(fValue, 0.0f, 1.0f);
        masterGainNorm_.store(clamped, std::memory_order_relaxed);
        break;
    }

    default:
        break;
    }
}

// T3.14: once per position where values were delivered (a Discrete point's
// offset, a cell tick), after all of them and before the events of that
// sample: the coupling matrix is rebuilt once when any of them touched one of
// its inputs (MB-075), then the receivers whose pad, matrix or kit changed are
// re-tuned once (T4.1).
void Processor::onParamsDelivered(std::size_t /*offset*/) noexcept
{
    applyCouplingChanges();
}

// T3.14: a kit load, setupProcessing and a kit-switch fade leave receivers to
// re-tune without a delivered value; they are re-tuned at the next cell tick
// (an absolute position, the call start at 44.1 kHz / 512), and retried at
// each tick while a fade defers them.
void Processor::onCell(std::size_t /*offset*/) noexcept
{
    applyCouplingChanges();
}

bool Processor::wantsCell() const noexcept
{
    return couplingMatrixDirty_ || receiverDirtyMask_ != 0u;
}

void Processor::applyCouplingChanges() noexcept
{
    if (couplingMatrixDirty_)
    {
        couplingMatrixDirty_ = false;
        recomputeCouplingMatrix();
    }
    configureDirtyReceivers();
}

void Processor::onEvent(const Event& event) noexcept
{
    applyNoteEvent(event);
}

// Render samples [offset, offset + n) of this block: the voices, then the
// post-voice stage (aux delay, coupling, NaN rail, bus limiter, master gain,
// kit-fade countdowns) for the same samples. The slicer calls it only with a
// usable main bus and 0 < n <= kVoicePoolMaxBlock (T3.12). T3.13 (design
// section 4, step 2): the post-voice stage runs per slice, so the output of a
// slice is complete when render returns, and a cut never separates the voices
// of a slice from their bus processing.
void Processor::render(std::size_t offset, std::size_t n, const Krate::DSP::BlockContext& /*ctx*/) noexcept
{
    const auto start = static_cast<int32>(offset);
    const auto len = static_cast<int32>(n);
    float* const outL = callOutL_ + start;
    float* const outR = callOutR_ + start;

    // The voices, feed offset 0: the pool's source buffers then describe
    // this slice, with a new active-source mask from its first sample.
    if (callNumOutputBuses_ <= 1)
    {
        // No aux buses available -- fall back to Phase 3 behavior
        voicePool_.processBlock(outL, outR, len);
    }
    else
    {
        std::array<float*, kMaxOutputBuses> segL{};
        std::array<float*, kMaxOutputBuses> segR{};
        for (int b = 1; b < callNumOutputBuses_; ++b)
        {
            const auto i = static_cast<std::size_t>(b);
            segL[i] = callAuxL_[i] != nullptr ? callAuxL_[i] + start : nullptr;
            segR[i] = callAuxR_[i] != nullptr ? callAuxR_[i] + start : nullptr;
        }
        voicePool_.processBlock(outL, outR,
                                segL.data(), segR.data(),
                                busActive_.data(), callNumOutputBuses_, len);

        // T4.26 (MB-241): the aux buses take the main-bus limiter's
        // look-ahead delay, so every output bus stays sample-aligned.
        for (int b = 1; b < callNumOutputBuses_; ++b)
        {
            const auto i = static_cast<std::size_t>(b);
            if (callAuxL_[i] != nullptr && callAuxR_[i] != nullptr)
                delayAuxBus(b, callAuxL_[i] + start, callAuxR_[i] + start, len);
        }
    }

    // ============================================================
    // Cross-pad coupling (FR-072; receiver model, fix plan T4.1)
    // per-pad pre-pan voice outputs -> CouplingMatrix -> receivers (each
    // pad's own modes, a snare's wires) -> delay -> energy limiter ->
    // add to L/R at each receiving pad's pan.
    // T2.27 (MB-066): the sources are pre-pan, so a panned pad drives
    // coupling as hard as a centred one.
    // Skip the loop when coupling is bypassed (Global Coupling = 0).
    // T2.26 (MB-064): also skip it once no voice and no receiver has
    // been active for the idle hold (2 ms maximum delay + 100 ms), which
    // drains the delay lines; they are cleared when the skip starts, so
    // the next hit starts from empty lines. A kit-switch fade always
    // runs to its end.
    // ============================================================
    // Block-rate T4.6 (BR-082, BR-205): the hold is counted in rendered samples and
    // the skip starts at the sample where it is reached AND the limiter
    // envelope is under its cap; there the delay lines and the limiter are
    // reset and the rest of the slice is skipped. The lines then hold only
    // zeros (the idle receivers render exact zeros) and a sub-cap envelope,
    // kept or reset, never changes an output sample (instant attack), so the
    // skip is an exact no-op on the output whatever the slice lengths.
    const bool voicesIdle = !voicePool_.isAnyVoiceActive();
    const bool couplingIdle = !receivers_.isRinging();
    // The main silence check after slicer_.run() reads it from the last slice.
    lastSliceIdle_ = voicesIdle && couplingIdle;
    if (!(voicesIdle && couplingIdle))
    {
        couplingIdleSamples_ = 0;
    }
    bool receiversRan = false;
    if (!receivers_.isBypassed()
        && (couplingIdleSamples_ < couplingIdleHoldSamples_ || couplingFadeRemaining_ > 0
            || couplingLimiter_.envelope() > CouplingEnergyLimiter::kThreshold))
    {
        const bool countIdle = voicesIdle && couplingIdle;
        receiversRan = true;
        const float delayMs = couplingDelayMs_.load(std::memory_order_relaxed);
        const float delaySamples = delayMs * static_cast<float>(sampleRate_) * 0.001f;
        float* cl = couplingScratchL_.get();
        float* cr = couplingScratchR_.get();
        // A slice is at most kVoicePoolMaxBlock, the size of the scratch.
        std::fill(cl, cl + len, 0.0f);
        std::fill(cr, cr + len, 0.0f);
        receivers_.process(voicePool_.sourceBuffers(), voicePool_.activeSourceMask(),
                           couplingMatrix_.effectiveGainArray(), cl, cr, len);

        for (int32 s = 0; s < len; ++s)
        {
            float l = couplingDelay_.readLinear(delaySamples);
            float r = couplingDelayR_.readLinear(delaySamples);
            couplingDelay_.write(cl[s]);
            couplingDelayR_.write(cr[s]);
            couplingLimiter_.processStereo(l, r);
            // T2.3 (MB-054): after a kit load the old kit's coupling
            // tail fades linearly over 5 ms; then the receivers are
            // flushed and take the new kit's amount (finishCouplingFade).
            if (couplingFadeRemaining_ > 0)
            {
                const float fade = static_cast<float>(couplingFadeRemaining_)
                                 / static_cast<float>(kitFadeSamples_);
                l *= fade;
                r *= fade;
                if (--couplingFadeRemaining_ == 0)
                    finishCouplingFade();
            }
            couplingReturnPeak_ = std::max({couplingReturnPeak_, std::abs(l), std::abs(r)});
            outL[s] += l;
            outR[s] += r;
            // T4.6: the idle hold, per rendered sample. A kit-switch fade
            // always runs to its end (and its flush restarts the hold).
            if (countIdle && couplingFadeRemaining_ == 0)
            {
                if (couplingIdleSamples_ < couplingIdleHoldSamples_)
                    ++couplingIdleSamples_;
                if (couplingIdleSamples_ >= couplingIdleHoldSamples_
                    && couplingLimiter_.envelope() <= CouplingEnergyLimiter::kThreshold)
                {
                    couplingDelay_.reset();
                    couplingDelayR_.reset();
                    couplingLimiter_.reset();
                    break;
                }
            }
        }
    }
    else if (receivers_.isBypassed() && couplingFadeRemaining_ == 0
             && (receivers_.isRinging() || couplingLimiter_.envelope() > 0.0f))
    {
        // T4.1: Global Coupling reached 0 while receivers still rang.
        // Bypassed receivers are not processed, so their state would
        // wait and replay when coupling is turned back on: flush it once
        // (receivers, air-path delays, energy envelope).
        resetCouplingState();
    }
    // T4.6: the receivers' wire-noise clock counts every sample of the call.
    if (!receiversRan)
        receivers_.advanceClock(len);

    // ============================================================
    // T2.2 (MB-010, MB-154): the main bus NaN rail, one check per slice,
    // before the limiter. The voice rail (DrumVoice::processBlock) cleans
    // each voice; this catches what reaches the bus another way (the
    // coupling return). A NaN or Inf anywhere makes the sum non-finite:
    // silence the slice and flush the limiter and the coupling state
    // (engine, delay, energy envelope), so neither the -20 dBFS coupling
    // cap nor the bus stays latched. Every reset is allocation-free.
    // ============================================================
    {
        float busSum = 0.0f;
        for (int32 s = 0; s < len; ++s)
            busSum += outL[s] + outR[s];
        if (!Krate::DSP::detail::isFinite(busSum))
        {
            std::fill(outL, outL + len, 0.0f);
            std::fill(outR, outR + len, 0.0f);
            busLimiter_.reset();
            ++busLimiterResets_;
            resetCouplingState();
        }
    }

    // ============================================================
    // Gain-staging Step 1: main-bus true-peak brickwall limiter.
    // Runs AFTER the voice sum + coupling return and BEFORE the master
    // gain, so it bounds the mix to -1 dBTP. This is what lets the
    // per-voice path drop its softClip gain stage (Step 2): the bus,
    // not each voice, guarantees the ceiling.
    // ============================================================
    busLimiter_.processBlock(outL, outR, len);
    ++busLimiterCalls_;

    // ============================================================
    // Phase 9: master output gain on the main bus only.
    // norm 0..1 -> dB -24..+12 -> linear gain. The peak meter in
    // process() observes the post-master signal so the UI level reflects
    // what the host actually receives.
    // ============================================================
    // T2.10 (MB-059): a new target (host automation, a kit load) starts a
    // 10 ms geometric ramp (equal dB per sample) from the gain applied to
    // the last sample; the ramp runs across slice and block boundaries, so
    // the curve does not depend on the host block size, and a new target
    // mid-ramp restarts from the current value. The ramp ends on the target
    // exactly. The target is read at the slice's start.
    // T2.3 (MB-091): while the old kit's voices fade out after a kit load
    // no new target is taken, so the fading tail is not raised; the ramp
    // follows the fade.
    {
        if (kitFadeRemaining_ == 0)
        {
            const float target =
                masterGainFromNorm(masterGainNorm_.load(std::memory_order_relaxed));
            if (target != masterGainTarget_)
            {
                masterGainTarget_ = target;
                if (masterGainRampSamples_ > 1 && target != masterGainApplied_)
                {
                    masterGainRatio_ = std::pow(
                        target / masterGainApplied_,
                        1.0f / static_cast<float>(masterGainRampSamples_));
                    masterGainRampRemaining_ = masterGainRampSamples_;
                }
                else
                {
                    masterGainApplied_ = target;
                    masterGainRampRemaining_ = 0;
                }
            }
        }

        int32 s = 0;
        for (; s < len && masterGainRampRemaining_ > 0; ++s)
        {
            if (--masterGainRampRemaining_ == 0)
                masterGainApplied_ = masterGainTarget_;
            else
                masterGainApplied_ *= masterGainRatio_;
            outL[s] *= masterGainApplied_;
            outR[s] *= masterGainApplied_;
        }
        if (s < len && masterGainApplied_ != 1.0f)
        {
            const float gain = masterGainApplied_;
            for (; s < len; ++s)
            {
                outL[s] *= gain;
                outR[s] *= gain;
            }
        }
    }

    // T2.3 (MB-054, MB-091): a coupling fade the loop above did not render
    // (the engine went bypassed under automation) has nothing audible left:
    // end it now.
    if (couplingFadeRemaining_ > 0 && receivers_.isBypassed())
        finishCouplingFade();
    advanceKitFade(len);
    kitCutBase_ = offset + n;  // T4.8: the countdowns now count from the next slice
}

// T2.3 (MB-054, MB-091), region process:kit-fade: the kit-fade and
// limiter-reset countdowns over n more samples (a slice, or a call that
// rendered none).
// Once the old kit's voices and coupling tail have faded, clear the bus
// limiter's gain reduction so the new kit's first hit is not ducked by
// the old kit's last one. Only when nothing sounds: resetting the gain
// under a sounding voice (one struck during the fade) would step it, and
// that voice keeps the limiter's normal release instead.
// T4.26: the limiter's look-ahead delay still holds the last
// reportedLatency_ samples of the fade, so the reset waits until they have
// left it; resetting at once would cut them (a step at the fade's end).
// Block-rate T4.8 (BR-084): the countdowns are cut positions of the slicer
// (nextCut), so in render a countdown reaches exactly 0 at a slice end; the
// action belongs to the next sample and runs in onCut, after that sample's
// events. A call that renders no slice may overshoot: the counter stops at 0
// and the action runs at the next rendered slice start.
void Processor::advanceKitFade(int32 n) noexcept
{
    kitTailRemaining_ = std::max(0, kitTailRemaining_ - n);
    if (kitFadeRemaining_ > 0)
    {
        kitFadeRemaining_ = std::max(0, kitFadeRemaining_ - n);
        if (kitFadeRemaining_ == 0)
            kitFadeEndDue_ = true;
    }
    else if (limiterResetRemaining_ > 0)
    {
        limiterResetRemaining_ = std::max(0, limiterResetRemaining_ - n);
    }
}

// T4.8: the next kit-fade cut, as a call offset. A due action is at the slice
// start the counters count from; a running countdown ends that many samples on.
std::size_t Processor::nextCut(std::size_t from) const noexcept
{
    std::size_t cut = std::numeric_limits<std::size_t>::max();
    if (kitFadeEndDue_ || limiterResetRemaining_ == 0)
        cut = kitCutBase_;
    else if (kitFadeRemaining_ > 0)
        cut = kitCutBase_ + static_cast<std::size_t>(kitFadeRemaining_);
    else if (limiterResetRemaining_ > 0)
        cut = kitCutBase_ + static_cast<std::size_t>(limiterResetRemaining_);
    return std::max(from, cut);
}

// T4.8: at the sample where a countdown reached 0. "Nothing sounds" is read
// after the events of this sample, so a note at exactly this sample counts as
// sounding at every block size. The fade ended exactly here, so the reset
// waits the whole look-ahead; the master-gain stage of the slice starting here
// takes the new target at its first sample.
void Processor::onCut(std::size_t /*offset*/) noexcept
{
    const bool silent = couplingFadeRemaining_ == 0 && !voicePool_.isAnyVoiceActive();
    if (limiterResetRemaining_ == 0)
    {
        limiterResetRemaining_ = -1;
        if (silent)
        {
            busLimiter_.reset();
            ++busLimiterResets_;
        }
    }
    if (kitFadeEndDue_)
    {
        kitFadeEndDue_ = false;
        if (silent)
        {
            const int flush = static_cast<int>(busLimiter_.lookaheadSamples());
            if (flush <= 0)
            {
                busLimiter_.reset();
                ++busLimiterResets_;
            }
            else
                limiterResetRemaining_ = flush;
        }
    }
}

// Apply the queued editor audition events ("AuditionPad" / "AuditionPadOff",
// T2.4, MB-006, MB-055) in order, from the audio thread. Every event applies
// at the block start, so a pad-up right behind its own pad-down would release
// the voice before its first sample (the amp envelope would release from 0
// and the click would be silent): such a pad-up, and everything queued after
// it, waits for the next call. Requests posted while the host was not
// processing are dropped (discardAudition_).
void Processor::consumePendingAudition()
{
    std::uint32_t word = 0;
    if (discardAudition_.exchange(false, std::memory_order_acq_rel))
    {
        while (auditionQueue_.peek(word))
            auditionQueue_.pop();
        return;
    }

    std::uint32_t padsStarted = 0;  // bit p: pad p's pad-down applied in this call
    while (auditionQueue_.peek(word))
    {
        const int midi  = static_cast<int>(word & 0x7Fu);
        const int velByte = static_cast<int>((word >> 7) & 0x7Fu);
        if ((word & 0x4000u) == 0u || midi < 36 || midi > 67)
        {
            auditionQueue_.pop();
            continue;
        }
        const std::uint32_t padBit = 1u << static_cast<unsigned>(midi - 36);
        if (velByte == 0)
        {
            if ((padsStarted & padBit) != 0u)
                return;  // the pad-up of a click shorter than this block: next call
            voicePool_.noteOff(static_cast<std::uint8_t>(midi));
        }
        else
        {
            const float velNorm = static_cast<float>(velByte) / 127.0f;
            voicePool_.noteOn(static_cast<std::uint8_t>(midi), velNorm);
            padsStarted |= padBit;
        }
        auditionQueue_.pop();
    }
}

// One MIDI event: note-on/note-off on any MIDI note in [36, 67]; a note-on
// with velocity <= 0 is a note-off.
void Processor::applyNoteEvent(const Event& event)
{
    switch (event.type)
    {
    case Event::kNoteOnEvent:
    {
        const int16 pitch = event.noteOn.pitch;
        if (pitch < 36 || pitch > 67)
            break;
        if (event.noteOn.velocity <= 0.0f)
        {
            voicePool_.noteOff(static_cast<std::uint8_t>(pitch));
            break;
        }
        voicePool_.noteOn(static_cast<std::uint8_t>(pitch),
                          event.noteOn.velocity);
        break;
    }
    case Event::kNoteOffEvent:
    {
        const int16 pitch = event.noteOff.pitch;
        if (pitch < 36 || pitch > 67)
            break;
        voicePool_.noteOff(static_cast<std::uint8_t>(pitch));
        break;
    }
    default:
        break;
    }
}

tresult PLUGIN_API Processor::process(ProcessData& data)
{
    // Flush denormals for this block. Modal/waveguide resonator tails and the
    // coupling delay decay into denormal range, where x86 traps cost hundreds
    // of cycles per operation.
    //
    // Must be set HERE and not in setupProcessing(): MXCSR is per-thread state,
    // and hosts call setupProcessing() on the main thread while process() runs
    // on a dedicated audio thread (some rotate plugins across a render pool).
    // The guard restores the host's FP environment on scope exit.
    const Krate::DSP::ScopedDenormalMode denormalGuard;

    // T045: start CPU-usage timer (steady_clock::now is lock-free and
    // allocation-free on all supported platforms).
    const auto cpuT0 = std::chrono::steady_clock::now();

    // MB-001: a kit or pad preset the message thread parsed lands here, before
    // this block's parameter changes, so they apply on top of the new kit.
    consumePendingLoad();

    // T3.12 (BR-134): the main bus through the shared guard (process_bus.h):
    // outputs, channel buffers, two channels and both pointers present. With
    // no usable main bus the slicer still delivers the call's parameters and
    // events and renders nothing.
    const Krate::Plugins::StereoOut mainOut = Krate::Plugins::resolveMainOut(data);
    const bool hasMainOut = mainOut.valid;
    float* const outL = mainOut.left;
    float* const outR = mainOut.right;

    // FR-044 / FR-048: auxiliary bus buffer pointers from data.outputs[1..N]
    int numOutputBuses = 0;
    std::array<float*, kMaxOutputBuses> auxLPtrs{};
    std::array<float*, kMaxOutputBuses> auxRPtrs{};

    if (hasMainOut && data.numSamples > 0)
    {
        numOutputBuses = std::min(static_cast<int>(data.numOutputs), kMaxOutputBuses);

        for (int b = 1; b < numOutputBuses; ++b)
        {
            if (data.outputs[b].channelBuffers32 != nullptr)
            {
                auxLPtrs[static_cast<std::size_t>(b)] =
                    data.outputs[b].channelBuffers32[0];
                auxRPtrs[static_cast<std::size_t>(b)] =
                    data.outputs[b].channelBuffers32[1];

                // Zero aux buffers once per block (host may not guarantee
                // zeroed); the voice segments below accumulate into them.
                if (auxLPtrs[static_cast<std::size_t>(b)] != nullptr)
                    std::memset(auxLPtrs[static_cast<std::size_t>(b)], 0,
                                static_cast<std::size_t>(data.numSamples) * sizeof(float));
                if (auxRPtrs[static_cast<std::size_t>(b)] != nullptr)
                    std::memset(auxRPtrs[static_cast<std::size_t>(b)], 0,
                                static_cast<std::size_t>(data.numSamples) * sizeof(float));
            }
        }
    }

    // An audition request (IMessage "AuditionPad") starts at sample 0.
    if (data.numSamples > 0)
        consumePendingAudition();

    // T3.12 / T3.14: the shared slicer (block_slicer.h) delivers the call's
    // parameters (Discrete steps at their offsets, Continuous values at the
    // reference-cell ticks, policyOf) and renders the voices (render) in
    // slices cut there and at the event offsets, each event applied (onEvent)
    // at its own sample after the values of that sample: T1.14 (MB-051). The
    // cursor sorts the list by offset (BR-037); offsets are clamped into the
    // block. T1.14 (MB-089): a zero-sample call is the host's parameter flush
    // (ivstaudioprocessor.h, ProcessData::numSamples): its steps and its
    // events apply at once, in list order, its Continuous values wait for the
    // next tick (getState saves them), and nothing renders.
    callOutL_ = outL;
    callOutR_ = outR;
    callNumOutputBuses_ = numOutputBuses;
    callAuxL_ = auxLPtrs;
    callAuxR_ = auxRPtrs;
    kitCutBase_ = 0;  // T4.8: the kit-fade countdowns count from this call's first slice
    slicer_->run(data, *this);

    // The zero-sample call: the audition queue after the events, as before;
    // no render, meters or CPU timing.
    if (data.numSamples <= 0)
    {
        consumePendingAudition();
        if (padsDirty_)
            publishPadConfigs();
        return kResultOk;
    }

    // T3.13: render() ran the post-voice stage for every slice (aux delay,
    // coupling, NaN rail, bus limiter, master gain, kit-fade countdowns).
    // What is published once per call stays here: the silence flags from
    // the whole block, the pad glow, the meters and the pad configs.
    if (hasMainOut)
    {
        if (numOutputBuses > 1)
        {
            // Set silence flags for aux buses
            for (int b = 1; b < numOutputBuses; ++b)
            {
                bool auxSilent = true;
                if (auxLPtrs[static_cast<std::size_t>(b)] != nullptr)
                {
                    for (int32 s = 0; s < data.numSamples; ++s)
                    {
                        if (auxLPtrs[static_cast<std::size_t>(b)][s] != 0.0f ||
                            auxRPtrs[static_cast<std::size_t>(b)][s] != 0.0f)
                        {
                            auxSilent = false;
                            break;
                        }
                    }
                }
                data.outputs[b].silenceFlags = auxSilent ? 3ULL : 0ULL;
            }
        }

        // T2.26 (MB-064, MB-182): the main bus is flagged silent from what it
        // holds, not from whether coupling is enabled. With no voice and no
        // coupling resonator active, a block whose every sample is below
        // -140 dBFS is zeroed and flagged; otherwise the flag is cleared.
        // T3.13: "no voice and no resonator active" as the last slice found it
        // after its voices (lastSliceIdle_, set in render).
        bool mainSilent = false;
        if (lastSliceIdle_)
        {
            constexpr float kSilenceThreshold = 1e-7f;  // -140 dBFS
            mainSilent = true;
            for (int32 s = 0; s < data.numSamples; ++s)
            {
                if (std::abs(outL[s]) >= kSilenceThreshold
                    || std::abs(outR[s]) >= kSilenceThreshold)
                {
                    mainSilent = false;
                    break;
                }
            }
            if (mainSilent)
            {
                std::fill(outL, outL + data.numSamples, 0.0f);
                std::fill(outR, outR + data.numSamples, 0.0f);
            }
        }
        data.outputs[0].silenceFlags = mainSilent ? 3ULL : 0ULL;
    }

    // A call that rendered no slice (no usable main bus): a coupling fade has
    // nothing audible left and ends now (T2.3, MB-054, MB-091), and the
    // kit-fade countdowns still run, so a fade ends while the host feeds no
    // output.
    if (!hasMainOut)
    {
        if (couplingFadeRemaining_ > 0)
            finishCouplingFade();
        advanceKitFade(data.numSamples);
    }

    // ============================================================
    // Phase 6 (T043): publish per-pad glow amplitudes.
    // Walk both main and shadow voice slots, take the max currentLevel per
    // pad, and publish. Pads with no active voice are published as 0.0 so
    // the UI can decay its own smoothing.
    // ============================================================
    {
        std::array<float, kNumPads> padAmp{};
        padAmp.fill(0.0f);
        for (int slot = 0; slot < kMaxVoices; ++slot)
        {
            const auto& m = voicePool_.voiceMeta(slot);
            if (m.state != VoiceSlotState::Free)
            {
                const int padIdx = static_cast<int>(m.originatingNote)
                                 - static_cast<int>(kFirstDrumNote);
                if (padIdx >= 0 && padIdx < kNumPads)
                {
                    const float lvl = m.currentLevel * m.fastReleaseGain;
                    padAmp[static_cast<std::size_t>(padIdx)] =
                        std::max(padAmp[static_cast<std::size_t>(padIdx)], lvl);
                }
            }
            const auto& rm = voicePool_.releasingMeta(slot);
            if (rm.state != VoiceSlotState::Free)
            {
                const int padIdx = static_cast<int>(rm.originatingNote)
                                 - static_cast<int>(kFirstDrumNote);
                if (padIdx >= 0 && padIdx < kNumPads)
                {
                    const float lvl = rm.currentLevel * rm.fastReleaseGain;
                    padAmp[static_cast<std::size_t>(padIdx)] =
                        std::max(padAmp[static_cast<std::size_t>(padIdx)], lvl);
                }
            }
        }
        for (int pad = 0; pad < kNumPads; ++pad)
            padGlowPublisher_.publish(pad, padAmp[static_cast<std::size_t>(pad)]);
    }

    // ============================================================
    // Phase 6 (T045): publish MetersBlock via DataExchangeHandler.
    // Peak L/R since the last sent block, active voice count, CPU permille,
    // pad glow, output-bus activation.
    // ============================================================
    if (dataExchangeHandler_ && hasMainOut)
    {
        float peakL = 0.0f;
        float peakR = 0.0f;
        for (int32 s = 0; s < data.numSamples; ++s)
        {
            const float aL = std::abs(outL[s]);
            const float aR = std::abs(outR[s]);
            peakL = std::max(peakL, aL);
            peakR = std::max(peakR, aR);
        }

        // T045: compute CPU usage (per-mille of the block budget) using a
        // simple EWMA smoother so brief spikes do not dominate the meter.
        // blockBudget = numSamples / sampleRate (in seconds).
        std::uint16_t cpuPermille = 0;
        if (sampleRate_ > 0.0 && data.numSamples > 0)
        {
            const auto cpuT1 = std::chrono::steady_clock::now();
            const double elapsedSec =
                std::chrono::duration<double>(cpuT1 - cpuT0).count();
            const double blockBudgetSec =
                static_cast<double>(data.numSamples) / sampleRate_;
            const double ratio =
                blockBudgetSec > 0.0 ? (elapsedSec / blockBudgetSec) : 0.0;
            const float instantaneousPermille =
                static_cast<float>(std::clamp(ratio * 1000.0, 0.0, 65535.0));
            // EWMA: alpha = 0.1 smooths ~10 blocks; cheap and audio-safe.
            constexpr float kEwmaAlpha = 0.1f;
            cpuPermilleEwma_ =
                cpuPermilleEwma_ + kEwmaAlpha
                * (instantaneousPermille - cpuPermilleEwma_);
            cpuPermille = static_cast<std::uint16_t>(
                std::clamp(cpuPermilleEwma_ + 0.5f, 0.0f, 65535.0f));
        }

        // T2.31 (MB-065): fold this block's peaks and the glow snapshot into
        // the accumulators, so a block the queue cannot take (it holds only a
        // few blocks between UI drains) still reaches the meter in the next
        // block that is sent.
        metersPeakAccL_ = std::max(metersPeakAccL_, peakL);
        metersPeakAccR_ = std::max(metersPeakAccR_, peakR);
        std::array<std::uint8_t, kNumPads> buckets{};
        padGlowPublisher_.snapshot(buckets);
        for (std::size_t p = 0; p < buckets.size(); ++p)
            metersGlowAcc_[p] = std::max(metersGlowAcc_[p], buckets[p]);

        auto block = dataExchangeHandler_->getCurrentOrNewBlock();
        if (block.blockID != Steinberg::Vst::InvalidDataExchangeBlockID
            && block.data != nullptr
            && block.size >= sizeof(MetersBlock))
        {
            MetersBlock mb;
            mb.peakL        = metersPeakAccL_;
            mb.peakR        = metersPeakAccR_;
            mb.activeVoices = static_cast<std::uint16_t>(
                                  voicePool_.getActiveVoiceCount());
            mb.cpuPermille  = cpuPermille;

            // The folded glow buckets travel in the block so the
            // controller-side UI can mirror per-pad amplitude across the
            // separate-component boundary.
            static_assert(sizeof(mb.padGlowBuckets) == sizeof(metersGlowAcc_),
                          "MetersBlock glow bucket size must match kNumPads");
            std::memcpy(mb.padGlowBuckets, metersGlowAcc_.data(), sizeof(metersGlowAcc_));

            // T2.31 (MB-100): the host activates buses on the processor only;
            // the controller learns them from this mask.
            static_assert(kMaxOutputBuses <= 16, "busActiveMask is 16 bits wide");
            std::uint16_t busMask = 0;
            for (std::size_t b = 0; b < busActive_.size(); ++b)
            {
                if (busActive_[b])
                    busMask = static_cast<std::uint16_t>(busMask | (1u << b));
            }
            mb.busActiveMask = static_cast<std::uint16_t>(busMask | 1u);

            std::memcpy(block.data, &mb, sizeof(MetersBlock));
            if (dataExchangeHandler_->sendCurrentBlock())
            {
                metersPeakAccL_ = 0.0f;
                metersPeakAccR_ = 0.0f;
                metersGlowAcc_.fill(0);
            }
        }
    }

    // MB-001: getState reads the pad configs from this published copy, never
    // the live ones this thread writes.
    if (padsDirty_)
        publishPadConfigs();

    return kResultOk;
}

// State layout and the versions read: state/state_codec.h.

// ==============================================================================
// Preset-load hand-off (MB-001)
// ==============================================================================
// setState and the kit- and pad-preset loads (notify) run on the
// host's message thread while process() may run on the audio thread, so none
// of them writes the voice pool, the pad configs, the allocator or the
// coupling engine.
//
// - pendingLoad_ (PendingLoad, allocated once in the constructor) holds the
//   parsed load: a kit and/or one pad preset per pad. Only the thread that
//   moved pendingSlot_ to kSlotWriting (a host-thread call) writes or reads
//   it; only the thread that moved it to kSlotApplying (process() on the audio
//   thread, or a lifecycle call while processing is stopped) applies it.
// - pendingSlot_ hands it over:
//     Idle/Ready -> Writing   host thread, CAS, acquire
//     Writing    -> Ready     host thread, store, release (publishes the load)
//     Ready      -> Applying  consumer, CAS, acquire
//     Applying   -> Idle      consumer, store, release
//   The audio thread never waits: a slot held for Writing is applied a block
//   later. The host thread yields while a slot is Applying.
// - A kit replaces a kit and every pad preset not yet applied; a pad preset
//   keeps a pending kit, which applies first.
// - While processing is not active (active_ false) the load applies at once on
//   its own thread. setState, the load messages, setActive, setupProcessing
//   and getState hold lifecycleMutex_ (process() never does).
// - getState reads the pad configs from a copy the writer publishes after
//   every block that changed one (triple buffer, never the live configs), and
//   returns a load that is still pending as if it were applied.
// ==============================================================================

int Processor::acquireLoadSlot() noexcept
{
    for (;;)
    {
        int slot = pendingSlot_.load(std::memory_order_acquire);
        if ((slot == kSlotIdle || slot == kSlotReady) &&
            pendingSlot_.compare_exchange_weak(slot, kSlotWriting,
                                               std::memory_order_acquire,
                                               std::memory_order_relaxed))
            return slot;
        std::this_thread::yield();  // being applied: wait for it
    }
}

template <typename Fill>
void Processor::publishLoad(const Fill& fill)
{
    const std::scoped_lock lifecycle(lifecycleMutex_);
    (void)acquireLoadSlot();
    fill(*pendingLoad_);
    // T3.14 (design 2.3): a host value still waiting for its cell tick never
    // overwrites the state loaded after it; the slicer drops the pending
    // values at its next call. Raised before the slot reads Ready, so the call
    // that applies this load has the request too.
    slicer_->requestStateLoaded();
    pendingSlot_.store(kSlotReady, std::memory_order_release);

    // Processing is stopped: no audio thread can exist, apply it now.
    if (!active_.load(std::memory_order_acquire))
        consumePendingLoad();
}

void Processor::consumePendingLoad() noexcept
{
    int expected = kSlotReady;
    if (!pendingSlot_.compare_exchange_strong(expected, kSlotApplying,
                                              std::memory_order_acquire,
                                              std::memory_order_relaxed))
        return;  // nothing published, or a host-thread call holds the slot

    PendingLoad& load = *pendingLoad_;
    if (load.hasKit)
    {
        // FR-052: a kit-preset browser load keeps the selected pad.
        if (load.keepSelectedPad)
            load.kit.selectedPadIndex = selectedPadIndex_.load();
        applyKitSnapshot(load.kit);
    }
    for (int pad = 0; pad < kNumPads; ++pad)
    {
        if (load.hasPadPreset[static_cast<std::size_t>(pad)])
            applyPadPresetSnapshot(pad, load.padPresets[static_cast<std::size_t>(pad)]);
    }
    load.hasKit = false;
    load.keepSelectedPad = false;
    load.hasPadPreset.fill(false);

    // Publish before the slot reads Idle, so a getState that sees Idle sees
    // the loaded pads together with the loaded globals.
    publishPadConfigs();
    pendingSlot_.store(kSlotIdle, std::memory_order_release);
}

void Processor::publishPadConfigs() noexcept
{
    auto& copies = *padCopies_;
    copies[padCopyBack_] = voicePool_.padConfigsArray();
    padCopyBack_ = static_cast<std::uint8_t>(
        padCopyMiddle_.exchange(static_cast<std::uint8_t>(padCopyBack_ | kPadCopyFresh),
                                std::memory_order_acq_rel) & kPadCopyIndexMask);
    padsDirty_ = false;
}

const std::array<PadConfig, kNumPads>& Processor::latestPublishedPadConfigs() noexcept
{
    if ((padCopyMiddle_.load(std::memory_order_acquire) & kPadCopyFresh) != 0u)
    {
        padCopyFront_ = static_cast<std::uint8_t>(
            padCopyMiddle_.exchange(padCopyFront_, std::memory_order_acq_rel)
            & kPadCopyIndexMask);
    }
    return (*padCopies_)[padCopyFront_];
}

tresult PLUGIN_API Processor::getState(IBStream* state)
{
    if (!state)
        return kResultFalse;
    return State::writeKitBlob(state, snapshotForSave());
}

State::KitSnapshot Processor::snapshotForSave()
{
    // A load, setActive or setupProcessing on another thread finishes first;
    // process() never waits.
    const std::scoped_lock lifecycle(lifecycleMutex_);

    // Hold a load the audio thread has not applied yet (it is the newest
    // state), so it cannot be applied while this reads.
    bool holdsPending = false;
    for (;;)
    {
        int slot = pendingSlot_.load(std::memory_order_acquire);
        if (slot == kSlotIdle)
            break;
        if (slot == kSlotReady &&
            pendingSlot_.compare_exchange_weak(slot, kSlotWriting,
                                               std::memory_order_acquire,
                                               std::memory_order_relaxed))
        {
            holdsPending = true;
            break;
        }
        if (slot != kSlotReady)
            std::this_thread::yield();  // being applied: wait for it
    }

    // Build a KitSnapshot from the current processor state and delegate to
    // the shared codec. Session-scoped fields (uiMode) are NOT emitted from
    // the processor path -- the controller resets them to defaults before
    // setComponentState is consumed. hasSession=false.
    State::KitSnapshot kit;
    kit.maxPolyphony        = maxPolyphony_.load();
    kit.voiceStealingPolicy = voiceStealingPolicy_.load();
    kit.selectedPadIndex    = selectedPadIndex_.load();
    kit.globalCoupling      =
        static_cast<double>(globalCoupling_.load(std::memory_order_relaxed));
    kit.snareBuzz           =
        static_cast<double>(snareBuzz_.load(std::memory_order_relaxed));
    kit.tomResonance        =
        static_cast<double>(tomResonance_.load(std::memory_order_relaxed));
    kit.couplingDelayMs     =
        static_cast<double>(couplingDelayMs_.load(std::memory_order_relaxed));
    kit.masterGainNorm      =
        static_cast<double>(masterGainNorm_.load(std::memory_order_relaxed));

    const PendingLoad* pending = holdsPending ? pendingLoad_.get() : nullptr;
    if (pending != nullptr && pending->hasKit)
    {
        // The values applyKitSnapshot would store (the globals live in float
        // atomics).
        const auto& k = pending->kit;
        kit.maxPolyphony        = k.maxPolyphony;
        kit.voiceStealingPolicy = k.voiceStealingPolicy;
        if (!pending->keepSelectedPad)
            kit.selectedPadIndex = k.selectedPadIndex;
        kit.globalCoupling  = static_cast<double>(static_cast<float>(k.globalCoupling));
        kit.snareBuzz       = static_cast<double>(static_cast<float>(k.snareBuzz));
        kit.tomResonance    = static_cast<double>(static_cast<float>(k.tomResonance));
        kit.couplingDelayMs = static_cast<double>(static_cast<float>(k.couplingDelayMs));
        kit.masterGainNorm  = static_cast<double>(static_cast<float>(k.masterGainNorm));
    }

    const auto& pads = latestPublishedPadConfigs();
    for (int pad = 0; pad < kNumPads; ++pad)
    {
        const auto p = static_cast<std::size_t>(pad);
        if (pending == nullptr)
        {
            kit.pads[p] = State::toPadSnapshot(pads[p]);
            continue;
        }
        // The pad as the pending apply leaves it: the kit, then the pad preset.
        PadConfig cfg = pads[p];
        if (pending->hasKit)
            State::applyPadSnapshot(pending->kit.pads[p], cfg);
        if (pending->hasPadPreset[p])
            State::applyPadPresetSnapshot(pending->padPresets[p], cfg);
        kit.pads[p] = State::toPadSnapshot(cfg);
    }

    // T3.14 (design 2.3): a host value the slicer holds for its cell tick is
    // the newest value of its parameter: saved as it will be stored. A load
    // still pending wins over it (the slicer drops it, publishLoad).
    if (!holdsPending)
    {
        slicer_->readPending([&kit](ParamID id, double normalized) {
            layPendingValue(kit, id, normalized);
        });
    }

    if (holdsPending)
        pendingSlot_.store(kSlotReady, std::memory_order_release);

    // T4.36: a pad whose Body Trim still waits for the host rate (a state
    // loaded before setupProcessing) is saved with the trim measured at the
    // current rate, so a save in between keeps the migration. The pending
    // migration itself still resolves at the host rate.
    if (trimMigration_->mask != 0)
    {
        State::BodyTrimMigration migration(sampleRate_);
        for (int pad = 0; pad < kNumPads; ++pad)
        {
            const auto p = static_cast<std::size_t>(pad);
            if ((trimMigration_->mask & (1u << p)) != 0u)
                kit.pads[p].sound[State::kBodyTrimSoundSlot] =
                    migration.trimNormFor(trimMigration_->played[p]);
        }
    }

    kit.hasSession = false;
    return kit;
}

tresult Processor::writeSubPreset(Steinberg::int64 kind, Steinberg::int64 arg, IBStream* out)
{
    if (out == nullptr)
        return kResultFalse;
    if (kind == kKitPresetKind)
    {
        // A kit preset is the kit getState saves, plus the session-scoped UI
        // mode only kit presets persist (FR-030 / FR-072).
        State::KitSnapshot kit = snapshotForSave();
        kit.hasSession = true;
        kit.uiMode = arg >= 1 ? 1 : 0;
        return State::writeKitBlob(out, kit);
    }
    if (kind == kPadPresetKind)
    {
        if (arg < 0 || arg >= kNumPads)
            return kResultFalse;
        // The pad's sound slice of the kit getState saves (no choke, bus,
        // coupling or macros; enable and pan are written but ignored on load,
        // FR-061).
        const State::KitSnapshot kit = snapshotForSave();
        const auto& pad = kit.pads[static_cast<std::size_t>(arg)];
        State::PadPresetSnapshot preset;
        preset.exciterType = pad.exciterType;
        preset.bodyModel   = pad.bodyModel;
        std::copy_n(pad.sound.begin(), preset.sound.size(), preset.sound.begin());
        return State::writePadPresetBlob(out, preset);
    }
    return kNotImplemented;
}

tresult PLUGIN_API Processor::setState(IBStream* state)
{
    if (!state)
        return kResultFalse;

    State::KitSnapshot kit;
    if (State::readComponentState(state, kit) != kResultOk)
        return kResultFalse;

    // A host load carries its selected pad. A kit replaces any pad preset not
    // yet applied. T4.36: its Body Trims are migrated (or left pending) under
    // the lifecycle lock, where the host rate is known for certain.
    BodyTrimReport report;
    publishLoad([this, &kit, &report](PendingLoad& load) {
        report = migrateKitBodyTrims(kit);
        load.hasKit = true;
        load.kit = kit;
        load.keepSelectedPad = false;
        load.hasPadPreset.fill(false);
    });
    sendBodyTrimReport(report);
    return kResultOk;
}

Processor::BodyTrimReport Processor::migrateKitBodyTrims(State::KitSnapshot& kit)
{
    auto& pending = *trimMigration_;
    pending.mask = 0;  // a kit replaces every pad
    BodyTrimReport report;
    if (!kit.savedBeforeCeiling)
        return report;

    for (int pad = 0; pad < kNumPads; ++pad)
    {
        const auto p = static_cast<std::size_t>(pad);
        pending.played[p] = State::bodyTrimMigrationConfig(kit.pads[p]);
    }
    report.key = State::bodyTrimMigrationKey(kit);
    if (!rateKnown_)
    {
        pending.mask = 0xFFFFFFFFu;
        pending.key = report.key;
        return report;  // resolved by setupProcessing
    }

    State::BodyTrimMigration migration(sampleRate_);
    for (int pad = 0; pad < kNumPads; ++pad)
    {
        const auto p = static_cast<std::size_t>(pad);
        // The value the pad config will hold (float).
        report.trims[p] = static_cast<double>(
            static_cast<float>(migration.trimNormFor(pending.played[p])));
        kit.pads[p].sound[State::kBodyTrimSoundSlot] = report.trims[p];
    }
    report.mask = 0xFFFFFFFFu;
    return report;
}

Processor::BodyTrimReport Processor::migratePadPresetBodyTrim(int pad, State::PadPresetSnapshot& preset)
{
    auto& pending = *trimMigration_;
    const auto p = static_cast<std::size_t>(pad);
    const std::uint32_t bit = 1u << p;
    pending.mask &= ~bit;  // the preset replaces the pad's sound
    BodyTrimReport report;
    if (!preset.savedBeforeCeiling)
        return report;

    pending.played[p] = State::bodyTrimMigrationConfig(preset);
    report.key = State::bodyTrimMigrationKey(preset);
    if (!rateKnown_)
    {
        pending.mask |= bit;
        pending.key = report.key;
        return report;  // resolved by setupProcessing
    }

    State::BodyTrimMigration migration(sampleRate_);
    report.trims[p] = static_cast<double>(
        static_cast<float>(migration.trimNormFor(pending.played[p])));
    preset.sound[State::kBodyTrimSoundSlot] = report.trims[p];
    report.mask = bit;
    return report;
}

Processor::BodyTrimReport Processor::resolvePendingBodyTrims()
{
    auto& pending = *trimMigration_;
    BodyTrimReport report;
    if (pending.mask == 0)
        return report;

    State::BodyTrimMigration migration(sampleRate_);
    for (int pad = 0; pad < kNumPads; ++pad)
    {
        const auto p = static_cast<std::size_t>(pad);
        if ((pending.mask & (1u << p)) == 0u)
            continue;
        const auto trim = static_cast<float>(migration.trimNormFor(pending.played[p]));
        voicePool_.padConfigMut(pad).bodyTrim = trim;
        report.trims[p] = static_cast<double>(trim);
    }
    report.key = pending.key;
    report.mask = pending.mask;
    pending.mask = 0;  // a later rate change does not re-migrate
    publishPadConfigs();
    return report;
}

void Processor::sendBodyTrimReport(const BodyTrimReport& report)
{
    if (report.mask == 0)
        return;
    if (auto msg = Steinberg::owned(allocateMessage()))
    {
        msg->setMessageID("BodyTrimMigrated");
        if (auto* attrs = msg->getAttributes())
        {
            attrs->setInt("key", static_cast<Steinberg::int64>(report.key));
            attrs->setInt("mask", static_cast<Steinberg::int64>(report.mask));
            attrs->setBinary("trims", report.trims.data(),
                             static_cast<Steinberg::uint32>(sizeof(double) * report.trims.size()));
            sendMessage(msg);
        }
    }
}

void Processor::applyKitSnapshot(const State::KitSnapshot& kit)
{
    // T2.3 (MB-054, MB-091): what sounds at the switch fades instead of
    // being cut. Read before the voices move to their fades.
    const bool couplingRings = !receivers_.isBypassed() && receivers_.isRinging();
    const bool sounding = voicePool_.isAnyVoiceActive() || couplingRings;
    if (sounding)
        kitTailRemaining_ = kitFadeSamples_ + static_cast<int>(busLimiter_.lookaheadSamples());

    // Every sounding voice fades out linearly over the 5 ms fast-release time
    // (VoicePool::fadeOutAllVoicesForKitSwitch, through the steal / choke
    // shadow slots) and every voice left in a main role is wiped, so the prior
    // kit's residual audio state (envelopes, modal banks, filters) can't
    // bleed into the new kit's first hits -- the "panic" that resolved the
    // user-reported tonal beep after kit switch + rapid hits, without the
    // click of cutting ringing voices. Per-pad params are re-applied by the
    // next noteOn.
    voicePool_.fadeOutAllVoicesForKitSwitch();
    kitFadeRemaining_ = kitFadeSamples_;

    installKit(kit);

    // Flush the coupling receivers BEFORE installing the new kit's coupling
    // amount: the prior kit's receivers still ring with the prior kit's
    // modes, and a new kit with a smaller (or zero) Global Coupling would
    // leave that tail ringing un-driven (the user's "infinite ring",
    // test_kit_switch_infinite_ring.cpp test 3). installKit marked every
    // receiver for re-tuning to the new kit (recomputeCouplingMatrix).
    //
    // The reset must come BEFORE the amount is applied; otherwise the
    // smoother target would be wiped by the reset. resetCouplingState() does
    // both, in that order, with the kit's Global Coupling stored first
    // (installKit).
    //
    // T2.3 (MB-054): while the prior kit's resonators ring, the flush waits
    // for a 5 ms linear fade of the coupling return (process()); its end runs
    // resetCouplingState() with the new kit's amount (finishCouplingFade). A
    // fade already in flight keeps going and ends with the newest amount.
    if (couplingRings && kitFadeSamples_ > 0)
    {
        if (couplingFadeRemaining_ == 0)
            couplingFadeRemaining_ = kitFadeSamples_;
    }
    else if (couplingFadeRemaining_ == 0)
    {
        resetCouplingState();
    }

    // Phase 9: master gain. process() ramps to it; with nothing sounding, and
    // the tail of an earlier load's fade out of the limiter's look-ahead,
    // there is nothing to step, and the new gain applies at once.
    if (kitTailRemaining_ == 0)
        snapMasterGain(masterGainFromNorm(static_cast<float>(kit.masterGainNorm)));
}

void Processor::snapMasterGain(float gain) noexcept
{
    masterGainApplied_ = gain;
    masterGainTarget_ = gain;
    masterGainRatio_ = 1.0f;
    masterGainRampRemaining_ = 0;
}

void Processor::installKit(const State::KitSnapshot& kit)
{
    // Polyphony / stealing.
    maxPolyphony_.store(kit.maxPolyphony);
    voiceStealingPolicy_.store(kit.voiceStealingPolicy);
    voicePool_.setMaxPolyphony(kit.maxPolyphony);
    voicePool_.setVoiceStealingPolicy(
        static_cast<VoiceStealingPolicy>(kit.voiceStealingPolicy));

    // Per-pad configs.
    for (int pad = 0; pad < kNumPads; ++pad)
    {
        State::applyPadSnapshot(
            kit.pads[static_cast<std::size_t>(pad)],
            voicePool_.padConfigMut(pad));
    }

    // Sync choke group table from padConfigs.
    for (int pad = 0; pad < kNumPads; ++pad)
        voicePool_.setPadChokeGroup(pad, voicePool_.padConfig(pad).chokeGroup);

    selectedPadIndex_ = kit.selectedPadIndex;

    // Globals. The coupling engine takes Global Coupling when applyKitSnapshot
    // (or setupProcessing / setActive) resets it.
    globalCoupling_.store(static_cast<float>(kit.globalCoupling), std::memory_order_relaxed);
    snareBuzz_.store(static_cast<float>(kit.snareBuzz), std::memory_order_relaxed);
    tomResonance_.store(static_cast<float>(kit.tomResonance), std::memory_order_relaxed);
    couplingDelayMs_.store(static_cast<float>(kit.couplingDelayMs), std::memory_order_relaxed);
    masterGainNorm_.store(static_cast<float>(kit.masterGainNorm),
                          std::memory_order_relaxed);

    // Refresh categories and recompute the coupling matrix.
    for (int i = 0; i < kNumPads; ++i)
        padCategories_[static_cast<size_t>(i)] = effectivePadCategory(i);
    recomputeCouplingMatrix();
}

void Processor::resetCouplingState() noexcept
{
    // T1.19 (MB-067, MB-115, MB-094): the stored Global Coupling is applied
    // with the flush (and at once: nothing rings to step), so coupling never
    // stays silent until the knob moves.
    receivers_.setGlobalAmount(globalCoupling_.load(std::memory_order_relaxed));
    receivers_.reset();
    couplingDelay_.reset();
    couplingDelayR_.reset();
    couplingLimiter_.reset();
    couplingIdleSamples_ = 0;  // T2.26: the idle hold starts over
    couplingFadeRemaining_ = 0;  // T2.3: a flush ends a kit-switch fade
}

void Processor::finishCouplingFade() noexcept
{
    resetCouplingState();
}

void Processor::applyPadPresetSnapshot(int pad, const State::PadPresetSnapshot& preset)
{
    auto& cfg = voicePool_.padConfigMut(pad);
    State::applyPadPresetSnapshot(preset, cfg);

    // Exciter, body and pitch-env time can change the pad's category. The pad
    // keeps its macros (FR-061); they now offset the preset's fields.
    padCategories_[static_cast<size_t>(pad)] = effectivePadCategory(pad);
    recomputeCouplingMatrix();
}

// ==============================================================================
// activateBus -- FR-045: track bus activation for multi-bus output
// ==============================================================================

tresult PLUGIN_API Processor::activateBus(MediaType type, BusDirection dir,
                                           int32 index, TBool state)
{
    auto result = AudioEffect::activateBus(type, dir, index, state);
    if (result == kResultTrue && type == kAudio && dir == kOutput)
    {
        if (index >= 0 && std::cmp_less(index, busActive_.size()))
        {
            busActive_[static_cast<std::size_t>(index)] = (state != 0);
            // FR-045: main bus (index 0) is always active
            busActive_[0] = true;
        }
    }
    return result;
}

// Audit finding 14: lock every output bus to stereo. The render path
// (process(), :713-746) reads channelBuffers32[0] and [1] unconditionally on
// every bus, so the base AudioEffect::setBusArrangements default (which accepts
// any host-proposed arrangement, including mono/quad) would let a non-compliant
// host trigger an out-of-bounds heap read on the audio thread. Membrum is an
// instrument: no audio inputs, 1 main + 15 aux stereo outputs.
tresult PLUGIN_API Processor::setBusArrangements(
    SpeakerArrangement* /*inputs*/, int32 numIns,
    SpeakerArrangement* outputs, int32 numOuts)
{
    // No audio input buses exist; reject any input arrangement request.
    if (numIns != 0)
        return kResultFalse;

    if (numOuts < 0 || numOuts > kMaxOutputBuses)
        return kResultFalse;

    // Every proposed output bus must be stereo.
    for (int32 i = 0; i < numOuts; ++i)
    {
        if (outputs[i] != SpeakerArr::kStereo)
            return kResultFalse;
    }

    return kResultTrue;
}

tresult PLUGIN_API Processor::setupProcessing(ProcessSetup& setup)
{
    // NOTE: denormal (FTZ/DAZ) control used to live here. MXCSR is per-thread,
    // so setting it on the setup thread never reached the audio thread; it is
    // now a ScopedDenormalMode at the top of process(). Do not re-add it here.

    // MB-001: processing is stopped here; apply a load still pending.
    std::unique_lock lifecycle(lifecycleMutex_);
    consumePendingLoad();

    // T1.6: no strike-norm measurement may run while the pool is re-prepared.
    voicePool_.strikeNorm().stopWorker();

    sampleRate_ = setup.sampleRate;
    // T3.13 (BR-135): every buffer holds one slice of the constant cap
    // kVoicePoolMaxBlock, never the host's declared maximum.
    voicePool_.prepare(sampleRate_, kVoicePoolMaxBlock);
    voicePool_.setMaxPolyphony(maxPolyphony_.load());
    voicePool_.setVoiceStealingPolicy(
        static_cast<VoiceStealingPolicy>(voiceStealingPolicy_.load()));

    // T4.1: prepare the coupling receivers, their block scratch and the 2 ms
    // air-path delays; every receiver is re-tuned at this rate. T3.12
    // (BR-135): the scratch holds kVoicePoolMaxBlock, a constant, whatever
    // maximum the host declared; render() runs the receivers per slice.
    receivers_.prepare(sampleRate_, kVoicePoolMaxBlock);
    couplingScratchL_ = std::make_unique<float[]>(static_cast<std::size_t>(kVoicePoolMaxBlock));
    couplingScratchR_ = std::make_unique<float[]>(static_cast<std::size_t>(kVoicePoolMaxBlock));
    couplingDelay_.prepare(sampleRate_, 0.002f);  // 2 ms max delay
    couplingDelayR_.prepare(sampleRate_, 0.002f);
    receiverDirtyMask_ = 0xFFFFFFFFu;
    // T2.26 (MB-015, MB-064): the energy limiter's release and the idle hold
    // of the coupling loop (2 ms maximum delay + 100 ms) at this rate.
    couplingLimiter_.prepare(sampleRate_);
    couplingIdleHoldSamples_ = static_cast<int>(std::ceil((0.002 + 0.1) * sampleRate_));
    resetCouplingState();  // MB-067 / MB-115: re-applies Global Coupling

    // T2.3: a kit-switch fade lasts the voices' fast release, plus margin.
    kitFadeSamples_ =
        static_cast<int>(std::ceil(static_cast<double>(kFastReleaseSecs) * sampleRate_)) + 2;
    kitFadeRemaining_ = 0;
    limiterResetRemaining_ = -1;
    kitTailRemaining_ = 0;

    // T2.10 (MB-059): the master gain ramp length at this rate; no ramp from a
    // stale value across a rate change.
    masterGainRampSamples_ = static_cast<int>(std::lround(kMasterGainRampSeconds * sampleRate_));
    snapMasterGain(masterGainFromNorm(masterGainNorm_.load(std::memory_order_relaxed)));

    // Gain-staging Step 1: main-bus true-peak brickwall limiter at -1 dBTP.
    // T4.26 (MB-241, user ruling 2026-11-25): 1 ms of look-ahead, so the gain
    // ramps down over the look-ahead instead of stepping on the sample that
    // needs it (a zero-look-ahead limiter pins each new rising-edge maximum to
    // the ceiling: Hamalainen, DAFx-02, 2002). The look-ahead is reported as
    // latency and the aux buses are delayed by the same amount.
    busLimiter_.setLookaheadMs(1.0);
    // T2.23 (MB-241, user ruling 2026-11-26): the true peak is read by the
    // limiter's linear-phase interpolating detector, inside the same 1 ms
    // (latency unchanged). The IIR detector under-read the inter-sample peak
    // of a dense downbeat: the gain was set by the raw sample, which then left
    // at exactly the ceiling, and the output's true peak read up to -0.88 dBTP.
    busLimiter_.setInterpolatingDetector(true);
    busLimiter_.prepare(sampleRate_, static_cast<std::size_t>(kVoicePoolMaxBlock));
    busLimiter_.setCeilingDb(-1.0f);
    reportedLatency_.store(static_cast<int>(busLimiter_.lookaheadSamples()),
                           std::memory_order_relaxed);

    auxDelayLength_ = static_cast<int>(busLimiter_.lookaheadSamples());
    auxDelay_.assign(static_cast<std::size_t>(kMaxOutputBuses) * 2u
                         * static_cast<std::size_t>(auxDelayLength_),
                     0.0f);
    resetAuxDelays();

    // T3.12: the shared slicer, with the reference cell (design 2.9) and the
    // pool's constant cap kVoicePoolMaxBlock (cut on absolute multiples; the
    // 512 reference render is never cut by it). No host maximum.
    cellClock_.prepare(Krate::DSP::ControlClock::referenceTime(512, sampleRate_));
    slicer_->prepare(sampleRate_,
                    Krate::Plugins::SliceClocks{
                        .cell = Krate::Plugins::SliceClock{.clock = &cellClock_, .slicerAdvances = true},
                        .controller = Krate::Plugins::SliceClock{},
                        .maxSlice = kVoicePoolMaxBlock});

    // T4.36 (MB-284): the host rate is known; a state loaded before it gets
    // its Body Trims now (once: a later rate change does not re-migrate), and
    // the controller is told after the lifecycle lock is released.
    rateKnown_ = true;
    const BodyTrimReport report = resolvePendingBodyTrims();

    const tresult result = AudioEffect::setupProcessing(setup);
    lifecycle.unlock();
    sendBodyTrimReport(report);
    return result;
}

uint32 PLUGIN_API Processor::getLatencySamples()
{
    return static_cast<uint32>(reportedLatency_.load(std::memory_order_relaxed));
}

void Processor::delayAuxBus(int bus, float* left, float* right, int numSamples) noexcept
{
    const int n = auxDelayLength_;
    if (n <= 0 || bus <= 0 || bus >= kMaxOutputBuses)
        return;
    const auto b = static_cast<std::size_t>(bus);
    float* lineL = auxDelay_.data() + b * 2u * static_cast<std::size_t>(n);
    float* lineR = lineL + n;
    int pos = auxDelayPos_[b];
    for (int s = 0; s < numSamples; ++s)
    {
        const float dl = lineL[pos];
        const float dr = lineR[pos];
        lineL[pos] = left[s];
        lineR[pos] = right[s];
        left[s] = dl;
        right[s] = dr;
        pos = (pos + 1 == n) ? 0 : pos + 1;
    }
    auxDelayPos_[b] = pos;
}

void Processor::resetAuxDelays() noexcept
{
    std::fill(auxDelay_.begin(), auxDelay_.end(), 0.0f);
    auxDelayPos_.fill(0);
}

tresult PLUGIN_API Processor::setActive(TBool state)
{
    // MB-001: processing is stopped on both edges; a load still pending
    // applies here. A load on another thread waits for the flag to settle.
    const std::scoped_lock lifecycle(lifecycleMutex_);
    if (!state)
        active_.store(false, std::memory_order_release);
    consumePendingLoad();

    if (state)
    {
        voicePool_.prepare(sampleRate_, kVoicePoolMaxBlock);
        // MB-094: the coupling resonators, delay and energy envelope go with
        // the voices, and the stored Global Coupling stays live.
        resetCouplingState();
        // T1.6: pads edited while processing runs are re-measured on this
        // low-priority worker, off the audio thread.
        voicePool_.strikeNorm().startWorker();
        voicePool_.setMaxPolyphony(maxPolyphony_.load());
        voicePool_.setVoiceStealingPolicy(
            static_cast<VoiceStealingPolicy>(voiceStealingPolicy_.load()));

        // Clear the bus limiter's detector + gain state so a reactivation does
        // not inherit stale gain reduction or oversampler history.
        busLimiter_.reset();
        // T4.26: the aux delay lines start empty, like the limiter's.
        resetAuxDelays();
        // T3.12: the slicer rewinds its absolute position and the cell clock
        // and holds no pending value.
        (*slicer_).reset();

        // T2.3: nothing sounds after the re-prepare above, so no fade is in
        // flight and the master gain starts at its target (no ramp).
        kitFadeRemaining_ = 0;
        limiterResetRemaining_ = -1;
        kitTailRemaining_ = 0;
        snapMasterGain(masterGainFromNorm(masterGainNorm_.load(std::memory_order_relaxed)));

        // T2.31: no peak from before this activation reaches the meter.
        metersPeakAccL_ = 0.0f;
        metersPeakAccR_ = 0.0f;
        metersGlowAcc_.fill(0);

        // Phase 6 (T045): open the DataExchange queue for MetersBlock.
        if (dataExchangeHandler_)
        {
            Steinberg::Vst::ProcessSetup setup{};
            setup.sampleRate          = sampleRate_;
            setup.maxSamplesPerBlock  = kVoicePoolMaxBlock;
            setup.processMode         = Steinberg::Vst::kRealtime;
            setup.symbolicSampleSize  = Steinberg::Vst::kSample32;
            dataExchangeHandler_->onActivate(setup);
        }

        active_.store(true, std::memory_order_release);
    }
    else
    {
        // T3.12: no process() runs; a value the slicer still holds applies now.
        slicer_->flushPending(*this);
        // T3.14: a flushed pad value is in the next getState.
        if (padsDirty_)
            publishPadConfigs();

        // T2.4: an audition request posted from here on is stale by the
        // time processing resumes; the next process() drops it.
        discardAudition_.store(true, std::memory_order_release);

        // T1.6: processing has stopped; so does the strike-norm worker.
        voicePool_.strikeNorm().stopWorker();

        // Phase 6 (T045): close the DataExchange queue cleanly.
        if (dataExchangeHandler_)
            dataExchangeHandler_->onDeactivate();

        // Reset publishers so stale values do not persist after bypass.
        padGlowPublisher_.reset();
    }
    return kResultOk;
}

tresult PLUGIN_API Processor::setProcessing(TBool state)
{
    // T2.4 (MB-055): an audition request posted while the host is not
    // processing must not fire on resume; the next process() drops the queue
    // (it is the queue's only consumer).
    if (!state)
        discardAudition_.store(true, std::memory_order_release);
    return AudioEffect::setProcessing(state);
}

// ==============================================================================
// Phase 6 (T045): connect/disconnect -- DataExchange lifecycle.
// ==============================================================================
tresult PLUGIN_API Processor::connect(IConnectionPoint* other)
{
    const auto result = AudioEffect::connect(other);
    if (result == kResultTrue)
    {
        auto configCallback = [](Steinberg::Vst::DataExchangeHandler::Config& config,
                                 const Steinberg::Vst::ProcessSetup& /*setup*/) {
            // sizeof(MetersBlock) rounded UP to the alignment: the SDK fallback
            // allocates each block with std::aligned_alloc(alignment, blockSize),
            // and macOS returns null for a size that is not a multiple of the
            // alignment (48 % 32 = 16), so every lockBlock() failed and no meter
            // block ever reached the controller there.
            constexpr Steinberg::uint32 kAlignment = 32;
            constexpr Steinberg::uint32 kBlockSize =
                ((static_cast<Steinberg::uint32>(sizeof(MetersBlock)) + kAlignment - 1u) /
                 kAlignment) * kAlignment;
            static_assert(kBlockSize % kAlignment == 0 && kBlockSize >= sizeof(MetersBlock));
            config.blockSize     = kBlockSize;
            config.numBlocks     = 4;
            config.alignment     = kAlignment;
            config.userContextID = kMetersDataExchangeUserContextId;
            return true;
        };
        dataExchangeHandler_ =
            std::make_unique<Steinberg::Vst::DataExchangeHandler>(this, configCallback);
        dataExchangeHandler_->onConnect(other, getHostContext());
    }
    return result;
}

tresult PLUGIN_API Processor::disconnect(IConnectionPoint* other)
{
    if (dataExchangeHandler_)
    {
        dataExchangeHandler_->onDisconnect(other);
        dataExchangeHandler_.reset();
    }
    return AudioEffect::disconnect(other);
}

// ==============================================================================
// notify() -- IMessage handler: the audition-pad messages and the shared
// preset state messages (saves, kit- and pad-preset loads); everything else
// delegates to the SDK base.
// ==============================================================================
tresult PLUGIN_API Processor::notify(Steinberg::Vst::IMessage* message)
{
    if (message == nullptr)
        return AudioEffect::notify(message);

    const auto* id = message->getMessageID();
    if (id == nullptr)
        return AudioEffect::notify(message);

    if (std::strcmp(id, "AuditionPad") == 0)
    {
        auto* attrs = message->getAttributes();
        if (attrs == nullptr) return kResultOk;
        Steinberg::int64 midi = 0;
        Steinberg::int64 velocity = 100;
        attrs->getInt("midi", midi);
        attrs->getInt("velocity", velocity);
        const std::uint32_t word =
            0x4000u
            | (static_cast<std::uint32_t>(midi & 0x7F))
            | ((static_cast<std::uint32_t>(velocity & 0x7F)) << 7);
        // T2.4: queued, never overwritten; a full queue refuses the event.
        return auditionQueue_.push(word) ? kResultOk : kResultFalse;
    }

    if (std::strcmp(id, "AuditionPadOff") == 0)
    {
        auto* attrs = message->getAttributes();
        if (attrs == nullptr) return kResultOk;
        Steinberg::int64 midi = 0;
        attrs->getInt("midi", midi);
        // Encode velocity=0 in the audition word so the audio-thread
        // consume path takes the noteOff branch (same as a MIDI release).
        const std::uint32_t word =
            0x4000u
            | (static_cast<std::uint32_t>(midi & 0x7F))
            | (0u << 7);  // velocity 0
        return auditionQueue_.push(word) ? kResultOk : kResultFalse;
    }

    // The shared preset state messages (state-path-audit T1, T3, T5): a save
    // asks for getState's bytes, or for a kit or pad preset this processor
    // writes itself; a kit or pad preset load takes its one apply below.
    {
        tresult presetResult = kResultFalse;
        const auto loadPreset = [this](Steinberg::int64 kind, Steinberg::int64 arg, IBStream* stream) {
            if (kind == kKitPresetKind)
                return loadKitPreset(stream);
            if (kind == kPadPresetKind)
                return loadPadPreset(arg, stream);
            return static_cast<tresult>(kNotImplemented);
        };
        const auto writePreset = [this](Steinberg::int64 kind, Steinberg::int64 arg, IBStream* out) {
            return writeSubPreset(kind, arg, out);
        };
        if (Krate::Plugins::handlePresetStateMessage(*this, message, presetResult, loadPreset, writePreset))
            return presetResult;
    }

    return AudioEffect::notify(message);
}

// A kit-preset browser load (R-202): the same parse and apply as setState, so
// the voice and coupling flushes, noiseLayerGain, the body-damping sentinel and
// the macro cache resync all run. FR-052: a kit load keeps the selected pad.
// MB-001: parsed here (message thread), applied by the next process().
tresult Processor::loadKitPreset(IBStream* stream)
{
    State::KitSnapshot kit;
    if (stream == nullptr || State::readComponentState(stream, kit) != kResultOk)
        return kResultFalse;
    BodyTrimReport report;  // T4.36, as in setState
    publishLoad([this, &kit, &report](PendingLoad& load) {
        report = migrateKitBodyTrims(kit);
        load.hasKit = true;
        load.kit = kit;
        load.keepSelectedPad = true;
        load.hasPadPreset.fill(false);  // a kit replaces unapplied pad presets
    });
    sendBodyTrimReport(report);
    return kResultOk;
}

// A pad-preset browser load (R-203) into @p pad: State::applyPadPresetSnapshot
// is the one apply (sound fields incl. noiseLayerGain and the body-damping
// sentinel; FR-061 keeps choke, bus, coupling, macros, enabled and pan).
tresult Processor::loadPadPreset(Steinberg::int64 pad, IBStream* stream)
{
    if (stream == nullptr || pad < 0 || pad >= kNumPads)
        return kResultFalse;
    State::PadPresetSnapshot preset;
    if (State::readPadPresetBlob(stream, preset) != kResultOk)
        return kResultFalse;
    // MB-001: applied by the next process(), after a pending kit.
    const auto padIdx = static_cast<std::size_t>(pad);
    BodyTrimReport report;  // T4.36: a preset saved before the ceiling
    publishLoad([this, &preset, &report, padIdx](PendingLoad& load) {
        report = migratePadPresetBodyTrim(static_cast<int>(padIdx), preset);
        load.hasPadPreset[padIdx] = true;
        load.padPresets[padIdx] = preset;
    });
    sendBodyTrimReport(report);
    return kResultOk;
}

} // namespace Membrum
