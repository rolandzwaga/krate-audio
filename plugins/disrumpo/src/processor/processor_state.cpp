// ==============================================================================
// Audio Processor Implementation
// ==============================================================================

#include "processor.h"
#include "plugin_ids.h"
#include "state_codec.h"

#include "dsp/sweep_morph_link.h"
#include "dsp/sweep_envelope.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstevents.h"

#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/core/note_value.h>

#include "display/shared_display_bridge.h"
#include "display/display_bridge_log.h"

#include <algorithm>  // for std::max, std::min
#include <cmath>      // for std::log10, std::pow
#include <cstring>    // for memcpy
#include <memory>     // for std::make_unique
#include <random>     // for instance ID generation
#include <thread>     // for std::this_thread::yield

namespace Disrumpo {

// The codec's sweep envelope ranges are the envelope's own ends (state_codec.h cannot include the DSP header).
static_assert(kSweepEnvAttackMsRange.min == kMinSweepEnvAttackMs &&
              kSweepEnvAttackMsRange.min + kSweepEnvAttackMsRange.span == kMaxSweepEnvAttackMs);
static_assert(kSweepEnvReleaseMsRange.min == kMinSweepEnvReleaseMs &&
              kSweepEnvReleaseMsRange.min + kSweepEnvReleaseMsRange.span == kMaxSweepEnvReleaseMs);

// ==============================================================================
// Processor state persistence (getState / setState)
// ==============================================================================
//
// State hand-off (D-003). VST3 lets the host call setState on its UI thread
// while process() runs on the audio thread, so setState must not write the
// crossovers, band processors, morph engines, sweep or mod engine.
//
// - pendingState_ (ComponentState, a fixed-size member, no heap) holds a full
//   snapshot of the saved state. Only the thread that moved pendingSlot_ to
//   kSlotWriting (setState / getState: the host's UI thread) writes or reads it;
//   only the thread that moved it to kSlotApplying (process() on the audio thread,
//   or setActive / setupProcessing while processing is stopped) reads it.
// - pendingSlot_ (std::atomic<int>) hands it over:
//     Idle/Ready -> Writing   host thread, CAS, acquire (sees the last apply done)
//     Writing    -> Ready     host thread, store, release (publishes the snapshot)
//     Ready      -> Applying  consumer, CAS, acquire (sees the snapshot)
//     Applying   -> Idle      consumer, store, release
//   The audio thread never waits: a slot held for Writing is applied a block
//   later. The host thread yields while a slot is Applying (one apply).
// - A second setState before a block applied the first overwrites it (last load
//   wins); the section flags of both stay set, because both are still owed.
// - While processing is not active (active_ false) setState applies on its own
//   thread at once, through the same applyPendingState(). setState, setActive,
//   setupProcessing and getState hold lifecycleMutex_ (process() never does), so a
//   setActive or setupProcessing on another thread (some hosts: their audio thread)
//   cannot run while that apply runs, and getState never saves a half-applied load.
// - getState saves a pending snapshot when there is one (so it returns a load the
//   audio thread has not applied yet), else the live state, read on the host
//   thread as getState always did. setState seeds the snapshot from the same live
//   reads, so fields an older or truncated stream lacks keep their values.
// ==============================================================================

// ==============================================================================
// IComponent - State Management
// ==============================================================================

Steinberg::tresult PLUGIN_API Processor::getState(Steinberg::IBStream* state) {
    // FR-018, FR-037: Serialize all parameters to IBStream
    // FR-020: Version field MUST be first for future migration

    Steinberg::IBStreamer streamer(state, kLittleEndian);

    // A setState, setActive or setupProcessing on another thread finishes first, so the
    // live state is never saved half-applied (lifecycleMutex_); process() never waits
    const std::scoped_lock lifecycle(lifecycleMutex_);

    // A load the audio thread has not applied yet is the newest state (D-003)
    for (;;) {
        int slot = pendingSlot_.load(std::memory_order_acquire);
        if (slot == kSlotReady) {
            if (!pendingSlot_.compare_exchange_weak(slot, kSlotWriting, std::memory_order_acquire,
                                                    std::memory_order_relaxed)) {
                continue;
            }
            const auto result = writeComponentState(pendingState_, instanceId_, streamer);
            pendingSlot_.store(kSlotReady, std::memory_order_release);
            return result;
        }
        if (slot == kSlotIdle) {
            break;
        }
        std::this_thread::yield();  // being applied or written: wait for it
    }

    auto live = std::make_unique<ComponentState>();
    captureState(*live);
    // A Continuous point the host has delivered and the slicer holds for the next cell tick is the
    // parameter's value already (T3.29): it is saved, in the unit the state stores it in
    slicer_->readPending([&live](Steinberg::Vst::ParamID id, double value) noexcept {
        applyNormalizedParam(*live, id, value);
    });
    return writeComponentState(*live, instanceId_, streamer);
}

void Processor::captureState(ComponentState& s) const noexcept {
    s.inputGain = inputGain_.load(std::memory_order_relaxed);
    s.outputGain = outputGain_.load(std::memory_order_relaxed);
    s.globalMix = globalMix_.load(std::memory_order_relaxed);
    s.bandCount = bandCount_.load(std::memory_order_relaxed);
    s.bandStates = bandStates_;
    for (int c = 0; c < kMaxBands - 1; ++c) {
        const auto i = static_cast<size_t>(c);
        // A crossover the band count does not run: the value last set, not where the network holds it
        const bool unused = c >= s.bandCount - 1;
        s.crossoverHz[i] = (unused && storedCrossoverSet_[i].load(std::memory_order_relaxed))
                               ? storedCrossoverHz_[i].load(std::memory_order_relaxed)
                               : crossoverL_.getCrossoverFrequency(c);
    }

    // Sweep: frequency, width and intensity are the user's base values; the
    // sweepProcessor_ getters return the per-block modulated ones.
    s.sweepEnabled = sweepProcessor_.isEnabled();
    s.sweepFrequencyHz = baseSweepFrequency_.load(std::memory_order_relaxed);
    s.sweepWidthNorm = baseSweepWidthNorm_.load(std::memory_order_relaxed);
    s.sweepIntensityNorm = baseSweepIntensityNorm_.load(std::memory_order_relaxed);
    s.sweepFalloff = sweepProcessor_.getFalloffMode();
    s.sweepMorphLink = sweepProcessor_.getMorphLinkMode();
    s.sweepLfoEnabled = sweepLFO_.isEnabled();
    s.sweepLfoRateHz = sweepLFO_.getRate();
    s.sweepLfoWaveform = sweepLFO_.getWaveform();
    s.sweepLfoDepth = sweepLFO_.getDepth();
    s.sweepLfoSync = sweepLFO_.isTempoSynced();
    s.sweepLfoNoteValue = sweepLFO_.getNoteValue();
    s.sweepLfoNoteModifier = sweepLFO_.getNoteModifier();
    s.sweepEnvEnabled = sweepEnvelope_.isEnabled();
    s.sweepEnvAttackMs = sweepEnvelope_.getAttackTime();
    s.sweepEnvReleaseMs = sweepEnvelope_.getReleaseTime();
    s.sweepEnvSensitivity = sweepEnvelope_.getSensitivity();
    s.customCurve = customCurve_;

    const auto& me = modulationEngine_;
    s.lfo1 = ModLfoState{.rateHz = me.getLFO1Rate(), .waveform = me.getLFO1Waveform(),
                         .phaseDeg = me.getLFO1PhaseOffset(), .tempoSync = me.getLFO1TempoSync(),
                         .noteValue = me.getLFO1NoteValue(), .noteModifier = me.getLFO1NoteModifier(),
                         .unipolar = me.getLFO1Unipolar(), .retrigger = me.getLFO1Retrigger()};
    s.lfo2 = ModLfoState{.rateHz = me.getLFO2Rate(), .waveform = me.getLFO2Waveform(),
                         .phaseDeg = me.getLFO2PhaseOffset(), .tempoSync = me.getLFO2TempoSync(),
                         .noteValue = me.getLFO2NoteValue(), .noteModifier = me.getLFO2NoteModifier(),
                         .unipolar = me.getLFO2Unipolar(), .retrigger = me.getLFO2Retrigger()};
    s.envFollowerAttackMs = me.getEnvFollowerAttack();
    s.envFollowerReleaseMs = me.getEnvFollowerRelease();
    s.envFollowerSensitivity = me.getEnvFollowerSensitivity();
    s.envFollowerSource = me.getEnvFollowerSource();
    s.randomRateHz = me.getRandomRate();
    s.randomSmoothness = me.getRandomSmoothness();
    s.randomTempoSync = me.getRandomTempoSync();
    s.chaosModel = me.getChaosModel();
    s.chaosSpeed = me.getChaosSpeed();
    s.chaosCoupling = me.getChaosCoupling();
    s.sampleHoldSource = me.getSampleHoldSource();
    s.sampleHoldRateHz = me.getSampleHoldRate();
    s.sampleHoldSlewMs = me.getSampleHoldSlew();
    s.pitchFollowerMinHz = me.getPitchFollowerMinHz();
    s.pitchFollowerMaxHz = me.getPitchFollowerMaxHz();
    s.pitchFollowerConfidence = me.getPitchFollowerConfidence();
    s.pitchFollowerTrackingMs = me.getPitchFollowerTrackingSpeed();
    s.transientSensitivity = me.getTransientSensitivity();
    s.transientAttackMs = me.getTransientAttack();
    s.transientDecayMs = me.getTransientDecay();
    s.runglerRateHz = me.getRunglerOsc1Freq();
    s.runglerDepth = me.getRunglerDepth();
    s.runglerBits = me.getRunglerBits();
    s.runglerLoop = me.getRunglerLoopMode();
    for (size_t m = 0; m < Krate::DSP::kMaxMacros; ++m) {
        s.macros[m] = me.getMacro(m);
    }
    for (size_t r = 0; r < Krate::DSP::kMaxModRoutings; ++r) {
        s.routings[r] = me.getRouting(r);
    }

    s.morph = bandMorphCache_;
}

Steinberg::tresult PLUGIN_API Processor::setState(Steinberg::IBStream* state) {
    return loadState(state, true);
}

Steinberg::tresult Processor::loadState(Steinberg::IBStream* state, bool adoptInstanceId) {
    // FR-019, FR-038: Deserialize parameters from IBStream; FR-021: corrupted or invalid data changes nothing.
    // readComponentState (state/component_state.h) is the one reader: every version gate and migration is there.
    if (state == nullptr) {
        return Steinberg::kResultFalse;
    }
    Steinberg::IBStreamer streamer(state, kLittleEndian);

    // setActive / setupProcessing on another thread (some hosts call them on their audio
    // thread) wait until this load is applied or handed over, so "inactive" holds until
    // then; a getState waits for the whole load, instance ID included
    const std::scoped_lock lifecycle(lifecycleMutex_);

    // Read into pendingState_, seeded from the newest state: an unapplied load
    // (its section flags still owed) or the live one (D-003)
    ComponentStateRead read = ComponentStateRead::Refused;
    ComponentStateTrailer trailer;
    {
        const bool deferred = active_.load(std::memory_order_acquire);
        ComponentState& s = pendingState_;
        const int previousSlot = acquireStateSlot();
        if (previousSlot != kSlotReady) {
            captureState(s);
            s.hasBands = false;
            s.hasCrossover = {};
            s.hasSweep = false;
            s.hasModulation = false;
            s.hasRungler = false;
            s.hasMorph = false;
        }
        read = readComponentState(streamer, s, trailer);

        if (read == ComponentStateRead::Refused) {
            // Not a Disrumpo state: the reader wrote nothing, so the slot goes back as it was
            pendingSlot_.store(previousSlot, std::memory_order_release);
            return Steinberg::kResultFalse;
        }
        if (deferred) {
            // process() applies it at the top of its next call
            pendingSlot_.store(kSlotReady, std::memory_order_release);
        } else {
            // Processing is stopped: nothing else reads the live objects
            applyPendingState();
            pendingSlot_.store(kSlotIdle, std::memory_order_release);
        }
    }

    if (read != ComponentStateRead::Complete) {
        // Stream ended before the band count: globals only, as always
        return Steinberg::kResultOk;
    }

    // SharedDisplayBridge: the instance ID read from the state trailer above
    {
        const Steinberg::int64 storedId = trailer.instanceId;
        if (trailer.hasInstanceId && adoptInstanceId)
        {
            // Re-register with the stored ID (supports state restore), unless another
            // live processor holds it (duplicated track, copied settings): then keep
            // this processor's own ID so the two never share an entry (D-056)
            auto& bridge = Krate::Plugins::SharedDisplayBridge::instance();
            const auto stored = static_cast<uint64_t>(storedId);
            if (stored != instanceId_ && bridge.registerInstanceIfFree(stored, &sharedDisplay_)) {
                bridge.unregisterInstance(instanceId_, &sharedDisplay_);
                instanceId_ = stored;
            }
        }
        // If marker not found, keep the constructor-generated ID (old state format)
    }

    return Steinberg::kResultOk;
}

// ==============================================================================
// State hand-off (D-003): see the contract at the top of this file
// ==============================================================================

int Processor::acquireStateSlot() noexcept {
    for (;;) {
        int slot = pendingSlot_.load(std::memory_order_acquire);
        if ((slot == kSlotIdle || slot == kSlotReady) &&
            pendingSlot_.compare_exchange_weak(slot, kSlotWriting, std::memory_order_acquire,
                                               std::memory_order_relaxed)) {
            return slot;
        }
        std::this_thread::yield();  // the slot is being applied (or written): wait for it
    }
}

void Processor::consumePendingState() noexcept {
    int expected = kSlotReady;
    if (!pendingSlot_.compare_exchange_strong(expected, kSlotApplying, std::memory_order_acquire,
                                              std::memory_order_relaxed)) {
        return;  // nothing published, or a host-thread call holds the slot: next block
    }
    applyPendingState();
    pendingSlot_.store(kSlotIdle, std::memory_order_release);
}

void Processor::applyPendingState() noexcept {
    const ComponentState& s = pendingState_;

    inputGain_.store(s.inputGain, std::memory_order_relaxed);
    outputGain_.store(s.outputGain, std::memory_order_relaxed);
    globalMix_.store(s.globalMix, std::memory_order_relaxed);

    if (s.hasBands) {
        bandCount_.store(s.bandCount, std::memory_order_relaxed);
        for (size_t b = 0; b < static_cast<size_t>(kMaxBands); ++b) {
            auto& bs = bandStates_[b];
            const auto& from = s.bandStates[b];
            bs.gainDb = from.gainDb;
            bs.pan = from.pan;
            bs.solo = from.solo;
            bs.bypass = from.bypass;
            bs.mute = from.mute;
            bandProcessors_[b].setGainDb(bs.gainDb);
            bandProcessors_[b].setPan(bs.pan);
            bandProcessors_[b].setMute(bs.mute);
            bandProcessors_[b].setBypassed(bs.bypass);
        }

        // The crossovers take the band count in process() (through the output dip
        // when audio is running, D-023), setActive or setupProcessing. The
        // frequencies restored here are marked set, so that switch keeps them (D-048)
        for (int c = 0; c < kMaxBands - 1; ++c) {
            if (s.hasCrossover[static_cast<size_t>(c)]) {
                crossoverL_.setCrossoverFrequency(c, s.crossoverHz[static_cast<size_t>(c)]);
                crossoverR_.setCrossoverFrequency(c, s.crossoverHz[static_cast<size_t>(c)]);
                storedCrossoverHz_[static_cast<size_t>(c)].store(s.crossoverHz[static_cast<size_t>(c)],
                                                                 std::memory_order_relaxed);
                storedCrossoverSet_[static_cast<size_t>(c)].store(true, std::memory_order_relaxed);
            }
        }
    }

    if (s.hasSweep) {
        sweepProcessor_.setEnabled(s.sweepEnabled);
        baseSweepFrequency_.store(s.sweepFrequencyHz, std::memory_order_relaxed);
        sweepProcessor_.setCenterFrequency(s.sweepFrequencyHz);
        // process() re-applies width/intensity from the base atomics every block.
        baseSweepWidthNorm_.store(s.sweepWidthNorm, std::memory_order_relaxed);
        sweepProcessor_.setWidth(kSweepWidthOctRange.toPlain(s.sweepWidthNorm));
        baseSweepIntensityNorm_.store(s.sweepIntensityNorm, std::memory_order_relaxed);
        sweepProcessor_.setIntensity(kSweepIntensityRange.toPlain(s.sweepIntensityNorm));
        sweepProcessor_.setFalloffMode(s.sweepFalloff);
        sweepProcessor_.setMorphLinkMode(s.sweepMorphLink);

        sweepLFO_.setEnabled(s.sweepLfoEnabled);
        sweepLFO_.setRate(s.sweepLfoRateHz);
        sweepLFO_.setWaveform(s.sweepLfoWaveform);
        sweepLFO_.setDepth(s.sweepLfoDepth);
        sweepLFO_.setTempoSync(s.sweepLfoSync);
        sweepLFO_.setNoteValue(s.sweepLfoNoteValue, s.sweepLfoNoteModifier);

        sweepEnvelope_.setEnabled(s.sweepEnvEnabled);
        sweepEnvelope_.setAttackTime(s.sweepEnvAttackMs);
        sweepEnvelope_.setReleaseTime(s.sweepEnvReleaseMs);
        sweepEnvelope_.setSensitivity(s.sweepEnvSensitivity);

        customCurve_ = s.customCurve;  // fixed-size value type; sweepProcessor_ keeps its pointer
        syncCurvePointsFromCurve();
    }

    if (s.hasModulation) {
        auto& me = modulationEngine_;
        me.setLFO1Rate(s.lfo1.rateHz);
        me.setLFO1Waveform(s.lfo1.waveform);
        me.setLFO1PhaseOffset(s.lfo1.phaseDeg);
        me.setLFO1TempoSync(s.lfo1.tempoSync);
        me.setLFO1NoteValue(s.lfo1.noteValue, s.lfo1.noteModifier);
        me.setLFO1Unipolar(s.lfo1.unipolar);
        me.setLFO1Retrigger(s.lfo1.retrigger);
        me.setLFO2Rate(s.lfo2.rateHz);
        me.setLFO2Waveform(s.lfo2.waveform);
        me.setLFO2PhaseOffset(s.lfo2.phaseDeg);
        me.setLFO2TempoSync(s.lfo2.tempoSync);
        me.setLFO2NoteValue(s.lfo2.noteValue, s.lfo2.noteModifier);
        me.setLFO2Unipolar(s.lfo2.unipolar);
        me.setLFO2Retrigger(s.lfo2.retrigger);
        me.setEnvFollowerAttack(s.envFollowerAttackMs);
        me.setEnvFollowerRelease(s.envFollowerReleaseMs);
        me.setEnvFollowerSensitivity(s.envFollowerSensitivity);
        me.setEnvFollowerSource(s.envFollowerSource);
        me.setRandomRate(s.randomRateHz);
        me.setRandomSmoothness(s.randomSmoothness);
        me.setRandomTempoSync(s.randomTempoSync);
        me.setChaosModel(s.chaosModel);
        me.setChaosSpeed(s.chaosSpeed);
        me.setChaosCoupling(s.chaosCoupling);
        me.setSampleHoldSource(s.sampleHoldSource);
        me.setSampleHoldRate(s.sampleHoldRateHz);
        me.setSampleHoldSlew(s.sampleHoldSlewMs);
        me.setPitchFollowerMinHz(s.pitchFollowerMinHz);
        me.setPitchFollowerMaxHz(s.pitchFollowerMaxHz);
        me.setPitchFollowerConfidence(s.pitchFollowerConfidence);
        me.setPitchFollowerTrackingSpeed(s.pitchFollowerTrackingMs);
        me.setTransientSensitivity(s.transientSensitivity);
        me.setTransientAttack(s.transientAttackMs);
        me.setTransientDecay(s.transientDecayMs);
        if (s.hasRungler) {
            me.setRunglerOsc1Freq(s.runglerRateHz);
            me.setRunglerOsc2Freq(s.runglerRateHz * 1.5f);
            me.setRunglerDepth(s.runglerDepth);
            me.setRunglerBits(s.runglerBits);
            me.setRunglerLoopMode(s.runglerLoop);
        }
        for (size_t m = 0; m < Krate::DSP::kMaxMacros; ++m) {
            me.setMacroValue(m, s.macros[m].value);
            me.setMacroMin(m, s.macros[m].minOutput);
            me.setMacroMax(m, s.macros[m].maxOutput);
            me.setMacroCurve(m, s.macros[m].curve);
        }
        for (size_t r = 0; r < Krate::DSP::kMaxModRoutings; ++r) {
            me.setRouting(r, s.routings[r]);
        }
    }

    if (s.hasMorph) {
        for (size_t b = 0; b < static_cast<size_t>(kMaxBands); ++b) {
            bandStates_[b].xLink = s.bandStates[b].xLink;
            bandStates_[b].yLink = s.bandStates[b].yLink;
            auto& cache = bandMorphCache_[b];
            cache = s.morph[b];
            bandProcessors_[b].setMorphMode(cache.morphMode);
            bandProcessors_[b].setMorphSmoothingTime(cache.morphSmoothingMs);
            bandProcessors_[b].setMorphEnabled(true);
            bandProcessors_[b].setMorphNodes(cache.nodes, cache.activeNodeCount);
            bandProcessors_[b].setMorphPosition(cache.morphX, cache.morphY);
        }
    }

    // The loaded patch's latency and tail are reported at once, also while inactive (D-026)
    updateLatencyAndTail();
}

} // namespace Disrumpo
