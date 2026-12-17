// Krate Demo fixture tests: the DS5 event input, the 16-voice sine bank and the received record (specs/krate-demo-phase5
// tasks.md T033; plan §7.2, §3.23; FR-128, DS5). Red until T059 implements the processor side.
//
// The processor is driven in-process on the test thread, as fixture_threads_test.cpp does (ThreadsProcessHost): a
// FixtureSession creates and initializes it, a HostProcessData prepared for one block feeds it, and FixtureTestAccess
// reads what it received. No editor is opened, nothing is installed and no settings are touched (FixtureSession
// redirects them).

#include "fixture_test_support.h"

#include "fixture_ids.h"

#include "public.sdk/source/vst/hosting/eventlist.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "public.sdk/source/vst/hosting/processdata.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivstevents.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace Krate::DemoFixture::Test {

namespace {

using Steinberg::int16;
using Steinberg::int32;
using Steinberg::kResultOk;
using Steinberg::kResultTrue;
using Steinberg::tresult;
using Steinberg::Vst::Event;
using Steinberg::Vst::ParamID;
using Steinberg::Vst::ParamValue;
using Steinberg::Vst::Sample32;

constexpr double kSampleRate = 48000.0;   // tasks.md T033
constexpr int32 kBlockSamples = 512;
constexpr int32 kEventChannels = 16;      // plan §3.23: addEventInput(STR16("Event In"), 16)
// Written into every output sample before process(), so a sample the processor never wrote cannot read as silence.
constexpr Sample32 kUnwrittenSentinel = 7.0f;
// Plan §3.23: a voice's amplitude is 0.1 · velocity · gain. With velocity 1 and gain 1, 200 samples of a 440 Hz sine
// (more than one period of ~109 samples at 48 kHz) reach within 1 % of it; float rounding stays far below 1e-4.
constexpr float kVoiceAmplitude = 0.1f;
constexpr float kPeakFloor = 0.099f;
constexpr float kPeakCeilingMargin = 1e-4f;

// ------------------------------------------------------------------------------
// Host side of the processor: 48 kHz, 512-sample stereo, one event list and one parameter-change list
// ------------------------------------------------------------------------------

class VoiceProcessHost {
public:
    explicit VoiceProcessHost(FixtureProcessor& processor) : processor_(processor), changes_(2), events_(16) {
        Steinberg::Vst::ProcessSetup setup{.processMode = Steinberg::Vst::kRealtime,
                                           .symbolicSampleSize = Steinberg::Vst::kSample32,
                                           .maxSamplesPerBlock = kBlockSamples,
                                           .sampleRate = kSampleRate};
        REQUIRE(processor_.setupProcessing(setup) == kResultOk);
        REQUIRE(processor_.setActive(true) == kResultOk);
        active_ = true;
        REQUIRE(data_.prepare(processor_, kBlockSamples, Steinberg::Vst::kSample32));
        REQUIRE(data_.numInputs == 1);
        REQUIRE(data_.numOutputs == 1);
        REQUIRE(data_.inputs[0].numChannels == 2);
        REQUIRE(data_.outputs[0].numChannels == 2);
        data_.processMode = Steinberg::Vst::kRealtime;
        data_.numSamples = kBlockSamples;
        data_.inputParameterChanges = &changes_;
        data_.inputEvents = &events_;
        static_cast<void>(processor_.setProcessing(1u));   // AudioEffect answers kNotImplemented; not a precondition
    }
    ~VoiceProcessHost() {
        static_cast<void>(processor_.setProcessing(0u));
        if (active_)
            static_cast<void>(processor_.setActive(0u));
    }
    VoiceProcessHost(const VoiceProcessHost&) = delete;
    VoiceProcessHost& operator=(const VoiceProcessHost&) = delete;

    void addPoint(ParamID id, int32 sampleOffset, ParamValue value) {
        int32 queueIndex = 0;
        Steinberg::Vst::IParamValueQueue* queue = changes_.addParameterData(id, queueIndex);
        REQUIRE(queue != nullptr);
        int32 pointIndex = 0;
        REQUIRE(queue->addPoint(sampleOffset, value, pointIndex) == kResultOk);
    }

    void addNoteOn(int32 sampleOffset, int16 channel, int16 pitch, float velocity) {
        Event event{};
        event.busIndex = 0;
        event.sampleOffset = sampleOffset;
        event.type = Event::kNoteOnEvent;
        event.noteOn.channel = channel;
        event.noteOn.pitch = pitch;
        event.noteOn.tuning = 0.0f;
        event.noteOn.velocity = velocity;
        event.noteOn.length = 0;
        event.noteOn.noteId = -1;
        REQUIRE(events_.addEvent(event) == kResultOk);
    }

