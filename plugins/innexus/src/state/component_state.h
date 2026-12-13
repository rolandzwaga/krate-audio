#pragma once

// ==============================================================================
// Innexus component state: one struct, one writer, one reader
// ==============================================================================
// Everything that touches the component-state format goes through these
// (state-path audit Phase 5, T9.8):
// - Processor::getState: Processor::captureState, then writeComponentState.
// - Processor::setState: readComponentState, then Processor::applyState.
// - Controller::setComponentState (and so the preset browser's load mirror):
//   readComponentState, then componentStateToController.
// - The factory preset generator (tools/innexus_preset_generator.cpp) fills a
//   ComponentState, writeComponentState, Processor::setState, one block,
//   Processor::getState (route C).
//
// ONE UNIT PER FIELD (version 3): the state stores exactly the units this
// struct holds, which are the processor's own, so getState(setState(x)) is a
// byte fixed point. Versions 1 and 2 stored the harmonic level, the residual
// level and the transient emphasis as plain 0..2 and the residual brightness as
// plain -1..+1; readComponentState migrates them (parameters/state_ranges.h).
// Version 1 also carried a timbral blend after the harmonic memory, discarded.
//
// VERSION 4 (block-rate audit T6.17, BR-059, ruling R23 (b)): version 3's
// layout. Before it, Body Size and Body Material never reached the body
// resonator, so a stream of version 3 or lower loads both at their defaults
// (restoreInertBodyShape), the sound it had; from version 4 they act.
//
// A field the stream does not reach, or carries invalid, takes its default (a
// load is decided by the stream alone); the defaults are a fresh processor's.
// The stream ends with the instance-ID trailer (kInstanceIdMarker + uint64),
// the SharedDisplayBridge Tier 3 fallback: not state, carried alongside.
// ==============================================================================

#include "dsp/dual_stft_config.h"         // kShortWindowConfig: the residual frames' analysis sizes
#include "parameters/innexus_params.h"  // releaseTimeToNormalized
#include "parameters/state_ranges.h"
#include "plugin_ids.h"

