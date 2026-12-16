// Krate Demo fixture: the audio processor (plan §3.3 "Sources", FR-003). gain and bypass are applied to the audio
// only; the component state is their two values, gain (float) then bypass (int32), little-endian.

#include "fixture_processor.h"

#include "fixture_ids.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/vstspeaker.h"

#include <algorithm>

namespace Krate::DemoFixture {

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace {

// The value of the last point in a queue (ivstparameterchanges.h:92-96); false when the queue holds none.
bool lastPointValue(IParamValueQueue& queue, ParamValue& value) {
    const int32 count = queue.getPointCount();
    if (count <= 0)
        return false;
    int32 offset = 0;
    return queue.getPoint(count - 1, offset, value) == kResultOk;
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
    return kResultOk;
}

tresult PLUGIN_API FixtureProcessor::setBusArrangements(SpeakerArrangement* inputs, int32 numIns,
                                                        SpeakerArrangement* outputs, int32 numOuts) {
    if (numIns == 1 && numOuts == 1 && inputs[0] == SpeakerArr::kStereo && outputs[0] == SpeakerArr::kStereo)
        return AudioEffect::setBusArrangements(inputs, numIns, outputs, numOuts);
    return kResultFalse;
}

tresult PLUGIN_API FixtureProcessor::setupProcessing(ProcessSetup& setup) {
    return AudioEffect::setupProcessing(setup);
}

tresult PLUGIN_API FixtureProcessor::setActive(TBool state) {
    return AudioEffect::setActive(state);
}

// Audio thread. The last point of each queue sets the value for the whole block (a per-block gain, no smoothing: the
// fixture is not a product). Allocates nothing, locks nothing, calls no presentation code (FR-003).
tresult PLUGIN_API FixtureProcessor::process(ProcessData& data) {
    if (IParameterChanges* changes = data.inputParameterChanges; changes != nullptr) {
        const int32 queues = changes->getParameterCount();
        for (int32 i = 0; i < queues; ++i) {
            IParamValueQueue* queue = changes->getParameterData(i);
            ParamValue value = 0.0;
            if (queue == nullptr || !lastPointValue(*queue, value))
                continue;
            switch (queue->getParameterId()) {
                case kGainId:
                    gain_ = static_cast<float>(std::clamp(value, 0.0, 1.0));   // plain range 0..1 = normalized
                    break;
                case kBypassId:
                    bypass_ = value >= 0.5;
                    break;
                default:
                    break;
            }
        }
    }

    if (data.numInputs >= 1 && data.numOutputs >= 1 && data.numSamples > 0 && data.inputs != nullptr &&
        data.outputs != nullptr) {
        const AudioBusBuffers& in = data.inputs[0];
        AudioBusBuffers& out = data.outputs[0];
        if (in.channelBuffers32 != nullptr && out.channelBuffers32 != nullptr) {
            const float gain = bypass_ ? 1.0f : gain_;   // bypass passes the input through
            const int32 channels = std::min(in.numChannels, out.numChannels);
            for (int32 c = 0; c < channels; ++c) {
                const Sample32* src = in.channelBuffers32[c];
                Sample32* dst = out.channelBuffers32[c];
                if (src == nullptr || dst == nullptr)
                    continue;
                std::transform(src, src + data.numSamples, dst, [gain](Sample32 s) { return s * gain; });
            }
            out.silenceFlags = in.silenceFlags;
        }
    }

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