    void addNoteOff(int32 sampleOffset, int16 channel, int16 pitch, float velocity) {
        Event event{};
        event.busIndex = 0;
        event.sampleOffset = sampleOffset;
        event.type = Event::kNoteOffEvent;
        event.noteOff.channel = channel;
        event.noteOff.pitch = pitch;
        event.noteOff.velocity = velocity;
        event.noteOff.noteId = -1;
        event.noteOff.tuning = 0.0f;
        REQUIRE(events_.addEvent(event) == kResultOk);
    }

    // Silent input (silence flags clear, so the input reads as ordinary zeros); every output sample set to the sentinel.
    void fillSilentInput() {
        for (int32 c = 0; c < data_.inputs[0].numChannels; ++c)
            std::fill_n(data_.inputs[0].channelBuffers32[c], kBlockSamples, 0.0f);
        data_.inputs[0].silenceFlags = 0;
        for (int32 c = 0; c < data_.outputs[0].numChannels; ++c)
            std::fill_n(data_.outputs[0].channelBuffers32[c], kBlockSamples, kUnwrittenSentinel);
    }

    tresult process() { return processor_.process(data_); }

    [[nodiscard]] const Sample32* output(int32 channel) const { return data_.outputs[0].channelBuffers32[channel]; }
    [[nodiscard]] int32 outputChannels() const { return data_.outputs[0].numChannels; }

private:
    FixtureProcessor& processor_;
    Steinberg::Vst::HostProcessData data_;
    Steinberg::Vst::ParameterChanges changes_;
    Steinberg::Vst::EventList events_;
    bool active_ = false;
};

} // namespace

// ------------------------------------------------------------------------------
// FR-128, DS5: one event input bus with 16 channels
// ------------------------------------------------------------------------------

TEST_CASE("KrateDemoFixture_HasEventInput", "[krate-demo][fixture][voice]") {
    FixtureSession session;
    FixtureProcessor& processor = session.processor();

    REQUIRE(processor.getBusCount(Steinberg::Vst::kEvent, Steinberg::Vst::kInput) == 1);
    Steinberg::Vst::BusInfo info{};
    REQUIRE(processor.getBusInfo(Steinberg::Vst::kEvent, Steinberg::Vst::kInput, 0, info) == kResultTrue);
    REQUIRE(info.mediaType == Steinberg::Vst::kEvent);
    REQUIRE(info.direction == Steinberg::Vst::kInput);
    REQUIRE(info.channelCount == kEventChannels);

    // The audio buses are unchanged: one stereo input, one stereo output (plan §3.23, setBusArrangements unchanged).
    REQUIRE(processor.getBusCount(Steinberg::Vst::kAudio, Steinberg::Vst::kInput) == 1);
    REQUIRE(processor.getBusCount(Steinberg::Vst::kAudio, Steinberg::Vst::kOutput) == 1);
}

// ------------------------------------------------------------------------------
// FR-128, DS5: a note sounds from its note-on's sampleOffset to its note-off's, and nowhere else
// ------------------------------------------------------------------------------

TEST_CASE("KrateDemoFixture_NoteGatesTone", "[krate-demo][fixture][voice]") {
    constexpr int32 kNoteOnOffset = 100;
    constexpr int32 kNoteOffOffset = 300;
    constexpr int16 kPitch = 69;   // 440 Hz (plan §3.23: 440 · 2^((n - 69) / 12))

    FixtureSession session;
    FixtureProcessor& processor = session.processor();
    VoiceProcessHost host(processor);   // no parameter point: gain stays at its default 1, bypass off

    host.fillSilentInput();
    host.addNoteOn(kNoteOnOffset, 0, kPitch, 1.0f);
    host.addNoteOff(kNoteOffOffset, 0, kPitch, 0.0f);
    REQUIRE(host.process() == kResultOk);

    REQUIRE(host.outputChannels() == 2);
    for (int32 c = 0; c < host.outputChannels(); ++c) {
        INFO("output channel " << c);
        const Sample32* out = host.output(c);

        // Before the note-on: input · gain, and the input is silence.
        for (int32 i = 0; i < kNoteOnOffset; ++i) {
            INFO("sample " << i);
            REQUIRE(out[i] == 0.0f);
        }

        // While the note is held: the tone. A sine starting at phase 0 may land exactly on 0 once; no other sample does.
        // The per-sample bound also rejects the sentinel and a NaN (every comparison with NaN is false).
        int zeroSamples = 0;
        float peak = 0.0f;
        for (int32 i = kNoteOnOffset; i < kNoteOffOffset; ++i) {
            INFO("sample " << i << " = " << out[i]);
            REQUIRE(std::abs(out[i]) <= kVoiceAmplitude + kPeakCeilingMargin);
            if (out[i] == 0.0f)
                ++zeroSamples;
            peak = std::max(peak, std::abs(out[i]));
        }
        INFO("zero samples while held: " << zeroSamples << ", peak " << peak);
        REQUIRE(zeroSamples <= 1);
        REQUIRE(peak >= kPeakFloor);
        REQUIRE(peak <= kVoiceAmplitude + kPeakCeilingMargin);

        // From the note-off on: silence.
        for (int32 i = kNoteOffOffset; i < kBlockSamples; ++i) {
            INFO("sample " << i);
            REQUIRE(out[i] == 0.0f);
        }
    }
}

