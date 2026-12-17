// Krate Demo host tests: the in-process test-double plugin (specs/krate-demo-phase5 spec DS15; plan §7.1; tasks.md
// T003 item 5, T058). TestDoubleProcessor is a Steinberg::Vst::AudioEffect (vstaudioeffect.h:33) whose process() records
// into the handle's fixed arrays without allocation or lock; TestDoubleController is a Steinberg::Vst::EditController
// whose createView stays the SDK's nullptr (vsteditcontroller.h:60). Both come from an in-process CPluginFactory
// (pluginfactory.h:41) whose class entries carry the handle as their create context (registerClass,
// pluginfactory.cpp:84).

#include "test_double_plugin.h"

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/base/ipluginbase.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/vstspeaker.h"
#include "base/source/fstreamer.h"
#include "public.sdk/source/main/pluginfactory.h"
#include "public.sdk/source/vst/vstaudioeffect.h"
#include "public.sdk/source/vst/vsteditcontroller.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <map>
#include <mutex>
#include <thread>
#include <utility>

namespace Krate::DemoHost::Test {

namespace {

using Steinberg::int32;
using Steinberg::tresult;
using Steinberg::uint32;
using Steinberg::Vst::ParamID;
using Steinberg::Vst::ParamValue;

// 16 random bytes each (generated 2026-12-17 for this file; no other class in the repo uses them).
const Steinberg::FUID kProcessorClassA(0x710870ea, 0x1d3973fd, 0x5b7cca0c, 0x06ae3e50);
const Steinberg::FUID kProcessorClassB(0xb506614e, 0x83c35bb5, 0xedfb4770, 0x6fb12d9a);
const Steinberg::FUID kControllerClass(0x52801c63, 0xcbdd6cb2, 0x0d7cc86b, 0x1fe0d06f);

// The factory keeps the handle alive for as long as a host holds it; each class entry's create context is &handle_.
class TestDoubleFactory final : public Steinberg::CPluginFactory {
public:
    TestDoubleFactory(const Steinberg::PFactoryInfo& info, std::shared_ptr<TestDoubleHandle> handle)
        : CPluginFactory(info), handle_(std::move(handle))
    {
    }

    [[nodiscard]] void* createContext() noexcept { return &handle_; }

private:
    std::shared_ptr<TestDoubleHandle> handle_;
};

[[nodiscard]] const std::shared_ptr<TestDoubleHandle>& handleFrom(void* context)
{
    return *static_cast<const std::shared_ptr<TestDoubleHandle>*>(context);
}

} // namespace

std::vector<TestDoubleParam> defaultTestDoubleParams()
{
    using Steinberg::Vst::ParameterInfo;
    return {
        {.id = 10, .title = u"Continuous", .stepCount = 0, .defaultValue = 0.0, .flags = ParameterInfo::kCanAutomate},
        {.id = 11, .title = u"Not Automatable", .stepCount = 0, .defaultValue = 0.0, .flags = 0},
        {.id = 12, .title = u"Read Only", .stepCount = 0, .defaultValue = 0.0, .flags = ParameterInfo::kIsReadOnly},
        {.id = 13, .title = u"Steps 256", .stepCount = 256, .defaultValue = 0.0, .flags = ParameterInfo::kCanAutomate},
        {.id = 14, .title = u"Steps 300", .stepCount = 300, .defaultValue = 0.0, .flags = ParameterInfo::kCanAutomate},
        {.id = 15,
         .title = u"Hidden",
         .stepCount = 0,
         .defaultValue = 0.0,
         .flags = ParameterInfo::kCanAutomate | ParameterInfo::kIsHidden},
    };
}

// ------------------------------------------------------------------------------
// The recorded data and the hooks
// ------------------------------------------------------------------------------

struct TestDoubleHandle::State {
    explicit State(const TestDoubleOptions& o)
        : options(o), blocks(kMaxBlocks), points(kMaxPoints), events(kMaxEvents), latency(o.latencySamples)
    {
    }

    const TestDoubleOptions options;