#include <krate/dsp/processors/harmonic_snapshot.h>
#include <krate/dsp/processors/residual_types.h>

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ibstream.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace Innexus {

/// Tags the instance ID that ends the state stream ("KRAT", SharedDisplayBridge Tier 3 fallback)
inline constexpr Steinberg::int32 kInstanceIdMarker = 0x4B524154;

/// What one Innexus component state holds, in the processor's units; the defaults are a fresh processor's.
struct ComponentState {
    // M1
    float releaseTimeMs = 100.0f;
    float inharmonicityAmount = 1.0f;
    float masterGain = 1.0f;
    float bypass = 0.0f;
    std::string filePath;  ///< the analysed sample's path (FR-056); empty: none

    // M2 (FR-027), normalized 0..1 as the processor holds them (version 3)
    float harmonicLevel = 0.5f;
    float residualLevel = 0.15f;
    float residualBrightness = 0.5f;
    float transientEmphasis = 0.0f;
    std::vector<Krate::DSP::ResidualFrame> residualFrames;  ///< empty: none stored
    std::int32_t analysisFFTSize = 0;
    std::int32_t analysisHopSize = 0;

    // M3 (sidechain)
    std::int32_t inputSource = 0;  ///< 0 sample, 1 sidechain
    std::int32_t latencyMode = 0;  ///< 0 low latency, 1 high precision

    // M4 (musical control)
    std::int8_t freeze = 0;
    float morphPosition = 0.0f;
    std::int32_t harmonicFilterType = 0;  ///< index 0..4
    float responsiveness = 0.5f;

    // M5 (harmonic memory)
    std::int32_t selectedSlot = 0;  ///< 0..7
    std::array<Krate::DSP::MemorySlot, 8> memorySlots{};  ///< snapshot when occupied, and the per-slot ADSR

    // M6 (creative extensions)
    float stereoSpread = 0.0f;
    float evolutionEnable = 0.0f;
    float evolutionSpeed = 0.0f;
    float evolutionDepth = 0.5f;
    float evolutionMode = 0.0f;
    float mod1Enable = 0.0f;
    float mod1Waveform = 0.0f;
    float mod1Rate = 0.0f;
    float mod1Depth = 0.0f;
    float mod1RangeStart = 0.0f;
    float mod1RangeEnd = 1.0f;
    float mod1Target = 0.0f;
    float mod2Enable = 0.0f;
    float mod2Waveform = 0.0f;
    float mod2Rate = 0.0f;
    float mod2Depth = 0.0f;
    float mod2RangeStart = 0.0f;
    float mod2RangeEnd = 1.0f;
    float mod2Target = 0.0f;
    float detuneSpread = 0.0f;
    float blendEnable = 0.0f;
    std::array<float, 8> blendSlotWeights{};
    float blendLiveWeight = 0.0f;

    // Harmonic physics
    float warmth = 0.0f;
    float coupling = 0.0f;
    float stability = 0.0f;
    float entropy = 0.0f;

    // Analysis feedback loop
    float feedbackAmount = 0.0f;
    float feedbackDecay = 0.2f;

    // ADSR envelope detection
    float adsrAttackMs = 10.0f;
    float adsrDecayMs = 100.0f;
    float adsrSustainLevel = 1.0f;
    float adsrReleaseMs = 100.0f;
    float adsrAmount = 0.0f;
    float adsrTimeScale = 1.0f;
    float adsrAttackCurve = 0.0f;
    float adsrDecayCurve = 0.0f;
    float adsrReleaseCurve = 0.0f;

    float partialCount = 0.0f;
    float mod1RateSync = 1.0f;
    float mod1NoteValue = 0.5f;
    float mod2RateSync = 1.0f;
    float mod2NoteValue = 0.5f;
    float voiceMode = 0.0f;

    // Physical modelling (Spec 127-132)
    float physModelMix = 0.0f;
    float resonanceDecay = 0.5f;  ///< seconds, 0.01..5
    float resonanceBrightness = 0.5f;
    float resonanceStretch = 0.0f;
    float resonanceScatter = 0.0f;
    float exciterType = 0.0f;
    float impactHardness = 0.5f;
    float impactMass = 0.3f;
    float impactBrightness = 0.5f;
    float impactPosition = 0.13f;
    float resonanceType = 0.0f;
    float waveguideStiffness = 0.0f;
    float waveguidePickPosition = 0.13f;
    float bowPressure = 0.3f;
    float bowSpeed = 0.5f;
    float bowPosition = 0.13f;
    float bowOversampling = 0.0f;
    float bodySize = 0.5f;
    float bodyMaterial = 0.5f;
    float bodyMix = 0.0f;
    float sympatheticAmount = 0.0f;
    float sympatheticDecay = 0.5f;

    // The instance-ID trailer (read only; the writer takes the ID it ends with as an argument)
    bool hasInstanceId = false;
    std::uint64_t instanceId = 0;
};

/// Writes @p s as an Innexus component state (kCurrentStateVersion) into @p state, ending with the instance-ID
/// trailer (kInstanceIdMarker + @p instanceId, 12 bytes).
inline Steinberg::tresult writeComponentState(const ComponentState& s, std::uint64_t instanceId,
                                              Steinberg::IBStream* state)
{
    if (state == nullptr)
        return Steinberg::kResultFalse;

    Steinberg::IBStreamer streamer(state, kLittleEndian);
    streamer.writeInt32(kCurrentStateVersion);

    // --- M1 parameters ---
    streamer.writeFloat(s.releaseTimeMs);
    streamer.writeFloat(s.inharmonicityAmount);
    streamer.writeFloat(s.masterGain);
    streamer.writeFloat(s.bypass);

    // Sample file path (FR-056): IBStream::write takes a non-const buffer, so the path is written from a copy
    std::string path = s.filePath;
    const auto pathLen = static_cast<Steinberg::int32>(path.size());
    streamer.writeInt32(pathLen);
    if (pathLen > 0)
        state->write(path.data(), pathLen, nullptr);

    // --- M2 parameters (FR-027), normalized ---
    streamer.writeFloat(s.harmonicLevel);
    streamer.writeFloat(s.residualLevel);
    streamer.writeFloat(s.residualBrightness);
    streamer.writeFloat(s.transientEmphasis);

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
            streamer.writeInt8(frame.transientFlag ? static_cast<Steinberg::int8>(1) : static_cast<Steinberg::int8>(0));
        }
    }
    else
    {
        streamer.writeInt32(0);  // residualFrameCount = 0
        streamer.writeInt32(0);  // analysisFFTSize
        streamer.writeInt32(0);  // analysisHopSize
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
    for (const auto& slot : s.memorySlots)  // FR-020b
    {
        streamer.writeInt8(slot.occupied ? static_cast<Steinberg::int8>(1) : static_cast<Steinberg::int8>(0));
        if (!slot.occupied)
            continue;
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

    // --- M6 parameters (creative extensions) ---
    for (const float v : {s.stereoSpread, s.evolutionEnable, s.evolutionSpeed, s.evolutionDepth, s.evolutionMode,
                          s.mod1Enable, s.mod1Waveform, s.mod1Rate, s.mod1Depth, s.mod1RangeStart, s.mod1RangeEnd,
                          s.mod1Target, s.mod2Enable, s.mod2Waveform, s.mod2Rate, s.mod2Depth, s.mod2RangeStart,
                          s.mod2RangeEnd, s.mod2Target, s.detuneSpread, s.blendEnable})
        streamer.writeFloat(v);
    for (const float w : s.blendSlotWeights)
        streamer.writeFloat(w);
    streamer.writeFloat(s.blendLiveWeight);

    // --- Harmonic physics, analysis feedback, ADSR detection ---
    for (const float v : {s.warmth, s.coupling, s.stability, s.entropy, s.feedbackAmount, s.feedbackDecay,
                          s.adsrAttackMs, s.adsrDecayMs, s.adsrSustainLevel, s.adsrReleaseMs, s.adsrAmount,
                          s.adsrTimeScale, s.adsrAttackCurve, s.adsrDecayCurve, s.adsrReleaseCurve})
        streamer.writeFloat(v);

    // Per-slot ADSR data
    for (const auto& slot : s.memorySlots)
    {
        for (const float v : {slot.adsrAttackMs, slot.adsrDecayMs, slot.adsrSustainLevel, slot.adsrReleaseMs,
                              slot.adsrAmount, slot.adsrTimeScale, slot.adsrAttackCurve, slot.adsrDecayCurve,
                              slot.adsrReleaseCurve})
            streamer.writeFloat(v);
    }

    // --- Partial count, modulator tempo sync, voice mode, physical modelling (Spec 127-132) ---
    for (const float v :
         {s.partialCount, s.mod1RateSync, s.mod1NoteValue, s.mod2RateSync, s.mod2NoteValue, s.voiceMode,
          s.physModelMix, s.resonanceDecay, s.resonanceBrightness, s.resonanceStretch, s.resonanceScatter,
          s.exciterType, s.impactHardness, s.impactMass, s.impactBrightness, s.impactPosition, s.resonanceType,
          s.waveguideStiffness, s.waveguidePickPosition, s.bowPressure, s.bowSpeed, s.bowPosition, s.bowOversampling,
          s.bodySize, s.bodyMaterial, s.bodyMix, s.sympatheticAmount, s.sympatheticDecay})
        streamer.writeFloat(v);

    // SharedDisplayBridge: the instance-ID trailer (Tier 3 fallback)
    streamer.writeInt32(kInstanceIdMarker);
    streamer.writeInt64(static_cast<Steinberg::int64>(instanceId));

    return Steinberg::kResultOk;
}

namespace component_state_detail {

/// One stream float into @p field through @p map, when the stream still has one.
template <typename Map>
void readFloat(Steinberg::IBStreamer& streamer, float& field, Map map)
{
    float v = 0.0f;
    if (streamer.readFloat(v))
        field = map(v);
}

inline float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }
inline float flag(float v) { return v > 0.5f ? 1.0f : 0.0f; }

}  // namespace component_state_detail

