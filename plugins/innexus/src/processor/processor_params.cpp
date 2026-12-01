// ==============================================================================
// Processor Parameter Changes
// ==============================================================================

#include "processor.h"
#include "parameters/state_ranges.h"

#include "pluginterfaces/vst/ivstparameterchanges.h"

#include <algorithm>
#include <cmath>

namespace Innexus {

// ==============================================================================
// Process Parameter Changes
// ==============================================================================
// NOLINTNEXTLINE(readability-convert-member-functions-to-static) -- accesses atomic members via includes clang-tidy can't resolve
void Processor::processParameterChanges(
    Steinberg::Vst::IParameterChanges* changes)
{
    if (!changes)
        return;

    // Parameter automation is applied at BLOCK rate, not sample-accurately
    // (QS-10). Each queue may carry several points with sample offsets into the
    // block; only the last is read, and sampleOffset is deliberately ignored.
    //
    // This is a considered trade-off rather than an oversight. Every parameter
    // that is consumed per sample -- stereo spread, detune spread, the two
    // modulator rates and depths, evolution speed and depth, harmonic and
    // residual levels, brightness, the physics controls, morph position -- runs
    // through an OnePoleSmoother with a 5-10 ms time constant (see the smoother
    // members in processor.h). The smoother ramp is far longer than one block,
    // so honouring sampleOffset would move the start of a ramp by at most one
    // block and would not be audible.
    //
    // If a parameter is ever consumed per sample WITHOUT a smoother, that
    // reasoning no longer holds and it would need real sample-accurate handling.
    auto numParams = changes->getParameterCount();
    for (Steinberg::int32 i = 0; i < numParams; ++i)
    {
        auto* paramQueue = changes->getParameterData(i);
        if (!paramQueue)
            continue;

        Steinberg::Vst::ParamValue value;
        Steinberg::int32 sampleOffset;
        auto numPoints = paramQueue->getPointCount();
        if (paramQueue->getPoint(numPoints - 1, sampleOffset, value) ==
            Steinberg::kResultTrue)
        {
            switch (paramQueue->getParameterId())
            {
            case kBypassId:
                bypass_.store(static_cast<float>(value));
                break;
            case kMasterGainId:
                masterGain_.store(static_cast<float>(value));
                break;
            case kReleaseTimeId:
            {
                // Exponential mapping: 20ms to 5000ms
                constexpr float kMinMs = 20.0f;
                constexpr float kMaxMs = 5000.0f;
                constexpr float kRatio = kMaxMs / kMinMs;
                auto timeMs = kMinMs * std::pow(kRatio, static_cast<float>(value));
                releaseTimeMs_.store(std::clamp(timeMs, kMinMs, kMaxMs));
                break;
            }
            case kInharmonicityAmountId:
                inharmonicityAmount_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;
            case kPartialCountId:
                partialCount_.store(static_cast<float>(value));
                break;
            case kHarmonicLevelId:
                harmonicLevel_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;
            case kResidualLevelId:
                residualLevel_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;
            case kResidualBrightnessId:
                residualBrightness_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;
            case kTransientEmphasisId:
                transientEmphasis_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;
            case kInputSourceId:
                inputSource_.store(
                    static_cast<float>(value) > 0.5f ? 1.0f : 0.0f);
                break;
            case kLatencyModeId:
            {
                auto newMode = static_cast<float>(value) > 0.5f
                    ? LatencyMode::HighPrecision
                    : LatencyMode::LowLatency;
                latencyMode_.store(
                    static_cast<float>(value) > 0.5f ? 1.0f : 0.0f);
                liveAnalysis_.setLatencyMode(newMode);
                break;
            }
            // M4 Musical Control parameters
            case kFreezeId:
                freeze_.store(static_cast<float>(value) > 0.5f ? 1.0f : 0.0f);
                break;
            case kMorphPositionId:
                morphPosition_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;
            case kHarmonicFilterTypeId:
                harmonicFilterType_.store(static_cast<float>(value));
                break;
            case kResponsivenessId:
                responsiveness_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;
            // M5 Harmonic Memory parameters
            case kMemorySlotId:
                memorySlot_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;
            case kMemoryCaptureId:
                memoryCapture_.store(static_cast<float>(value));
                break;
            case kMemoryRecallId:
                memoryRecall_.store(static_cast<float>(value));
                break;

            // M6 Creative Extensions parameters
            case kStereoSpreadId:
                stereoSpread_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;
            case kEvolutionEnableId:
                evolutionEnable_.store(
                    static_cast<float>(value) > 0.5f ? 1.0f : 0.0f);
                break;
            case kEvolutionSpeedId:
                evolutionSpeed_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;
            case kEvolutionDepthId:
                evolutionDepth_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;
            case kEvolutionModeId:
                evolutionMode_.store(static_cast<float>(value));
                break;
            case kMod1EnableId:
                mod1Enable_.store(
                    static_cast<float>(value) > 0.5f ? 1.0f : 0.0f);
                break;
            case kMod1WaveformId:
                mod1Waveform_.store(static_cast<float>(value));
                break;
            case kMod1RateId:
                mod1Rate_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;
            case kMod1DepthId:
                mod1Depth_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;
            case kMod1RangeStartId:
                mod1RangeStart_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;
            case kMod1RangeEndId:
                mod1RangeEnd_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;
            case kMod1TargetId:
                mod1Target_.store(static_cast<float>(value));
                break;
            case kMod1RateSyncId:
                mod1RateSync_.store(
                    static_cast<float>(value) > 0.5f ? 1.0f : 0.0f);
                break;
            case kMod1NoteValueId:
                mod1NoteValue_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;
            case kMod2EnableId:
                mod2Enable_.store(
                    static_cast<float>(value) > 0.5f ? 1.0f : 0.0f);
                break;
            case kMod2WaveformId:
                mod2Waveform_.store(static_cast<float>(value));
                break;
            case kMod2RateId:
                mod2Rate_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;
            case kMod2DepthId:
                mod2Depth_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;
            case kMod2RangeStartId:
                mod2RangeStart_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;
            case kMod2RangeEndId:
                mod2RangeEnd_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;
            case kMod2TargetId:
                mod2Target_.store(static_cast<float>(value));
                break;
            case kMod2RateSyncId:
                mod2RateSync_.store(
                    static_cast<float>(value) > 0.5f ? 1.0f : 0.0f);
                break;
            case kMod2NoteValueId:
                mod2NoteValue_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;
            case kDetuneSpreadId:
                detuneSpread_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;
            case kBlendEnableId:
                blendEnable_.store(
                    static_cast<float>(value) > 0.5f ? 1.0f : 0.0f);
                break;
            case kBlendSlotWeight1Id:
            case kBlendSlotWeight2Id:
            case kBlendSlotWeight3Id:
            case kBlendSlotWeight4Id:
            case kBlendSlotWeight5Id:
            case kBlendSlotWeight6Id:
            case kBlendSlotWeight7Id:
            case kBlendSlotWeight8Id:
            {
                auto idx = paramQueue->getParameterId() - kBlendSlotWeight1Id;
                blendSlotWeights_[idx].store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;
            }
            case kBlendLiveWeightId:
                blendLiveWeight_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;

            // Harmonic Physics (Spec A)
            case kWarmthId:
                warmth_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;
            case kCouplingId:
                coupling_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;
            case kStabilityId:
                stability_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;
            case kEntropyId:
                entropy_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;

            // Analysis Feedback Loop (Spec B)
            case kAnalysisFeedbackId:
                feedbackAmount_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;
            case kAnalysisFeedbackDecayId:
                feedbackDecay_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;

            // ADSR Envelope (Spec 124)
            case kAdsrAttackId:
            {
                // Logarithmic mapping: 1-5000ms
                constexpr float kMin = 1.0f;
                constexpr float kMax = 5000.0f;
                auto timeMs = kMin * std::pow(kMax / kMin, static_cast<float>(value));
                adsrAttackMs_.store(std::clamp(timeMs, kMin, kMax));
                break;
            }
            case kAdsrDecayId:
            {
                constexpr float kMin = 1.0f;
                constexpr float kMax = 5000.0f;
                auto timeMs = kMin * std::pow(kMax / kMin, static_cast<float>(value));
                adsrDecayMs_.store(std::clamp(timeMs, kMin, kMax));
                break;
            }
            case kAdsrSustainId:
                adsrSustainLevel_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;
            case kAdsrReleaseId:
            {
                constexpr float kMin = 1.0f;
                constexpr float kMax = 5000.0f;
                auto timeMs = kMin * std::pow(kMax / kMin, static_cast<float>(value));
                adsrReleaseMs_.store(std::clamp(timeMs, kMin, kMax));
                break;
            }
            case kAdsrAmountId:
                adsrAmount_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;
            case kAdsrTimeScaleId:
            {
                // Linear mapping: 0.25-4.0
                constexpr float kMin = 0.25f;
                constexpr float kMax = 4.0f;
                auto plain = kMin + static_cast<float>(value) * (kMax - kMin);
                adsrTimeScale_.store(std::clamp(plain, kMin, kMax));
                break;
            }
            case kAdsrAttackCurveId:
            {
                // Linear mapping: -1.0 to +1.0
                auto plain = -1.0f + static_cast<float>(value) * 2.0f;
                adsrAttackCurve_.store(std::clamp(plain, -1.0f, 1.0f));
                break;
            }
            case kAdsrDecayCurveId:
            {
                auto plain = -1.0f + static_cast<float>(value) * 2.0f;
                adsrDecayCurve_.store(std::clamp(plain, -1.0f, 1.0f));
                break;
            }
            case kAdsrReleaseCurveId:
            {
                auto plain = -1.0f + static_cast<float>(value) * 2.0f;
                adsrReleaseCurve_.store(std::clamp(plain, -1.0f, 1.0f));
                break;
            }

            case kVoiceModeId:
                voiceMode_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;

            // Physical Modelling (Spec 127)
            case kPhysModelMixId:
                physModelMix_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;
            case kResonanceDecayId:
            {
                // Log mapping: 0.01s to 5.0s
                // normalized 0->0.01, 1->5.0: plain = 0.01 * 500^norm
                auto decaySec = ResonanceDecayRange::toSeconds(static_cast<float>(value));
                resonanceDecay_.store(std::clamp(decaySec, 0.01f, 5.0f));
                break;
            }
            case kResonanceBrightnessId:
                resonanceBrightness_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;
            case kResonanceStretchId:
                resonanceStretch_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;
            case kResonanceScatterId:
                resonanceScatter_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;

            // Waveguide String Resonance (Spec 129)
            case kResonanceTypeId:
                resonanceType_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;
            case kWaveguideStiffnessId:
                waveguideStiffness_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;
            case kWaveguidePickPositionId:
                waveguidePickPosition_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;

            // Bow Exciter (Spec 130)
            case kBowPressureId:
            {
                auto plain = std::clamp(static_cast<float>(value), 0.0f, 1.0f);
                bowPressure_.store(plain);
                for (auto& v : voices_)
                    v.bowExciter.setPressure(plain);
                break;
            }
            case kBowSpeedId:
            {
                auto plain = std::clamp(static_cast<float>(value), 0.0f, 1.0f);
                bowSpeed_.store(plain);
                for (auto& v : voices_)
                    v.bowExciter.setSpeed(plain);
                break;
            }
            case kBowPositionId:
            {
                auto plain = std::clamp(static_cast<float>(value), 0.0f, 1.0f);
                bowPosition_.store(plain);
                for (auto& v : voices_)
                    v.bowExciter.setPosition(plain);
                break;
            }
            case kBowOversamplingId:
            {
                bool enabled = static_cast<float>(value) > 0.5f;
                bowOversampling_.store(enabled ? 1.0f : 0.0f);
                for (auto& v : voices_)
                    v.bowExciter.setOversamplingEnabled(enabled);
                break;
            }

            // Impact Exciter (Spec 128)
            case kExciterTypeId:
                exciterType_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;
            case kImpactHardnessId:
                impactHardness_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;
            case kImpactMassId:
                impactMass_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;
            case kImpactBrightnessId:
                impactBrightness_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;
            case kImpactPositionId:
                impactPosition_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;

            // Body Resonance (Spec 131)
            case kBodySizeId:
                bodySize_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;
            case kBodyMaterialId:
                bodyMaterial_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;
            case kBodyMixId:
                bodyMix_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;

            // Sympathetic Resonance (Spec 132)
            case kSympatheticAmountId:
                sympatheticAmount_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;
            case kSympatheticDecayId:
                sympatheticDecay_.store(
                    std::clamp(static_cast<float>(value), 0.0f, 1.0f));
                break;

            default:
                break;
            }
        }
    }
}

} // namespace Innexus
