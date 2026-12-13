// ==============================================================================
// Disrumpo component state: the one writer and the one reader (state/component_state.h)
// ==============================================================================

#include "state/component_state.h"

#include "dsp/shape_slot_descriptors.h"

#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/core/note_value.h>

#include <algorithm>
#include <cstdint>

namespace Disrumpo {

Steinberg::tresult writeComponentState(const ComponentState& s, std::uint64_t instanceId,
                                       Steinberg::IBStreamer& streamer) {
    // Write version first (MUST be first per FR-020)
    if (!streamer.writeInt32(kPresetVersion)) {
        return Steinberg::kResultFalse;
    }

    // Write global parameters in order (per data-model.md Section 3)
    if (!streamer.writeFloat(s.inputGain)) {
        return Steinberg::kResultFalse;
    }
    if (!streamer.writeFloat(s.outputGain)) {
        return Steinberg::kResultFalse;
    }
    if (!streamer.writeFloat(s.globalMix)) {
        return Steinberg::kResultFalse;
    }

    // FR-037: Band management state (v2+)
    // Band count
    if (!streamer.writeInt32(s.bandCount)) {
        return Steinberg::kResultFalse;
    }

    // Per-band state for all 8 bands (fixed for format stability)
    for (int b = 0; b < kMaxBands; ++b) {
        const auto& bs = s.bandStates[static_cast<size_t>(b)];
        if (!streamer.writeFloat(bs.gainDb)) return Steinberg::kResultFalse;
        if (!streamer.writeFloat(bs.pan)) return Steinberg::kResultFalse;
        if (!streamer.writeInt8(static_cast<Steinberg::int8>(bs.solo ? 1 : 0))) return Steinberg::kResultFalse;
        if (!streamer.writeInt8(static_cast<Steinberg::int8>(bs.bypass ? 1 : 0))) return Steinberg::kResultFalse;
        if (!streamer.writeInt8(static_cast<Steinberg::int8>(bs.mute ? 1 : 0))) return Steinberg::kResultFalse;
    }

    // Crossover frequencies (7 floats)
    for (float freq : s.crossoverHz) {
        if (!streamer.writeFloat(freq)) return Steinberg::kResultFalse;
    }

    // =========================================================================
    // Sweep System State (v4+) — SC-012
    // =========================================================================

    // Sweep Core (6 values). Frequency, width and intensity are the user's base values. From v14 every field is
    // written in the state's own units (Hz, ms, degrees): no conversion here (one unit per field).
    if (!streamer.writeInt8(static_cast<Steinberg::int8>(s.sweepEnabled ? 1 : 0)))
        return Steinberg::kResultFalse;
    if (!streamer.writeFloat(s.sweepFrequencyHz))
        return Steinberg::kResultFalse;
    if (!streamer.writeFloat(s.sweepWidthNorm))
        return Steinberg::kResultFalse;
    if (!streamer.writeFloat(s.sweepIntensityNorm))
        return Steinberg::kResultFalse;
    if (!streamer.writeInt8(static_cast<Steinberg::int8>(s.sweepFalloff)))
        return Steinberg::kResultFalse;
    if (!streamer.writeInt8(static_cast<Steinberg::int8>(s.sweepMorphLink)))
        return Steinberg::kResultFalse;

    // LFO (6 values)
    if (!streamer.writeInt8(static_cast<Steinberg::int8>(s.sweepLfoEnabled ? 1 : 0)))
        return Steinberg::kResultFalse;
    if (!streamer.writeFloat(s.sweepLfoRateHz)) return Steinberg::kResultFalse;
    if (!streamer.writeInt8(static_cast<Steinberg::int8>(s.sweepLfoWaveform)))
        return Steinberg::kResultFalse;
    if (!streamer.writeFloat(s.sweepLfoDepth))
        return Steinberg::kResultFalse;
    if (!streamer.writeInt8(static_cast<Steinberg::int8>(s.sweepLfoSync ? 1 : 0)))
        return Steinberg::kResultFalse;
    // Encoded as the standard dropdown index (0-20, kNoteValueDropdownMapping)
    if (!streamer.writeInt8(static_cast<Steinberg::int8>(noteToStreamIndex(s.sweepLfoNoteValue, s.sweepLfoNoteModifier))))
        return Steinberg::kResultFalse;

    // Envelope (4 values)
    if (!streamer.writeInt8(static_cast<Steinberg::int8>(s.sweepEnvEnabled ? 1 : 0)))
        return Steinberg::kResultFalse;
    if (!streamer.writeFloat(s.sweepEnvAttackMs))
        return Steinberg::kResultFalse;
    if (!streamer.writeFloat(s.sweepEnvReleaseMs))
        return Steinberg::kResultFalse;
    if (!streamer.writeFloat(s.sweepEnvSensitivity))
        return Steinberg::kResultFalse;

    // Custom Curve breakpoints
    {
        int32_t pointCount = static_cast<int32_t>(s.customCurve.getBreakpointCount());
        if (!streamer.writeInt32(pointCount)) return Steinberg::kResultFalse;
        for (int32_t i = 0; i < pointCount; ++i) {
            auto bp = s.customCurve.getBreakpoint(i);
            if (!streamer.writeFloat(bp.x)) return Steinberg::kResultFalse;
            if (!streamer.writeFloat(bp.y)) return Steinberg::kResultFalse;
        }
    }

    // =========================================================================
    // Modulation System State (v5+) — SC-010
    // =========================================================================

    // --- Source Parameters ---

    // LFO 1 and LFO 2 (7 values each: rate[float], shape[int8], phase[float],
    //         sync[int8], noteValue[int8], unipolar[int8], retrigger[int8])
    for (const ModLfoState* lfo : {&s.lfo1, &s.lfo2}) {
        if (!streamer.writeFloat(lfo->rateHz)) return Steinberg::kResultFalse;
        if (!streamer.writeInt8(static_cast<Steinberg::int8>(lfo->waveform)))
            return Steinberg::kResultFalse;
        if (!streamer.writeFloat(lfo->phaseDeg))
            return Steinberg::kResultFalse;
        if (!streamer.writeInt8(static_cast<Steinberg::int8>(lfo->tempoSync ? 1 : 0)))
            return Steinberg::kResultFalse;
        if (!streamer.writeInt8(static_cast<Steinberg::int8>(noteToStreamIndex(lfo->noteValue, lfo->noteModifier))))
            return Steinberg::kResultFalse;
        if (!streamer.writeInt8(static_cast<Steinberg::int8>(lfo->unipolar ? 1 : 0)))
            return Steinberg::kResultFalse;
        if (!streamer.writeInt8(static_cast<Steinberg::int8>(lfo->retrigger ? 1 : 0)))
            return Steinberg::kResultFalse;
    }

    // Envelope Follower (4 values: attack[float], release[float], sensitivity[float], source[int8])
    if (!streamer.writeFloat(s.envFollowerAttackMs))
        return Steinberg::kResultFalse;
    if (!streamer.writeFloat(s.envFollowerReleaseMs))
        return Steinberg::kResultFalse;
    if (!streamer.writeFloat(s.envFollowerSensitivity))
        return Steinberg::kResultFalse;
    if (!streamer.writeInt8(static_cast<Steinberg::int8>(s.envFollowerSource)))
        return Steinberg::kResultFalse;

    // Random (3 values: rate[float], smoothness[float], sync[int8])
    if (!streamer.writeFloat(s.randomRateHz))
        return Steinberg::kResultFalse;
    if (!streamer.writeFloat(s.randomSmoothness))
        return Steinberg::kResultFalse;
    if (!streamer.writeInt8(static_cast<Steinberg::int8>(s.randomTempoSync ? 1 : 0)))
        return Steinberg::kResultFalse;

    // Chaos (3 values: model[int8], speed[float], coupling[float])
    if (!streamer.writeInt8(static_cast<Steinberg::int8>(s.chaosModel)))
        return Steinberg::kResultFalse;
    if (!streamer.writeFloat(s.chaosSpeed))
        return Steinberg::kResultFalse;
    if (!streamer.writeFloat(s.chaosCoupling))
        return Steinberg::kResultFalse;

    // Sample & Hold (3 values: source[int8], rate[float], slew[float])
    if (!streamer.writeInt8(static_cast<Steinberg::int8>(s.sampleHoldSource)))
        return Steinberg::kResultFalse;
    if (!streamer.writeFloat(s.sampleHoldRateHz))
        return Steinberg::kResultFalse;
    if (!streamer.writeFloat(s.sampleHoldSlewMs))
        return Steinberg::kResultFalse;

    // Pitch Follower (4 values: minHz[float], maxHz[float], confidence[float], trackingSpeed[float])
    if (!streamer.writeFloat(s.pitchFollowerMinHz))
        return Steinberg::kResultFalse;
    if (!streamer.writeFloat(s.pitchFollowerMaxHz))
        return Steinberg::kResultFalse;
    if (!streamer.writeFloat(s.pitchFollowerConfidence))
        return Steinberg::kResultFalse;
    if (!streamer.writeFloat(s.pitchFollowerTrackingMs))
        return Steinberg::kResultFalse;

    // Transient (3 values: sensitivity[float], attack[float], decay[float])
    if (!streamer.writeFloat(s.transientSensitivity))
        return Steinberg::kResultFalse;
    if (!streamer.writeFloat(s.transientAttackMs))
        return Steinberg::kResultFalse;
    if (!streamer.writeFloat(s.transientDecayMs))
        return Steinberg::kResultFalse;

    // Rungler (v11+: 4 values: rate[float], depth[float], bits[int8], loop[int8])
    if (!streamer.writeFloat(s.runglerRateHz))
        return Steinberg::kResultFalse;
    if (!streamer.writeFloat(s.runglerDepth))
        return Steinberg::kResultFalse;
    if (!streamer.writeInt8(static_cast<Steinberg::int8>(s.runglerBits)))
        return Steinberg::kResultFalse;
    if (!streamer.writeInt8(static_cast<Steinberg::int8>(s.runglerLoop ? 1 : 0)))
        return Steinberg::kResultFalse;

    // Macros (4 × 4 = 16 values: value[float], min[float], max[float], curve[int8])
    for (const auto& macro : s.macros) {
        if (!streamer.writeFloat(macro.value)) return Steinberg::kResultFalse;
        if (!streamer.writeFloat(macro.minOutput)) return Steinberg::kResultFalse;
        if (!streamer.writeFloat(macro.maxOutput)) return Steinberg::kResultFalse;
        if (!streamer.writeInt8(static_cast<Steinberg::int8>(macro.curve)))
            return Steinberg::kResultFalse;
    }

    // --- Routing Parameters (32 × 4 values: source[int8], dest[int32], amount[float], curve[int8]) ---
    for (const auto& routing : s.routings) {
        if (!streamer.writeInt8(static_cast<Steinberg::int8>(routing.source)))
            return Steinberg::kResultFalse;
        if (!streamer.writeInt32(static_cast<int32_t>(routing.destParamId)))
            return Steinberg::kResultFalse;
        if (!streamer.writeFloat(routing.amount))
            return Steinberg::kResultFalse;
        if (!streamer.writeInt8(static_cast<Steinberg::int8>(routing.curve)))
            return Steinberg::kResultFalse;
    }

    // =========================================================================
    // Morph Node State (v6+)
    // =========================================================================
    for (int b = 0; b < kMaxBands; ++b) {
        const auto& cache = s.morph[static_cast<size_t>(b)];

        // Band morph position & config (3 floats + 2 int8)
        if (!streamer.writeFloat(cache.morphX)) return Steinberg::kResultFalse;
        if (!streamer.writeFloat(cache.morphY)) return Steinberg::kResultFalse;
        if (!streamer.writeInt8(static_cast<Steinberg::int8>(cache.morphMode)))
            return Steinberg::kResultFalse;
        if (!streamer.writeInt8(static_cast<Steinberg::int8>(cache.activeNodeCount)))
            return Steinberg::kResultFalse;
        if (!streamer.writeFloat(cache.morphSmoothingMs))
            return Steinberg::kResultFalse;

        // v13: sweep -> morph link modes (X, Y)
        if (!streamer.writeInt8(static_cast<Steinberg::int8>(s.bandStates[static_cast<size_t>(b)].xLink)))
            return Steinberg::kResultFalse;
        if (!streamer.writeInt8(static_cast<Steinberg::int8>(s.bandStates[static_cast<size_t>(b)].yLink)))
            return Steinberg::kResultFalse;

        // Per-node state (4 nodes × 7 values each)
        for (int n = 0; n < kMaxMorphNodes; ++n) {
            const auto& mn = cache.nodes[static_cast<size_t>(n)];
            if (!streamer.writeInt8(static_cast<Steinberg::int8>(mn.type)))
                return Steinberg::kResultFalse;
            if (!streamer.writeFloat(mn.commonParams.drive)) return Steinberg::kResultFalse;
            if (!streamer.writeFloat(mn.commonParams.mix)) return Steinberg::kResultFalse;
            if (!streamer.writeFloat(mn.commonParams.toneHz)) return Steinberg::kResultFalse;
            if (!streamer.writeFloat(mn.params.bias)) return Steinberg::kResultFalse;
            if (!streamer.writeFloat(mn.params.folds)) return Steinberg::kResultFalse;
            if (!streamer.writeFloat(mn.params.bitDepth)) return Steinberg::kResultFalse;

            // v9: Shape parameter slots
            for (float slotValue : mn.shapeSlots) {
                if (!streamer.writeFloat(slotValue)) return Steinberg::kResultFalse;
            }

            // v9: Per-type shadow storage (26 types × 10 slots)
            const auto& shadow = cache.shapeShadow[static_cast<size_t>(n)];
            for (const auto& typeSlot : shadow.typeSlots) {
                for (float slotValue : typeSlot) {
                    if (!streamer.writeFloat(slotValue))
                        return Steinberg::kResultFalse;
                }
            }
        }
    }

    // MorphPad node positions (a tagged trailer block after every earlier layout, so an older plugin
    // ignores it): marker, then band x node x (posX, posY, linePos)
    if (!streamer.writeInt32(kNodePositionsMarker)) return Steinberg::kResultFalse;
    for (int b = 0; b < kMaxBands; ++b) {
        for (int n = 0; n < kMaxMorphNodes; ++n) {
            const auto& mn = s.morph[static_cast<size_t>(b)].nodes[static_cast<size_t>(n)];
            if (!streamer.writeFloat(mn.posX)) return Steinberg::kResultFalse;
            if (!streamer.writeFloat(mn.posY)) return Steinberg::kResultFalse;
            if (!streamer.writeFloat(mn.linePos)) return Steinberg::kResultFalse;
        }
    }

    // SharedDisplayBridge: the instance ID stays the stream's last 12 bytes (Tier 3 fallback)
    streamer.writeInt32(kInstanceIdMarker);
    streamer.writeInt64(static_cast<Steinberg::int64>(instanceId));

    return Steinberg::kResultOk;
}

namespace {

/// One field the state keeps in its own units: v14 and later store it so (a non-finite value keeps the seed, a
/// finite one is clamped to [@p lo, @p hi]); v13 and older store it normalized, and @p fromNorm converts it as
/// setState always did.
template <typename FromNorm>
void readOwnUnit(Steinberg::IBStreamer& streamer, bool ownUnits, float& field, FromNorm fromNorm, float lo,
                 float hi) noexcept {
    float stored = 0.0f;
    if (!streamer.readFloat(stored)) return;
    if (!ownUnits) {
        field = fromNorm(stored);
        return;
    }
    if (Krate::DSP::detail::isFinite(stored)) field = std::clamp(stored, lo, hi);
}

void readOwnUnit(Steinberg::IBStreamer& streamer, bool ownUnits, float& field, const LinearRange& range) noexcept {
    readOwnUnit(streamer, ownUnits, field, [&range](float norm) { return range.toPlain(norm); }, range.min,
                range.min + range.span);
}

void readLfoRate(Steinberg::IBStreamer& streamer, bool ownUnits, float& field) noexcept {
    readOwnUnit(streamer, ownUnits, field, [](float norm) { return lfoRateNormToHz(norm); }, kMinLfoRateHz,
                kMaxLfoRateHz);
}

/// Every section after the three globals. @return false when the stream ended before the band count.
bool readSections(Steinberg::IBStreamer& streamer, int32_t version, ComponentState& s) noexcept {
    const bool ownUnits = version >= kStateVersionOwnUnits;
    // FR-038: Band management state (v2+)
    if (version >= 2) {
        // Read band count
        int32_t bandCount = kDefaultBands;
        if (!streamer.readInt32(bandCount)) {
            // Use defaults if read fails
            return false;
        }
        s.hasBands = true;
        s.bandCount = std::clamp(bandCount, kMinBands, 4);

        // Read per-band state
        // v7 and earlier wrote 8 bands; v8+ writes 4 bands
        constexpr int kV7MaxBands = 8;
        const int streamBands = (version <= 7) ? kV7MaxBands : kMaxBands;
        for (int b = 0; b < streamBands; ++b) {
            float gainDb = 0.0f;
            float pan = 0.0f;
            Steinberg::int8 soloVal = 0;
            Steinberg::int8 bypassVal = 0;
            Steinberg::int8 muteVal = 0;

            if (!streamer.readFloat(gainDb)) gainDb = 0.0f;
            if (!streamer.readFloat(pan)) pan = 0.0f;
            if (!streamer.readInt8(soloVal)) soloVal = 0;
            if (!streamer.readInt8(bypassVal)) bypassVal = 0;
            if (!streamer.readInt8(muteVal)) muteVal = 0;

            if (b < kMaxBands) {
                auto& bs = s.bandStates[static_cast<size_t>(b)];
                bs.gainDb = std::clamp(gainDb, kMinBandGainDb, kMaxBandGainDb);
                bs.pan = std::clamp(pan, -1.0f, 1.0f);
                bs.solo = (soloVal != 0);
                bs.bypass = (bypassVal != 0);
                bs.mute = (muteVal != 0);
            }
            // else: discard data from bands 4-7 (v7 migration)
        }

        // Read crossover frequencies
        // v7 and earlier wrote 7 crossovers; v8+ writes 3
        const int streamCrossovers = (version <= 7) ? 7 : (kMaxBands - 1);
        for (int c = 0; c < streamCrossovers; ++c) {
            float freq = 1000.0f;  // Default
            if (!streamer.readFloat(freq)) break;

            if (c < kMaxBands - 1) {
                s.crossoverHz[static_cast<size_t>(c)] = freq;
                s.hasCrossover[static_cast<size_t>(c)] = true;
            }
            // else: discard crossovers 3-6 (v7 migration)
        }
    }

    // =========================================================================
    // Sweep System State (v4+) — SC-012
    // =========================================================================
    if (version >= 4) {
        s.hasSweep = true;

        // Sweep Core
        Steinberg::int8 sweepEnable = 0;
        float sweepWidthNorm = kSweepWidthDefaultNorm;
        float sweepIntensityNorm = 0.25f;
        Steinberg::int8 sweepFalloff = 1;
        Steinberg::int8 sweepMorphLink = 0;

        if (streamer.readInt8(sweepEnable))
            s.sweepEnabled = (sweepEnable != 0);
        readOwnUnit(streamer, ownUnits, s.sweepFrequencyHz, [](float norm) { return sweepFreqNormToHz(norm); },
                    kNormMinFreqHz, kNormMaxFreqHz);
        if (streamer.readFloat(sweepWidthNorm))
            s.sweepWidthNorm = sweepWidthNorm;
        if (streamer.readFloat(sweepIntensityNorm))
            s.sweepIntensityNorm = sweepIntensityNorm;
        if (streamer.readInt8(sweepFalloff))
            s.sweepFalloff = static_cast<SweepFalloff>(sweepFalloff);
        if (streamer.readInt8(sweepMorphLink))
            s.sweepMorphLink = static_cast<MorphLinkMode>(
                std::clamp(static_cast<int>(sweepMorphLink), 0, kMorphLinkModeCount - 1));

        // LFO
        Steinberg::int8 lfoEnable = 0;
        Steinberg::int8 lfoWaveform = 0;
        float lfoDepth = 0.0f;
        Steinberg::int8 lfoSync = 0;
        Steinberg::int8 lfoNoteIndex = 0;

        if (streamer.readInt8(lfoEnable))
            s.sweepLfoEnabled = (lfoEnable != 0);
        readLfoRate(streamer, ownUnits, s.sweepLfoRateHz);
        if (streamer.readInt8(lfoWaveform))
            s.sweepLfoWaveform = static_cast<Krate::DSP::Waveform>(
                std::clamp(static_cast<int>(lfoWaveform), 0, 5));
        if (streamer.readFloat(lfoDepth))
            s.sweepLfoDepth = lfoDepth;
        if (streamer.readInt8(lfoSync))
            s.sweepLfoSync = (lfoSync != 0);
        if (streamer.readInt8(lfoNoteIndex)) {
            const auto mapping = noteFromStreamIndex(lfoNoteIndex, version);  // v9 and older: the old encoding
            s.sweepLfoNoteValue = mapping.note;
            s.sweepLfoNoteModifier = mapping.modifier;
        }

        // Envelope
        Steinberg::int8 envEnable = 0;
        float envSensitivity = 0.5f;

        if (streamer.readInt8(envEnable))
            s.sweepEnvEnabled = (envEnable != 0);
        readOwnUnit(streamer, ownUnits, s.sweepEnvAttackMs, kSweepEnvAttackMsRange);
        readOwnUnit(streamer, ownUnits, s.sweepEnvReleaseMs, kSweepEnvReleaseMsRange);
        if (streamer.readFloat(envSensitivity))
            s.sweepEnvSensitivity = envSensitivity;

        // Custom Curve
        int32_t pointCount = 2;
        if (streamer.readInt32(pointCount)) {
            auto& curve = s.customCurve;
            pointCount = std::clamp(pointCount, 2, 8);
            // Clear and rebuild custom curve (reset: a removal loop could stall
            // on an interior point that sits at x = 0 or 1, D-044)
            curve.reset();
            // Read first point (endpoint x=0)
            float px = 0.0f;
            float py = 0.0f;
            if (pointCount >= 1 && streamer.readFloat(px) && streamer.readFloat(py)) {
                curve.setBreakpoint(0, 0.0f, py);
            }
            // Read intermediate points
            for (int32_t i = 1; i < pointCount - 1; ++i) {
                if (streamer.readFloat(px) && streamer.readFloat(py)) {
                    curve.addBreakpoint(px, py);
                }
            }
            // Read last point (endpoint x=1)
            if (pointCount >= 2 && streamer.readFloat(px) && streamer.readFloat(py)) {
                curve.setBreakpoint(curve.getBreakpointCount() - 1, 1.0f, py);
            }
        }
    }

    // =========================================================================
    // Modulation System State (v5+) — SC-010
    // =========================================================================
    if (version >= 5) {
        s.hasModulation = true;

        // --- Source Parameters ---

        // LFO 1 and LFO 2 (7 values each)
        for (ModLfoState* lfo : {&s.lfo1, &s.lfo2}) {
            readLfoRate(streamer, ownUnits, lfo->rateHz);
            Steinberg::int8 shape = 0;
            if (streamer.readInt8(shape))
                lfo->waveform = static_cast<Krate::DSP::Waveform>(std::clamp(static_cast<int>(shape), 0, 5));
            readOwnUnit(streamer, ownUnits, lfo->phaseDeg, kLfoPhaseDegRange);
            Steinberg::int8 sync = 0;
            if (streamer.readInt8(sync))
                lfo->tempoSync = (sync != 0);
            Steinberg::int8 noteIdx = 0;
            if (streamer.readInt8(noteIdx)) {
                const auto mapping = noteFromStreamIndex(noteIdx, version);
                lfo->noteValue = mapping.note;
                lfo->noteModifier = mapping.modifier;
            }
            Steinberg::int8 unipolar = 0;
            if (streamer.readInt8(unipolar))
                lfo->unipolar = (unipolar != 0);
            Steinberg::int8 retrigger = 1;
            if (streamer.readInt8(retrigger))
                lfo->retrigger = (retrigger != 0);
        }

        // Envelope Follower (4 values)
        readOwnUnit(streamer, ownUnits, s.envFollowerAttackMs, kEnvFollowerAttackMsRange);
        readOwnUnit(streamer, ownUnits, s.envFollowerReleaseMs, kEnvFollowerReleaseMsRange);
        float envSensitivity = 0.5f;
        if (streamer.readFloat(envSensitivity))
            s.envFollowerSensitivity = envSensitivity;
        Steinberg::int8 envSource = 0;
        if (streamer.readInt8(envSource))
            s.envFollowerSource = static_cast<Krate::DSP::EnvFollowerSourceType>(
                std::clamp(static_cast<int>(envSource), 0, 4));

        // Random (3 values)
        readOwnUnit(streamer, ownUnits, s.randomRateHz, kRandomRateHzRange);
        float randomSmoothness = 0.0f;
        if (streamer.readFloat(randomSmoothness))
            s.randomSmoothness = randomSmoothness;
        Steinberg::int8 randomSync = 0;
        if (streamer.readInt8(randomSync))
            s.randomTempoSync = (randomSync != 0);

        // Chaos (3 values)
        Steinberg::int8 chaosModel = 0;
        if (streamer.readInt8(chaosModel))
            s.chaosModel = static_cast<Krate::DSP::ChaosModel>(std::clamp(static_cast<int>(chaosModel), 0, 3));
        readOwnUnit(streamer, ownUnits, s.chaosSpeed, kChaosSpeedRange);
        float chaosCoupling = 0.0f;
        if (streamer.readFloat(chaosCoupling))
            s.chaosCoupling = chaosCoupling;

        // Sample & Hold (3 values)
        Steinberg::int8 shSource = 0;
        if (streamer.readInt8(shSource))
            s.sampleHoldSource = static_cast<Krate::DSP::SampleHoldInputType>(
                std::clamp(static_cast<int>(shSource), 0, 3));
        readOwnUnit(streamer, ownUnits, s.sampleHoldRateHz, kSampleHoldRateHzRange);
        readOwnUnit(streamer, ownUnits, s.sampleHoldSlewMs, kSampleHoldSlewMsRange);

        // Pitch Follower (4 values)
        readOwnUnit(streamer, ownUnits, s.pitchFollowerMinHz, kPitchFollowerMinHzRange);
        readOwnUnit(streamer, ownUnits, s.pitchFollowerMaxHz, kPitchFollowerMaxHzRange);
        float pitchConfidence = 0.5f;
        if (streamer.readFloat(pitchConfidence))
            s.pitchFollowerConfidence = pitchConfidence;
        readOwnUnit(streamer, ownUnits, s.pitchFollowerTrackingMs, kPitchFollowerTrackingMsRange);

        // Transient (3 values)
        float transSensitivity = 0.5f;
        if (streamer.readFloat(transSensitivity))
            s.transientSensitivity = transSensitivity;
        readOwnUnit(streamer, ownUnits, s.transientAttackMs, kTransientAttackMsRange);
        readOwnUnit(streamer, ownUnits, s.transientDecayMs, kTransientDecayMsRange);

        // Rungler (v11+: 4 values: rate, depth, bits, loop)
        if (version >= 11) {
            s.hasRungler = true;
            readOwnUnit(streamer, ownUnits, s.runglerRateHz, kRunglerRateHzRange);
            float runglerDepth = 0.5f;
            if (streamer.readFloat(runglerDepth))
                s.runglerDepth = runglerDepth;
            Steinberg::int8 runglerBits = 8;
            if (streamer.readInt8(runglerBits))
                s.runglerBits = static_cast<size_t>(std::clamp(static_cast<int>(runglerBits), 4, 16));
            Steinberg::int8 runglerLoop = 0;
            if (streamer.readInt8(runglerLoop))
                s.runglerLoop = (runglerLoop != 0);
        }

        // Macros (4 × 4 = 16 values)
        for (auto& macro : s.macros) {
            float macroValue = 0.0f;
            if (streamer.readFloat(macroValue))
                macro.value = macroValue;
            float macroMin = 0.0f;
            if (streamer.readFloat(macroMin))
                macro.minOutput = macroMin;
            float macroMax = 1.0f;
            if (streamer.readFloat(macroMax))
                macro.maxOutput = macroMax;
            Steinberg::int8 macroCurve = 0;
            if (streamer.readInt8(macroCurve))
                macro.curve = static_cast<Krate::DSP::ModCurve>(std::clamp(static_cast<int>(macroCurve), 0, 3));
        }

        // --- Routing Parameters (32 × 4 values) ---
        for (auto& slot : s.routings) {
            Krate::DSP::ModRouting routing{};
            Steinberg::int8 source = 0;
            if (streamer.readInt8(source))  // v8 and older: pre-Rungler numbering (D-055)
                routing.source = static_cast<Krate::DSP::ModSource>(
                    std::clamp(migrateModSourceIndex(static_cast<int>(source), version), 0,
                               static_cast<int>(Krate::DSP::kModSourceCount - 1)));
            int32_t dest = 0;
            if (streamer.readInt32(dest)) {
                // v12: kParamsPerBand changed from 6 to 8 (added Tone, Bias).
                // Migrate old dest indices: old band offsets were at 6 + band*6 + param,
                // new layout is 6 + band*8 + param.
                constexpr int32_t kBandBaseI = static_cast<int32_t>(ModDest::kBandBase);
                constexpr int32_t kParamsPerBandI = static_cast<int32_t>(ModDest::kParamsPerBand);
                constexpr int32_t kTotalDestsI = static_cast<int32_t>(ModDest::kTotalDestinations);
                if (version <= 11 && dest >= kBandBaseI) {
                    constexpr int32_t kOldParamsPerBand = 6;
                    const int32_t bandRelative = dest - kBandBaseI;
                    const int32_t oldBand = bandRelative / kOldParamsPerBand;
                    const int32_t oldOffset = bandRelative % kOldParamsPerBand;
                    dest = kBandBaseI
                         + oldBand * kParamsPerBandI
                         + oldOffset;
                }
                routing.destParamId = static_cast<uint32_t>(
                    std::clamp(dest, 0, kTotalDestsI - 1));
            }
            if (!streamer.readFloat(routing.amount))
                routing.amount = 0.0f;
            Steinberg::int8 curve = 0;
            if (streamer.readInt8(curve))
                routing.curve = static_cast<Krate::DSP::ModCurve>(
                    std::clamp(static_cast<int>(curve), 0, 3));
            routing.active = (routing.source != Krate::DSP::ModSource::None);
            slot = routing;
        }
    }

    // =========================================================================
    // Morph Node State (v6+)
    // =========================================================================
    if (version >= 6) {
        s.hasMorph = true;

        // v7 and earlier wrote 8 bands of morph state; v8+ writes 4
        constexpr int kV7MorphBands = 8;
        const int streamMorphBands = (version <= 7) ? kV7MorphBands : kMaxBands;
        for (int b = 0; b < streamMorphBands; ++b) {
            // Read band morph position & config (always read to advance stream)
            float morphX = 0.5f;
            float morphY = 0.5f;
            Steinberg::int8 morphMode = 0;
            auto activeNodes = static_cast<Steinberg::int8>(kDefaultActiveNodes);
            float morphSmoothing = 0.0f;

            streamer.readFloat(morphX);
            streamer.readFloat(morphY);
            streamer.readInt8(morphMode);
            streamer.readInt8(activeNodes);
            streamer.readFloat(morphSmoothing);

            // v13: sweep -> morph link modes; older streams have none (None)
            Steinberg::int8 xLink = 0;
            Steinberg::int8 yLink = 0;
            if (version >= 13) {
                streamer.readInt8(xLink);
                streamer.readInt8(yLink);
            }

            const auto band = static_cast<size_t>(b);
            if (b < kMaxBands) {
                const auto toLinkMode = [](Steinberg::int8 v) {
                    return static_cast<MorphLinkMode>(
                        std::clamp(static_cast<int>(v), 0, kMorphLinkModeCount - 1));
                };
                s.bandStates[band].xLink = toLinkMode(xLink);
                s.bandStates[band].yLink = toLinkMode(yLink);
                auto& cache = s.morph[band];
                cache.morphX = morphX;
                cache.morphY = morphY;
                cache.morphMode =
                    static_cast<MorphMode>(std::clamp(static_cast<int>(morphMode), 0, 2));
                cache.activeNodeCount = std::clamp(
                    static_cast<int>(activeNodes), kMinActiveNodes, kMaxMorphNodes);
                cache.morphSmoothingMs = morphSmoothing;
            }

            // Per-node state (always read to advance stream)
            for (int n = 0; n < kMaxMorphNodes; ++n) {
                Steinberg::int8 nodeType = 0;
                float drive = 1.0f;
                float mix = 1.0f;
                float toneHz = 4000.0f;
                float bias = 0.0f;
                float folds = 1.0f;
                float bitDepth = 16.0f;

                streamer.readInt8(nodeType);
                streamer.readFloat(drive);
                streamer.readFloat(mix);
                streamer.readFloat(toneHz);
                streamer.readFloat(bias);
                streamer.readFloat(folds);
                streamer.readFloat(bitDepth);

                if (b < kMaxBands) {
                    auto& mn = s.morph[band].nodes[static_cast<size_t>(n)];
                    // The corners, and the line spot 1D Linear gave this node before line positions, until the
                    // node-position trailer block says otherwise
                    mn.posX = kDefaultNodePosX[n];
                    mn.posY = kDefaultNodePosY[n];
                    mn.linePos = legacyNodeLinePos(n, s.morph[band].activeNodeCount);
                    mn.type = static_cast<DistortionType>(
                        std::clamp(static_cast<int>(nodeType), 0, 25));
                    mn.commonParams.drive = drive;
                    mn.commonParams.mix = mix;
                    mn.commonParams.toneHz = toneHz;
                    // Folds and Bit Depth on their parameters' steps, as replaying the parameters
                    // (a preset-browser load's edits) leaves them (T1.38)
                    folds = nodeFoldsFromNorm(nodeFoldsToNorm(folds));
                    bitDepth = nodeBitDepthFromNorm(nodeBitDepthToNorm(bitDepth));
                    mn.params.bias = bias;
                    mn.params.folds = folds;
                    mn.params.bitDepth = bitDepth;
                }

                // v9: Shape parameter slots
                if (version >= 9) {
                    // NOLINTNEXTLINE(modernize-loop-convert) index needed: array access conditional on b < kMaxBands
                    for (int sl = 0; sl < MorphNode::kShapeSlotCount; ++sl) {
                        float slotValue;
                        if (streamer.readFloat(slotValue)) {
                            if (b < kMaxBands) {
                                s.morph[band].nodes[static_cast<size_t>(n)].shapeSlots[sl] = slotValue;
                            }
                        }
                    }

                    // v9: Per-type shadow storage (26 types × 10 slots)
                    // NOLINTNEXTLINE(modernize-loop-convert) index needed: array access conditional on b < kMaxBands
                    for (int t = 0; t < kDistortionTypeCount; ++t) {
                        for (int sl = 0; sl < MorphNode::kShapeSlotCount; ++sl) {
                            float shadowValue;
                            if (streamer.readFloat(shadowValue)) {
                                if (b < kMaxBands) {
                                    s.morph[band].shapeShadow[static_cast<size_t>(n)]
                                        .typeSlots[t][sl] = shadowValue;
                                }
                            }
                        }
                    }

                    // Re-derive the type-specific params from the restored slots, as
                    // replaying the parameters does, so nothing of the previous patch
                    // (or of the defaults) survives the load (D-050, D-156).
                    if (b < kMaxBands) {
                        auto& mn = s.morph[band].nodes[static_cast<size_t>(n)];
                        mn.params = DistortionParams{};
                        mn.params.bias = bias;
                        mn.params.folds = folds;
                        mn.params.bitDepth = bitDepth;
                        applyShapeSlots(mn.type, mn.shapeSlots, mn.params);
                    }
                } else if (b < kMaxBands) {
                    // v8 and older stored Bias, Folds and Bit Depth on the node, with no slots. From v9 the slot
                    // that sets one of them wins (every later save and reload derives it from the slot), so each
                    // goes into the slot that sets it for the node's type, and the params are derived as for v9.
                    // Otherwise they held for one load and fell to the slot's value on the next.
                    auto& mn = s.morph[band].nodes[static_cast<size_t>(n)];
                    for (int sl = 0; sl < MorphNode::kShapeSlotCount; ++sl) {
                        const ShapeSlotDescriptor& d = shapeSlotDescriptor(mn.type, sl);
                        if (d.floatField == &DistortionParams::bias) {
                            mn.shapeSlots[sl] = shapeSlotFromFloat(d, bias);
                        } else if (d.floatField == &DistortionParams::folds) {
                            mn.shapeSlots[sl] = shapeSlotFromFloat(d, folds);
                        } else if (d.floatField == &DistortionParams::bitDepth) {
                            mn.shapeSlots[sl] = shapeSlotFromFloat(d, bitDepth);
                        }
                    }
                    mn.params = DistortionParams{};
                    mn.params.bias = bias;
                    mn.params.folds = folds;
                    mn.params.bitDepth = bitDepth;
                    applyShapeSlots(mn.type, mn.shapeSlots, mn.params);
                }
            }
            // else (b >= kMaxBands): discard morph data from bands 4-7 (v7 migration)
        }
    }

    return true;
}

/// The trailer: tagged blocks, the instance ID ("KRAT") and the MorphPad node positions ("NPOS"), in either order
/// (getState writes both, a factory preset only the positions).
void readTrailer(Steinberg::IBStreamer& streamer, ComponentState& s, ComponentStateTrailer& trailer) noexcept {
    for (int block = 0; block < 2; ++block) {
        Steinberg::int32 marker = 0;
        if (!streamer.readInt32(marker)) break;
        if (marker == kInstanceIdMarker) {
            Steinberg::int64 id = 0;
            if (!streamer.readInt64(id)) break;
            trailer.hasInstanceId = true;
            trailer.instanceId = id;
        } else if (marker == kNodePositionsMarker) {
            for (int b = 0; b < kMaxBands; ++b) {
                for (int n = 0; n < kMaxMorphNodes; ++n) {
                    float x = 0.0f;
                    float y = 0.0f;
                    float line = 0.0f;
                    if (!streamer.readFloat(x) || !streamer.readFloat(y) || !streamer.readFloat(line)) break;
                    auto& mn = s.morph[static_cast<size_t>(b)].nodes[static_cast<size_t>(n)];
                    mn.posX = std::clamp(x, 0.0f, 1.0f);
                    mn.posY = std::clamp(y, 0.0f, 1.0f);
                    mn.linePos = std::clamp(line, 0.0f, 1.0f);
                }
            }
        } else {
            break;
        }
    }
}

}  // namespace

ComponentStateRead readComponentState(Steinberg::IBStreamer& streamer, ComponentState& s, ComponentStateTrailer& trailer) {
    // The version word, then the three globals (v1+): without them the stream is not a Disrumpo state, and nothing
    // is written to the seed. A future version is read as the current one.
    int32_t version = 0;
    if (!streamer.readInt32(version) || version < 1) {
        return ComponentStateRead::Refused;
    }
    float inputGain = 0.5f;
    float outputGain = 0.5f;
    float globalMix = 1.0f;
    if (!streamer.readFloat(inputGain) || !streamer.readFloat(outputGain) || !streamer.readFloat(globalMix)) {
        return ComponentStateRead::Refused;
    }
    s.inputGain = inputGain;
    s.outputGain = outputGain;
    s.globalMix = globalMix;

    if (!readSections(streamer, version, s)) {
        return ComponentStateRead::GlobalsOnly;  // the stream ended before the band count: globals only, as always
    }
    // Read before the state is applied, since the positions belong to it; without them the morph section left the
    // corners
    readTrailer(streamer, s, trailer);
    return ComponentStateRead::Complete;
}

CustomCurve customCurveFromPoints(const std::array<std::pair<float, float>, 8>& points, int count) noexcept {
    CustomCurve curve;
    curve.reset();
    const int n = std::clamp(count, 2, 8);
    curve.setBreakpoint(0, 0.0f, points[0].second);
    for (int i = 1; i < n - 1; ++i) {
        const auto& p = points[static_cast<size_t>(i)];
        curve.addBreakpoint(p.first, p.second);
    }
    curve.setBreakpoint(curve.getBreakpointCount() - 1, 1.0f, points[static_cast<size_t>(n - 1)].second);
    return curve;
}

void curvePointsFromCurve(const CustomCurve& curve, std::array<std::pair<float, float>, 8>& points,
                          int& count) noexcept {
    count = std::clamp(curve.getBreakpointCount(), 2, 8);
    for (int i = 0; i < count; ++i) {
        const Breakpoint bp = curve.getBreakpoint(i);
        points[static_cast<size_t>(i)] = {bp.x, bp.y};
    }
}

namespace {

void applySweepParam(ComponentState& s, SweepParamType type, double v) noexcept {
    const auto f = static_cast<float>(v);
    switch (type) {
        case SweepParamType::kSweepFrequency: s.sweepFrequencyHz = sweepFreqNormToHz(f); break;
        case SweepParamType::kSweepWidth: s.sweepWidthNorm = f; break;
        case SweepParamType::kSweepIntensity: s.sweepIntensityNorm = f; break;
        case SweepParamType::kSweepLFORate: s.sweepLfoRateHz = lfoRateNormToHz(f); break;
        case SweepParamType::kSweepLFODepth: s.sweepLfoDepth = f; break;
        case SweepParamType::kSweepEnvAttack: s.sweepEnvAttackMs = sweepEnvAttackMsFromNorm(v); break;
        case SweepParamType::kSweepEnvRelease: s.sweepEnvReleaseMs = sweepEnvReleaseMsFromNorm(v); break;
        case SweepParamType::kSweepEnvSensitivity: s.sweepEnvSensitivity = f; break;
        default: {
            const auto first = static_cast<int>(SweepParamType::kSweepCustomCurveP0X);
            const int rel = static_cast<int>(type) - first;
            if (rel < 0 || rel > static_cast<int>(SweepParamType::kSweepCustomCurveP7Y) - first) {
                break;
            }
            // The point of the curve's parameters, the curve rebuilt from all of them (Processor::onParam)
            std::array<std::pair<float, float>, 8> points{};
            int count = 2;
            curvePointsFromCurve(s.customCurve, points, count);
            auto& p = points[static_cast<size_t>(rel / 2)];
            (rel % 2 == 0 ? p.first : p.second) = unitFromNorm(v);
            s.customCurve = customCurveFromPoints(points, count);
            break;
        }
    }
}

void applyModParam(ComponentState& s, ModParamType type, double v) noexcept {
    const auto f = static_cast<float>(v);
    switch (type) {
        case ModParamType::kLFO1Rate: s.lfo1.rateHz = lfoRateNormToHz(f); break;
        case ModParamType::kLFO1Phase: s.lfo1.phaseDeg = kLfoPhaseDegRange.toPlain(f); break;
        case ModParamType::kLFO2Rate: s.lfo2.rateHz = lfoRateNormToHz(f); break;
        case ModParamType::kLFO2Phase: s.lfo2.phaseDeg = kLfoPhaseDegRange.toPlain(f); break;
        case ModParamType::kEnvFollowerAttack: s.envFollowerAttackMs = kEnvFollowerAttackMsRange.toPlain(f); break;
        case ModParamType::kEnvFollowerRelease: s.envFollowerReleaseMs = kEnvFollowerReleaseMsRange.toPlain(f); break;
        case ModParamType::kEnvFollowerSensitivity: s.envFollowerSensitivity = f; break;
        case ModParamType::kRandomRate: s.randomRateHz = kRandomRateHzRange.toPlain(f); break;
        case ModParamType::kRandomSmoothness: s.randomSmoothness = f; break;
        case ModParamType::kChaosSpeed: s.chaosSpeed = kChaosSpeedRange.toPlain(f); break;
        case ModParamType::kChaosCoupling: s.chaosCoupling = f; break;
        case ModParamType::kSampleHoldRate: s.sampleHoldRateHz = kSampleHoldRateHzRange.toPlain(f); break;
        case ModParamType::kSampleHoldSlew: s.sampleHoldSlewMs = kSampleHoldSlewMsRange.toPlain(f); break;
        case ModParamType::kPitchFollowerMinHz: s.pitchFollowerMinHz = kPitchFollowerMinHzRange.toPlain(f); break;
        case ModParamType::kPitchFollowerMaxHz: s.pitchFollowerMaxHz = kPitchFollowerMaxHzRange.toPlain(f); break;
        case ModParamType::kPitchFollowerConfidence: s.pitchFollowerConfidence = f; break;
        case ModParamType::kPitchFollowerTrackingSpeed:
            s.pitchFollowerTrackingMs = kPitchFollowerTrackingMsRange.toPlain(f);
            break;
        case ModParamType::kTransientSensitivity: s.transientSensitivity = f; break;
        case ModParamType::kTransientAttack: s.transientAttackMs = kTransientAttackMsRange.toPlain(f); break;
        case ModParamType::kTransientDecay: s.transientDecayMs = kTransientDecayMsRange.toPlain(f); break;
        case ModParamType::kRunglerRate: s.runglerRateHz = kRunglerRateHzRange.toPlain(f); break;
        case ModParamType::kRunglerDepth: s.runglerDepth = f; break;
        case ModParamType::kMacro1Value: s.macros[0].value = f; break;
        case ModParamType::kMacro1Min: s.macros[0].minOutput = f; break;
        case ModParamType::kMacro1Max: s.macros[0].maxOutput = f; break;
        case ModParamType::kMacro2Value: s.macros[1].value = f; break;
        case ModParamType::kMacro2Min: s.macros[1].minOutput = f; break;
        case ModParamType::kMacro2Max: s.macros[1].maxOutput = f; break;
        case ModParamType::kMacro3Value: s.macros[2].value = f; break;
        case ModParamType::kMacro3Min: s.macros[2].minOutput = f; break;
        case ModParamType::kMacro3Max: s.macros[2].maxOutput = f; break;
        case ModParamType::kMacro4Value: s.macros[3].value = f; break;
        case ModParamType::kMacro4Min: s.macros[3].minOutput = f; break;
        case ModParamType::kMacro4Max: s.macros[3].maxOutput = f; break;
        default: break;
    }
}

void applyNodeParam(BandMorphCache& cache, uint8_t node, NodeParamType type, double v) noexcept {
    auto& mn = cache.nodes[static_cast<size_t>(node)];
    switch (type) {
        case NodeParamType::kNodeDrive: mn.commonParams.drive = nodeDriveFromNorm(v); break;
        case NodeParamType::kNodeMix: mn.commonParams.mix = static_cast<float>(v); break;
        case NodeParamType::kNodeTone: mn.commonParams.toneHz = nodeToneHzFromNorm(v); break;
        case NodeParamType::kNodeBias:
            // The node parameter, then the type's slots again (the slot wins, Processor::onParam)
            mn.params.bias = bipolarFromNorm(v);
            applyShapeSlots(mn.type, mn.shapeSlots, mn.params);
            break;
        case NodeParamType::kNodePosX: mn.posX = unitFromNorm(v); break;
        case NodeParamType::kNodePosY: mn.posY = unitFromNorm(v); break;
        case NodeParamType::kNodeLinePos: mn.linePos = unitFromNorm(v); break;
        default: {
            const auto paramByte = static_cast<uint8_t>(type);
            if (paramByte >= static_cast<uint8_t>(NodeParamType::kNodeShape0) &&
                paramByte <= static_cast<uint8_t>(NodeParamType::kNodeShape9)) {
                const int slot = paramByte - static_cast<uint8_t>(NodeParamType::kNodeShape0);
                mn.shapeSlots[slot] = static_cast<float>(v);
                cache.shapeShadow[static_cast<size_t>(node)].typeSlots[static_cast<int>(mn.type)][slot] =
                    static_cast<float>(v);
                applyShapeSlots(mn.type, mn.shapeSlots, mn.params);
            }
            break;
        }
    }
}

void applyBandParam(ComponentState& s, uint8_t band, BandParamType type, double v) noexcept {
    switch (type) {
        case BandParamType::kBandGain: s.bandStates[band].gainDb = bandGainDbFromNorm(v); break;
        case BandParamType::kBandPan: s.bandStates[band].pan = bipolarFromNorm(v); break;
        case BandParamType::kBandMorphX: s.morph[band].morphX = static_cast<float>(v); break;
        case BandParamType::kBandMorphY: s.morph[band].morphY = static_cast<float>(v); break;
        case BandParamType::kBandMorphSmoothing:
            s.morph[band].morphSmoothingMs = kMorphSmoothingMsRange.toPlainExact(v);
            break;
        default: break;  // the Displayed proxies are the editor's: nothing stored
    }
}

}  // namespace

void applyNormalizedParam(ComponentState& s, Steinberg::Vst::ParamID id, double normalized) noexcept {
    const auto f = static_cast<float>(normalized);
    switch (id) {
        case kInputGainId: s.inputGain = f; return;
        case kOutputGainId: s.outputGain = f; return;
        case kGlobalMixId: s.globalMix = f; return;
        default: break;
    }
    if (isSweepParamId(id)) {
        applySweepParam(s, static_cast<SweepParamType>(id & 0xFF), normalized);
    } else if (isModulationParamId(id)) {
        if (isRoutingParamId(id)) {
            const uint8_t idx = extractRoutingIndex(id);
            if (idx < Krate::DSP::kMaxModRoutings && extractRoutingOffset(id) == 2) {  // Amount [-1, +1]
                s.routings[idx].amount = bipolarFromNorm(normalized);
            }
        } else {
            applyModParam(s, static_cast<ModParamType>(id & 0xFF), normalized);
        }
    } else if (isNodeParamId(id)) {
        const uint8_t band = extractBandFromNodeParam(id);
        const uint8_t node = extractNode(id);
        if (band < kMaxBands && node < kMaxMorphNodes) {
            applyNodeParam(s.morph[band], node, extractNodeParamType(id), normalized);
        }
    } else if (isBandParamId(id)) {
        const uint8_t band = extractBandIndex(id);
        if (band < kMaxBands) {
            applyBandParam(s, band, extractBandParamType(id), normalized);
        }
    } else if (isCrossoverParamId(id)) {
        const uint8_t index = extractCrossoverIndex(id);
        if (index < kMaxBands - 1) {
            s.crossoverHz[index] = crossoverNormToHzExact(normalized);
        }
    }
}

}  // namespace Disrumpo
