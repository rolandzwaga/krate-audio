#pragma once

// ==============================================================================
// Gradus Processor — Audio Thread Component
// ==============================================================================

#include "../parameters/arpeggiator_params.h"
#include "../dsp/audition_slide.h"
#include "../dsp/audition_voice.h"
#include "../plugin_ids.h"

#include "processor/block_slicer.h"

#include <krate/dsp/core/block_context.h>
#include <krate/dsp/core/control_clock.h>
#include <krate/dsp/primitives/smoother.h>
#include <krate/dsp/processors/arpeggiator_core.h>
#include <krate/dsp/processors/midi_note_delay.h>
#include <krate/dsp/systems/voice_allocator.h>

#include "pluginterfaces/vst/ivstmidicontrollers.h"
#include "public.sdk/source/vst/vstaudioeffect.h"

#include <array>
#include <atomic>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>

namespace Gradus {

// Shared constants
static constexpr int kMaxLaneSteps = 32;
static constexpr float kMaxLaneStepsF = 32.0f;
static constexpr float kAuditionDecayMinMs = 10.0f;
static constexpr float kAuditionDecayMaxMs = 2000.0f;
static constexpr float kAuditionDecayRangeMs = kAuditionDecayMaxMs - kAuditionDecayMinMs;
static constexpr int kAuditionWaveformCount = 3;
/// Voices in the audition pool. The arp can sound a full held chord plus its
/// MIDI-delay echoes at once, so a monophonic monitor misrepresented anything
/// but a single-note pattern.
static constexpr size_t kAuditionVoiceCount = 8;
/// The audition volume is the monitor's output gain: smoothed over 20 ms (block-rate ruling R3, BR-197).
static constexpr float kAuditionVolumeSmoothMs = 20.0f;
/// The polyphony gain rises over 5 ms when a voice ends (ruling R3's time for levels); it falls over the attack of the
/// new voice, so the sounding ones do not jump (GRA-042).
static constexpr float kAuditionPolyRiseMs = 5.0f;
static constexpr float kAuditionPolyFallMs = AuditionVoice::kAttackMs;

class Processor : public Steinberg::Vst::AudioEffect
{
public:
    Processor();
    ~Processor() override = default;

    // --- IAudioProcessor ---
    Steinberg::tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override;
    Steinberg::tresult PLUGIN_API terminate() override;
    Steinberg::tresult PLUGIN_API setActive(Steinberg::TBool state) override;
    Steinberg::tresult PLUGIN_API setupProcessing(
        Steinberg::Vst::ProcessSetup& setup) override;
    /// The audition release and the MIDI-echo tail (BR-136, design 2.6); relaxed atomics only, any host thread.
    Steinberg::uint32 PLUGIN_API getTailSamples() override;
    Steinberg::tresult PLUGIN_API setBusArrangements(
        Steinberg::Vst::SpeakerArrangement* inputs, Steinberg::int32 numIns,
        Steinberg::Vst::SpeakerArrangement* outputs, Steinberg::int32 numOuts) override;
    Steinberg::tresult PLUGIN_API process(
        Steinberg::Vst::ProcessData& data) override;
    Steinberg::tresult PLUGIN_API getState(Steinberg::IBStream* state) override;
    Steinberg::tresult PLUGIN_API setState(Steinberg::IBStream* state) override;
    Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage* message) override;

    /// The factory's instance: with a random seed of its own (GRA-066). A Processor made directly, as by the preset
    /// generator and the tests, has none and chooses as every instance did before.
    static Steinberg::FUnknown* createInstance(void*);

    /// Test seam: the arp engine, read-only.
    [[nodiscard]] const Krate::DSP::ArpeggiatorCore& arpCoreForTest() const noexcept { return arpCore_; }