    // Sized here, written only by process() (one audio thread), each count published with release after its element.
    std::vector<TestDoubleBlockRecord> blocks;
    std::vector<ReceivedPoint> points;
    std::vector<ReceivedEvent> events;
    std::atomic<std::uint64_t> processCalls{0};
    std::atomic<std::size_t> blocksRecorded{0};
    std::atomic<std::size_t> pointsRecorded{0};
    std::atomic<std::size_t> eventsRecorded{0};

    std::atomic<std::uint32_t> latency;
    std::atomic<TestDoubleController*> controller{nullptr}; // the initialized controller, else nullptr

    // performEditFromProcessOnce: armed by the test, taken by the next process().
    std::atomic<bool> editArmed{false};
    std::atomic<ParamID> editId{0};
    std::atomic<double> editValue{0.0};

    std::mutex titlesMutex;
    std::map<ParamID, std::u16string> titles; // renameParameter's titles

    std::atomic<std::int32_t> componentValue{0};          // options.componentState: the processor's state
    std::atomic<bool> failSetComponentState{false};       // failNextSetComponentState, taken by the next call
};

// ------------------------------------------------------------------------------
// TestDoubleController
// ------------------------------------------------------------------------------

class TestDoubleController final : public Steinberg::Vst::EditController {
public:
    explicit TestDoubleController(std::shared_ptr<TestDoubleHandle> handle) : handle_(std::move(handle)) {}

    static Steinberg::FUnknown* create(void* context)
    {
        return static_cast<Steinberg::Vst::IEditController*>(new TestDoubleController(handleFrom(context)));
    }

    tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override
    {
        const tresult result = EditController::initialize(context);
        if (result != Steinberg::kResultOk)
            return result;
        for (const TestDoubleParam& param : handle_->state_->options.params)
            parameters.addParameter(param.title.c_str(), nullptr, param.stepCount, param.defaultValue, param.flags,
                                    static_cast<int32>(param.id));
        handle_->state_->controller.store(this, std::memory_order_release);
        return Steinberg::kResultOk;
    }

    tresult PLUGIN_API terminate() override
    {
        TestDoubleController* self = this;
        handle_->state_->controller.compare_exchange_strong(self, nullptr, std::memory_order_acq_rel);
        return EditController::terminate();
    }

    // The SDK's info, with the title renameParameter set (kParamTitlesChanged, SC-037).
    tresult PLUGIN_API getParameterInfo(int32 paramIndex, Steinberg::Vst::ParameterInfo& info) override
    {
        const tresult result = EditController::getParameterInfo(paramIndex, info);
        if (result != Steinberg::kResultOk)
            return result;
        TestDoubleHandle::State& state = *handle_->state_;
        const std::scoped_lock lock(state.titlesMutex);
        if (const auto renamed = state.titles.find(info.id); renamed != state.titles.end()) {
            const std::size_t length = std::min<std::size_t>(renamed->second.size(), 127);
            std::copy_n(renamed->second.data(), length, info.title);
            info.title[length] = 0;
        }
        return result;
    }

    // "<id>:<value>" (DS15), so a value change always changes the string.
    tresult PLUGIN_API getParamStringByValue(ParamID tag, ParamValue valueNormalized,
                                             Steinberg::Vst::String128 string) override
    {
        if (parameters.getParameter(tag) == nullptr)
            return Steinberg::kResultFalse;
        char text[64] = {};
        std::snprintf(text, sizeof(text), "%u:%.6f", static_cast<unsigned>(tag), valueNormalized);
        std::size_t i = 0;
        for (; i < 127 && text[i] != 0; ++i)
            string[i] = static_cast<Steinberg::Vst::TChar>(text[i]);
        string[i] = 0;
        return Steinberg::kResultOk;
    }

    // failNextSetComponentState: one kResultFalse, then the SDK's answer again (FR-062's rollback case).
    tresult PLUGIN_API setComponentState(Steinberg::IBStream* state) override
    {
        if (handle_->state_->failSetComponentState.exchange(false, std::memory_order_acq_rel))
            return Steinberg::kResultFalse;
        return EditController::setComponentState(state);
    }

