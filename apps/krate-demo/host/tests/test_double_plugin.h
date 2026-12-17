#pragma once
// Krate Demo host tests: the in-process test-double plugin (specs/krate-demo-phase5 spec DS15; plan §7.1; tasks.md
// T003 item 5). Frozen by T003 (tasks.md rule 9): T058 implements it in test_double_plugin.cpp, with its processor
// (TestDoubleProcessor), controller (TestDoubleController) and the recorded data behind TestDoubleHandle::State.
//
// A real IComponent / IAudioProcessor and IEditController exposed by an in-process Steinberg::CPluginFactory
// (public.sdk/source/main/pluginfactory.h:41), wrapped in VST3::Hosting::PluginFactory (module.h:118). Its options are
// fixed at construction. It records, per process() call, the ProcessContext, the input's silenceFlags and largest
// absolute sample, and the parameter points and events it received, into fixed arrays without allocation.

#include "pluginterfaces/base/ftypes.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include "pluginterfaces/vst/vsttypes.h"
#include "public.sdk/source/vst/hosting/module.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace Krate::DemoHost::Test {

struct TestDoubleParam {
    Steinberg::Vst::ParamID id = 0;
    std::u16string title;
    std::int32_t stepCount = 0;
    double defaultValue = 0.0;
    std::int32_t flags = Steinberg::Vst::ParameterInfo::kCanAutomate;
};

// IDs 10 (continuous, kCanAutomate), 11 (flags 0: not automatable), 12 (kIsReadOnly), 13 (stepCount 256,
// kCanAutomate), 14 (stepCount 300, kCanAutomate), 15 (kCanAutomate | kIsHidden).
[[nodiscard]] std::vector<TestDoubleParam> defaultTestDoubleParams();

struct TestDoubleOptions {
    bool eventInput = true;
    bool audioInput = false;
    int classCount = 1; // 1 or 2 audio-module classes in the factory (FR-003)
    std::vector<TestDoubleParam> params = defaultTestDoubleParams();
    std::uint32_t tailSamples = 0;
    std::uint32_t latencySamples = 0;
    // The processor's getState / setState carry one int32 (setComponentValue); false keeps the SDK's kNotImplemented.
    bool componentState = false;
};

// One process() call.
struct TestDoubleBlockRecord {
    Steinberg::Vst::ProcessContext context;
    std::uint32_t inputSilenceFlags;
    float inputMaxAbs;
    std::int32_t pointCount;
    std::int32_t eventCount;
};

class TestDoubleProcessor;
class TestDoubleController;
class TestDoubleHandle;

// The factory over the options; `out` receives the handle the double's instances record into and take hooks from.
[[nodiscard]] VST3::Hosting::PluginFactory makeTestDoubleFactory(const TestDoubleOptions& options,
                                                                 std::shared_ptr<TestDoubleHandle>& out);

class TestDoubleHandle {
public:
    static constexpr std::size_t kMaxBlocks = 16384; // fixed capacity; later blocks are counted, not recorded
    static constexpr std::size_t kMaxPoints = 65536;
    static constexpr std::size_t kMaxEvents = 65536;

    struct ReceivedPoint {
        std::uint64_t block;   // the process() call index
        Steinberg::Vst::ParamID id;
        std::int32_t sampleOffset;
        double value;
    };
    struct ReceivedEvent {
        std::uint64_t block;   // the process() call index
        Steinberg::Vst::Event event;
    };

    explicit TestDoubleHandle(const TestDoubleOptions& options);
    ~TestDoubleHandle();
    TestDoubleHandle(const TestDoubleHandle&) = delete;
    TestDoubleHandle& operator=(const TestDoubleHandle&) = delete;

    [[nodiscard]] std::size_t blocks() const noexcept;                   // process() calls recorded
    [[nodiscard]] TestDoubleBlockRecord block(std::size_t index) const;  // zeroed when out of range
    [[nodiscard]] std::vector<ReceivedPoint> points() const;
    [[nodiscard]] std::vector<ReceivedEvent> events() const;

    // Handler calls the plugin makes (FR-060, FR-061, PD6).
    void performEditFromProcessOnce(Steinberg::Vst::ParamID id, double value); // from inside the next process()
    void performEditFromOwnThread(Steinberg::Vst::ParamID id, double value);   // from a thread the double starts
    void restart(Steinberg::int32 flags);                                       // restartComponent(flags)
    void renameParameter(Steinberg::Vst::ParamID id, std::u16string title);     // getParameterInfo's next title
    void setLatency(std::uint32_t samples);                                     // getLatencySamples' next answer
    void setValue(Steinberg::Vst::ParamID id, double value);                    // the controller's value
    void setComponentValue(std::int32_t value);  // the int32 the processor's state holds (options.componentState)
    void failNextSetComponentState();            // the controller's next setComponentState answers kResultFalse

private:
    friend class TestDoubleProcessor;
    friend class TestDoubleController;
    friend VST3::Hosting::PluginFactory makeTestDoubleFactory(const TestDoubleOptions& options,
                                                              std::shared_ptr<TestDoubleHandle>& out);

    struct State; // test_double_plugin.cpp
    std::unique_ptr<State> state_;
};

} // namespace Krate::DemoHost::Test