    // --- The shared host-block slicer's handler (block_slicer.h; block-rate adoption steps 1-3, T3.22, T3.23) ---
    /// The automation class of each ID (design 2.7, 5.1): the shared arp span through arpAutomationPolicy, Gradus's
    /// own IDs Discrete where the controller registers stepCount > 0, else Continuous.
    [[nodiscard]] static Krate::Plugins::AutomationPolicy policyOf(Steinberg::Vst::ParamID id) noexcept;
    /// One delivered value: an arp parameter or one of the four audition parameters.
    void onParam(Steinberg::Vst::ParamID id, double value, Krate::Plugins::AutomationPolicy policy) noexcept;
    /// The parameters delivered at this position go to the arp (the Dice roll included).
    void onParamsDelivered(std::size_t offset) noexcept;
    /// One input event, through the shared dispatcher (velocity 0 is a note-off).
    void onEvent(const Steinberg::Vst::Event& e) noexcept;
    void onNoteOn(Steinberg::int16 pitch, float velocity) noexcept;
    void onNoteOff(Steinberg::int16 pitch) noexcept;
    /// The arp, the echoes, the MIDI output and the audition for the samples [offset, offset + n).
    void render(std::size_t offset, std::size_t n, const Krate::DSP::BlockContext& ctx) noexcept;
    /// The slicer's cut source: the host's loop wrap inside this call (HostTransport::wrapOffset, GRA-013).
    [[nodiscard]] std::size_t nextCut(std::size_t from) const noexcept
    {
        const std::size_t wrap = slicer_->transport().wrapOffset();
        return (wrap > 0 && wrap >= from) ? wrap : SIZE_MAX;
    }
    /// The pattern restarts at the wrap: the slice that starts there begins at the loop start.
    void onCut(std::size_t /*offset*/) noexcept { arpCore_.notifyTransportLoop(); }
    /// The first slice after activation (design 2.4): the audition volume smoother starts at the delivered volume.
    void snapToParameters() noexcept;

    /// At least every parameter the controller registers: every ID lies in [kArpBaseId, kArpSequencerNoteLaneEndId]
    /// or in [kAuditionEnabledId, kAuditionDecayId] or in [kMidiPanicId, kMidiAftertouchId].
    static constexpr std::size_t kMaxParamQueues = 1024;
    static_assert(static_cast<std::size_t>(kArpSequencerNoteLaneEndId - kArpBaseId + 1)
                          + static_cast<std::size_t>(kAuditionDecayId - kAuditionEnabledId + 1)
                          + static_cast<std::size_t>(kMidiAftertouchId - kMidiPanicId + 1)
                      <= kMaxParamQueues,
                  "one automation queue per registered parameter");

private:
    // Parameter handling
    void applyParamsToEngine();
    /// The MIDI-delay step `step`'s configuration from arpParams_ (the engine push and the tail both read it).
    [[nodiscard]] Krate::DSP::MidiDelayStepConfig delayStepConfig(int step) const noexcept;

    // Arpeggiator
    Krate::DSP::ArpeggiatorCore arpCore_;
    std::array<Krate::DSP::ArpEvent, 128> arpEvents_{};
    std::array<Krate::DSP::ArpEvent, 512> combinedEvents_{};  // arp + delay echoes
    ArpeggiatorParams arpParams_;
    bool presetLoad_ = false;  ///< setState runs for the preset browser (notify); message thread only
    /// A load asks for the starting Spice pattern (GRA-U10); applyParamsToEngine puts it back on the audio thread.
    std::atomic<bool> startingOverlaysRequested_{false};

    // MIDI delay post-processor (echo scheduling; lane tracking is inside arpCore_)
    Krate::DSP::MidiNoteDelay midiDelay_;
    /// The tempo the last process() call used, for getTailSamples (any thread).
    std::atomic<double> tailTempoBPM_{120.0};

    // Previous arp param values — only call setters that reset internal state
    // when the value actually changes.
    Krate::DSP::ArpMode prevArpMode_{Krate::DSP::ArpMode::Up};
    int prevArpOctaveRange_{1};
    Krate::DSP::OctaveMode prevArpOctaveMode_{Krate::DSP::OctaveMode::Sequential};
    int prevArpNoteValue_{10};
    Krate::DSP::LatchMode prevArpLatchMode_{Krate::DSP::LatchMode::Off};
    Krate::DSP::ArpRetriggerMode prevArpRetrigger_{Krate::DSP::ArpRetriggerMode::Off};
    // Spec 142: track previous source mode so we can detect toggle edges and
    // emit a panic note-off for any sounding programmed note.
    int prevSourceMode_{0};  // 0 = Live (matches ArpeggiatorParams::sourceMode default)

    /// NoteOffs the host's full event list refused, per pitch: the arp and the echoes count them as sent, so render()
    /// sends them ahead of every new event. They outlive a setActive(): the host still waits for them (GRA-F202).
    std::bitset<128> owedNoteOffs_{};

    // Set on setActive(false) when note-off obligations were recorded for the
    // first process() after reactivation to discharge; see setActive().
    bool pendingDeactivateFlush_{false};