// ------------------------------------------------------------------------------
// FR-128, DS5: every point of every queue and every event of a block lands in the received record
// ------------------------------------------------------------------------------

TEST_CASE("KrateDemoFixture_RecordsReceivedPoints", "[krate-demo][fixture][voice]") {
    constexpr ParamValue kFirstGain = 0.25;
    constexpr ParamValue kSecondGain = 0.75;
    constexpr int32 kFirstPointOffset = 0;
    constexpr int32 kSecondPointOffset = 64;
    constexpr int32 kNoteOnOffset = 10;
    constexpr int32 kNoteOffOffset = 200;
    constexpr int16 kChannel = 2;
    constexpr int16 kPitch = 60;
    constexpr float kNoteOnVelocity = 0.5f;
    constexpr float kNoteOffVelocity = 0.25f;
    constexpr double kValueTolerance = 1e-12;   // the value is copied, not computed
    constexpr float kVelocityTolerance = 1e-6f;

    FixtureSession session;
    FixtureProcessor& processor = session.processor();
    FixtureTestAccess::clearReceived(processor);   // not processing yet
    VoiceProcessHost host(processor);

    host.fillSilentInput();
    host.addPoint(kGainId, kFirstPointOffset, kFirstGain);
    host.addPoint(kGainId, kSecondPointOffset, kSecondGain);
    host.addNoteOn(kNoteOnOffset, kChannel, kPitch, kNoteOnVelocity);
    host.addNoteOff(kNoteOffOffset, kChannel, kPitch, kNoteOffVelocity);
    REQUIRE(host.process() == kResultOk);

    const FixtureReceivedRecord& received = FixtureTestAccess::received(processor);
    REQUIRE(received.magic == FixtureReceivedRecord::kMagic);
    REQUIRE(received.layout == 1u);
    REQUIRE(received.overflow.load(std::memory_order_acquire) == 0u);

    REQUIRE(received.pointCount.load(std::memory_order_acquire) == 2u);
    const FixtureReceivedPoint& first = received.points[0];
    const FixtureReceivedPoint& second = received.points[1];
    REQUIRE(first.offset == kFirstPointOffset);
    REQUIRE(first.id == static_cast<std::uint32_t>(kGainId));
    REQUIRE(first.value == Catch::Approx(kFirstGain).margin(kValueTolerance));
    REQUIRE(second.offset == kSecondPointOffset);
    REQUIRE(second.id == static_cast<std::uint32_t>(kGainId));
    REQUIRE(second.value == Catch::Approx(kSecondGain).margin(kValueTolerance));

    REQUIRE(received.eventCount.load(std::memory_order_acquire) == 2u);
    const FixtureReceivedEvent& noteOn = received.events[0];
    const FixtureReceivedEvent& noteOff = received.events[1];
    REQUIRE(noteOn.offset == kNoteOnOffset);
    REQUIRE(noteOn.type == static_cast<std::uint16_t>(Event::kNoteOnEvent));
    REQUIRE(noteOn.channel == kChannel);
    REQUIRE(noteOn.pitch == kPitch);
    REQUIRE(noteOn.velocity == Catch::Approx(kNoteOnVelocity).margin(kVelocityTolerance));
    REQUIRE(noteOff.offset == kNoteOffOffset);
    REQUIRE(noteOff.type == static_cast<std::uint16_t>(Event::kNoteOffEvent));
    REQUIRE(noteOff.channel == kChannel);
    REQUIRE(noteOff.pitch == kPitch);
    REQUIRE(noteOff.velocity == Catch::Approx(kNoteOffVelocity).margin(kVelocityTolerance));

    // All four entries came from the one process() call of this block.
    REQUIRE(second.processCall == first.processCall);
    REQUIRE(noteOn.processCall == first.processCall);
    REQUIRE(noteOff.processCall == first.processCall);
}

} // namespace Krate::DemoFixture::Test
