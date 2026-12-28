// Krate Demo fixture: the audio processor (plan §3.3 "Sources", FR-003). gain and bypass are applied to the audio
// only; the component state is their two values, gain (float) then bypass (int32), little-endian.

#include "fixture_processor.h"

#include "fixture_ids.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/vstspeaker.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace Krate::DemoFixture {

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace {

constexpr float kVoiceLevel = 0.1f;   // plan §3.23: a voice's amplitude is 0.1 · velocity · gain

// One element into a fixed array of the received record: the element first, then the count with release; a full array
// counts an overflow instead (plan §3.23). Single writer (the audio thread), so a relaxed load of the count is enough.
template <typename Entry, std::size_t N>
void appendReceived(std::array<Entry, N>& entries, std::atomic<std::uint32_t>& count, std::atomic<std::uint32_t>& overflow,
                    const Entry& entry) {
    const std::uint32_t n = count.load(std::memory_order_relaxed);
    if (n >= N) {
        overflow.fetch_add(1, std::memory_order_release);
        return;
    }
    entries[n] = entry;
    count.store(n + 1, std::memory_order_release);
}

} // namespace

FixtureProcessor::FixtureProcessor() {
    setControllerClass(kFixtureControllerUID);
}

FUnknown* FixtureProcessor::createInstance(void* /*context*/) {
    return static_cast<IAudioProcessor*>(new FixtureProcessor());
}

tresult PLUGIN_API FixtureProcessor::initialize(FUnknown* context) {
    const tresult result = AudioEffect::initialize(context);
    if (result != kResultOk)
        return result;
    addAudioInput(STR16("Stereo In"), SpeakerArr::kStereo);
    addAudioOutput(STR16("Stereo Out"), SpeakerArr::kStereo);
    addEventInput(STR16("Event In"), 16);   // DS5 (plan §3.23)
    return kResultOk;
}

tresult PLUGIN_API FixtureProcessor::setBusArrangements(SpeakerArrangement* inputs, int32 numIns,
                                                        SpeakerArrangement* outputs, int32 numOuts) {
    if (numIns == 1 && numOuts == 1 && inputs[0] == SpeakerArr::kStereo && outputs[0] == SpeakerArr::kStereo)
        return AudioEffect::setBusArrangements(inputs, numIns, outputs, numOuts);
    return kResultFalse;
}

tresult PLUGIN_API FixtureProcessor::setupProcessing(ProcessSetup& setup) {
    if (setup.sampleRate > 0.0)
        sampleRate_ = setup.sampleRate;
    return AudioEffect::setupProcessing(setup);
}

tresult PLUGIN_API FixtureProcessor::setActive(TBool state) {
    return AudioEffect::setActive(state);
}