    void restartFromTest(int32 flags)
    {
        if (componentHandler)
            componentHandler->restartComponent(flags);
    }

private:
    std::shared_ptr<TestDoubleHandle> handle_;
};

// ------------------------------------------------------------------------------
// TestDoubleProcessor
// ------------------------------------------------------------------------------

class TestDoubleProcessor final : public Steinberg::Vst::AudioEffect {
public:
    explicit TestDoubleProcessor(std::shared_ptr<TestDoubleHandle> handle) : handle_(std::move(handle))
    {
        setControllerClass(kControllerClass);
    }

    static Steinberg::FUnknown* create(void* context)
    {
        return static_cast<Steinberg::Vst::IAudioProcessor*>(new TestDoubleProcessor(handleFrom(context)));
    }

    tresult PLUGIN_API initialize(Steinberg::FUnknown* context) override
    {
        const tresult result = AudioEffect::initialize(context);
        if (result != Steinberg::kResultOk)
            return result;
        const TestDoubleOptions& options = handle_->state_->options;
        if (options.audioInput)
            addAudioInput(STR16("Audio In"), Steinberg::Vst::SpeakerArr::kStereo);
        addAudioOutput(STR16("Audio Out"), Steinberg::Vst::SpeakerArr::kStereo);
        if (options.eventInput)
            addEventInput(STR16("Event In"), 16);
        return Steinberg::kResultOk;
    }

    // options.componentState: one little-endian int32 (componentValue); else the SDK's kNotImplemented.
    tresult PLUGIN_API getState(Steinberg::IBStream* stream) override
    {
        const TestDoubleHandle::State& state = *handle_->state_;
        if (!state.options.componentState)
            return AudioEffect::getState(stream);
        if (stream == nullptr)
            return Steinberg::kInvalidArgument;
        Steinberg::IBStreamer streamer(stream, kLittleEndian);
        return streamer.writeInt32(state.componentValue.load(std::memory_order_relaxed)) ? Steinberg::kResultOk
                                                                                         : Steinberg::kResultFalse;
    }

    tresult PLUGIN_API setState(Steinberg::IBStream* stream) override
    {
        TestDoubleHandle::State& state = *handle_->state_;
        if (!state.options.componentState)
            return AudioEffect::setState(stream);
        if (stream == nullptr)
            return Steinberg::kInvalidArgument;
        Steinberg::IBStreamer streamer(stream, kLittleEndian);
        Steinberg::int32 value = 0;
        if (!streamer.readInt32(value))
            return Steinberg::kResultFalse;
        state.componentValue.store(value, std::memory_order_relaxed);
        return Steinberg::kResultOk;
    }

    uint32 PLUGIN_API getTailSamples() override { return handle_->state_->options.tailSamples; }
    uint32 PLUGIN_API getLatencySamples() override
    {
        return handle_->state_->latency.load(std::memory_order_relaxed);
    }

