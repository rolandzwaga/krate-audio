// ==============================================================================
// Gradus Processor Implementation
// ==============================================================================

#include "processor.h"
#include "../plugin_ids.h"
#include "../parameters/component_state.h"
#include "../parameters/speed_curve_message.h"
#include "preset/preset_state_transport.h"

#include <krate/dsp/core/block_context.h>
#include <krate/dsp/core/db_utils.h>
#include <krate/dsp/core/note_value.h>
#include <krate/dsp/core/scoped_denormal_mode.h>

#include "midi/midi_event_dispatcher.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <random>

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace Krate::DSP;

namespace Gradus {

Processor::Processor()
{
    setControllerClass(kControllerUID);
}

FUnknown* Processor::createInstance(void* /*context*/)
{
    auto processor = std::make_unique<Processor>();
    processor->arpParams_.randomSeed.store(std::random_device{}(), std::memory_order_relaxed);
    return static_cast<IAudioProcessor*>(processor.release());
}

tresult PLUGIN_API Processor::initialize(FUnknown* context)
{
    tresult result = AudioEffect::initialize(context);
    if (result != kResultOk)
        return result;

    // Event input: MIDI notes in
    addEventInput(STR16("Event Input"));

    // Event output: arpeggiated MIDI notes out
    addEventOutput(STR16("MIDI Output"));

    // Audio output: stereo (for audition sound)
    addAudioOutput(STR16("Audio Output"), SpeakerArr::kStereo);

    // Gradus writes plain MIDI: a Slide step has to end the notes it slides from (GRA-001)
    arpCore_.setSlideReleasesPrevious(true);
    // A loop wrap inside a host block cuts the block there (nextCut / onCut, GRA-013)
    slicer_->transport().setFoldsAtCycleEnd(true);

    return kResultOk;
}

tresult PLUGIN_API Processor::terminate()
{
    return AudioEffect::terminate();
}

void Processor::dispatchAuditionEvents(
    std::span<const Krate::DSP::VoiceEvent> events, int semitonesAway, float slideMs) noexcept
{
    for (const auto& e : events) {
        if (e.voiceIndex >= kAuditionVoiceCount) continue;
        auto& voice = auditionVoices_[e.voiceIndex];
        switch (e.type) {
            case Krate::DSP::VoiceEvent::Type::Steal:
                // The allocator follows a hard steal with a NoteOn for the same
                // slot. The voice attacks from its present level there: silence
                // here would be a click, at every pitch struck again (GRA-042).
                break;
            case Krate::DSP::VoiceEvent::Type::NoteOn:
                voice.noteOn(e.frequency, e.velocity, semitonesAway, slideMs);
                break;
            case Krate::DSP::VoiceEvent::Type::NoteOff:
                voice.noteOff();
                break;
        }
    }
}

void Processor::releaseAuditionVoices() noexcept
{
    // By note, through the allocator: it gives no event for a voice that is
    // releasing already, so neither a second call nor the arp's own NoteOff
    // later on starts a release again.
    for (size_t v = 0; v < kAuditionVoiceCount; ++v) {
        const int note = auditionAllocator_.getVoiceNote(v);
        if (note >= 0) {
            dispatchAuditionEvents(auditionAllocator_.noteOff(static_cast<uint8_t>(note)));
        }
    }
}

void Processor::resetAuditionVoices() noexcept
{
    // voiceFinished() only moves Releasing -> Idle, so an Active slot has to be
    // released first or it would stay allocated forever and shrink the usable
    // pool. Release by note, then retire every slot.
    releaseAuditionVoices();
    for (size_t v = 0; v < kAuditionVoiceCount; ++v) {
        auditionVoices_[v].reset();
        auditionAllocator_.voiceFinished(v);
    }
    auditionSlide_.reset();
    // No voice sounds: the polyphony gain is 1.
    polyRamp_.snapTo(1.0f);
}

bool Processor::anyAuditionVoiceActive() const noexcept
{
    return std::ranges::any_of(auditionVoices_,
                               [](const AuditionVoice& v) { return v.isActive(); });
}

tresult PLUGIN_API Processor::setActive(TBool state)
{
    if (state) {
        // The activation starts as a fresh instance does (BR-128, BR-199): held keys, latch, step clock, lanes and
        // the PRNGs are reset, and the slicer's reset() starts the transport and the reference cell (T3.23) at the
        // activation. Only what the first process() still owes downstream is kept: the arp NoteOffs through the
        // panic obligation recorded below, the echo NoteOffs through the flushed MIDI delay.
        arpCore_.resetRetainingPanicNoteOff();  // Also resets midiDelayLane_ inside
        if (pendingDeactivateFlush_)
            pendingDeactivateFlush_ = false;  // midiDelay_ stays as flushWithNoteOffs() left it
        else
            midiDelay_.reset();
        (*slicer_).reset();
        wasTransportPlaying_ = false;  // a transport that plays on gives Sequencer mode its rising edge
        forgetKeys();
        pedalDown_ = false;
        // setActive(false) silenced the audition voices, and a fresh voice starts at phase 0; they are also allocated as
        // on a fresh instance.
        auditionAllocator_.reset();
    } else {
        // A continuous value that still waits for its cell tick goes to the parameters and the arp now: the reset of
        // the next activation drops what waits (GRA-051).
        slicer_->flushPending(*this);
        // Gradus emits its own arp and echo NoteOns to a MIDI *output* bus that
        // the host cannot recall, so deactivating mid-note would strand them
        // downstream. VST3 does not call process() after setActive(false)
        // returns, so we cannot emit here -- instead record the obligation and
        // let the first process() after reactivation discharge it.
        arpCore_.requestPanicNoteOff();
        midiDelay_.flushWithNoteOffs();
        pendingDeactivateFlush_ = true;
        resetAuditionVoices();
    }
    return AudioEffect::setActive(state);
}

tresult PLUGIN_API Processor::setupProcessing(ProcessSetup& setup)
{
    sampleRate_ = setup.sampleRate;
    maxBlockSize_ = setup.maxSamplesPerBlock;

    // A host reconfigures with setActive(false) -> setupProcessing() ->
    // setActive(true). The plain prepare() resets the arp, which would wipe both
    // the panic obligation recorded on deactivation and the sounding-note list
    // it has to release -- while midiDelay_ (untouched here) still flushes its
    // own echoes, leaving the two paths asymmetric and the arp notes stranded.
    if (pendingDeactivateFlush_)
        arpCore_.prepareRetainingPanicNoteOff(sampleRate_, static_cast<size_t>(maxBlockSize_));
    else
        arpCore_.prepare(sampleRate_, static_cast<size_t>(maxBlockSize_));
    for (auto& voice : auditionVoices_) {
        voice.prepare(sampleRate_);
        // Every voice renders at unit volume; the gain is applied per sample after the voices (render(), T3.24).
        voice.setVolume(1.0f);
    }
    volumeSmoother_.configure(kAuditionVolumeSmoothMs, static_cast<float>(sampleRate_));
    polyRamp_.configure(kAuditionPolyRiseMs, static_cast<float>(sampleRate_));
    (void)auditionAllocator_.setVoiceCount(kAuditionVoiceCount);
    // The reference cell (block-rate design 2.9): Continuous values reach the arp at its ticks, 512 samples at
    // 44.1 kHz and the same time at every rate. No controller clock and no cap (design section 3, Gradus). The
    // slicer's reset() on activation rewinds the cell.
    refCell_.prepare(Krate::DSP::ControlClock::referenceTime(512, sampleRate_));
    slicer_->prepare(sampleRate_, Krate::Plugins::SliceClocks{
                                      .cell = Krate::Plugins::SliceClock{.clock = &refCell_, .slicerAdvances = true},
                                      .controller = Krate::Plugins::SliceClock{},
                                      .maxSlice = 0});
    // The parameters reach the arp where a value is delivered, never at a bare block start (design 2.4): one push
    // at the first call carries the stored values (a fresh instance's defaults, a state loaded before activation).
    slicer_->requestParamPush();

    return AudioEffect::setupProcessing(setup);
}

namespace {

/// The longest note the arp can play with these settings, in ms (GRA-058). Released keys end every note, so this is the
/// most an echo can repeat; a tempo or a setting that changes under a note is not covered.
[[nodiscard]] double longestNoteMs(const ArpeggiatorParams& params, double tempoBPM) noexcept
{
    constexpr auto kRelaxed = std::memory_order_relaxed;
    // The gate, in steps. Spice raises a gate lane step to 1 at most, Humanize lengthens a gate by a tenth.
    double gateLane = 1.0;
    const int gateSteps = std::clamp(params.gateLaneLength.load(kRelaxed), 1, 32);
    for (size_t i = 0; i < static_cast<size_t>(gateSteps); ++i) {
        gateLane = std::max(gateLane, static_cast<double>(params.gateLaneSteps[i].load(kRelaxed)));
    }
    double steps = static_cast<double>(params.gateLength.load(kRelaxed)) / 100.0 * gateLane
                 * (1.0 + 0.1 * static_cast<double>(params.humanize.load(kRelaxed)));

    // Tied steps hold the note they follow; a Slide step holds it until its own last note has started.
    const int modSteps = std::clamp(params.modifierLaneLength.load(kRelaxed), 1, 32);
    int run = 0;
    int longestRun = 0;
    for (int i = 0; i < 2 * modSteps; ++i) {  // twice round: a run may cross the end of the lane
        const int flags = params.modifierLaneSteps[static_cast<size_t>(i % modSteps)].load(kRelaxed);
        const bool active = (flags & kStepActive) != 0;
        run = (active && (flags & kStepTie) != 0) ? std::min(run + 1, modSteps) : 0;
        longestRun = std::max(longestRun, run);
        if (active && (flags & kStepSlide) != 0) steps = std::max(steps, 2.0);
    }
    if (longestRun > 0) {
        const auto speed = static_cast<double>(params.modifierLaneSpeed.load(kRelaxed));
        const bool oneToOne = speed == 1.0 && params.modifierLaneJitter.load(kRelaxed) == 0
                           && !params.speedCurveEnabledFlags[3].load(kRelaxed);
        // A lane that does not move one step with each arp step: at most one pass of the lane
        const double tied = oneToOne ? static_cast<double>(longestRun)
                                     : static_cast<double>(modSteps) / std::clamp(speed, 0.25, 1.0);
        steps = std::max(steps, 1.0 + tied);
    }

    const double stepMs = params.tempoSync.load(kRelaxed)
        ? static_cast<double>(dropdownToDelayMs(params.noteValue.load(kRelaxed), tempoBPM))
        : 1000.0 / std::max(static_cast<double>(params.freeRate.load(kRelaxed)), 0.5);
    return steps * stepMs * (1.0 + static_cast<double>(params.swing.load(kRelaxed)) / 100.0);
}

} // namespace

// BR-136 (block-rate design 2.6): kInfiniteTail while Latch is Hold or Add, or the pedal
// holds a released key (the arp plays on after the keys are released), or the Source is
// Sequencer (it plays from the transport with no key). Otherwise the audition voice's release plus the longest
// MIDI-echo chain over the active delay steps with repeats, by MidiNoteDelay's own law
// (toNextRepeat): with d the step's delay (calculateDelaySamples: Free clamp(ms, 10, 2000),
// Synced the note value at the last call's tempo), n the repeats (0 to 16) that a source
// of velocity 127 has before the decay takes one below velocity 1, and g = clamp(gate
// scaling, 0.1, 2), echo k of a note of length L ends k x d + L x min(g^k, 2) ms after its
// source step; the powers by repeated multiplication, as toNextRepeat does. L is the longest
// note the settings allow (longestNoteMs); with a small g the first echoes can end last.
// Relaxed atomics and processSetup.sampleRate only: no allocation, no lock, any host thread.
uint32 PLUGIN_API Processor::getTailSamples()
{
    using Krate::DSP::MidiNoteDelay;
    constexpr auto kRelaxed = std::memory_order_relaxed;
    if (arpParams_.latchMode.load(kRelaxed) != 0 || pedalHoldsKeys_.load(kRelaxed)
        || arpParams_.sourceMode.load(kRelaxed) == 1) {
        return Krate::Plugins::tailSamplesFromSeconds(0.0, processSetup.sampleRate, true);
    }

    const double tempo = tailTempoBPM_.load(kRelaxed);
    const double noteMs = longestNoteMs(arpParams_, tempo);
    double echoMs = 0.0;
    for (size_t i = 0; i < MidiNoteDelay::kMaxSteps; ++i) {
        const Krate::DSP::MidiDelayStepConfig cfg = delayStepConfig(static_cast<int>(i));
        if (!cfg.active || cfg.feedbackCount <= 0) {
            continue;
        }
        const double d = cfg.timeMode == Krate::DSP::TimeMode::Free
            ? static_cast<double>(std::clamp(cfg.delayTimeMs, MidiNoteDelay::kMinDelayTimeMs,
                                             MidiNoteDelay::kMaxDelayTimeMs))
            : static_cast<double>(Krate::DSP::dropdownToDelayMs(cfg.noteValueIndex, tempo));
        const int feedback = std::clamp(cfg.feedbackCount, 0, MidiNoteDelay::kMaxFeedback);
        const float retain = 1.0f - std::clamp(cfg.velocityDecay, 0.0f, 1.0f);
        const double g = static_cast<double>(
            std::clamp(cfg.gateScaling, MidiNoteDelay::kMinGateScaling, MidiNoteDelay::kMaxGateScaling));
        double gn = 1.0;
        float velocityFactor = retain;
        int n = 0;
        while (n < feedback && std::round(127.0f * velocityFactor) >= 1.0f) {
            ++n;
            velocityFactor *= retain;
            gn = std::min(gn * g, static_cast<double>(MidiNoteDelay::kMaxGateScaling));
            echoMs = std::max(echoMs, static_cast<double>(n) * d + noteMs * gn);
        }
    }
    const double seconds = (static_cast<double>(AuditionVoice::kReleaseMs) + echoMs) / 1000.0;
    return Krate::Plugins::tailSamplesFromSeconds(seconds, processSetup.sampleRate, false);
}

tresult PLUGIN_API Processor::setBusArrangements(
    SpeakerArrangement* inputs, int32 numIns,
    SpeakerArrangement* outputs, int32 numOuts)
{
    // No audio inputs, one stereo output
    if (numIns != 0 || numOuts != 1)
        return kResultFalse;

    if (outputs[0] != SpeakerArr::kStereo)
        return kResultFalse;

    return AudioEffect::setBusArrangements(inputs, numIns, outputs, numOuts);
}

tresult PLUGIN_API Processor::process(ProcessData& data)
{
    // FTZ / DAZ for this block on this thread, the caller's mode restored on return,
    // as every other Krate plugin does. The audition monitor (linear ADSR, no filter or
    // feedback) has no tail that decays through the denormal range by itself.
    const Krate::DSP::ScopedDenormalMode denormalGuard;

    // Block-rate adoption (T3.22, T3.23): the shared slicer (block_slicer.h) reads the parameter queues and the event
    // list and calls the handler members below. needsAudioOut = false: the arp, the echoes and the MIDI output run
    // with no usable audio bus; only the audition render needs one (render(), resolveMainOut). Each key and each
    // Discrete / Trigger point reaches the arp at its own sample offset, Continuous values at the reference cell's
    // ticks (BR-070, BR-074, BR-198).
    callData_ = &data;
    callHasContext_ = data.processContext != nullptr;
    callFactsPending_ = true;

    // Thread hand-offs from the editor's SpeedCurveTable message (notify): staged curve tables and the enabled flags.
    arpCore_.consumePendingCurveTables();
    for (size_t i = 0; i < kSpeedCurveLaneCount; ++i) {
        arpCore_.setLaneSpeedCurveEnabled(i,
            arpParams_.speedCurveEnabledFlags[i].load(std::memory_order_relaxed));
    }

    const tresult result = slicer_->run(data, *this, {.needsAudioOut = false});
    // Silence from the samples of the whole call: every slice wrote its own part (GRA-052).
    if (const Krate::Plugins::StereoOut out = Krate::Plugins::resolveMainOut(data); out.valid && data.numSamples > 0) {
        Krate::Plugins::writeSilenceFlags(data.outputs[0], out.left, out.right, static_cast<size_t>(data.numSamples));
    }
    // A call with no slice and no key (zero samples) still acts on its transport facts, as before.
    actOnHostCallFacts();
    callData_ = nullptr;

    // --- 7. Output playhead parameters ---
    if (data.outputParameterChanges) {
        auto outputPlayhead = [&](ParamID id, float value) {
            int32 index = 0;
            auto* queue = data.outputParameterChanges->addParameterData(id, index);
            if (queue) {
                int32 sampleOffset = 0;
                queue->addPoint(sampleOffset, static_cast<ParamValue>(value), index);
            }
        };

        // The step that sounds, not the lane's own position, which is the next one (GRA-053)
        const std::pair<ParamID, size_t> playheads[] = {
            {kArpVelocityPlayheadId,  arpCore_.firedLaneStep(0)},
            {kArpGatePlayheadId,      arpCore_.firedLaneStep(1)},
            {kArpPitchPlayheadId,     arpCore_.firedLaneStep(2)},
            {kArpModifierPlayheadId,  arpCore_.firedLaneStep(3)},
            {kArpRatchetPlayheadId,   arpCore_.firedLaneStep(4)},
            {kArpConditionPlayheadId, arpCore_.firedLaneStep(5)},
            {kArpChordPlayheadId,     arpCore_.firedLaneStep(6)},
            {kArpInversionPlayheadId, arpCore_.firedLaneStep(7)},
            {kArpMidiDelayPlayheadId, arpCore_.firedLaneStep(8)},
            // Spec 142: Sequencer Note lane (lane 9) playhead for UI piano-roll cursor.
            {kArpSequencerNoteLanePlayheadId, arpCore_.firedLaneStep(9)},
        };
        for (const auto& [id, step] : playheads) {
            outputPlayhead(id, static_cast<float>(step) / kMaxLaneStepsF);
        }
    }

    return result;
}

// ==============================================================================
// Slicer handler (block_slicer.h; block-rate adoption step 1, T3.22)
// ==============================================================================

void Processor::onParamsDelivered(std::size_t /*offset*/) noexcept
{
    // --- 3. Apply params to arp engine ---
    // At the position the values were delivered (a Discrete / Trigger point's offset, a cell tick): a Dice point
    // rolls at its own offset (applyParamsToEngine consumes the flag).
    applyParamsToEngine();
}

void Processor::snapToParameters() noexcept
{
    // A static setting renders at its delivered volume from the first sample; automation glides on the smoother.
    volumeSmoother_.snapTo(auditionVolume_.load(std::memory_order_relaxed));
}

void Processor::actOnHostCallFacts() noexcept
{
    if (!callFactsPending_) {
        return;
    }
    callFactsPending_ = false;

    // --- 4. Transport sync ---
    // Source = Sequencer behaves like a step sequencer and follows the host
    // transport (spec 142 US1/FR-031): Stop must halt note emission. Source =
    // Live is a classic arp that free-runs off held notes, so it must keep
    // clocking even when the transport is stopped.
    //
    // The host transport is read through the shared HostTransport (slicer_->transport(), block-rate design 2.5): the
    // tempo only with kTempoValid (else the last valid one, 120 before any), the musical position only with
    // kProjectTimeMusicValid while playing, a loop when this call's ppq is below the previous call's end. A loop and
    // the play edge are facts of the host call: acted on once, before the call's first key and its first slice.
    // The per-slice sync to the musical position is in render().
    // The call's tempo, for getTailSamples's Synced echo times (BR-136); relaxed, allocation-free.
    tailTempoBPM_.store(slicer_->transport().at(0, 0).tempoBPM, std::memory_order_relaxed);
    const bool isSequencer =
        arpParams_.sourceMode.load(std::memory_order_relaxed) == 1;
    if (callHasContext_) {
        const Krate::DSP::BlockContext ctx = slicer_->transport().at(0, 0);
        const bool isPlaying = ctx.isPlaying;

        // Detect transport loop
        if (ctx.projectTimeMusicValid && slicer_->transport().looped()) {
            arpCore_.notifyTransportLoop();
        }

        // Restart the pattern on the rising transport-play edge -- but ONLY in
        // Sequencer mode. The restart is the one of a transport loop: the next
        // processBlock() sends the NoteOffs still owed and starts step 0, or
        // the step the song position names (GRA-021).
        // reset() sends no NoteOff and forgets the held keys. But a note can
        // be owed here, from a re-activation while the transport runs or from
        // a source switch in this same call (GRA-019), and a key that is down
        // is the transposition root; the host does not send it again (GRA-020).
        //
        // Live mode free-runs off held notes: pressing Play is simply not the
        // free-running arp's business.
        //
        // The echo tail is the host's problem either way: midiDelay_.process()
        // runs every block regardless of transport (only step generation is
        // gated at BlockContext::isPlaying), so echo NoteOns keep going out
        // while stopped with their NoteOffs still pending. reset() would discard
        // those obligations, so flush them the way setActive(false) does -- the
        // retained NoteOffs discharge in this same block's midiDelay_.process().
        if (isSequencer && isPlaying && !wasTransportPlaying_) {
            arpCore_.notifyTransportLoop();  // Also resets midiDelayLane_ inside
            midiDelay_.flushWithNoteOffs();
        }
        wasTransportPlaying_ = isPlaying;
    }
}

void Processor::onEvent(const Event& e) noexcept
{
    // The host-call facts act before the call's first key, as they did before the event walk.
    actOnHostCallFacts();

    // --- 2. Process incoming MIDI events → feed to arpCore ---
    // Each key reaches the arp at its own slice start (BR-070): the slicer cuts the block at the key's offset and
    // the arp renders the slice after it.
    // MIDI 1.0 running status expresses a key release as a NoteOn with velocity 0, and hosts forward that verbatim
    // on this legacy Event path; the shared dispatcher turns it into onNoteOff. Note this convention is MIDI-1.0
    // only: a MIDI-2.0 UMP velocity-0 note-on is a genuine note-on.
    Krate::Plugins::dispatchMidiEvent(e, *this);
}

void Processor::onNoteOn(int16 pitch, float velocity) noexcept
{
    // NaN passes the dispatcher's velocity <= 0 test: a non-finite velocity is a note-off here, as before. Treating
    // it as a note-on would hold the pitch forever and over-count physicalKeysHeld_.
    if (!Krate::DSP::detail::isFinite(velocity)) {
        onNoteOff(pitch);
        return;
    }
    // Round, do not truncate. The output path divides by
    // 127, so truncating here breaks the round trip: 72/127
    // is just under 0.566929 in float32, and multiplying
    // back gives 71.9999 -> 71. Eight of the 127 MIDI
    // velocities lost an LSB that way. Clamping also keeps
    // the float->uint8_t conversion defined if a
    // non-conformant host sends velocity outside [0,1]
    // (VST3 specifies normalized velocity, so this is
    // hardening, not a live-path change).
    const long midiVelocity = std::lround(
        static_cast<double>(velocity) * 127.0);
    const auto key = static_cast<uint8_t>(pitch);
    arpCore_.noteOn(key, static_cast<uint8_t>(std::clamp(midiVelocity, 1L, 127L)));
    if (key < keysDown_.size() && keysDown_[key] < UINT8_MAX) {
        ++keysDown_[key];
    }
}

void Processor::onNoteOff(int16 pitch) noexcept
{
    const auto key = static_cast<uint8_t>(pitch);
    if (key < keysDown_.size() && keysDown_[key] > 0) {
        --keysDown_[key];
        if (pedalDown_ && arpCore_.sourceMode() == SourceMode::Live && heldBackReleases_[key] < UINT8_MAX) {
            ++heldBackReleases_[key];
            pedalHoldsKeys_.store(true, std::memory_order_relaxed);
            return;
        }
    }
    arpCore_.noteOff(key);
}

void Processor::sendHeldBackReleases() noexcept
{
    for (size_t key = 0; key < heldBackReleases_.size(); ++key) {
        for (; heldBackReleases_[key] > 0; --heldBackReleases_[key]) {
            arpCore_.noteOff(static_cast<uint8_t>(key));
        }
    }
    pedalHoldsKeys_.store(false, std::memory_order_relaxed);
}

void Processor::forgetKeys() noexcept
{
    keysDown_.fill(0);
    heldBackReleases_.fill(0);
    pedalHoldsKeys_.store(false, std::memory_order_relaxed);
}

void Processor::render(std::size_t offset, std::size_t n, const Krate::DSP::BlockContext& ctx) noexcept
{
    ProcessData& data = *callData_;
    actOnHostCallFacts();

    // --- 4. Transport sync (per slice) ---
    // The step clock follows the host's musical position at this slice's start; a sync of a clock already on the
    // grid changes nothing (MusicalStepClock, T2.17).
    const bool isSequencer =
        arpParams_.sourceMode.load(std::memory_order_relaxed) == 1;
    if (ctx.projectTimeMusicValid) {
        arpCore_.syncToMusicalPosition(ctx.projectTimeMusic);
    }

    // --- 5. Process arp block ---
    // The transport's context at this slice, with Gradus's own playing rule. The bar line Retrigger Beat restarts
    // on is the host's musical position while its transport plays; without one the transport gives -1 (no bar line;
    // left at 0 the arp found one at the start of every block).
    BlockContext blockCtx = ctx;
    // With a host context the Sequencer follows the host transport and Live free-runs; with none (offline,
    // standalone) the Sequencer has no transport to follow, so it keeps running too.
    blockCtx.isPlaying = !callHasContext_ || !isSequencer || ctx.isPlaying;

    // --- 8. Audio output: audition voice ---
    // The main bus through the shared guard (process_bus.h, BR-134): an inactive bus has null channel pointers, and
    // with no usable bus nothing is cleared and no audition voice advances.
    // The audition voices take the arp and echo events at their sample offsets (BR-073, BR-195): each arp piece below
    // is cut at its events by the shared renderAtItems, and the voices render between them. The arp overwrites its
    // event span per piece, so the slice is cleared here and each piece renders its own samples.
    const Krate::Plugins::StereoOut out = Krate::Plugins::resolveMainOut(data);
    const bool auditionOn = auditionEnabled_.load(std::memory_order_relaxed);
    if (out.valid) {
        for (size_t s = 0; s < n; ++s) {
            out.left[offset + s] = 0.0f;
            out.right[offset + s] = 0.0f;
        }
    }
    const int waveform = auditionWaveform_.load(std::memory_order_relaxed);
    const float decayMs = auditionDecay_.load(std::memory_order_relaxed);
    const float userVolume = auditionVolume_.load(std::memory_order_relaxed);

    // Switched off: the sounding voices get their release and render until it has ended (GRA-081).
    if (!auditionOn && anyAuditionVoiceActive()) {
        releaseAuditionVoices();
    }
    if (!auditionOn) {
        auditionSlide_.reset();  // no note starts: nothing to slide from when it is switched on again
    }
    const float slideMs = arpParams_.slideTime.load(std::memory_order_relaxed);

    // One event to the voice pool. NoteOn only while audition is on. NoteOff unconditionally: a note started while
    // audition was on must still be released if the user switches audition off mid-note; if it was never started the
    // allocator simply returns an empty span. Events at one offset keep their list order.
    const auto applyToAudition = [this, auditionOn, slideMs](const ArpEvent& evt) noexcept {
        if (evt.type == ArpEvent::Type::NoteOn) {
            if (auditionOn) {
                const int semitonesAway = auditionSlide_.noteOn(evt);
                dispatchAuditionEvents(auditionAllocator_.noteOn(evt.note, evt.velocity), semitonesAway, slideMs);
            }
        } else if (evt.type == ArpEvent::Type::NoteOff) {
            auditionSlide_.noteOff(evt.note);
            dispatchAuditionEvents(auditionAllocator_.noteOff(evt.note));
        }
    };

    // The polyphony gain toward 1/N (1 for N <= 1). Polyphony headroom: voices accumulate into the same buffer, so
    // N of them at the user's volume would sum past full scale. Scale by 1/N, not the usual equal-power 1/sqrt(N).
    // Equal-power assumes the voices are decorrelated, and here they are not: a chord strikes every voice at the
    // same sample, from the same waveform, with phase starting at zero, so their peaks stack exactly. Measured: an
    // 8-note chord under 1/sqrt(N) peaked at 1.99. 1/N is the only scale that provably cannot clip, and it leaves the
    // single-voice case (N == 1) at exactly the level this monitor had when it was monophonic. The cost is that a
    // chord whose voices later decorrelate sounds quieter than the sum of its parts -- acceptable for an audition
    // monitor, and preferable to clipping.
    // The gain changes at the sample where a voice starts or ends, never at a block boundary (BR-197), and glides: a
    // falling target (a voice started) over kAuditionPolyFallMs, a rising one (a voice ended) over kAuditionPolyRiseMs,
    // so the other voices do not jump. While it falls it is above 1/N, so the envelope levels bound it as well: the
    // sum of N voices is at most the sum of their levels, and the gain at most its inverse.
    const auto setPolyTarget = [this](size_t sounding) noexcept {
        const float target = (sounding > 1) ? 1.0f / static_cast<float>(sounding) : 1.0f;
        if (target != polyRamp_.getTarget()) {
            polyRamp_.configure(target < polyRamp_.getCurrentValue() ? kAuditionPolyFallMs : kAuditionPolyRiseMs,
                                static_cast<float>(sampleRate_));
            polyRamp_.setTarget(target);
        }
    };

    // One segment between events, in chunks of the level buffer (their size changes no sample): every sounding voice
    // renders at unit volume into the cleared buffer, then one per-sample gain, the user volume on its smoother times
    // the polyphony gain, with N dropping by one at the sample where each voice's release ends.
    constexpr size_t kLevelChunk = 64;
    const auto renderAuditionChunk = [&](float* segL, float* segR, size_t len) noexcept {
        std::array<float, kLevelChunk> levels{};
        size_t sounding = 0;
        size_t numEnds = 0;
        for (size_t v = 0; v < kAuditionVoiceCount; ++v) {
            auto& voice = auditionVoices_[v];
            if (!voice.isActive()) continue;
            ++sounding;
            voice.setWaveform(waveform);
            voice.setDecay(decayMs);
            const size_t written = voice.processBlock(segL, segR, len, levels.data());
            // A voice clears active_ from inside processBlock when its release finishes; hand the slot back so it
            // can be reused, and keep the sample where it ended.
            if (!voice.isActive()) {
                auditionVoiceEnds_[numEnds++] = written;
                auditionAllocator_.voiceFinished(v);
            }
        }
        std::sort(auditionVoiceEnds_.begin(), auditionVoiceEnds_.begin() + static_cast<std::ptrdiff_t>(numEnds));
        size_t nextEnd = 0;
        for (size_t s = 0; s < len; ++s) {
            if (s == 0 || (nextEnd < numEnds && auditionVoiceEnds_[nextEnd] <= s)) {
                while (nextEnd < numEnds && auditionVoiceEnds_[nextEnd] <= s) {
                    --sounding;
                    ++nextEnd;
                }
                setPolyTarget(sounding);
            }
            const float headroom = 1.0f / std::max(1.0f, levels[s]);
            const float gain = volumeSmoother_.process() * std::min(polyRamp_.process(), headroom);
            segL[s] *= gain;
            segR[s] *= gain;
        }
    };
    const auto renderAuditionSegment = [&](float* segL, float* segR, size_t len) noexcept {
        volumeSmoother_.setTarget(userVolume);
        for (size_t s = 0; s < len; s += kLevelChunk) {
            renderAuditionChunk(segL + s, segR + s, std::min(kLevelChunk, len - s));
        }
    };

    // One NoteOff to the host; false when its event list is full.
    const auto sendNoteOff = [&data](size_t pitch, int32 sampleOffset) noexcept {
        Event e{};
        e.busIndex = 0;
        e.sampleOffset = sampleOffset;
        e.ppqPosition = 0;
        e.flags = 0;
        e.type = Event::kNoteOffEvent;
        e.noteOff.channel = 0;
        e.noteOff.pitch = static_cast<int16>(pitch);
        e.noteOff.velocity = 0.0f;
        e.noteOff.noteId = -1;  // Gradus doesn't track note IDs
        e.noteOff.tuning = 0.0f;
        return data.outputEvents->addEvent(e) == kResultTrue;
    };

    // The NoteOffs an earlier call could not deliver go first, so a pitch that is struck again is not cut (GRA-F202).
    if (data.outputEvents && owedNoteOffs_.any()) {
        for (size_t pitch = 0; pitch < owedNoteOffs_.size(); ++pitch) {
            if (!owedNoteOffs_[pitch]) continue;
            if (!sendNoteOff(pitch, static_cast<int32>(offset))) break;
            owedNoteOffs_[pitch] = false;
        }
    }

    // Pitch bend, mod wheel and channel pressure go on to the instrument behind Gradus: the slice starts at their own
    // sample, so they come ahead of its notes (GRA-F304).
    for (size_t i = 0; i < controllersToSend_.size(); ++i) {
        std::optional<double>& value = controllersToSend_[i];
        if (!value.has_value()) continue;
        if (data.outputEvents) {
            const bool isPitchBend = kPassedControllers[i] == kPitchBend;  // 14 bits, the others 7
            const long midiValue = std::lround(*value * (isPitchBend ? 16383.0 : 127.0));
            Event e{};
            e.sampleOffset = static_cast<int32>(offset);
            e.type = Event::kLegacyMIDICCOutEvent;
            e.midiCCOut.controlNumber = static_cast<uint8>(kPassedControllers[i]);
            e.midiCCOut.channel = 0;
            e.midiCCOut.value = static_cast<int8>(midiValue & 0x7F);
            e.midiCCOut.value2 = static_cast<int8>(midiValue >> 7);
            if (data.outputEvents->addEvent(e) != kResultTrue) continue;
        }
        value.reset();
    }

    // The arp walks the slice in pieces: when its 128-event span fills it stops at an event position and
    // reports the samples it walked, and the next piece starts there with a fresh span (BR-030, BR-072).
    // Each piece's events go through the echoes and out before the next piece, at offsets from the call start
    // (the slice start plus the piece start plus the event's own offset).
    const size_t callSamples = n;
    size_t pieceStart = 0;
    // NOLINTNEXTLINE(cppcoreguidelines-avoid-do-while): one arp pass per piece, at least one per slice
    do {
        BlockContext piece = blockCtx;
        piece.blockSize = callSamples - pieceStart;
        if (pieceStart > 0) {
            if (piece.transportPositionSamples >= 0) {
                piece.transportPositionSamples += static_cast<int64_t>(pieceStart);
            }
            if (piece.projectTimeMusicValid) {
                piece.projectTimeMusic += static_cast<double>(pieceStart) / piece.sampleRate * (piece.tempoBPM / 60.0);
            }
        }
        // The host's loop wrap ahead (this call is cut there, nextCut): its downbeat belongs to the restarted pattern.
        const size_t loopEnd = slicer_->transport().samplesToCycleEnd();
        if (loopEnd > offset + pieceStart) {
            arpCore_.notifyLoopEndAhead(loopEnd - offset - pieceStart);
        }
        size_t consumed = 0;
        size_t numArpEvents = arpCore_.processBlock(
            piece, std::span<ArpEvent>(arpEvents_.data(), arpEvents_.size()), consumed);

        // --- 5b. MIDI delay post-processing ---
        // The delay lane is inside arpCore_ and advances with the other lanes; each NoteOn carries the delay step it was
        // generated on (ArpEvent::delayStep), which picks its echo settings.
        BlockContext delayCtx = piece;
        delayCtx.blockSize = consumed;
        size_t numCombinedEvents = midiDelay_.process(
            delayCtx,
            std::span<const ArpEvent>(arpEvents_.data(), numArpEvents),
            numArpEvents,
            std::span<ArpEvent>(combinedEvents_.data(), combinedEvents_.size()));

        // --- 6. Route combined events → MIDI output ---
        if (data.outputEvents) {
            for (size_t i = 0; i < numCombinedEvents; ++i) {
                const auto& evt = combinedEvents_[i];
                const int32 sampleOffset = evt.sampleOffset + static_cast<int32>(offset + pieceStart);

                if (evt.type == ArpEvent::Type::NoteOn) {
                    Event outEvent{};
                    outEvent.busIndex = 0;
                    outEvent.sampleOffset = sampleOffset;
                    outEvent.ppqPosition = 0;
                    outEvent.flags = 0;
                    outEvent.type = Event::kNoteOnEvent;
                    outEvent.noteOn.channel = 0;
                    outEvent.noteOn.pitch = static_cast<int16>(evt.note);
                    outEvent.noteOn.velocity = static_cast<float>(evt.velocity) / 127.0f;
                    outEvent.noteOn.noteId = -1;  // Gradus doesn't track note IDs
                    outEvent.noteOn.tuning = 0.0f;
                    outEvent.noteOn.length = 0;
                    data.outputEvents->addEvent(outEvent);
                } else if (evt.type == ArpEvent::Type::NoteOff) {
                    const size_t pitch = evt.note;
                    if (!sendNoteOff(pitch, sampleOffset) && pitch < owedNoteOffs_.size()) {
                        owedNoteOffs_[pitch] = true;
                    }
                }
            }
        }

        // --- 8b. The audition for this piece, cut at its events (shared renderAtItems, BR-073) ---
        // Without a usable bus, or with audition off and every release ended, nothing renders: the events still reach
        // the pool (n = 0 applies them all), as they did before.
        const std::span<const ArpEvent> pieceEvents(combinedEvents_.data(), numCombinedEvents);
        if (out.valid && (auditionOn || anyAuditionVoiceActive())) {
            float* pieceL = out.left + offset + pieceStart;
            float* pieceR = out.right + offset + pieceStart;
            Krate::Plugins::renderAtItems(pieceEvents, consumed, applyToAudition,
                                          [&](size_t segStart, size_t segLen) noexcept {
                                              auditionSlide_.advance();
                                              renderAuditionSegment(pieceL + segStart, pieceR + segStart, segLen);
                                          });
        } else {
            Krate::Plugins::renderAtItems(pieceEvents, 0, applyToAudition, [](size_t, size_t) noexcept {});
            auditionSlide_.advance();
        }
        pieceStart += consumed;
    } while (pieceStart < callSamples);

    // --- 8c. Audition off and every release ended: the gains rest ---
    // They would otherwise stop where this slice ends, which depends on the host's blocks.
    if (!auditionOn && !anyAuditionVoiceActive()) {
        polyRamp_.snapTo(1.0f);
        volumeSmoother_.snapTo(userVolume);
    }
}

// ==============================================================================
// State Save/Load
// ==============================================================================

tresult PLUGIN_API Processor::getState(IBStream* state)
{
    // The one writer of the Gradus state layout (parameters/component_state.h).
    //
    // Block-rate design 2.3 (T3.23): a host value the slicer still holds for its cell tick is the newest value of
    // its parameter, so it is saved as it will be stored (a host that flushes a parameter while no audio runs still
    // saves it). Each pending value is laid onto a copy of the state with the parameter's own taper
    // (handleArpParamChange, a pure function), never through onParam; the audition IDs are session-only and skipped.
    // Message thread: the copy may be allocated here.
    bool anyPending = false;
    slicer_->readPending([&anyPending](ParamID id, double /*normalized*/) {
        if (id < kAuditionEnabledId || id > kAuditionDecayId) {
            anyPending = true;
        }
    });
    if (!anyPending) {
        return writeComponentState(arpParams_, state);
    }

    auto local = std::make_unique<ArpeggiatorParams>();
    makeFreshArpState(*local);
    {
        std::scoped_lock lock(arpParams_.speedCurveMutex_);
        assignArpState(*local, arpParams_);
    }
    slicer_->readPending([&local](ParamID id, double normalized) {
        if (id >= kAuditionEnabledId && id <= kAuditionDecayId) {
            return;  // session-only, not in the state
        }
        handleArpParamChange(*local, id, normalized);
    });
    return writeComponentState(*local, state);
}

tresult PLUGIN_API Processor::setState(IBStream* state)
{
    if (!state)
        return kResultFalse;

    // The one reader (parameters/component_state.h), into a fresh state: a load is
    // decided by the stream alone, so a section an older stream lacks takes its
    // default (FR-039a) and a refused stream changes nothing. Message thread, so the
    // fresh state may be allocated here.
    auto loaded = std::make_unique<ArpeggiatorParams>();
    makeFreshArpState(*loaded);
    if (!readComponentState(state, *loaded))
        return kResultFalse;
    // A preset leaves the instance its own random choices; only a project brings them along (GRA-066).
    if (presetLoad_)
        loaded->randomSeed.store(arpParams_.randomSeed.load(std::memory_order_relaxed), std::memory_order_relaxed);
    assignArpState(arpParams_, *loaded);
    // The roll of a Dice is not in the state: the loaded one plays with the starting pattern, as in a fresh instance
    // (GRA-U10). A Dice still waiting was meant for the pattern before the load.
    arpParams_.diceTrigger.store(false, std::memory_order_relaxed);
    startingOverlaysRequested_.store(true, std::memory_order_relaxed);
    // Block-rate design 2.3 (T3.23): a host point still waiting for its cell tick never overwrites this state; the
    // next call drops it and pushes the loaded values to the arp (applyParamsToEngine). An atomic request.
    slicer_->requestStateLoaded();

    // Bake speed curve tables from deserialized curve data and apply them, with
    // the loaded depths, to arpCore. A load (host or preset browser) has this one
    // writer; the SpeedCurveTable message carries only the editor's own edits.
    // Curves, depths and engine lanes share one order (Vel, Gate, Pitch, Mod,
    // Ratchet, Cond, Chord, Inv, MIDI Delay, Sequencer Note).
    {
        const std::array<const std::atomic<float>*, kSpeedCurveLaneCount> depths = {
            &arpParams_.velocityLaneSpeedCurveDepth, &arpParams_.gateLaneSpeedCurveDepth,
            &arpParams_.pitchLaneSpeedCurveDepth,    &arpParams_.modifierLaneSpeedCurveDepth,
            &arpParams_.ratchetLaneSpeedCurveDepth,  &arpParams_.conditionLaneSpeedCurveDepth,
            &arpParams_.chordLaneSpeedCurveDepth,    &arpParams_.inversionLaneSpeedCurveDepth,
            &arpParams_.midiDelayLaneSpeedCurveDepth, &arpParams_.seqNoteLaneSpeedCurveDepth};
        std::scoped_lock lock(arpParams_.speedCurveMutex_);
        for (size_t i = 0; i < kSpeedCurveLaneCount; ++i) {
            const auto& curve = arpParams_.speedCurves[i];
            arpParams_.speedCurveEnabledFlags[i].store(
                curve.enabled, std::memory_order_relaxed);
            std::array<float, 256> table{};
            curve.bakeToTable(table);
            arpCore_.setLaneSpeedCurveTable(i, table);
            arpCore_.setLaneSpeedCurveEnabled(i, curve.enabled);
            arpCore_.setLaneSpeedCurveDepth(i, depths[i]->load(std::memory_order_relaxed));
        }
    }

    // Audition params are session-only — not loaded from presets

    return kResultOk;
}

// ==============================================================================
// IMessage Handler — preset-browser loads and the editor's speed curve tables
// ==============================================================================

tresult PLUGIN_API Processor::notify(IMessage* message)
{
    if (!message) return kResultFalse;

    // The shared preset state messages (state-path-audit): a save asks for
    // getState's bytes; a preset-browser load (R-206) takes the same parse and
    // apply as a host load. Both run on the message thread, as setState does.
    {
        tresult result = kResultFalse;
        presetLoad_ = true;
        const bool handled = Krate::Plugins::handlePresetStateMessage(*this, message, result);
        presetLoad_ = false;
        if (handled)
            return result;
    }

    if (strcmp(message->getMessageID(), "SpeedCurveTable") == 0) {
        auto* attrs = message->getAttributes();
        if (!attrs) return kResultFalse;

        int64 lane = 0;
        int64 enabled = 0;
        if (attrs->getInt("lane", lane) != kResultOk) return kResultFalse;
        if (lane < 0 || lane >= static_cast<int64>(kSpeedCurveLaneCount)) return kResultFalse;
        attrs->getInt("enabled", enabled);

        auto laneIdx = static_cast<size_t>(lane);
        arpParams_.speedCurveEnabledFlags[laneIdx].store(
            enabled != 0, std::memory_order_relaxed);

        // Read depth value sent directly from controller
        int64 depthBits = 0;
        if (attrs->getInt("depth", depthBits) == kResultOk) {
            float depthVal = 0.0f;
            std::memcpy(&depthVal, &depthBits, sizeof(float));
            // The parameter first: applyParamsToEngine pushes it, so the next push keeps this depth.
            handleArpParamChange(arpParams_, kSpeedCurveDepthIds[laneIdx], static_cast<ParamValue>(depthVal));
            arpCore_.setLaneSpeedCurveDepth(laneIdx, depthVal);
        }

        // Read baked table from binary attribute (256 floats = 1024 bytes)
        const void* data = nullptr;
        Steinberg::uint32 size = 0;
        if (attrs->getBinary("table", data, size) == kResultOk &&
            data && size == 256 * sizeof(float)) {
            std::array<float, 256> table{};
            std::memcpy(table.data(), data, size);
            arpCore_.setLaneSpeedCurveTable(laneIdx, table);
        }

        // Read curve point data for serialization (JSON-like binary blob)
        const void* curveData = nullptr;
        Steinberg::uint32 curveSize = 0;
        if (attrs->getBinary("curveData", curveData, curveSize) == kResultOk &&
            curveData && curveSize > 0) {
            std::scoped_lock lock(arpParams_.speedCurveMutex_);
            auto& curve = arpParams_.speedCurves[laneIdx];
            curve.enabled = (enabled != 0);

            // Deserialize: presetIndex(int32) + numPoints(int32) + points(6 floats each)
            const auto* bytes = static_cast<const char*>(curveData);
            Steinberg::uint32 offset = 0;
            auto readInt = [&](int32& val) -> bool {
                if (offset + sizeof(int32) > curveSize) return false;
                std::memcpy(&val, bytes + offset, sizeof(int32));
                offset += sizeof(int32);
                return true;
            };
            auto readFloat = [&](float& val) -> bool {
                if (offset + sizeof(float) > curveSize) return false;
                std::memcpy(&val, bytes + offset, sizeof(float));
                offset += sizeof(float);
                return true;
            };

            int32 presetIdx = 0;
            int32 numPoints = 0;
            if (readInt(presetIdx) && readInt(numPoints)) {
                curve.presetIndex = presetIdx;
                numPoints = std::clamp(numPoints, int32{0}, int32{64});
                curve.points.clear();
                curve.points.reserve(static_cast<size_t>(numPoints));
                for (int32 i = 0; i < numPoints; ++i) {
                    SpeedCurvePoint pt;
                    if (!readFloat(pt.x) || !readFloat(pt.y) ||
                        !readFloat(pt.cpLeftX) || !readFloat(pt.cpLeftY) ||
                        !readFloat(pt.cpRightX) || !readFloat(pt.cpRightY)) break;
                    curve.points.push_back(pt);
                }
            }
        }

        return kResultOk;
    }

    return AudioEffect::notify(message);
}

// ==============================================================================
// Parameter Changes
// ==============================================================================

Krate::Plugins::AutomationPolicy Processor::policyOf(ParamID id) noexcept
{
    // Block-rate adoption step 3 (T3.23, design 2.7 and 5.1). The class follows the controller's registration
    // (registerArpParams, registerSequencerNoteLaneParams, Controller::initialize): stepCount > 0 is Discrete (a step
    // at its offset), stepCount 0 Continuous (the host's curve at the reference cell's ticks), Dice and the MIDI panic
    // Trigger, the sustain pedal Pedal, and the controllers that pass through Trigger: every message goes on.
    // Gradus_BlockRate_PolicyFollowsStepCount compares this table with the controller.
    using Krate::Plugins::AutomationPolicy;
    constexpr AutomationPolicy kDiscrete = AutomationPolicy::Discrete;
    constexpr AutomationPolicy kContinuous = AutomationPolicy::Continuous;

    // The span shared with Ruinae (3000-3387): the shared rule. The read-only playheads in it (stepCount 0, never
    // sent by a host) have no class there.
    if (id >= kArpBaseId && id <= kArpInversionLaneSpeedId) {
        return Krate::Shared::arpAutomationPolicy<ArpSharedScope>(id, kArpSharedConfig).value_or(kContinuous);
    }

    // Gradus's own IDs: the IDs lo..hi have the automation class is.
    struct Range {
        ParamID lo;
        ParamID hi;
        AutomationPolicy is;
    };
    static constexpr Range kTable[] = {
        {.lo = kArpRatchetDecayId, .hi = kArpStrumTimeId, .is = kContinuous},  // 0-100 %, 0-100 ms
        {.lo = kArpStrumDirectionId, .hi = kArpStrumDirectionId, .is = kDiscrete},  // 4-entry list
        {.lo = kArpVelocityLaneSwingId, .hi = kArpInversionLaneSwingId, .is = kContinuous},  // 0-75 %
        {.lo = kArpVelocityCurveTypeId, .hi = kArpVelocityCurveTypeId, .is = kDiscrete},  // 4-entry list
        {.lo = kArpVelocityCurveAmountId, .hi = kArpVelocityCurveAmountId, .is = kContinuous},  // 0-100 %
        {.lo = kArpTransposeId, .hi = kArpTransposeId, .is = kDiscrete},  // 48 steps
        {.lo = kArpVelocityLaneJitterId, .hi = kArpInversionLaneJitterId, .is = kDiscrete},  // 0-4 steps
        {.lo = kArpRangeLowId, .hi = kArpRangeModeId, .is = kDiscrete},  // MIDI notes, 3-entry list
        {.lo = kArpPinNoteId, .hi = kArpPinFlagStep31Id, .is = kDiscrete},  // MIDI note, 32 toggles
        {.lo = kArpMarkovPresetId, .hi = kArpMarkovPresetId, .is = kDiscrete},  // 6-entry list
        {.lo = kArpMarkovCell00Id, .hi = kArpMarkovCell66Id, .is = kContinuous},  // 0-1 cells
        {.lo = kArpVelocityLaneSpeedCurveDepthId, .hi = kArpInversionLaneSpeedCurveDepthId, .is = kContinuous},
        {.lo = kArpMidiDelayLaneLengthId, .hi = kArpMidiDelayTimeModeStep31Id, .is = kDiscrete},  // 1-32, Free / Synced
        {.lo = kArpMidiDelayTimeStep0Id, .hi = kArpMidiDelayTimeStep31Id, .is = kContinuous},  // normalized time
        {.lo = kArpMidiDelayFeedbackStep0Id, .hi = kArpMidiDelayFeedbackStep31Id, .is = kDiscrete},  // 0-16 repeats
        {.lo = kArpMidiDelayVelDecayStep0Id, .hi = kArpMidiDelayVelDecayStep31Id, .is = kContinuous},  // 0-100 %
        {.lo = kArpMidiDelayPitchShiftStep0Id, .hi = kArpMidiDelayPitchShiftStep31Id, .is = kDiscrete},  // -24..+24 st
        {.lo = kArpMidiDelayGateScaleStep0Id, .hi = kArpMidiDelayGateScaleStep31Id, .is = kContinuous},  // 10-200 %
        {.lo = kArpMidiDelayLaneSpeedId, .hi = kArpMidiDelayLaneSpeedId, .is = kDiscrete},  // speed list
        {.lo = kArpMidiDelayLaneSwingId, .hi = kArpMidiDelayLaneSwingId, .is = kContinuous},  // 0-75 %
        {.lo = kArpMidiDelayLaneJitterId, .hi = kArpMidiDelayLaneJitterId, .is = kDiscrete},  // 0-4 steps
        {.lo = kArpMidiDelayLaneSpeedCurveDepthId, .hi = kArpMidiDelayLaneSpeedCurveDepthId, .is = kContinuous},
        {.lo = kArpMidiDelayActiveStep0Id, .hi = kArpMidiDelayActiveStep31Id, .is = kDiscrete},  // toggles
        // Source Mode list, lane length 1-32, notes, toggles
        {.lo = kArpSourceModeId, .hi = kArpSequencerNoteLaneRestStep31Id, .is = kDiscrete},
        {.lo = kArpSequencerNoteLaneSpeedId, .hi = kArpSequencerNoteLaneSpeedId, .is = kDiscrete},  // speed list
        {.lo = kArpSequencerNoteLaneSwingId, .hi = kArpSequencerNoteLaneSwingId, .is = kContinuous},  // 0-75 %
        {.lo = kArpSequencerNoteLaneJitterId, .hi = kArpSequencerNoteLaneJitterId, .is = kDiscrete},  // 0-4 steps
        {.lo = kAuditionEnabledId, .hi = kAuditionEnabledId, .is = kDiscrete},  // toggle
        {.lo = kAuditionVolumeId, .hi = kAuditionVolumeId, .is = kContinuous},  // 0-1
        {.lo = kAuditionWaveformId, .hi = kAuditionWaveformId, .is = kDiscrete},  // 3-entry list
        {.lo = kAuditionDecayId, .hi = kAuditionDecayId, .is = kContinuous},  // 10-2000 ms
        {.lo = kMidiPanicId, .hi = kMidiPanicId, .is = AutomationPolicy::Trigger},  // CC 123 sends 0 again and again
        {.lo = kMidiSustainId, .hi = kMidiSustainId, .is = AutomationPolicy::Pedal},
        {.lo = kMidiPitchBendId, .hi = kMidiAftertouchId, .is = AutomationPolicy::Trigger},
    };
    for (const Range& r : kTable) {
        if (id >= r.lo && id <= r.hi) {
            return r.is;
        }
    }
    // The rest (stepCount 0): the speed-curve depth of the Sequencer Note lane and the two output-only playheads.
    return kContinuous;
}

// NOLINTNEXTLINE(readability-convert-member-functions-to-static)
void Processor::onParam(ParamID id, double value, Krate::Plugins::AutomationPolicy /*policy*/) noexcept
{
    // One delivered point (or a curve value at a cell tick): a Dice point reaches handleArpParamChange once per
    // point, so a pulse {1.0 @ 10, 0.0 @ 20} inside one block fires (BR-127).
    // Try arp params (base range 3000-3495 + speed curve 3500-3507 + delay 3510-3740
    // + sequencer note lane 3741-3811, spec 142)
    if ((id >= kArpBaseId && id <= kArpEndId) ||
        (id >= kArpVelocityLaneSpeedCurveDepthId && id <= kArpInversionLaneSpeedCurveDepthId) ||
        (id >= kArpMidiDelayLaneLengthId && id <= kArpMidiDelayPlayheadId) ||
        (id >= kArpSourceModeId && id <= kArpSequencerNoteLaneEndId)) {
        handleArpParamChange(arpParams_, id, value);
        return;
    }

    // All Sound Off or All Notes Off, 0 included: the keys, the latch and the waiting echoes are gone, and the slice
    // that starts here sends the NoteOffs (GRA-F302).
    if (id == kMidiPanicId) {
        forgetKeys();
        arpCore_.allNotesOff();
        midiDelay_.flushWithNoteOffs();
        return;
    }

    // The sustain pedal going up is the release of the keys that it held (GRA-F303).
    if (id == kMidiSustainId) {
        pedalDown_ = value >= 0.5;
        if (!pedalDown_) {
            sendHeldBackReleases();
        }
        return;
    }

    // The slice that starts here sends them on.
    if (id >= kMidiPitchBendId && id <= kMidiAftertouchId) {
        controllersToSend_[id - kMidiPitchBendId] = value;
        return;
    }

    // Audition params
    if (id == kAuditionEnabledId) { // NOLINT(bugprone-branch-clone)
        auditionEnabled_.store(value >= 0.5, std::memory_order_relaxed);
    } else if (id == kAuditionVolumeId) {
        auditionVolume_.store(static_cast<float>(value), std::memory_order_relaxed);
    } else if (id == kAuditionWaveformId) {
        int wf = static_cast<int>(std::round(value * (kAuditionWaveformCount - 1)));
        auditionWaveform_.store(std::clamp(wf, 0, kAuditionWaveformCount - 1),
            std::memory_order_relaxed);
    } else if (id == kAuditionDecayId) {
        float decay = kAuditionDecayMinMs + static_cast<float>(value) * kAuditionDecayRangeMs;
        auditionDecay_.store(decay, std::memory_order_relaxed);
    }
}

// ==============================================================================
// Apply Params to Engine (simplified from Ruinae — no mod offsets)
// ==============================================================================

Krate::DSP::MidiDelayStepConfig Processor::delayStepConfig(int step) const noexcept
{
    using namespace Krate::DSP;
    const auto i = static_cast<size_t>(step);
    MidiDelayStepConfig cfg;
    cfg.timeMode = arpParams_.midiDelayTimeModeSteps[i].load(std::memory_order_relaxed)
                   ? TimeMode::Synced : TimeMode::Free;

    float rawTime = arpParams_.midiDelayTimeSteps[i].load(std::memory_order_relaxed);
    if (cfg.timeMode == TimeMode::Free) {
        // Normalized 0-1 → 10-2000ms
        cfg.delayTimeMs = kAuditionDecayMinMs + rawTime * kAuditionDecayRangeMs;
    } else {
        // Normalized 0-1 → note value index 0-29
        cfg.noteValueIndex = std::clamp(
            static_cast<int>(std::round(rawTime * 29.0f)), 0, 29);
    }

    cfg.active = arpParams_.midiDelayActiveSteps[i].load(std::memory_order_relaxed) != 0;
    cfg.feedbackCount = arpParams_.midiDelayFeedbackSteps[i].load(std::memory_order_relaxed);
    cfg.velocityDecay = arpParams_.midiDelayVelDecaySteps[i].load(std::memory_order_relaxed);
    cfg.pitchShiftPerRepeat = arpParams_.midiDelayPitchShiftSteps[i].load(std::memory_order_relaxed);
    cfg.gateScaling = arpParams_.midiDelayGateScaleSteps[i].load(std::memory_order_relaxed);
    return cfg;
}

void Processor::applyParamsToEngine()
{
    using namespace Krate::DSP;

    // Mode — only call when value changes (resets step index)
    {
        const auto modeInt = arpParams_.mode.load(std::memory_order_relaxed);
        const auto mode = static_cast<ArpMode>(modeInt);
        if (mode != prevArpMode_) {
            arpCore_.setMode(mode);
            prevArpMode_ = mode;
        }
    }
    {
        const auto octaveMode = static_cast<OctaveMode>(
            arpParams_.octaveMode.load(std::memory_order_relaxed));
        if (octaveMode != prevArpOctaveMode_) {
            arpCore_.setOctaveMode(octaveMode);
            prevArpOctaveMode_ = octaveMode;
        }
    }
    {
        const auto noteValue = arpParams_.noteValue.load(std::memory_order_relaxed);
        if (noteValue != prevArpNoteValue_) {
            auto mapping = getNoteValueFromDropdown(noteValue);
            arpCore_.setNoteValue(mapping.note, mapping.modifier);
            prevArpNoteValue_ = noteValue;
        }
    }

    // Direct parameter application (no modulation)
    arpCore_.setTempoSync(arpParams_.tempoSync.load(std::memory_order_relaxed));
    arpCore_.setFreeRate(arpParams_.freeRate.load(std::memory_order_relaxed));
    arpCore_.setGateLength(arpParams_.gateLength.load(std::memory_order_relaxed));
    {
        const auto octaveRange = arpParams_.octaveRange.load(std::memory_order_relaxed);
        if (octaveRange != prevArpOctaveRange_) {
            arpCore_.setOctaveRange(octaveRange);
            prevArpOctaveRange_ = octaveRange;
        }
    }
    arpCore_.setSwing(arpParams_.swing.load(std::memory_order_relaxed));
    arpCore_.setSpice(arpParams_.spice.load(std::memory_order_relaxed));

    {
        const auto latchMode = static_cast<LatchMode>(
            arpParams_.latchMode.load(std::memory_order_relaxed));
        if (latchMode != prevArpLatchMode_) {
            arpCore_.setLatchMode(latchMode);
            prevArpLatchMode_ = latchMode;
        }
    }
    {
        const auto retrigger = static_cast<ArpRetriggerMode>(
            arpParams_.retrigger.load(std::memory_order_relaxed));
        if (retrigger != prevArpRetrigger_) {
            arpCore_.setRetrigger(retrigger);
            prevArpRetrigger_ = retrigger;
        }
    }

    // --- Sync float-step lanes (Velocity, Gate) ---
    auto syncFloatLane = [&](auto& lane, const std::atomic<float>* steps,
                             const std::atomic<int>& lengthParam) {
        const auto len = lengthParam.load(std::memory_order_relaxed);
        lane.setLength(kMaxLaneSteps);
        for (int i = 0; i < kMaxLaneSteps; ++i) {
            lane.setStep(static_cast<size_t>(i),
                steps[i].load(std::memory_order_relaxed));
        }
        lane.setLength(static_cast<size_t>(len));
    };
    syncFloatLane(arpCore_.velocityLane(), arpParams_.velocityLaneSteps.data(),
        arpParams_.velocityLaneLength);
    syncFloatLane(arpCore_.gateLane(), arpParams_.gateLaneSteps.data(),
        arpParams_.gateLaneLength);

    // --- Sync int-step lanes (Pitch, Modifier, Ratchet, Condition, Chord, Inversion) ---
    auto syncIntLane = [&](auto& lane, const auto* steps,
                           const std::atomic<int>& lengthParam,
                           auto minVal, auto maxVal) {
        const auto len = lengthParam.load(std::memory_order_relaxed);
        lane.setLength(kMaxLaneSteps);
        for (int i = 0; i < kMaxLaneSteps; ++i) {
            auto val = std::clamp(steps[i].load(std::memory_order_relaxed),
                static_cast<decltype(steps[0].load())>(minVal),
                static_cast<decltype(steps[0].load())>(maxVal));
            lane.setStep(static_cast<size_t>(i),
                static_cast<decltype(lane.getStep(0))>(val));
        }
        lane.setLength(static_cast<size_t>(len));
    };
    syncIntLane(arpCore_.pitchLane(), arpParams_.pitchLaneSteps.data(),
        arpParams_.pitchLaneLength, -24, 24);
    // Modifier lane: uint8_t steps, no clamping needed (full range)
    {
        const auto modLen = arpParams_.modifierLaneLength.load(std::memory_order_relaxed);
        arpCore_.modifierLane().setLength(kMaxLaneSteps);
        for (int i = 0; i < kMaxLaneSteps; ++i) {
            arpCore_.modifierLane().setStep(static_cast<size_t>(i),
                static_cast<uint8_t>(arpParams_.modifierLaneSteps[i].load(
                    std::memory_order_relaxed)));
        }
        arpCore_.modifierLane().setLength(static_cast<size_t>(modLen));
    }
    arpCore_.setAccentVelocity(arpParams_.accentVelocity.load(std::memory_order_relaxed));
    arpCore_.setSlideTime(arpParams_.slideTime.load(std::memory_order_relaxed));

    syncIntLane(arpCore_.ratchetLane(), arpParams_.ratchetLaneSteps.data(),
        arpParams_.ratchetLaneLength, 1, 4);

    // --- Euclidean Timing ---
    arpCore_.setEuclideanSteps(
        arpParams_.euclideanSteps.load(std::memory_order_relaxed));
    arpCore_.setEuclideanHits(
        arpParams_.euclideanHits.load(std::memory_order_relaxed));
    arpCore_.setEuclideanRotation(
        arpParams_.euclideanRotation.load(std::memory_order_relaxed));
    arpCore_.setEuclideanEnabled(
        arpParams_.euclideanEnabled.load(std::memory_order_relaxed));

    syncIntLane(arpCore_.conditionLane(), arpParams_.conditionLaneSteps.data(),
        arpParams_.conditionLaneLength, 0, 17);
    arpCore_.setFillActive(arpParams_.fillToggle.load(std::memory_order_relaxed));

    // --- Dice & Humanize ---
    // The seed first: the Dice draws from it.
    arpCore_.setRandomSeed(arpParams_.randomSeed.load(std::memory_order_relaxed));
    // A load before the Dice: one pressed after it wins.
    if (startingOverlaysRequested_.exchange(false, std::memory_order_relaxed)) {
        arpCore_.restoreStartingOverlays();
    }
    {
        bool expected = true;
        if (arpParams_.diceTrigger.compare_exchange_strong(
                expected, false, std::memory_order_relaxed)) {
            arpCore_.triggerDice();
        }
    }
    arpCore_.setHumanize(arpParams_.humanize.load(std::memory_order_relaxed));

    // --- Ratchet Swing ---
    arpCore_.setRatchetSwing(arpParams_.ratchetSwing.load(std::memory_order_relaxed));

    // --- Scale Mode ---
    arpCore_.setScaleType(static_cast<Krate::DSP::ScaleType>(
        arpParams_.scaleType.load(std::memory_order_relaxed)));
    arpCore_.setRootNote(arpParams_.rootNote.load(std::memory_order_relaxed));
    arpCore_.setScaleQuantizeInput(
        arpParams_.scaleQuantizeInput.load(std::memory_order_relaxed));

    // --- Markov Matrix (49 cells) ---
    // Copy atomic snapshots into a plain array for the NoteSelector.
    {
        std::array<float, Krate::DSP::kMarkovMatrixSize> matrix{};
        for (size_t i = 0; i < Krate::DSP::kMarkovMatrixSize; ++i) {
            matrix[i] =
                arpParams_.markovMatrix[i].load(std::memory_order_relaxed);
        }
        arpCore_.setMarkovMatrix(matrix);
    }

    syncIntLane(arpCore_.chordLane(), arpParams_.chordLaneSteps.data(),
        arpParams_.chordLaneLength, 0, 4);
    syncIntLane(arpCore_.inversionLane(), arpParams_.inversionLaneSteps.data(),
        arpParams_.inversionLaneLength, 0, 3);
    arpCore_.setVoicingMode(static_cast<Krate::DSP::VoicingMode>(
        arpParams_.voicingMode.load(std::memory_order_relaxed)));

    // Per-lane speed multipliers
    arpCore_.setLaneSpeed(0, arpParams_.velocityLaneSpeed.load(std::memory_order_relaxed));
    arpCore_.setLaneSpeed(1, arpParams_.gateLaneSpeed.load(std::memory_order_relaxed));
    arpCore_.setLaneSpeed(2, arpParams_.pitchLaneSpeed.load(std::memory_order_relaxed));
    arpCore_.setLaneSpeed(3, arpParams_.modifierLaneSpeed.load(std::memory_order_relaxed));
    arpCore_.setLaneSpeed(4, arpParams_.ratchetLaneSpeed.load(std::memory_order_relaxed));
    arpCore_.setLaneSpeed(5, arpParams_.conditionLaneSpeed.load(std::memory_order_relaxed));
    arpCore_.setLaneSpeed(6, arpParams_.chordLaneSpeed.load(std::memory_order_relaxed));
    arpCore_.setLaneSpeed(7, arpParams_.inversionLaneSpeed.load(std::memory_order_relaxed));

    // Per-lane speed curve depth: automation, a load and the editor's message
    // (notify, for a host that does not relay the knob) all store the parameter.
    arpCore_.setLaneSpeedCurveDepth(0, arpParams_.velocityLaneSpeedCurveDepth.load(std::memory_order_relaxed));
    arpCore_.setLaneSpeedCurveDepth(1, arpParams_.gateLaneSpeedCurveDepth.load(std::memory_order_relaxed));
    arpCore_.setLaneSpeedCurveDepth(2, arpParams_.pitchLaneSpeedCurveDepth.load(std::memory_order_relaxed));
    arpCore_.setLaneSpeedCurveDepth(3, arpParams_.modifierLaneSpeedCurveDepth.load(std::memory_order_relaxed));
    arpCore_.setLaneSpeedCurveDepth(4, arpParams_.ratchetLaneSpeedCurveDepth.load(std::memory_order_relaxed));
    arpCore_.setLaneSpeedCurveDepth(5, arpParams_.conditionLaneSpeedCurveDepth.load(std::memory_order_relaxed));
    arpCore_.setLaneSpeedCurveDepth(6, arpParams_.chordLaneSpeedCurveDepth.load(std::memory_order_relaxed));
    arpCore_.setLaneSpeedCurveDepth(7, arpParams_.inversionLaneSpeedCurveDepth.load(std::memory_order_relaxed));

    // Per-lane speed curve enabled flags and staged tables: a hand-off from the
    // editor's message, applied once per call in process() (T3.23).


    // v1.5 Features
    arpCore_.setRatchetDecay(arpParams_.ratchetDecay.load(std::memory_order_relaxed));
    arpCore_.setStrumTime(arpParams_.strumTime.load(std::memory_order_relaxed));
    arpCore_.setStrumDirection(arpParams_.strumDirection.load(std::memory_order_relaxed));
    arpCore_.setLaneSwing(0, arpParams_.velocityLaneSwing.load(std::memory_order_relaxed));
    arpCore_.setLaneSwing(1, arpParams_.gateLaneSwing.load(std::memory_order_relaxed));
    arpCore_.setLaneSwing(2, arpParams_.pitchLaneSwing.load(std::memory_order_relaxed));
    arpCore_.setLaneSwing(3, arpParams_.modifierLaneSwing.load(std::memory_order_relaxed));
    arpCore_.setLaneSwing(4, arpParams_.ratchetLaneSwing.load(std::memory_order_relaxed));
    arpCore_.setLaneSwing(5, arpParams_.conditionLaneSwing.load(std::memory_order_relaxed));
    arpCore_.setLaneSwing(6, arpParams_.chordLaneSwing.load(std::memory_order_relaxed));
    arpCore_.setLaneSwing(7, arpParams_.inversionLaneSwing.load(std::memory_order_relaxed));

    // v1.5 Part 2 Features
    arpCore_.setVelocityCurveType(arpParams_.velocityCurveType.load(std::memory_order_relaxed));
    arpCore_.setVelocityCurveAmount(arpParams_.velocityCurveAmount.load(std::memory_order_relaxed));
    arpCore_.setTranspose(arpParams_.transpose.load(std::memory_order_relaxed));
    arpCore_.setLaneLengthJitter(0, arpParams_.velocityLaneJitter.load(std::memory_order_relaxed));
    arpCore_.setLaneLengthJitter(1, arpParams_.gateLaneJitter.load(std::memory_order_relaxed));
    arpCore_.setLaneLengthJitter(2, arpParams_.pitchLaneJitter.load(std::memory_order_relaxed));
    arpCore_.setLaneLengthJitter(3, arpParams_.modifierLaneJitter.load(std::memory_order_relaxed));
    arpCore_.setLaneLengthJitter(4, arpParams_.ratchetLaneJitter.load(std::memory_order_relaxed));
    arpCore_.setLaneLengthJitter(5, arpParams_.conditionLaneJitter.load(std::memory_order_relaxed));
    arpCore_.setLaneLengthJitter(6, arpParams_.chordLaneJitter.load(std::memory_order_relaxed));
    arpCore_.setLaneLengthJitter(7, arpParams_.inversionLaneJitter.load(std::memory_order_relaxed));

    // v1.5 Part 3: Note Range Mapping
    arpCore_.setRangeLow(arpParams_.rangeLow.load(std::memory_order_relaxed));
    arpCore_.setRangeHigh(arpParams_.rangeHigh.load(std::memory_order_relaxed));
    arpCore_.setRangeMode(arpParams_.rangeMode.load(std::memory_order_relaxed));

    // v1.5 Part 3: Step Pinning
    arpCore_.setPinNote(arpParams_.pinNote.load(std::memory_order_relaxed));
    for (int i = 0; i < 32; ++i) {
        arpCore_.setStepPinned(static_cast<size_t>(i),
            arpParams_.pinFlags[i].load(std::memory_order_relaxed) != 0);
    }

    // Always enabled in Gradus (no operating mode selector)
    arpCore_.setEnabled(true);

    // --- MIDI Delay Lane ---
    {
        const auto delayLen = arpParams_.midiDelayLaneLength.load(std::memory_order_relaxed);
        arpCore_.midiDelayLane().setLength(static_cast<size_t>(delayLen));

        // Lane 8 modulators (speed / swing / jitter / speed-curve depth).
        // The delay lane advances via advanceLaneBySpeed(midiDelayLane_, 8),
        // which reads exactly these slots -- without these calls params
        // 3703-3706 were stored, saved, loaded and shown in the UI but never
        // reached the engine, so the lane always clocked at the base rate.
        // Mirrors the lane-9 (Sequencer Note) block below.
        arpCore_.setLaneSpeed(8,
            arpParams_.midiDelayLaneSpeed.load(std::memory_order_relaxed));
        arpCore_.setLaneSwing(8,
            arpParams_.midiDelayLaneSwing.load(std::memory_order_relaxed));
        arpCore_.setLaneLengthJitter(8,
            arpParams_.midiDelayLaneJitter.load(std::memory_order_relaxed));
        arpCore_.setLaneSpeedCurveDepth(8,
            arpParams_.midiDelayLaneSpeedCurveDepth.load(std::memory_order_relaxed));

        for (int i = 0; i < 32; ++i) {
            midiDelay_.setStepConfig(static_cast<size_t>(i), delayStepConfig(i));
        }
    }

    // --- Spec 142: Sequencer Note lane (lane 9) sync ---
    {
        // Sync source mode (Live / Sequencer). On a Live->Seq or Seq->Live
        // transition, emit a panic note-off for any sounding programmed note
        // BEFORE handing control to the new source. Lane playheads are NOT
        // reset (spec Q5-A). Block-boundary granularity is acceptable —
        // Source toggle is a meta-control, not sample-accurate.
        const int newSourceMode = std::clamp(
            arpParams_.sourceMode.load(std::memory_order_relaxed), 0, 1);
        if (newSourceMode != prevSourceMode_) {
            // The Sequencer knows no pedal: a key that only the pedal held would transpose the pattern (GRA-F303).
            sendHeldBackReleases();
            // Panic note-off for any sounding programmed note BEFORE handing
            // the pipeline to the new source. requestPanicNoteOff() sets the
            // arp's needsDisableNoteOff_ flag; the next processBlock() emits
            // a noteOff at sample 0 for every entry in currentArpNotes_,
            // then clears the buffer. Lane playheads are NOT touched (Q5-A).
            arpCore_.requestPanicNoteOff();
            arpCore_.setSourceMode(static_cast<Krate::DSP::SourceMode>(newSourceMode));
            prevSourceMode_ = newSourceMode;
        } else {
            // Idempotent: always assert the current source mode so a stale
            // arpCore_ (e.g. after setState) gets the right value.
            arpCore_.setSourceMode(static_cast<Krate::DSP::SourceMode>(newSourceMode));
        }

        // Sync lane 9 (Sequencer Note) pattern: length, 32 pitches, 32 rest flags.
        const auto seqLen = std::clamp(
            arpParams_.seqNoteLaneLength.load(std::memory_order_relaxed), 1, 32);
        arpCore_.seqNoteLane().setLength(kMaxLaneSteps);
        for (int i = 0; i < kMaxLaneSteps; ++i) {
            const int pitch = std::clamp(
                arpParams_.seqNoteLanePitches[i].load(std::memory_order_relaxed),
                0, 127);
            arpCore_.seqNoteLane().setStep(static_cast<size_t>(i),
                static_cast<uint8_t>(pitch));
        }
        arpCore_.seqNoteLane().setLength(static_cast<size_t>(seqLen));
        for (int i = 0; i < kMaxLaneSteps; ++i) {
            const int rest =
                arpParams_.seqNoteLaneRestFlags[i].load(std::memory_order_relaxed);
            arpCore_.seqRestFlags()[i].store(
                static_cast<uint8_t>(rest != 0 ? 1 : 0),
                std::memory_order_relaxed);
        }

        // Sync lane 9 modulators (speed, swing, jitter, speed-curve depth).
        // These calls are now safe thanks to the T029 audit (each setter
        // accepts laneIndex < kNumLanes == 10).
        arpCore_.setLaneSpeed(9,
            arpParams_.seqNoteLaneSpeed.load(std::memory_order_relaxed));
        arpCore_.setLaneSwing(9,
            arpParams_.seqNoteLaneSwing.load(std::memory_order_relaxed));
        arpCore_.setLaneLengthJitter(9,
            arpParams_.seqNoteLaneJitter.load(std::memory_order_relaxed));
        arpCore_.setLaneSpeedCurveDepth(9,
            arpParams_.seqNoteLaneSpeedCurveDepth.load(std::memory_order_relaxed));
    }
}

} // namespace Gradus