    // The sustain pedal (GRA-F303). In Live it holds back the release of a key, so the key stays in the arp; in Sequencer
    // mode nothing is held back. The arp counts the presses of a key (GRA-F301) and has to get one release for each, so
    // these are counts too, which the shared SustainLatch does not keep.
    bool pedalDown_{false};
    /// Per key: presses without a release, since the last panic or activation. A late release holds back nothing.
    std::array<std::uint8_t, 128> keysDown_{};
    std::array<std::uint8_t, 128> heldBackReleases_{};
    /// Any release is held back: the arp plays on without a key, for getTailSamples (any thread).
    std::atomic<bool> pedalHoldsKeys_{false};
    /// The releases that the pedal held back reach the arp now.
    void sendHeldBackReleases() noexcept;
    /// The arp has forgotten every key (a panic, an activation): no release of them counts.
    void forgetKeys() noexcept;

    /// The MIDI controllers that pass through (GRA-F304), in the order of their IDs from kMidiPitchBendId.
    static constexpr std::array<Steinberg::Vst::CtrlNumber, 3> kPassedControllers = {
        Steinberg::Vst::kPitchBend, Steinberg::Vst::kCtrlModWheel, Steinberg::Vst::kAfterTouch};
    /// The value of each that the slice which starts now has to send. One that a full event list refused stays here and
    /// goes out with the next slice, unless a newer one has come: a bend must not stay off centre.
    std::array<std::optional<double>, kPassedControllers.size()> controllersToSend_{};

    // Transport state
    bool wasTransportPlaying_{false};

    // The shared host-block slicer (T3.22): the reference cell (T3.23), no controller clock, no cap. Heap-allocated
    // with the object: about 300 KiB, too large for a Processor that lives on a stack (tests, tools).
    using Slicer = Krate::Plugins::HostBlockSlicer<kMaxParamQueues>;
    std::unique_ptr<Slicer> slicer_ = std::make_unique<Slicer>();
    /// The reference cell (design 2.9): Continuous values reach the arp at its ticks (512 samples at 44.1 kHz).
    Krate::DSP::ControlClock refCell_;
    /// The call being processed, set in process() around slicer_->run() for render().
    Steinberg::Vst::ProcessData* callData_ = nullptr;
    /// The call carried a ProcessContext (a pointer test): without one a Sequencer keeps running, as before.
    bool callHasContext_ = false;
    /// The host-call facts (a transport loop, the Sequencer play edge) still wait for this call's first key or slice.
    bool callFactsPending_ = false;
    /// Acts on the host-call facts once per call, before the call's first key, slice or (no slice) its end.
    void actOnHostCallFacts() noexcept;

    // Audition voice pool. VoiceAllocator owns the note-to-voice routing and
    // the stealing policy; the voices themselves hold no note identity.
    std::array<AuditionVoice, kAuditionVoiceCount> auditionVoices_{};
    Krate::DSP::VoiceAllocator auditionAllocator_;

    AuditionSlide auditionSlide_;  ///< Where the notes of a Slide step start
    /// Act on a VoiceAllocator event span (note-on / note-off / hard steal). A note-on starts `semitonesAway` from its
    /// own pitch and glides to it in `slideMs`.
    void dispatchAuditionEvents(
        std::span<const Krate::DSP::VoiceEvent> events, int semitonesAway = 0, float slideMs = 0.0f) noexcept;
    /// Silence every audition voice and return the allocator to all-idle.
    void resetAuditionVoices() noexcept;
    /// Release every audition voice that is not releasing yet.
    void releaseAuditionVoices() noexcept;
    [[nodiscard]] bool anyAuditionVoiceActive() const noexcept;
    /// The audition gain, per sample (T3.24, BR-197): the user volume on a one-pole smoother and the 1/N polyphony
    /// gain on a linear ramp that falls over kAuditionPolyFallMs and rises over kAuditionPolyRiseMs.
    Krate::DSP::OnePoleSmoother volumeSmoother_{0.7f};
    Krate::DSP::LinearRamp polyRamp_{1.0f};
    /// Per segment: the sample at which each voice that ended inside it stopped (fixed capacity, the pool size).
    std::array<size_t, kAuditionVoiceCount> auditionVoiceEnds_{};

    // Audition sound params
    std::atomic<bool>  auditionEnabled_{false};
    std::atomic<float> auditionVolume_{0.7f};
    std::atomic<int>   auditionWaveform_{0};
    std::atomic<float> auditionDecay_{200.0f};

    double sampleRate_ = 44100.0;
    Steinberg::int32 maxBlockSize_ = 512;
};

} // namespace Gradus