/// Body Size and Body Material at their defaults (kBodySizeId / kBodyMaterialId's registered 0.5): the values every
/// state written before version 4 rendered with, whatever it stored (BR-059, ruling R23 (b)). Also applied by the
/// factory preset generator, whose per-preset values never acted before the fix.
inline void restoreInertBodyShape(ComponentState& s) noexcept
{
    s.bodySize = 0.5f;      // ComponentState::bodySize's default
    s.bodyMaterial = 0.5f;  // ComponentState::bodyMaterial's default
}

/// Reads an Innexus component state of any loadable version from @p state into @p out (which starts at a fresh
/// processor's values). kResultFalse, with @p out unchanged, for a stream too short to carry the version or of a
/// version this build cannot load: nothing may be applied from it.
inline Steinberg::tresult readComponentState(Steinberg::IBStream* state, ComponentState& out)
{
    using component_state_detail::clamp01;
    using component_state_detail::flag;
    using component_state_detail::readFloat;

    if (state == nullptr)
        return Steinberg::kResultFalse;

    Steinberg::IBStreamer streamer(state, kLittleEndian);
    Steinberg::int32 version = 0;
    if (!streamer.readInt32(version) || !isLoadableStateVersion(version))
        return Steinberg::kResultFalse;

    ComponentState s;
    const auto clampTo = [](float lo, float hi) { return [lo, hi](float v) { return std::clamp(v, lo, hi); }; };

    // --- M1 parameters ---
    readFloat(streamer, s.releaseTimeMs, clampTo(20.0f, 5000.0f));
    readFloat(streamer, s.inharmonicityAmount, clamp01);
    readFloat(streamer, s.masterGain, clamp01);
    readFloat(streamer, s.bypass, flag);

    // Sample file path (FR-056)
    Steinberg::int32 pathLen = 0;
    if (streamer.readInt32(pathLen) && pathLen > 0 && pathLen < 4096)
    {
        std::string path(static_cast<size_t>(pathLen), '\0');
        Steinberg::int32 bytesRead = 0;
        if (state->read(path.data(), pathLen, &bytesRead) == Steinberg::kResultOk && bytesRead == pathLen)
            s.filePath = path;
    }

    // --- M2 parameters (FR-027): normalized from version 3; plain before (the migration) ---
    if (version >= 3)
    {
        readFloat(streamer, s.harmonicLevel, clamp01);
        readFloat(streamer, s.residualLevel, clamp01);
        readFloat(streamer, s.residualBrightness, clamp01);
        readFloat(streamer, s.transientEmphasis, clamp01);
    }
    else
    {
        const auto level = [](float plain) { return kLevelPlainRange.toNorm(std::clamp(plain, 0.0f, 2.0f)); };
        readFloat(streamer, s.harmonicLevel, level);
        readFloat(streamer, s.residualLevel, level);
        readFloat(streamer, s.residualBrightness,
                  [](float plain) { return kBrightnessPlainRange.toNorm(std::clamp(plain, -1.0f, 1.0f)); });
        readFloat(streamer, s.transientEmphasis, level);
    }

    // Residual frames: taken only when every frame read whole
    Steinberg::int32 frameCount = 0;
    Steinberg::int32 fftSize = 0;
    Steinberg::int32 hopSize = 0;
    if (streamer.readInt32(frameCount) && streamer.readInt32(fftSize) && streamer.readInt32(hopSize) &&
        frameCount > 0)
    {
        std::vector<Krate::DSP::ResidualFrame> frames;
        frames.reserve(static_cast<size_t>(frameCount));
        bool readOk = true;
        for (Steinberg::int32 f = 0; f < frameCount && readOk; ++f)
        {
            Krate::DSP::ResidualFrame frame;
            float v = 0.0f;
            for (size_t b = 0; b < Krate::DSP::kResidualBands && readOk; ++b)
            {
                readOk = streamer.readFloat(v);
                frame.bandEnergies[b] = std::max(v, 0.0f);
            }
            readOk = readOk && streamer.readFloat(v);
            frame.totalEnergy = std::max(v, 0.0f);
            Steinberg::int8 transientByte = 0;
            readOk = readOk && streamer.readInt8(transientByte);
            frame.transientFlag = (transientByte != 0);
            if (readOk)
                frames.push_back(frame);
        }
        // Taken only at the analyzer's sizes (kShortWindowConfig, the only sizes SampleAnalyzer has
        // ever written): the voices' residual synths are prepared for them off the audio thread, and
        // frames that claim other sizes (a state this plugin never wrote) would make the next sample
        // load re-prepare every voice inside process(). Rejected frames load as none (read whole, so
        // the fields after them stay aligned).
        const bool analyzerSizes = std::cmp_equal(fftSize, kShortWindowConfig.fftSize) &&
                                   std::cmp_equal(hopSize, kShortWindowConfig.hopSize);
        if (readOk && !frames.empty() && analyzerSizes)
        {
            s.residualFrames = std::move(frames);
            s.analysisFFTSize = fftSize;
            s.analysisHopSize = hopSize;
        }
    }

    // --- M3 parameters (sidechain) ---
    Steinberg::int32 intVal = 0;
    if (streamer.readInt32(intVal))
        s.inputSource = intVal > 0 ? 1 : 0;
    if (streamer.readInt32(intVal))
        s.latencyMode = intVal > 0 ? 1 : 0;

    // --- M4 parameters (musical control) ---
    Steinberg::int8 freezeByte = 0;
    if (streamer.readInt8(freezeByte))
        s.freeze = freezeByte != 0 ? 1 : 0;
    readFloat(streamer, s.morphPosition, clamp01);
    if (streamer.readInt32(intVal))
        s.harmonicFilterType = std::clamp(intVal, Steinberg::int32{0}, Steinberg::int32{4});
    readFloat(streamer, s.responsiveness, clamp01);

    // --- M5 parameters (harmonic memory) ---
    if (streamer.readInt32(intVal))
        s.selectedSlot = std::clamp(intVal, Steinberg::int32{0}, Steinberg::int32{7});
    for (auto& slot : s.memorySlots)
    {
        Steinberg::int8 occupiedByte = 0;
        if (!streamer.readInt8(occupiedByte) || occupiedByte == 0)
            continue;
        auto& snap = slot.snapshot;
        float v = 0.0f;
        bool readOk = streamer.readFloat(v);
        snap.f0Reference = v;
        Steinberg::int32 numPartials = 0;
        readOk = readOk && streamer.readInt32(numPartials);
        snap.numPartials = static_cast<int>(
            std::clamp(numPartials, Steinberg::int32{0}, static_cast<Steinberg::int32>(Krate::DSP::kMaxPartials)));
        for (auto* values : {snap.relativeFreqs.data(), snap.normalizedAmps.data(), snap.phases.data(),
                             snap.inharmonicDeviation.data()})
        {
            for (size_t i = 0; i < Krate::DSP::kMaxPartials && readOk; ++i)
            {
                readOk = streamer.readFloat(v);
                values[i] = v;
            }
        }
        for (size_t i = 0; i < Krate::DSP::kResidualBands && readOk; ++i)
        {
            readOk = streamer.readFloat(v);
            snap.residualBands[i] = v;
        }
        for (float* field : {&snap.residualEnergy, &snap.globalAmplitude, &snap.spectralCentroid, &snap.brightness})
        {
            readOk = readOk && streamer.readFloat(v);
            *field = v;
        }
        slot.occupied = readOk;
        if (!readOk)
            snap = Krate::DSP::HarmonicSnapshot{};
    }

    // --- M6 parameters (creative extensions) ---
    if (version == 1)
    {
        float timbralBlend = 0.0f;
        static_cast<void>(streamer.readFloat(timbralBlend));  // version 1's timbral blend: gone, discarded
    }
    readFloat(streamer, s.stereoSpread, clamp01);
    readFloat(streamer, s.evolutionEnable, flag);
    readFloat(streamer, s.evolutionSpeed, clamp01);
    readFloat(streamer, s.evolutionDepth, clamp01);
    readFloat(streamer, s.evolutionMode, clamp01);
    readFloat(streamer, s.mod1Enable, flag);
    for (float* field : {&s.mod1Waveform, &s.mod1Rate, &s.mod1Depth, &s.mod1RangeStart, &s.mod1RangeEnd, &s.mod1Target})
        readFloat(streamer, *field, clamp01);
    readFloat(streamer, s.mod2Enable, flag);
    for (float* field : {&s.mod2Waveform, &s.mod2Rate, &s.mod2Depth, &s.mod2RangeStart, &s.mod2RangeEnd, &s.mod2Target,
                         &s.detuneSpread})
        readFloat(streamer, *field, clamp01);
    readFloat(streamer, s.blendEnable, flag);
    for (float& weight : s.blendSlotWeights)
        readFloat(streamer, weight, clamp01);
    readFloat(streamer, s.blendLiveWeight, clamp01);

    // --- Harmonic physics, analysis feedback ---
    for (float* field : {&s.warmth, &s.coupling, &s.stability, &s.entropy, &s.feedbackAmount, &s.feedbackDecay})
        readFloat(streamer, *field, clamp01);

    // --- ADSR envelope detection ---
    const auto timeMs = clampTo(1.0f, 5000.0f);
    const auto timeScale = clampTo(0.25f, 4.0f);
    const auto curve = clampTo(-1.0f, 1.0f);
    readFloat(streamer, s.adsrAttackMs, timeMs);
    readFloat(streamer, s.adsrDecayMs, timeMs);
    readFloat(streamer, s.adsrSustainLevel, clamp01);
    readFloat(streamer, s.adsrReleaseMs, timeMs);
    readFloat(streamer, s.adsrAmount, clamp01);
    readFloat(streamer, s.adsrTimeScale, timeScale);
    readFloat(streamer, s.adsrAttackCurve, curve);
    readFloat(streamer, s.adsrDecayCurve, curve);
    readFloat(streamer, s.adsrReleaseCurve, curve);
    for (auto& slot : s.memorySlots)
    {
        readFloat(streamer, slot.adsrAttackMs, timeMs);
        readFloat(streamer, slot.adsrDecayMs, timeMs);
        readFloat(streamer, slot.adsrSustainLevel, clamp01);
        readFloat(streamer, slot.adsrReleaseMs, timeMs);
        readFloat(streamer, slot.adsrAmount, clamp01);
        readFloat(streamer, slot.adsrTimeScale, timeScale);
        readFloat(streamer, slot.adsrAttackCurve, curve);
        readFloat(streamer, slot.adsrDecayCurve, curve);
        readFloat(streamer, slot.adsrReleaseCurve, curve);
    }

    // --- Partial count, modulator tempo sync, voice mode ---
    readFloat(streamer, s.partialCount, clamp01);
    readFloat(streamer, s.mod1RateSync, flag);
    readFloat(streamer, s.mod1NoteValue, clamp01);
    readFloat(streamer, s.mod2RateSync, flag);
    readFloat(streamer, s.mod2NoteValue, clamp01);
    readFloat(streamer, s.voiceMode, clamp01);

    // --- Physical modelling (Spec 127-132) ---
    readFloat(streamer, s.physModelMix, clamp01);
    readFloat(streamer, s.resonanceDecay, clampTo(0.01f, 5.0f));
    for (float* field :
         {&s.resonanceBrightness, &s.resonanceStretch, &s.resonanceScatter, &s.exciterType, &s.impactHardness,
          &s.impactMass, &s.impactBrightness, &s.impactPosition, &s.resonanceType, &s.waveguideStiffness,
          &s.waveguidePickPosition, &s.bowPressure, &s.bowSpeed, &s.bowPosition, &s.bowOversampling, &s.bodySize,
          &s.bodyMaterial, &s.bodyMix, &s.sympatheticAmount, &s.sympatheticDecay})
        readFloat(streamer, *field, clamp01);
    if (version <= 3)
        restoreInertBodyShape(s);

    // SharedDisplayBridge: the instance-ID trailer
    Steinberg::int32 marker = 0;
    Steinberg::int64 storedId = 0;
    if (streamer.readInt32(marker) && marker == kInstanceIdMarker && streamer.readInt64(storedId))
    {
        s.hasInstanceId = true;
        s.instanceId = static_cast<std::uint64_t>(storedId);
    }

    out = std::move(s);
    return Steinberg::kResultOk;
}