    // No allocation, no lock: element stores into the pre-sized arrays, then a release store of the count.
    tresult PLUGIN_API process(Steinberg::Vst::ProcessData& data) override
    {
        TestDoubleHandle::State& state = *handle_->state_;
        const std::uint64_t call = state.processCalls.fetch_add(1, std::memory_order_relaxed);
        const bool samples32 = data.symbolicSampleSize == Steinberg::Vst::kSample32;

        TestDoubleBlockRecord record{};
        if (data.processContext != nullptr)
            record.context = *data.processContext;
        if (data.numInputs > 0 && data.inputs != nullptr) {
            const Steinberg::Vst::AudioBusBuffers& input = data.inputs[0];
            record.inputSilenceFlags = static_cast<std::uint32_t>(input.silenceFlags);
            if (samples32 && input.channelBuffers32 != nullptr) {
                for (int32 c = 0; c < input.numChannels; ++c) {
                    const float* channel = input.channelBuffers32[c];
                    if (channel == nullptr)
                        continue;
                    for (int32 i = 0; i < data.numSamples; ++i)
                        record.inputMaxAbs = std::max(record.inputMaxAbs, std::abs(channel[i]));
                }
            }
        }

        if (Steinberg::Vst::IParameterChanges* changes = data.inputParameterChanges; changes != nullptr) {
            const int32 queues = changes->getParameterCount();
            for (int32 q = 0; q < queues; ++q) {
                Steinberg::Vst::IParamValueQueue* queue = changes->getParameterData(q);
                if (queue == nullptr)
                    continue;
                const ParamID id = queue->getParameterId();
                const int32 count = queue->getPointCount();
                for (int32 p = 0; p < count; ++p) {
                    int32 offset = 0;
                    ParamValue value = 0.0;
                    if (queue->getPoint(p, offset, value) != Steinberg::kResultOk)
                        continue;
                    ++record.pointCount;
                    const std::size_t at = state.pointsRecorded.load(std::memory_order_relaxed);
                    if (at < TestDoubleHandle::kMaxPoints) {
                        state.points[at] = {.block = call, .id = id, .sampleOffset = offset, .value = value};
                        state.pointsRecorded.store(at + 1, std::memory_order_release);
                    }
                }
            }
        }

        if (Steinberg::Vst::IEventList* events = data.inputEvents; events != nullptr) {
            const int32 count = events->getEventCount();
            for (int32 e = 0; e < count; ++e) {
                Steinberg::Vst::Event event{};
                if (events->getEvent(e, event) != Steinberg::kResultOk)
                    continue;
                ++record.eventCount;
                const std::size_t at = state.eventsRecorded.load(std::memory_order_relaxed);
                if (at < TestDoubleHandle::kMaxEvents) {
                    state.events[at] = {.block = call, .event = event};
                    state.eventsRecorded.store(at + 1, std::memory_order_release);
                }
            }
        }

        // Silent output on every bus.
        for (int32 b = 0; b < data.numOutputs && data.outputs != nullptr; ++b) {
            Steinberg::Vst::AudioBusBuffers& output = data.outputs[b];
            if (samples32 && output.channelBuffers32 != nullptr) {
                for (int32 c = 0; c < output.numChannels; ++c)
                    if (float* channel = output.channelBuffers32[c]; channel != nullptr)
                        std::fill_n(channel, data.numSamples, 0.0f);
            }
            output.silenceFlags = output.numChannels >= 64 ? ~std::uint64_t{0}
                                                           : (std::uint64_t{1} << output.numChannels) - 1;
        }

        // performEditFromProcessOnce: a handler call from the audio thread, as a misbehaving plugin makes (FR-061).
        if (state.editArmed.exchange(false, std::memory_order_acq_rel)) {
            if (TestDoubleController* controller = state.controller.load(std::memory_order_acquire))
                controller->performEdit(state.editId.load(std::memory_order_relaxed),
                                        state.editValue.load(std::memory_order_relaxed));
        }

        if (call < TestDoubleHandle::kMaxBlocks) {
            state.blocks[call] = record;
            state.blocksRecorded.store(call + 1, std::memory_order_release);
        }
        return Steinberg::kResultOk;
    }

private:
    std::shared_ptr<TestDoubleHandle> handle_;
};

// ------------------------------------------------------------------------------
// TestDoubleHandle
// ------------------------------------------------------------------------------

TestDoubleHandle::TestDoubleHandle(const TestDoubleOptions& options) : state_(std::make_unique<State>(options)) {}

TestDoubleHandle::~TestDoubleHandle() = default;

std::size_t TestDoubleHandle::blocks() const noexcept
{
    return state_->blocksRecorded.load(std::memory_order_acquire);
}

TestDoubleBlockRecord TestDoubleHandle::block(std::size_t index) const
{
    if (index >= blocks())
        return TestDoubleBlockRecord{};
    return state_->blocks[index];
}

std::vector<TestDoubleHandle::ReceivedPoint> TestDoubleHandle::points() const
{
    const std::size_t count = state_->pointsRecorded.load(std::memory_order_acquire);
    const auto first = state_->points.begin();
    return {first, first + static_cast<std::ptrdiff_t>(count)};
}

std::vector<TestDoubleHandle::ReceivedEvent> TestDoubleHandle::events() const
{
    const std::size_t count = state_->eventsRecorded.load(std::memory_order_acquire);
    const auto first = state_->events.begin();
    return {first, first + static_cast<std::ptrdiff_t>(count)};
}

void TestDoubleHandle::performEditFromProcessOnce(Steinberg::Vst::ParamID id, double value)
{
    state_->editId.store(id, std::memory_order_relaxed);
    state_->editValue.store(value, std::memory_order_relaxed);
    state_->editArmed.store(true, std::memory_order_release);
}

void TestDoubleHandle::performEditFromOwnThread(Steinberg::Vst::ParamID id, double value)
{
    TestDoubleController* controller = state_->controller.load(std::memory_order_acquire);
    if (controller == nullptr)
        return;
    // The thread holds a reference for the call; joined before returning, so the call has happened when this returns.
    std::thread caller([keep = Steinberg::IPtr<TestDoubleController>(controller), id, value] {
        keep->performEdit(id, value);
    });
    caller.join();
}

void TestDoubleHandle::restart(Steinberg::int32 flags)
{
    if (TestDoubleController* controller = state_->controller.load(std::memory_order_acquire))
        controller->restartFromTest(flags);
}

void TestDoubleHandle::renameParameter(Steinberg::Vst::ParamID id, std::u16string title)
{
    const std::scoped_lock lock(state_->titlesMutex);
    state_->titles[id] = std::move(title);
}

void TestDoubleHandle::setLatency(std::uint32_t samples)
{
    state_->latency.store(samples, std::memory_order_relaxed);
}

void TestDoubleHandle::setValue(Steinberg::Vst::ParamID id, double value)
{
    if (TestDoubleController* controller = state_->controller.load(std::memory_order_acquire))
        controller->setParamNormalized(id, value);
}

void TestDoubleHandle::setComponentValue(std::int32_t value)
{
    state_->componentValue.store(value, std::memory_order_relaxed);
}

void TestDoubleHandle::failNextSetComponentState()
{
    state_->failSetComponentState.store(true, std::memory_order_release);
}

// ------------------------------------------------------------------------------
// The factory
// ------------------------------------------------------------------------------

VST3::Hosting::PluginFactory makeTestDoubleFactory(const TestDoubleOptions& options,
                                                   std::shared_ptr<TestDoubleHandle>& out)
{
    out = std::make_shared<TestDoubleHandle>(options);
    const Steinberg::PFactoryInfo info("Krate Audio Test Double", "", "", Steinberg::PFactoryInfo::kNoFlags);
    auto* factory = new TestDoubleFactory(info, out);
    // The SDK's reference-counted pattern: owned() adopts the one reference new returned (smartpointer.h).
    const Steinberg::IPtr<Steinberg::IPluginFactory> adopted =
        Steinberg::owned(static_cast<Steinberg::IPluginFactory*>(factory));

    // One or two audio-module classes (FR-003, DS15), one controller class they share.
    const Steinberg::FUID* processorClasses[] = {&kProcessorClassA, &kProcessorClassB};
    const char* processorNames[] = {"Krate Demo Test Double A", "Krate Demo Test Double B"};
    const int classes = std::clamp(options.classCount, 1, 2);
    for (int i = 0; i < classes; ++i) {
        const Steinberg::PClassInfo2 processor(processorClasses[i]->toTUID(), Steinberg::PClassInfo::kManyInstances,
                                               kVstAudioEffectClass, processorNames[i], 0, "Fx", "Krate Audio",
                                               "0.1.0", kVstVersionString);
        factory->registerClass(&processor, &TestDoubleProcessor::create, factory->createContext());
    }
    const Steinberg::PClassInfo2 controller(kControllerClass.toTUID(), Steinberg::PClassInfo::kManyInstances,
                                            kVstComponentControllerClass, "Krate Demo Test Double Controller", 0, "",
                                            "Krate Audio", "0.1.0", kVstVersionString);
    factory->registerClass(&controller, &TestDoubleController::create, factory->createContext());
    return VST3::Hosting::PluginFactory(adopted);
}

} // namespace Krate::DemoHost::Test
