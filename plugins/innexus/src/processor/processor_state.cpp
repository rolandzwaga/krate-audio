// ==============================================================================
// Processor State Management (getState / setState)
// ==============================================================================

#include "processor.h"
#include "component_state.h"

#include "pluginterfaces/base/ibstream.h"
#include "base/source/fstreamer.h"
#include "display/shared_display_bridge.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>

namespace Innexus {

// ==============================================================================
// State Management (T083: FR-056, SC-009)
// ==============================================================================
Steinberg::tresult PLUGIN_API Processor::getState(Steinberg::IBStream* state)
{
    if (!state)
        return Steinberg::kResultFalse;

    // The snapshot holds the 8 memory slots (about 12 KB): off the stack
    auto s = std::make_unique<ComponentState>();
    captureState(*s);
    // The one writer of the Innexus state layout (component_state.h)
    return writeComponentState(*s, instanceId_, state);
}

void Processor::captureState(ComponentState& s) const
{
    constexpr auto kRelaxed = std::memory_order_relaxed;

    // --- M1 parameters ---
    s.releaseTimeMs = releaseTimeMs_.load(kRelaxed);
    s.inharmonicityAmount = inharmonicityAmount_.load(kRelaxed);
    s.masterGain = masterGain_.load(kRelaxed);
    s.bypass = bypass_.load(kRelaxed);
    s.filePath = loadedFilePath_;  // FR-056

    // --- M2 parameters (FR-027): normalized -> plain for persistence (data-model.md) ---
    s.harmonicLevelPlain = harmonicLevel_.load(kRelaxed) * 2.0f;             // plain 0.0-2.0
    s.residualLevelPlain = residualLevel_.load(kRelaxed) * 2.0f;             // plain 0.0-2.0
    s.brightnessPlain = residualBrightness_.load(kRelaxed) * 2.0f - 1.0f;    // plain -1.0 to +1.0
    s.transientEmphasisPlain = transientEmphasis_.load(kRelaxed) * 2.0f;     // plain 0.0-2.0

    // --- M2 residual frames (FR-027) ---
    const SampleAnalysis* analysis = currentAnalysis_.load(std::memory_order_acquire);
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
    s.memorySlots = memorySlots_;  // FR-020b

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

Steinberg::tresult writeComponentState(const ComponentState& s, std::uint64_t instanceId, Steinberg::IBStream* state)
{
    if (!state)
        return Steinberg::kResultFalse;

    Steinberg::IBStreamer streamer(state, kLittleEndian);

    // Write state version -- v2 (removed timbral blend / cross-synthesis)
    streamer.writeInt32(2);

    // --- M1 parameters ---
    streamer.writeFloat(s.releaseTimeMs);
    streamer.writeFloat(s.inharmonicityAmount);
    streamer.writeFloat(s.masterGain);
    streamer.writeFloat(s.bypass);

    // Write sample file path (FR-056)
    auto pathLen = static_cast<Steinberg::int32>(s.filePath.size());
    streamer.writeInt32(pathLen);
    if (pathLen > 0)
    {
        state->write(const_cast<char*>(s.filePath.data()), pathLen, nullptr);
    }

    // --- M2 parameters (FR-027), plain ---
    streamer.writeFloat(s.harmonicLevelPlain);
    streamer.writeFloat(s.residualLevelPlain);
    streamer.writeFloat(s.brightnessPlain);
    streamer.writeFloat(s.transientEmphasisPlain);

    // --- M2 residual frames (FR-027) ---
    if (!s.residualFrames.empty())
    {
        streamer.writeInt32(static_cast<Steinberg::int32>(s.residualFrames.size()));
        streamer.writeInt32(s.analysisFFTSize);
        streamer.writeInt32(s.analysisHopSize);
        for (const auto& frame : s.residualFrames)
        {
            for (size_t b = 0; b < Krate::DSP::kResidualBands; ++b)
                streamer.writeFloat(frame.bandEnergies[b]);
            streamer.writeFloat(frame.totalEnergy);
            streamer.writeInt8(frame.transientFlag ? static_cast<Steinberg::int8>(1)
                                                    : static_cast<Steinberg::int8>(0));
        }
    }
    else
    {
        streamer.writeInt32(0); // residualFrameCount = 0
        streamer.writeInt32(0); // analysisFFTSize
        streamer.writeInt32(0); // analysisHopSize
    }

    // --- M3 parameters (sidechain) ---
    streamer.writeInt32(s.inputSource);
    streamer.writeInt32(s.latencyMode);

    // --- M4 parameters (musical control) ---
    streamer.writeInt8(s.freeze);
    streamer.writeFloat(s.morphPosition);
    streamer.writeInt32(s.harmonicFilterType);
    streamer.writeFloat(s.responsiveness);

    // --- M5 parameters (harmonic memory) ---
    streamer.writeInt32(s.selectedSlot);

    // Write all 8 memory slots (FR-020b)
    for (const auto& slot : s.memorySlots)
    {
        streamer.writeInt8(slot.occupied ? static_cast<Steinberg::int8>(1)
                                        : static_cast<Steinberg::int8>(0));
        if (slot.occupied)
        {
            const auto& snap = slot.snapshot;
            streamer.writeFloat(snap.f0Reference);
            streamer.writeInt32(static_cast<Steinberg::int32>(snap.numPartials));
            for (size_t i = 0; i < Krate::DSP::kMaxPartials; ++i)
                streamer.writeFloat(snap.relativeFreqs[i]);
            for (size_t i = 0; i < Krate::DSP::kMaxPartials; ++i)
                streamer.writeFloat(snap.normalizedAmps[i]);
            for (size_t i = 0; i < Krate::DSP::kMaxPartials; ++i)
                streamer.writeFloat(snap.phases[i]);
            for (size_t i = 0; i < Krate::DSP::kMaxPartials; ++i)
                streamer.writeFloat(snap.inharmonicDeviation[i]);
            for (size_t i = 0; i < Krate::DSP::kResidualBands; ++i)
                streamer.writeFloat(snap.residualBands[i]);
            streamer.writeFloat(snap.residualEnergy);
            streamer.writeFloat(snap.globalAmplitude);
            streamer.writeFloat(snap.spectralCentroid);
            streamer.writeFloat(snap.brightness);
        }
    }

    // --- M6 parameters (creative extensions) ---
    // Note: timbralBlend was removed in v2 (no longer written)
    streamer.writeFloat(s.stereoSpread);
    streamer.writeFloat(s.evolutionEnable);
    streamer.writeFloat(s.evolutionSpeed);
    streamer.writeFloat(s.evolutionDepth);
    streamer.writeFloat(s.evolutionMode);
    streamer.writeFloat(s.mod1Enable);
    streamer.writeFloat(s.mod1Waveform);
    streamer.writeFloat(s.mod1Rate);
    streamer.writeFloat(s.mod1Depth);
    streamer.writeFloat(s.mod1RangeStart);
    streamer.writeFloat(s.mod1RangeEnd);
    streamer.writeFloat(s.mod1Target);
    streamer.writeFloat(s.mod2Enable);
    streamer.writeFloat(s.mod2Waveform);
    streamer.writeFloat(s.mod2Rate);
    streamer.writeFloat(s.mod2Depth);
    streamer.writeFloat(s.mod2RangeStart);
    streamer.writeFloat(s.mod2RangeEnd);
    streamer.writeFloat(s.mod2Target);
    streamer.writeFloat(s.detuneSpread);
    streamer.writeFloat(s.blendEnable);
    for (const float weight : s.blendSlotWeights)
        streamer.writeFloat(weight);
    streamer.writeFloat(s.blendLiveWeight);

    // --- Harmonic Physics parameters ---
    streamer.writeFloat(s.warmth);
    streamer.writeFloat(s.coupling);
    streamer.writeFloat(s.stability);
    streamer.writeFloat(s.entropy);

    // --- Analysis Feedback Loop parameters ---
    streamer.writeFloat(s.feedbackAmount);
    streamer.writeFloat(s.feedbackDecay);

    // --- ADSR Envelope Detection parameters ---
    streamer.writeFloat(s.adsrAttackMs);
    streamer.writeFloat(s.adsrDecayMs);
    streamer.writeFloat(s.adsrSustainLevel);
    streamer.writeFloat(s.adsrReleaseMs);
    streamer.writeFloat(s.adsrAmount);
    streamer.writeFloat(s.adsrTimeScale);
    streamer.writeFloat(s.adsrAttackCurve);
    streamer.writeFloat(s.adsrDecayCurve);
    streamer.writeFloat(s.adsrReleaseCurve);

    // Per-slot ADSR data (8 slots x 9 floats = 72 floats)
    for (const auto& slot : s.memorySlots)
    {
        streamer.writeFloat(slot.adsrAttackMs);
        streamer.writeFloat(slot.adsrDecayMs);
        streamer.writeFloat(slot.adsrSustainLevel);
        streamer.writeFloat(slot.adsrReleaseMs);
        streamer.writeFloat(slot.adsrAmount);
        streamer.writeFloat(slot.adsrTimeScale);
        streamer.writeFloat(slot.adsrAttackCurve);
        streamer.writeFloat(slot.adsrDecayCurve);
        streamer.writeFloat(slot.adsrReleaseCurve);
    }

    // --- Partial Count parameter ---
    streamer.writeFloat(s.partialCount);

    // --- Modulator Tempo Sync parameters ---
    streamer.writeFloat(s.mod1RateSync);
    streamer.writeFloat(s.mod1NoteValue);
    streamer.writeFloat(s.mod2RateSync);
    streamer.writeFloat(s.mod2NoteValue);

    // --- Voice Mode parameter ---
    streamer.writeFloat(s.voiceMode);

    // --- Physical Modelling parameters (Spec 127) ---
    streamer.writeFloat(s.physModelMix);
    streamer.writeFloat(s.resonanceDecay);
    streamer.writeFloat(s.resonanceBrightness);
    streamer.writeFloat(s.resonanceStretch);
    streamer.writeFloat(s.resonanceScatter);

    // --- Impact Exciter parameters (Spec 128) ---
    streamer.writeFloat(s.exciterType);
    streamer.writeFloat(s.impactHardness);
    streamer.writeFloat(s.impactMass);
    streamer.writeFloat(s.impactBrightness);
    streamer.writeFloat(s.impactPosition);

    // --- Waveguide String Resonance parameters (Spec 129) ---
    streamer.writeFloat(s.resonanceType);
    streamer.writeFloat(s.waveguideStiffness);
    streamer.writeFloat(s.waveguidePickPosition);

    // --- Bow Exciter parameters (Spec 130) ---
    streamer.writeFloat(s.bowPressure);
    streamer.writeFloat(s.bowSpeed);
    streamer.writeFloat(s.bowPosition);
    streamer.writeFloat(s.bowOversampling);

    // --- Body Resonance parameters (Spec 131) ---
    streamer.writeFloat(s.bodySize);
    streamer.writeFloat(s.bodyMaterial);
    streamer.writeFloat(s.bodyMix);

    // --- Sympathetic Resonance parameters (Spec 132) ---
    streamer.writeFloat(s.sympatheticAmount);
    streamer.writeFloat(s.sympatheticDecay);

    // SharedDisplayBridge: append instance ID for Tier 3 fallback
    streamer.writeInt32(kInstanceIdMarker);
    streamer.writeInt64(static_cast<Steinberg::int64>(instanceId));

    return Steinberg::kResultOk;
}

Steinberg::tresult PLUGIN_API Processor::setState(Steinberg::IBStream* state)
{
    if (!state)
        return Steinberg::kResultFalse;

    Steinberg::IBStreamer streamer(state, kLittleEndian);

    // Read version
    Steinberg::int32 version = 0;
    if (!streamer.readInt32(version))
        return Steinberg::kResultFalse;

    if (!isLoadableStateVersion(version))
        return Steinberg::kResultFalse;

    float floatVal = 0.0f;

    // --- M1 parameters ---
    if (streamer.readFloat(floatVal))
        releaseTimeMs_.store(std::clamp(floatVal, 20.0f, 5000.0f));

    if (streamer.readFloat(floatVal))
        inharmonicityAmount_.store(std::clamp(floatVal, 0.0f, 1.0f));

    if (streamer.readFloat(floatVal))
        masterGain_.store(std::clamp(floatVal, 0.0f, 1.0f));

    if (streamer.readFloat(floatVal))
        bypass_.store(floatVal > 0.5f ? 1.0f : 0.0f);

    // Read sample file path (FR-056)
    Steinberg::int32 pathLen = 0;
    if (streamer.readInt32(pathLen) && pathLen > 0 && pathLen < 4096)
    {
        std::string filePath(static_cast<size_t>(pathLen), '\0'); // NOLINT(bugprone-unused-local-non-trivial-variable) -- used on line below; clang-tidy can't resolve includes
        Steinberg::int32 bytesRead = 0;
        if (state->read(filePath.data(), pathLen, &bytesRead) ==
            Steinberg::kResultOk && bytesRead == pathLen)
        {
            loadSample(filePath);
        }
    }
    else if (pathLen == 0)
    {
        loadedFilePath_.clear();
    }

    // --- M2 parameters (FR-027) ---
    if (streamer.readFloat(floatVal))
        harmonicLevel_.store(std::clamp(floatVal, 0.0f, 2.0f) / 2.0f);

    if (streamer.readFloat(floatVal))
        residualLevel_.store(std::clamp(floatVal, 0.0f, 2.0f) / 2.0f);

    if (streamer.readFloat(floatVal))
        residualBrightness_.store((std::clamp(floatVal, -1.0f, 1.0f) + 1.0f) / 2.0f);

    if (streamer.readFloat(floatVal))
        transientEmphasis_.store(std::clamp(floatVal, 0.0f, 2.0f) / 2.0f);

    // Read residual frames
    Steinberg::int32 residualFrameCount = 0;
    Steinberg::int32 analysisFFTSizeInt = 0;
    Steinberg::int32 analysisHopSizeInt = 0;

    if (streamer.readInt32(residualFrameCount) &&
        streamer.readInt32(analysisFFTSizeInt) &&
        streamer.readInt32(analysisHopSizeInt) &&
        residualFrameCount > 0)
    {
        auto analysisFFTSize = static_cast<size_t>(analysisFFTSizeInt);
        auto analysisHopSize = static_cast<size_t>(analysisHopSizeInt);

        auto* analysis = currentAnalysis_.load(std::memory_order_acquire);
        auto* newAnalysis = analysis
            ? new SampleAnalysis(*analysis)
            : new SampleAnalysis();

        newAnalysis->analysisFFTSize = analysisFFTSize;
        newAnalysis->analysisHopSize = analysisHopSize;
        newAnalysis->residualFrames.clear();
        newAnalysis->residualFrames.reserve(
            static_cast<size_t>(residualFrameCount));

        bool readOk = true;
        for (Steinberg::int32 f = 0; f < residualFrameCount && readOk; ++f)
        {
            Krate::DSP::ResidualFrame frame;

            for (size_t b = 0; b < Krate::DSP::kResidualBands; ++b)
            {
                if (!streamer.readFloat(floatVal))
                {
                    readOk = false;
                    break;
                }
                frame.bandEnergies[b] = std::max(floatVal, 0.0f);
            }
            if (!readOk) break;

            if (!streamer.readFloat(floatVal))
            {
                readOk = false;
                break;
            }
            frame.totalEnergy = std::max(floatVal, 0.0f);

            Steinberg::int8 transientByte = 0;
            if (!streamer.readInt8(transientByte))
            {
                readOk = false;
                break;
            }
            frame.transientFlag = (transientByte != 0);

            newAnalysis->residualFrames.push_back(frame);
        }

        if (readOk && !newAnalysis->residualFrames.empty())
        {
            if (analysisFFTSize > 0 && analysisHopSize > 0)
            {
                for (auto& voice : voices_)
                {
                    voice.residualSynth.prepare(
                        analysisFFTSize, analysisHopSize,
                        static_cast<float>(sampleRate_));
                }
            }

            auto* old = currentAnalysis_.exchange(
                newAnalysis, std::memory_order_acq_rel);
            pendingDeletion_ = old;
        }
        else
        {
            delete newAnalysis;
        }
    }

    // --- M3 parameters (sidechain) ---
    Steinberg::int32 inputSourceInt = 0;
    Steinberg::int32 latencyModeInt = 0;
    if (streamer.readInt32(inputSourceInt))
        inputSource_.store(inputSourceInt > 0 ? 1.0f : 0.0f);
    if (streamer.readInt32(latencyModeInt))
    {
        latencyMode_.store(latencyModeInt > 0 ? 1.0f : 0.0f);
        auto restoredMode = latencyModeInt > 0
            ? LatencyMode::HighPrecision
            : LatencyMode::LowLatency;
        liveAnalysis_.setLatencyMode(restoredMode);
    }

    // --- M4 parameters (musical control) ---
    Steinberg::int8 freezeState = 0;
    if (streamer.readInt8(freezeState))
        freeze_.store(freezeState ? 1.0f : 0.0f);

    float morphPos = 0.0f;
    if (streamer.readFloat(morphPos))
        morphPosition_.store(std::clamp(morphPos, 0.0f, 1.0f));

    Steinberg::int32 filterType = 0;
    if (streamer.readInt32(filterType))
        harmonicFilterType_.store(
            std::clamp(static_cast<float>(filterType) / 4.0f, 0.0f, 1.0f));

    float resp = 0.5f;
    if (streamer.readFloat(resp))
        responsiveness_.store(std::clamp(resp, 0.0f, 1.0f));

    // --- M5 parameters (harmonic memory) ---
    Steinberg::int32 selectedSlot = 0;
    if (streamer.readInt32(selectedSlot))
    {
        selectedSlot = std::clamp(selectedSlot, static_cast<Steinberg::int32>(0),
                                 static_cast<Steinberg::int32>(7));
        memorySlot_.store(static_cast<float>(selectedSlot) / 7.0f,
                         std::memory_order_relaxed);
    }

    for (int s = 0; s < 8; ++s)
    {
        auto& slot = memorySlots_[static_cast<size_t>(s)];
        Steinberg::int8 occupiedByte = 0;
        if (!streamer.readInt8(occupiedByte))
        {
            slot.occupied = false;
            continue;
        }

        slot.occupied = (occupiedByte != 0);
        if (!slot.occupied)
            continue;

        auto& snap = slot.snapshot;
        bool readOk = true;

        readOk = readOk && streamer.readFloat(floatVal);
        if (readOk) snap.f0Reference = floatVal;

        Steinberg::int32 numPartials = 0;
        readOk = readOk && streamer.readInt32(numPartials);
        if (readOk) snap.numPartials = static_cast<int>(
            std::clamp(numPartials, static_cast<Steinberg::int32>(0),
                       static_cast<Steinberg::int32>(Krate::DSP::kMaxPartials)));

        for (size_t i = 0; i < Krate::DSP::kMaxPartials && readOk; ++i)
        {
            readOk = streamer.readFloat(floatVal);
            if (readOk) snap.relativeFreqs[i] = floatVal;
        }
        for (size_t i = 0; i < Krate::DSP::kMaxPartials && readOk; ++i)
        {
            readOk = streamer.readFloat(floatVal);
            if (readOk) snap.normalizedAmps[i] = floatVal;
        }
        for (size_t i = 0; i < Krate::DSP::kMaxPartials && readOk; ++i)
        {
            readOk = streamer.readFloat(floatVal);
            if (readOk) snap.phases[i] = floatVal;
        }
        for (size_t i = 0; i < Krate::DSP::kMaxPartials && readOk; ++i)
        {
            readOk = streamer.readFloat(floatVal);
            if (readOk) snap.inharmonicDeviation[i] = floatVal;
        }

        for (size_t i = 0; i < Krate::DSP::kResidualBands && readOk; ++i)
        {
            readOk = streamer.readFloat(floatVal);
            if (readOk) snap.residualBands[i] = floatVal;
        }

        readOk = readOk && streamer.readFloat(floatVal);
        if (readOk) snap.residualEnergy = floatVal;

        readOk = readOk && streamer.readFloat(floatVal);
        if (readOk) snap.globalAmplitude = floatVal;

        readOk = readOk && streamer.readFloat(floatVal);
        if (readOk) snap.spectralCentroid = floatVal;

        readOk = readOk && streamer.readFloat(floatVal);
        if (readOk) snap.brightness = floatVal;

        if (!readOk)
        {
            slot.occupied = false;
            slot.snapshot = Krate::DSP::HarmonicSnapshot{};
        }
    }

    // --- M6 parameters (creative extensions) ---
    // v1 had timbralBlend here — read and discard to advance stream position
    if (version == 1) {
        streamer.readFloat(floatVal); // discard timbralBlend
    }
    if (streamer.readFloat(floatVal))
        stereoSpread_.store(std::clamp(floatVal, 0.0f, 1.0f));
    if (streamer.readFloat(floatVal))
        evolutionEnable_.store(floatVal > 0.5f ? 1.0f : 0.0f);
    if (streamer.readFloat(floatVal))
        evolutionSpeed_.store(std::clamp(floatVal, 0.0f, 1.0f));
    if (streamer.readFloat(floatVal))
        evolutionDepth_.store(std::clamp(floatVal, 0.0f, 1.0f));
    if (streamer.readFloat(floatVal))
        evolutionMode_.store(std::clamp(floatVal, 0.0f, 1.0f));
    if (streamer.readFloat(floatVal))
        mod1Enable_.store(floatVal > 0.5f ? 1.0f : 0.0f);
    if (streamer.readFloat(floatVal))
        mod1Waveform_.store(std::clamp(floatVal, 0.0f, 1.0f));
    if (streamer.readFloat(floatVal))
        mod1Rate_.store(std::clamp(floatVal, 0.0f, 1.0f));
    if (streamer.readFloat(floatVal))
        mod1Depth_.store(std::clamp(floatVal, 0.0f, 1.0f));
    if (streamer.readFloat(floatVal))
        mod1RangeStart_.store(std::clamp(floatVal, 0.0f, 1.0f));
    if (streamer.readFloat(floatVal))
        mod1RangeEnd_.store(std::clamp(floatVal, 0.0f, 1.0f));
    if (streamer.readFloat(floatVal))
        mod1Target_.store(std::clamp(floatVal, 0.0f, 1.0f));
    if (streamer.readFloat(floatVal))
        mod2Enable_.store(floatVal > 0.5f ? 1.0f : 0.0f);
    if (streamer.readFloat(floatVal))
        mod2Waveform_.store(std::clamp(floatVal, 0.0f, 1.0f));
    if (streamer.readFloat(floatVal))
        mod2Rate_.store(std::clamp(floatVal, 0.0f, 1.0f));
    if (streamer.readFloat(floatVal))
        mod2Depth_.store(std::clamp(floatVal, 0.0f, 1.0f));
    if (streamer.readFloat(floatVal))
        mod2RangeStart_.store(std::clamp(floatVal, 0.0f, 1.0f));
    if (streamer.readFloat(floatVal))
        mod2RangeEnd_.store(std::clamp(floatVal, 0.0f, 1.0f));
    if (streamer.readFloat(floatVal))
        mod2Target_.store(std::clamp(floatVal, 0.0f, 1.0f));
    if (streamer.readFloat(floatVal))
        detuneSpread_.store(std::clamp(floatVal, 0.0f, 1.0f));
    if (streamer.readFloat(floatVal))
        blendEnable_.store(floatVal > 0.5f ? 1.0f : 0.0f);
    for (int i = 0; i < 8; ++i)
    {
        if (streamer.readFloat(floatVal))
            blendSlotWeights_[static_cast<size_t>(i)].store(
                std::clamp(floatVal, 0.0f, 1.0f));
    }
    if (streamer.readFloat(floatVal))
        blendLiveWeight_.store(std::clamp(floatVal, 0.0f, 1.0f));

    // Update evolution engine waypoints and blender weights after state load
    evolutionEngine_.updateWaypoints(memorySlots_);
    for (int i = 0; i < 8; ++i)
        harmonicBlender_.setSlotWeight(
            i, blendSlotWeights_[static_cast<size_t>(i)].load(
                std::memory_order_relaxed));
    harmonicBlender_.setLiveWeight(
        blendLiveWeight_.load(std::memory_order_relaxed));

    // --- Harmonic Physics parameters ---
    if (streamer.readFloat(floatVal))
        warmth_.store(std::clamp(floatVal, 0.0f, 1.0f));
    if (streamer.readFloat(floatVal))
        coupling_.store(std::clamp(floatVal, 0.0f, 1.0f));
    if (streamer.readFloat(floatVal))
        stability_.store(std::clamp(floatVal, 0.0f, 1.0f));
    if (streamer.readFloat(floatVal))
        entropy_.store(std::clamp(floatVal, 0.0f, 1.0f));

    // --- Analysis Feedback Loop parameters ---
    if (streamer.readFloat(floatVal))
        feedbackAmount_.store(std::clamp(floatVal, 0.0f, 1.0f));
    if (streamer.readFloat(floatVal))
        feedbackDecay_.store(std::clamp(floatVal, 0.0f, 1.0f));

    // --- ADSR Envelope Detection parameters ---
    if (streamer.readFloat(floatVal))
        adsrAttackMs_.store(std::clamp(floatVal, 1.0f, 5000.0f));
    if (streamer.readFloat(floatVal))
        adsrDecayMs_.store(std::clamp(floatVal, 1.0f, 5000.0f));
    if (streamer.readFloat(floatVal))
        adsrSustainLevel_.store(std::clamp(floatVal, 0.0f, 1.0f));
    if (streamer.readFloat(floatVal))
        adsrReleaseMs_.store(std::clamp(floatVal, 1.0f, 5000.0f));
    if (streamer.readFloat(floatVal))
        adsrAmount_.store(std::clamp(floatVal, 0.0f, 1.0f));
    if (streamer.readFloat(floatVal))
        adsrTimeScale_.store(std::clamp(floatVal, 0.25f, 4.0f));
    if (streamer.readFloat(floatVal))
        adsrAttackCurve_.store(std::clamp(floatVal, -1.0f, 1.0f));
    if (streamer.readFloat(floatVal))
        adsrDecayCurve_.store(std::clamp(floatVal, -1.0f, 1.0f));
    if (streamer.readFloat(floatVal))
        adsrReleaseCurve_.store(std::clamp(floatVal, -1.0f, 1.0f));

    // Per-slot ADSR data
    for (int i = 0; i < 8; ++i)
    {
        auto& slot = memorySlots_[static_cast<size_t>(i)];
        if (streamer.readFloat(floatVal))
            slot.adsrAttackMs = std::clamp(floatVal, 1.0f, 5000.0f);
        if (streamer.readFloat(floatVal))
            slot.adsrDecayMs = std::clamp(floatVal, 1.0f, 5000.0f);
        if (streamer.readFloat(floatVal))
            slot.adsrSustainLevel = std::clamp(floatVal, 0.0f, 1.0f);
        if (streamer.readFloat(floatVal))
            slot.adsrReleaseMs = std::clamp(floatVal, 1.0f, 5000.0f);
        if (streamer.readFloat(floatVal))
            slot.adsrAmount = std::clamp(floatVal, 0.0f, 1.0f);
        if (streamer.readFloat(floatVal))
            slot.adsrTimeScale = std::clamp(floatVal, 0.25f, 4.0f);
        if (streamer.readFloat(floatVal))
            slot.adsrAttackCurve = std::clamp(floatVal, -1.0f, 1.0f);
        if (streamer.readFloat(floatVal))
            slot.adsrDecayCurve = std::clamp(floatVal, -1.0f, 1.0f);
        if (streamer.readFloat(floatVal))
            slot.adsrReleaseCurve = std::clamp(floatVal, -1.0f, 1.0f);
    }

    // --- Partial Count parameter ---
    if (streamer.readFloat(floatVal))
        partialCount_.store(std::clamp(floatVal, 0.0f, 1.0f));

    // --- Modulator Tempo Sync parameters (graceful fallback for old states) ---
    if (streamer.readFloat(floatVal))
        mod1RateSync_.store(floatVal > 0.5f ? 1.0f : 0.0f);
    if (streamer.readFloat(floatVal))
        mod1NoteValue_.store(std::clamp(floatVal, 0.0f, 1.0f));
    if (streamer.readFloat(floatVal))
        mod2RateSync_.store(floatVal > 0.5f ? 1.0f : 0.0f);
    if (streamer.readFloat(floatVal))
        mod2NoteValue_.store(std::clamp(floatVal, 0.0f, 1.0f));

    // --- Voice Mode parameter (graceful fallback: defaults to Mono for old states) ---
    if (streamer.readFloat(floatVal))
        voiceMode_.store(std::clamp(floatVal, 0.0f, 1.0f));

    // --- Physical Modelling parameters (Spec 127, graceful fallback for old states) ---
    if (streamer.readFloat(floatVal))
        physModelMix_.store(std::clamp(floatVal, 0.0f, 1.0f));
    if (streamer.readFloat(floatVal))
        resonanceDecay_.store(std::clamp(floatVal, 0.01f, 5.0f));
    if (streamer.readFloat(floatVal))
        resonanceBrightness_.store(std::clamp(floatVal, 0.0f, 1.0f));
    if (streamer.readFloat(floatVal))
        resonanceStretch_.store(std::clamp(floatVal, 0.0f, 1.0f));
    if (streamer.readFloat(floatVal))
        resonanceScatter_.store(std::clamp(floatVal, 0.0f, 1.0f));

    // --- Impact Exciter parameters (Spec 128, graceful fallback for old states) ---
    if (streamer.readFloat(floatVal))
        exciterType_.store(std::clamp(floatVal, 0.0f, 1.0f));
    if (streamer.readFloat(floatVal))
        impactHardness_.store(std::clamp(floatVal, 0.0f, 1.0f));
    if (streamer.readFloat(floatVal))
        impactMass_.store(std::clamp(floatVal, 0.0f, 1.0f));
    if (streamer.readFloat(floatVal))
        impactBrightness_.store(std::clamp(floatVal, 0.0f, 1.0f));
    if (streamer.readFloat(floatVal))
        impactPosition_.store(std::clamp(floatVal, 0.0f, 1.0f));

    // --- Waveguide String Resonance parameters (Spec 129, graceful fallback for old states) ---
    if (streamer.readFloat(floatVal))
        resonanceType_.store(std::clamp(floatVal, 0.0f, 1.0f));
    if (streamer.readFloat(floatVal))
        waveguideStiffness_.store(std::clamp(floatVal, 0.0f, 1.0f));
    if (streamer.readFloat(floatVal))
        waveguidePickPosition_.store(std::clamp(floatVal, 0.0f, 1.0f));

    // --- Bow Exciter parameters (Spec 130, graceful fallback for old states) ---
    if (streamer.readFloat(floatVal))
        bowPressure_.store(std::clamp(floatVal, 0.0f, 1.0f));
    if (streamer.readFloat(floatVal))
        bowSpeed_.store(std::clamp(floatVal, 0.0f, 1.0f));
    if (streamer.readFloat(floatVal))
        bowPosition_.store(std::clamp(floatVal, 0.0f, 1.0f));
    if (streamer.readFloat(floatVal))
        bowOversampling_.store(std::clamp(floatVal, 0.0f, 1.0f));

    // --- Body Resonance parameters (Spec 131, graceful fallback for old states) ---
    if (streamer.readFloat(floatVal))
        bodySize_.store(std::clamp(floatVal, 0.0f, 1.0f));
    if (streamer.readFloat(floatVal))
        bodyMaterial_.store(std::clamp(floatVal, 0.0f, 1.0f));
    if (streamer.readFloat(floatVal))
        bodyMix_.store(std::clamp(floatVal, 0.0f, 1.0f));

    // --- Sympathetic Resonance parameters (Spec 132, graceful fallback) ---
    // Old presets without these fields will use defaults (amount=0.0, decay=0.5)
    if (streamer.readFloat(floatVal))
        sympatheticAmount_.store(std::clamp(floatVal, 0.0f, 1.0f));
    if (streamer.readFloat(floatVal))
        sympatheticDecay_.store(std::clamp(floatVal, 0.0f, 1.0f));

    // SharedDisplayBridge: try to read instance ID from state trailer
    {
        Steinberg::int32 marker = 0;
        Steinberg::int64 storedId = 0;
        if (streamer.readInt32(marker) && marker == kInstanceIdMarker
            && streamer.readInt64(storedId))
        {
            Krate::Plugins::SharedDisplayBridge::instance().unregisterInstance(instanceId_);
            instanceId_ = static_cast<uint64_t>(storedId);
            Krate::Plugins::SharedDisplayBridge::instance().registerInstance(
                instanceId_, &sharedDisplay_);
        }
    }

    return Steinberg::kResultOk;
}

} // namespace Innexus