/// Every parameter @p s sets, as normalized values through @p setParam(ParamID, double).
template <typename SetParamFunc>
void componentStateToController(const ComponentState& s, const SetParamFunc& setParam)
{
    const auto unit = [&setParam](Steinberg::Vst::ParamID id, float v) { setParam(id, static_cast<double>(v)); };
    const auto logMs = [](float ms) { return std::log(static_cast<double>(ms) / 1.0) / std::log(5000.0 / 1.0); };
    const auto bipolar = [](float v) { return (static_cast<double>(v) + 1.0) / 2.0; };

    // M1
    setParam(kReleaseTimeId, releaseTimeToNormalized(s.releaseTimeMs));
    unit(kInharmonicityAmountId, s.inharmonicityAmount);
    unit(kMasterGainId, s.masterGain);
    unit(kBypassId, s.bypass);
    // M2 (normalized in the state)
    unit(kHarmonicLevelId, s.harmonicLevel);
    unit(kResidualLevelId, s.residualLevel);
    unit(kResidualBrightnessId, s.residualBrightness);
    unit(kTransientEmphasisId, s.transientEmphasis);
    // M3
    setParam(kInputSourceId, static_cast<double>(s.inputSource));
    setParam(kLatencyModeId, static_cast<double>(s.latencyMode));
    // M4
    setParam(kFreezeId, s.freeze != 0 ? 1.0 : 0.0);
    unit(kMorphPositionId, s.morphPosition);
    setParam(kHarmonicFilterTypeId, static_cast<double>(s.harmonicFilterType) / 4.0);
    unit(kResponsivenessId, s.responsiveness);
    // M5: the recall / capture triggers are momentary
    setParam(kMemorySlotId, static_cast<double>(s.selectedSlot) / 7.0);
    setParam(kMemoryCaptureId, 0.0);
    setParam(kMemoryRecallId, 0.0);
    // M6
    unit(kStereoSpreadId, s.stereoSpread);
    unit(kEvolutionEnableId, s.evolutionEnable);
    unit(kEvolutionSpeedId, s.evolutionSpeed);
    unit(kEvolutionDepthId, s.evolutionDepth);
    unit(kEvolutionModeId, s.evolutionMode);
    unit(kMod1EnableId, s.mod1Enable);
    unit(kMod1WaveformId, s.mod1Waveform);
    unit(kMod1RateId, s.mod1Rate);
    unit(kMod1DepthId, s.mod1Depth);
    unit(kMod1RangeStartId, s.mod1RangeStart);
    unit(kMod1RangeEndId, s.mod1RangeEnd);
    unit(kMod1TargetId, s.mod1Target);
    unit(kMod2EnableId, s.mod2Enable);
    unit(kMod2WaveformId, s.mod2Waveform);
    unit(kMod2RateId, s.mod2Rate);
    unit(kMod2DepthId, s.mod2Depth);
    unit(kMod2RangeStartId, s.mod2RangeStart);
    unit(kMod2RangeEndId, s.mod2RangeEnd);
    unit(kMod2TargetId, s.mod2Target);
    unit(kDetuneSpreadId, s.detuneSpread);
    unit(kBlendEnableId, s.blendEnable);
    const std::array<Steinberg::Vst::ParamID, 8> weightIds{kBlendSlotWeight1Id, kBlendSlotWeight2Id,
                                                           kBlendSlotWeight3Id, kBlendSlotWeight4Id,
                                                           kBlendSlotWeight5Id, kBlendSlotWeight6Id,
                                                           kBlendSlotWeight7Id, kBlendSlotWeight8Id};
    for (size_t i = 0; i < weightIds.size(); ++i)
        unit(weightIds[i], s.blendSlotWeights[i]);
    unit(kBlendLiveWeightId, s.blendLiveWeight);
    // Harmonic physics, analysis feedback
    unit(kWarmthId, s.warmth);
    unit(kCouplingId, s.coupling);
    unit(kStabilityId, s.stability);
    unit(kEntropyId, s.entropy);
    unit(kAnalysisFeedbackId, s.feedbackAmount);
    unit(kAnalysisFeedbackDecayId, s.feedbackDecay);
    // ADSR detection: times 1..5000 ms on a log law, time scale 0.25..4, curves -1..+1
    setParam(kAdsrAttackId, logMs(s.adsrAttackMs));
    setParam(kAdsrDecayId, logMs(s.adsrDecayMs));
    unit(kAdsrSustainId, s.adsrSustainLevel);
    setParam(kAdsrReleaseId, logMs(s.adsrReleaseMs));
    unit(kAdsrAmountId, s.adsrAmount);
    setParam(kAdsrTimeScaleId, (static_cast<double>(s.adsrTimeScale) - 0.25) / (4.0 - 0.25));
    setParam(kAdsrAttackCurveId, bipolar(s.adsrAttackCurve));
    setParam(kAdsrDecayCurveId, bipolar(s.adsrDecayCurve));
    setParam(kAdsrReleaseCurveId, bipolar(s.adsrReleaseCurve));
    // Partial count, modulator tempo sync, voice mode
    unit(kPartialCountId, s.partialCount);
    unit(kMod1RateSyncId, s.mod1RateSync);
    unit(kMod1NoteValueId, s.mod1NoteValue);
    unit(kMod2RateSyncId, s.mod2RateSync);
    unit(kMod2NoteValueId, s.mod2NoteValue);
    unit(kVoiceModeId, s.voiceMode);
    // Physical modelling: the decay is seconds in the state, its parameter the log law's position
    unit(kPhysModelMixId, s.physModelMix);
    setParam(kResonanceDecayId,
             static_cast<double>(std::clamp(ResonanceDecayRange::toNorm(s.resonanceDecay), 0.0f, 1.0f)));
    unit(kResonanceBrightnessId, s.resonanceBrightness);
    unit(kResonanceStretchId, s.resonanceStretch);
    unit(kResonanceScatterId, s.resonanceScatter);
    unit(kExciterTypeId, s.exciterType);
    unit(kImpactHardnessId, s.impactHardness);
    unit(kImpactMassId, s.impactMass);
    unit(kImpactBrightnessId, s.impactBrightness);
    unit(kImpactPositionId, s.impactPosition);
    unit(kResonanceTypeId, s.resonanceType);
    unit(kWaveguideStiffnessId, s.waveguideStiffness);
    unit(kWaveguidePickPositionId, s.waveguidePickPosition);
    unit(kBowPressureId, s.bowPressure);
    unit(kBowSpeedId, s.bowSpeed);
    unit(kBowPositionId, s.bowPosition);
    unit(kBowOversamplingId, s.bowOversampling);
    unit(kBodySizeId, s.bodySize);
    unit(kBodyMaterialId, s.bodyMaterial);
    unit(kBodyMixId, s.bodyMix);
    unit(kSympatheticAmountId, s.sympatheticAmount);
    unit(kSympatheticDecayId, s.sympatheticDecay);
}

}  // namespace Innexus