// Audio thread. Every point of every queue and every event is recorded first (DS5, plan §3.23). The last point of each
// queue sets the value for the whole block (a per-block gain, no smoothing: the fixture is not a product). Allocates
// nothing, locks nothing, calls no presentation code (FR-003).
tresult PLUGIN_API FixtureProcessor::process(ProcessData& data) {
    const std::uint64_t processCall = processCalls_.load(std::memory_order_relaxed);

    if (IParameterChanges* changes = data.inputParameterChanges; changes != nullptr) {
        const int32 queues = changes->getParameterCount();
        for (int32 i = 0; i < queues; ++i) {
            IParamValueQueue* queue = changes->getParameterData(i);
            if (queue == nullptr)
                continue;
            const ParamID id = queue->getParameterId();
            const int32 points = queue->getPointCount();
            bool hasValue = false;
            ParamValue value = 0.0;
            for (int32 p = 0; p < points; ++p) {
                int32 offset = 0;
                ParamValue pointValue = 0.0;
                if (queue->getPoint(p, offset, pointValue) != kResultOk)
                    continue;
                appendReceived(received_.points, received_.pointCount, received_.overflow,
                               FixtureReceivedPoint{.processCall = processCall, .offset = offset, .id = id,
                                                    .value = pointValue});
                hasValue = true;
                value = pointValue;   // the last point wins
            }
            if (!hasValue)
                continue;
            switch (id) {
                case kGainId:
                    gain_ = static_cast<float>(std::clamp(value, 0.0, 1.0));   // plain range 0..1 = normalized
                    break;
                case kBypassId:
                    bypass_ = value >= 0.5;
                    break;
                case kProgramId:   // the state holds the gain it set, never the program (specs/krate-demo-phase25 FR-051)
                    gain_ = static_cast<float>(programGain(value));
                    break;
                default:
                    break;
            }
        }
    }

    IEventList* events = data.inputEvents;
    const int32 eventCount = events != nullptr ? events->getEventCount() : 0;
    for (int32 e = 0; e < eventCount; ++e) {
        Event event{};
        if (events->getEvent(e, event) != kResultOk)
            continue;
        FixtureReceivedEvent entry{.processCall = processCall, .offset = event.sampleOffset, .type = event.type,
                                   .channel = -1, .pitch = -1, .velocity = 0.0f};
        if (event.type == Event::kNoteOnEvent) {
            entry.channel = event.noteOn.channel;
            entry.pitch = event.noteOn.pitch;
            entry.velocity = event.noteOn.velocity;
        } else if (event.type == Event::kNoteOffEvent) {
            entry.channel = event.noteOff.channel;
            entry.pitch = event.noteOff.pitch;
            entry.velocity = event.noteOff.velocity;
        }
        appendReceived(received_.events, received_.eventCount, received_.overflow, entry);
    }

    AudioBusBuffers* out = nullptr;   // the output the sine bank adds to; null when the block carries no audio
    int32 channels = 0;
    if (data.numInputs >= 1 && data.numOutputs >= 1 && data.numSamples > 0 && data.inputs != nullptr &&
        data.outputs != nullptr) {
        const AudioBusBuffers& in = data.inputs[0];
        AudioBusBuffers& bus = data.outputs[0];
        if (in.channelBuffers32 != nullptr && bus.channelBuffers32 != nullptr) {
            const float gain = bypass_ ? 1.0f : gain_;   // bypass passes the input through
            channels = std::min(in.numChannels, bus.numChannels);
            for (int32 c = 0; c < channels; ++c) {
                const Sample32* src = in.channelBuffers32[c];
                Sample32* dst = bus.channelBuffers32[c];
                if (src == nullptr || dst == nullptr)
                    continue;
                std::transform(src, src + data.numSamples, dst, [gain](Sample32 s) { return s * gain; });
            }
            bus.silenceFlags = in.silenceFlags;
            out = &bus;
        }
    }

    // The 16-voice sine bank (DS5, plan §3.23), added to every output channel, silent under bypass. Each voice sounds from
    // its note-on's sampleOffset to its note-off's; events are applied in list order, each at its offset clamped into the
    // part of the block not yet rendered. Events gate the voices even in a block that carries no audio.
    const int32 numSamples = std::max(data.numSamples, 0);
    bool sounded = false;
    const auto render = [&](int32 from, int32 to) {
        if (out == nullptr || bypass_ || from >= to)
            return;
        for (FixtureVoice& voice : voices_) {
            if (voice.pitch < 0)
                continue;
            const double increment = 440.0 * std::exp2((static_cast<double>(voice.pitch) - 69.0) / 12.0) / sampleRate_;
            const float amplitude = kVoiceLevel * voice.velocity * gain_;
            for (int32 i = from; i < to; ++i) {
                const auto s = static_cast<Sample32>(amplitude * std::sin(2.0 * std::numbers::pi * voice.phase));
                for (int32 c = 0; c < channels; ++c) {
                    if (Sample32* dst = out->channelBuffers32[c]; dst != nullptr)
                        dst[i] += s;
                }
                voice.phase += increment;
                if (voice.phase >= 1.0)
                    voice.phase -= 1.0;
            }
            sounded = true;
        }
    };
    int32 cursor = 0;
    for (int32 e = 0; e < eventCount; ++e) {
        Event event{};
        if (events->getEvent(e, event) != kResultOk)
            continue;
        const int32 at = std::clamp(event.sampleOffset, cursor, numSamples);
        render(cursor, at);
        cursor = at;
        if (event.type == Event::kNoteOnEvent) {
            // A free voice takes the note; with all 16 sounding the note is not played.
            const auto voice =
                std::find_if(voices_.begin(), voices_.end(), [](const FixtureVoice& v) { return v.pitch < 0; });
            if (voice != voices_.end())
                *voice = FixtureVoice{.channel = event.noteOn.channel, .pitch = event.noteOn.pitch, .phase = 0.0,
                                      .velocity = event.noteOn.velocity};
        } else if (event.type == Event::kNoteOffEvent) {
            const auto voice = std::find_if(voices_.begin(), voices_.end(), [&event](const FixtureVoice& v) {
                return v.pitch >= 0 && v.channel == event.noteOff.channel && v.pitch == event.noteOff.pitch;
            });
            if (voice != voices_.end())
                *voice = FixtureVoice{};
        }
    }
    render(cursor, numSamples);
    if (sounded && out != nullptr)
        out->silenceFlags = 0;   // a voice sounded: the output is not silent

    // The gain parameter in effect for this block (FR-090); read only by FixtureTestAccess.
    appliedGain_.store(gain_, std::memory_order_relaxed);
    processCalls_.fetch_add(1, std::memory_order_relaxed);
    return kResultOk;
}

// The only writer of the component state: gain (float), then bypass (int32), little-endian.
tresult PLUGIN_API FixtureProcessor::getState(IBStream* state) {
    if (state == nullptr)
        return kInvalidArgument;
    IBStreamer streamer(state, kLittleEndian);
    if (!streamer.writeFloat(gain_) || !streamer.writeInt32(bypass_ ? 1 : 0))
        return kResultFalse;
    return kResultOk;
}

// Reads what getState wrote; a short stream changes nothing.
tresult PLUGIN_API FixtureProcessor::setState(IBStream* state) {
    if (state == nullptr)
        return kInvalidArgument;
    IBStreamer streamer(state, kLittleEndian);
    float gain = 0.0f;
    int32 bypass = 0;
    if (!streamer.readFloat(gain) || !streamer.readInt32(bypass))
        return kResultFalse;
    gain_ = std::clamp(gain, 0.0f, 1.0f);
    bypass_ = bypass != 0;
    return kResultOk;
}

} // namespace Krate::DemoFixture
