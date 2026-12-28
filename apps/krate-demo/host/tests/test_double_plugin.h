#pragma once
// Krate Demo host tests: the in-process test-double plugin (specs/krate-demo-phase5 spec DS15; plan §7.1; tasks.md
// T003 item 5). Frozen by T003 (tasks.md rule 9): T058 implements it in test_double_plugin.cpp, with its processor
// (TestDoubleProcessor), controller (TestDoubleController) and the recorded data behind TestDoubleHandle::State.
//
// A real IComponent / IAudioProcessor and IEditController exposed by an in-process Steinberg::CPluginFactory
// (public.sdk/source/main/pluginfactory.h:41), wrapped in VST3::Hosting::PluginFactory (module.h:118). Its options are
// fixed at construction. It records, per process() call, the ProcessContext, the input's silenceFlags and largest
// absolute sample, and the parameter points and events it received, into fixed arrays without allocation.

#include "host_sync.h"

#include "pluginterfaces/base/ftypes.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include "pluginterfaces/vst/ivstunits.h"
#include "pluginterfaces/vst/vsttypes.h"
#include "public.sdk/source/vst/hosting/module.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace Krate::DemoHost::Test {

struct TestDoubleParam {
    Steinberg::Vst::ParamID id = 0;
    std::u16string title;
    std::int32_t stepCount = 0;
    double defaultValue = 0.0;
    std::int32_t flags = Steinberg::Vst::ParameterInfo::kCanAutomate;
    Steinberg::Vst::UnitID unitId = Steinberg::Vst::kRootUnitId;
};

// IDs 10 (continuous, kCanAutomate), 11 (flags 0: not automatable), 12 (kIsReadOnly), 13 (stepCount 256,
// kCanAutomate), 14 (stepCount 300, kCanAutomate), 15 (kCanAutomate | kIsHidden).
[[nodiscard]] std::vector<TestDoubleParam> defaultTestDoubleParams();

// The double's Presentation API (specs/krate-demo-phase12 tasks.md T004, T010; plan §7.1).
enum class TestDoublePresentationMode : std::uint8_t {
    Absent,        // the controller has no IPresentationTransport
    RefusesMajor1, // it has one, and its negotiation answers unsupported_api_version
    Scripted,      // it negotiates major 1 and answers from TestDoublePresentation
};

// The double's MIDI side (specs/krate-demo-phase25 plan §3.16): what its IMidiMapping and IUnitInfo::getUnitByBus
// answer for event input bus 0; every other channel or controller is answered kResultFalse.
struct TestDoubleAssignment {
    std::int16_t channel;
    std::int16_t controller;
    Steinberg::Vst::ParamID id;
};
struct TestDoubleUnit {
    std::int32_t channel;
    Steinberg::Vst::UnitID unit;
};
// One call of either interface, named as the method ("getMidiControllerAssignment", "getUnitByBus").
struct TestDoubleMidiCall {
    std::string name;
    sync::ThreadRole role;
};

struct TestDoubleOptions {
    bool eventInput = true;
    bool audioInput = false;
    int classCount = 1; // 1 or 2 audio-module classes in the factory (FR-003)
    std::vector<TestDoubleParam> params = defaultTestDoubleParams();
    std::uint32_t tailSamples = 0;
    std::uint32_t latencySamples = 0;
    // The processor's getState / setState carry one int32 (setComponentValue); false keeps the SDK's kNotImplemented.
    bool componentState = false;
    TestDoublePresentationMode presentation = TestDoublePresentationMode::Absent;
    std::optional<std::vector<TestDoubleAssignment>> midiMapping; // absent: no IMidiMapping is answered
    std::optional<std::vector<TestDoubleUnit>> unitByBus;         // absent: no IUnitInfo is answered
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

// The scripted presentation side of the double, one object per handle, so its record spans every instance the host makes
// (state.reset). Operations are named as on the wire ("get_presentation_schema"). Every member may be called from any
// thread, except sendEvent and sendBurst: they deliver on the calling thread, which must be the host's UI thread
// (HostTestAccess::postToUi).
class TestDoublePresentation {
public:
    struct Call {
        std::string operation;
        std::thread::id thread;
    };

    TestDoublePresentation();
    ~TestDoublePresentation();
    TestDoublePresentation(const TestDoublePresentation&) = delete;
    TestDoublePresentation& operator=(const TestDoublePresentation&) = delete;

    // The response document of every later call of `operation`. Without one the double answers a small valid default,
    // in which each started operation gets the next identifier; identifiers start at 1 in every new controller.
    void setAnswer(std::string operation, std::string responseJson);
    // SC-005 only: as setAnswer, with a document that is no valid contract answer. selfCheck() skips it.
    void plantInvalidAnswer(std::string operation, std::string document);

    // Delivers one event document to the registered receiver. The double writes the document's `sequence`: it rises by
    // 1 with every event of the instance.
    void sendEvent(const std::string& eventJson);
    void sendBurst(std::size_t count); // `count` valid state events, one after another, before it returns

    [[nodiscard]] std::vector<Call> calls() const; // every call of every instance, in order
    [[nodiscard]] std::size_t callCount(std::string_view operation) const;
    [[nodiscard]] std::size_t callsDuringDelivery() const; // calls that arrived while an event was being delivered
    // What a wrong test did: an event before the negotiation or without a receiver, a document that does not decode.
    [[nodiscard]] std::vector<std::string> errors() const;
    // Every scripted and default document passes its decoder of presentation_wire_codec.h, and errors() is empty.
    // Each case that uses the double REQUIREs it.
    [[nodiscard]] bool selfCheck() const;

private:
    friend class TestDoubleController;

    struct Impl; // test_double_plugin.cpp
    std::unique_ptr<Impl> impl_;
};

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
    void setMidiMapping(std::vector<TestDoubleAssignment> table); // IMidiMapping's answers from now on
    void setParams(std::vector<TestDoubleParam> params);          // the list the controller answers from now on
    [[nodiscard]] std::vector<TestDoubleMidiCall> midiCalls() const; // every call of either interface, in order

    [[nodiscard]] TestDoublePresentation& presentation() noexcept; // meaningful with options.presentation != Absent

private:
    friend class TestDoubleProcessor;
    friend class TestDoubleController;
    friend VST3::Hosting::PluginFactory makeTestDoubleFactory(const TestDoubleOptions& options,
                                                              std::shared_ptr<TestDoubleHandle>& out);

    struct State; // test_double_plugin.cpp
    std::unique_ptr<State> state_;
};

} // namespace Krate::DemoHost::Test
