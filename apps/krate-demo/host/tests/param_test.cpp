// Krate Demo host tests: live parameter sets and reads, the FR-036 refusals and the reply / completion order
// (specs/krate-demo-phase5 tasks.md T025; plan §7.1 rows SC-004, SC-005, SC-046 C++; spec FR-031, FR-032, FR-036,
// FR-147, Q15). Red until G6 (T058 fills the fixture support and the test double, the host core answers), by assertion.
//
// Three cases need the fixture controller object itself, to log the order of the host's controller call against the
// reply or the completion report (SC-046 "call order log"; FR-035's case also watches the processor's process()). They load the fixture's own classes, compiled into this
// executable from krate_demo_fixture_core, through an in-process factory and HostTestAccess::loadFromFactory (DS15's
// seam, the same session code as plugin.load), with a controller derived from FixtureController whose
// setParamNormalized holds the UI thread for kHoldOnUi on the one call the case watches. A host that answered before
// that call (or reported the transition before mirroring it) is seen by the test thread during the hold, so the logged
// order is decided by the host's order, never by a race.

#include "host_test_support.h"
#include "test_seams.h"

// kGainId, kBypassId, kFixture*UID, the fixture classes: fixture-plugin/src (krate_demo_fixture_core's public include)
#include "fixture_controller.h"
#include "fixture_ids.h"
#include "fixture_processor.h"

#include "pluginterfaces/base/ipluginbase.h"
#include "pluginterfaces/base/smartpointer.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/vsttypes.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/main/pluginfactory.h"
#include "fixture_test_optional.h"

#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

using Krate::DemoFixture::Test::requireValue;

namespace {

using Krate::DemoFixture::FixtureController;
using Krate::DemoFixture::FixtureProcessor;
using Krate::DemoFixture::kBypassId;
using Krate::DemoFixture::kGainId;
using Krate::DemoHost::AudioLogRecord;
using Krate::DemoHost::HostTestAccess;
using Krate::DemoHost::kAudioLogApplyParam;
using Krate::DemoHost::kAudioLogLivePoint;
using Krate::DemoHost::Test::HostReply;
using Krate::DemoHost::Test::HostSessionFixture;
using Krate::DemoHost::Test::TestDoubleHandle;
using Krate::DemoHost::Test::TestDoubleOptions;
using nlohmann::json;

constexpr int kSampleRate = 48000;
constexpr int kBlockSize = 256;
constexpr double kReadbackTolerance = 1e-6; // SC-004
constexpr auto kGuard = std::chrono::seconds{10}; // a safety guard against a hang, never a time bar
// Long enough that a reply (or a notification) written before the held call reaches the test thread inside the hold.
constexpr auto kHoldOnUi = std::chrono::milliseconds{300};
// FR-035: the watched process() call's hold, longer than kHoldOnUi, so a mirror drain the UI thread made during it
// (setParamNormalized held kHoldOnUi, then the completion report) is logged before the call returns.
constexpr auto kHoldInProcess = std::chrono::milliseconds{900};

// plan §3.3's table (errors.h)
constexpr int kUnknownParameterCode = -32007;
constexpr int kValueOutOfRangeCode = -32008;
constexpr int kParameterReadOnlyCode = -32009;
constexpr int kRampNotAutomatableCode = -32010;
constexpr int kInvalidParamsCode = -32602;

// The test double's IDs (DS15, defaultTestDoubleParams): 10 continuous, 11 not automatable, 12 read-only.
constexpr Steinberg::Vst::ParamID kDoubleContinuousId = 10;
constexpr Steinberg::Vst::ParamID kDoubleNotAutomatableId = 11;
constexpr Steinberg::Vst::ParamID kDoubleReadOnlyId = 12;
constexpr Steinberg::Vst::ParamID kAbsentId = 999;

// ------------------------------------------------------------------------------
// Small helpers
// ------------------------------------------------------------------------------

// FR-031's seam (TestSeams::onAfterLiveFold, audio thread): when armed, the next block's audio thread waits between its
// live-point fold and its publish until the case releases it (kGuard at most). Atomics only.
struct FoldHold {
    std::atomic<bool> armed{false};
    std::atomic<bool> held{false};
    std::atomic<bool> release{false};
};

FoldHold& foldHold()
{
    static FoldHold hold;
    return hold;
}

void holdAfterLiveFold()
{
    FoldHold& hold = foldHold();
    if (!hold.armed.exchange(false, std::memory_order_acq_rel))
        return;
    hold.held.store(true, std::memory_order_release);
    const auto until = std::chrono::steady_clock::now() + kGuard;
    while (!hold.release.load(std::memory_order_acquire) && std::chrono::steady_clock::now() < until)
        std::this_thread::yield();
}

std::string utf8(const std::filesystem::path& path)
{
    const std::u8string text = path.u8string();
    return {text.begin(), text.end()};
}

bool waitUntil(const std::function<bool()>& predicate, std::chrono::milliseconds guard = kGuard)
{
    const auto deadline = std::chrono::steady_clock::now() + guard;
    while (std::chrono::steady_clock::now() < deadline) {
        if (predicate())
            return true;
        std::this_thread::sleep_for(std::chrono::milliseconds{2});
    }
    return predicate();
}

json paramEntry(std::int64_t sample, Steinberg::Vst::ParamID id, double value, int transition)
{
    return {{"sample", sample}, {"kind", "param"}, {"id", id}, {"value", value}, {"transition", transition}};
}

// The error object of a refused request, after checking its code.
json requireError(const HostReply& reply, int code)
{
    REQUIRE_FALSE(reply.result.has_value());
    REQUIRE(reply.error.has_value());
    const json& error = *reply.error;
    REQUIRE(error.contains("code"));
    CHECK(error.at("code").get<int>() == code);
    REQUIRE(error.contains("data"));
    return error;
}

// One FR-084 refusal: its code and data.name.
json requireNamedError(const HostReply& reply, int code, std::string_view name)
{
    json error = requireError(reply, code);
    REQUIRE(error.at("data").contains("name"));
    CHECK(error.at("data").at("name").get<std::string>() == name);
    return error;
}

// process.configure (48000 / 256, realtime: a few blocks per case, no time bar) and process.start at sample 0.
void startRealtimeRun(HostSessionFixture& fx)
{
    const json config = fx.call("process.configure",
                                {{"sampleRate", kSampleRate}, {"blockSize", kBlockSize}, {"pacing", "realtime"}});
    REQUIRE(config.at("sampleRate").get<int>() == kSampleRate);
    REQUIRE(config.at("blockSize").get<int>() == kBlockSize);
    const json started = fx.call("process.start", {{"wavPath", utf8(fx.path("run.wav"))}, {"startSample", 0}});
    REQUIRE(started.contains("run"));
}

bool waitForAudioBlock(HostSessionFixture& fx, std::uint64_t block)
{
    return waitUntil([&fx, block] { return fx.audioBlock() >= block; });
}

// A param.set while processing: the reply names the block that carries the point and its absolute sample (FR-031).
std::uint64_t setWhileProcessing(HostSessionFixture& fx, Steinberg::Vst::ParamID id, double value)
{
    const json result = fx.call("param.set", {{"id", id}, {"value", value}});
    CHECK(result.at("id").get<Steinberg::Vst::ParamID>() == id);
    CHECK(result.at("value").get<double>() == value);
    REQUIRE(result.at("block").is_number_integer());
    REQUIRE(result.at("sample").is_string());
    const auto block = result.at("block").get<std::uint64_t>();
    // startSample 0: the block's first sample is block · blockSize (plan §3.5's example: block 12, sample "3072").
    CHECK(result.at("sample").get<std::string>() == std::to_string(block * static_cast<std::uint64_t>(kBlockSize)));
    return block;
}

double getValue(HostSessionFixture& fx, Steinberg::Vst::ParamID id)
{
    const json result = fx.call("param.get", {{"id", id}});
    CHECK(result.at("id").get<Steinberg::Vst::ParamID>() == id);
    REQUIRE(result.contains("valueString"));
    return result.at("value").get<double>();
}

std::vector<char> decodeBase64(std::string_view text)
{
    const auto sextet = [](char c) -> int {
        if (c >= 'A' && c <= 'Z')
            return c - 'A';
        if (c >= 'a' && c <= 'z')
            return c - 'a' + 26;
        if (c >= '0' && c <= '9')
            return c - '0' + 52;
        if (c == '+')
            return 62;
        if (c == '/')
            return 63;
        return -1;
    };
    std::vector<char> out;
    std::uint32_t buffer = 0;
    int bits = 0;
    for (const char c : text) {
        if (c == '=')
            break;
        const int value = sextet(c);
        REQUIRE(value >= 0);
        buffer = (buffer << 6U) | static_cast<std::uint32_t>(value);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(static_cast<char>((buffer >> static_cast<std::uint32_t>(bits)) & 0xFFU));
        }
    }
    return out;
}

struct FixtureReadback {
    double gain = -1.0;
    double bypass = -1.0;
};

// SC-004: a fresh fixture controller, made on this thread, reads the captured component state back.
FixtureReadback readBackThroughFreshController(const json& capture)
{
    REQUIRE(capture.contains("component"));
    std::vector<char> bytes = decodeBase64(capture.at("component").at("base64").get<std::string>());
    REQUIRE_FALSE(bytes.empty());
    CHECK(bytes.size() == capture.at("component").at("bytes").get<std::size_t>());

    const Steinberg::IPtr<FixtureController> controller = Steinberg::owned(new FixtureController());
    REQUIRE(controller->initialize(nullptr) == Steinberg::kResultOk);
    Steinberg::MemoryStream stream(bytes.data(), static_cast<Steinberg::TSize>(bytes.size()));
    const Steinberg::tresult applied = controller->setComponentState(&stream);
    FixtureReadback out;
    out.gain = controller->getParamNormalized(kGainId);
    out.bypass = controller->getParamNormalized(kBypassId);
    controller->terminate();
    REQUIRE(applied == Steinberg::kResultOk);
    return out;
}

// ------------------------------------------------------------------------------
// The in-process fixture with the order probe (SC-046 C++)
// ------------------------------------------------------------------------------

class ParamOrderProbeController;

// What the case watches and the order log. Outlives the session (declared before the HostSessionFixture).
struct ParamOrderProbe {
    std::atomic<FixtureProcessor*> processor{nullptr};
    std::atomic<ParamOrderProbeController*> controller{nullptr};

    // Armed by the test thread before the watched call can happen; read on the UI thread after the acquire.
    std::atomic<bool> armed{false};
    Steinberg::Vst::ParamID armedId = 0;
    double armedValue = 0.0;
    std::string armedLabel;

    void arm(Steinberg::Vst::ParamID id, double value, std::string label)
    {
        armedId = id;
        armedValue = value;
        armedLabel = std::move(label);
        armed.store(true, std::memory_order_release);
    }

    // FR-035: the process() call whose input carries this (id, value) point is watched. Armed by the test thread
    // before the run starts; read on the audio thread after the acquire.
    std::atomic<bool> processArmed{false};
    Steinberg::Vst::ParamID processArmedId = 0;
    double processArmedValue = 0.0;

    void armProcess(Steinberg::Vst::ParamID id, double value)
    {
        processArmedId = id;
        processArmedValue = value;
        processArmed.store(true, std::memory_order_release);
    }

    void note(std::string what)
    {
        const std::scoped_lock lock(mutex);
        order.push_back(std::move(what));
    }

    [[nodiscard]] std::vector<std::string> orderLog() const
    {
        const std::scoped_lock lock(mutex);
        return order;
    }

    mutable std::mutex mutex;
    std::vector<std::string> order;
};

// The fixture controller with one watched setParamNormalized: on the armed (id, value) it holds the calling (UI)
// thread for kHoldOnUi, logs the armed label, then makes the call.
class ParamOrderProbeController final : public FixtureController {
public:
    explicit ParamOrderProbeController(ParamOrderProbe& probe) : probe_(&probe) {}

    Steinberg::tresult PLUGIN_API setParamNormalized(Steinberg::Vst::ParamID tag,
                                                     Steinberg::Vst::ParamValue value) override
    {
        if (probe_->armed.load(std::memory_order_acquire) && tag == probe_->armedId && value == probe_->armedValue) {
            probe_->armed.store(false, std::memory_order_relaxed);
            std::this_thread::sleep_for(kHoldOnUi);
            probe_->note(probe_->armedLabel);
        }
        return FixtureController::setParamNormalized(tag, value);
    }

private:
    ParamOrderProbe* probe_;
};

// The fixture processor with one watched process(): the call whose input carries the armed (id, value) point holds
// the audio thread for kHoldInProcess, runs the fixture's process(), then logs "process returned".
class ParamOrderProbeProcessor final : public FixtureProcessor {
public:
    explicit ParamOrderProbeProcessor(ParamOrderProbe& probe) : probe_(&probe) {}

    Steinberg::tresult PLUGIN_API process(Steinberg::Vst::ProcessData& data) override
    {
        const bool watched = probe_->processArmed.load(std::memory_order_acquire) && carriesArmedPoint(data);
        if (watched) {
            probe_->processArmed.store(false, std::memory_order_relaxed);
            std::this_thread::sleep_for(kHoldInProcess);
        }
        const Steinberg::tresult result = FixtureProcessor::process(data);
        if (watched)
            probe_->note("process returned");
        return result;
    }

private:
    [[nodiscard]] bool carriesArmedPoint(const Steinberg::Vst::ProcessData& data) const
    {
        Steinberg::Vst::IParameterChanges* changes = data.inputParameterChanges;
        if (changes == nullptr)
            return false;
        for (Steinberg::int32 i = 0; i < changes->getParameterCount(); ++i) {
            Steinberg::Vst::IParamValueQueue* queue = changes->getParameterData(i);
            if (queue == nullptr || queue->getParameterId() != probe_->processArmedId)
                continue;
            for (Steinberg::int32 k = 0; k < queue->getPointCount(); ++k) {
                Steinberg::int32 offset = 0;
                Steinberg::Vst::ParamValue value = 0.0;
                if (queue->getPoint(k, offset, value) == Steinberg::kResultTrue && value == probe_->processArmedValue)
                    return true;
            }
        }
        return false;
    }

    ParamOrderProbe* probe_;
};

Steinberg::FUnknown* createProbeProcessor(void* context)
{
    // The SDK factory pattern: the caller adopts the one reference.
    auto* processor = new ParamOrderProbeProcessor(*static_cast<ParamOrderProbe*>(context));
    static_cast<ParamOrderProbe*>(context)->processor.store(processor, std::memory_order_release);
    return static_cast<Steinberg::Vst::IAudioProcessor*>(processor);
}

Steinberg::FUnknown* createProbeController(void* context)
{
    auto* probe = static_cast<ParamOrderProbe*>(context);
    auto* controller = new ParamOrderProbeController(*probe); // the SDK factory pattern, as createProbeProcessor
    probe->controller.store(controller, std::memory_order_release);
    return static_cast<Steinberg::Vst::IEditController*>(controller);
}

// The fixture's two classes (fixture_entry.cpp's class infos) over the probe's create functions.
VST3::Hosting::PluginFactory makeProbeFixtureFactory(ParamOrderProbe& probe)
{
    using Steinberg::PClassInfo;
    using Steinberg::PClassInfo2;
    const Steinberg::PFactoryInfo info("Krate Audio", "", "", Steinberg::PFactoryInfo::kNoFlags);
    auto* factory = new Steinberg::CPluginFactory(info);
    // The SDK's reference-counted pattern: owned() adopts the one reference new returned (smartpointer.h).
    const Steinberg::IPtr<Steinberg::IPluginFactory> owner =
        Steinberg::owned(static_cast<Steinberg::IPluginFactory*>(factory));
    const PClassInfo2 processorInfo(Krate::DemoFixture::kFixtureProcessorUID.toTUID(), PClassInfo::kManyInstances,
                                    kVstAudioEffectClass, Krate::DemoFixture::kFixtureName,
                                    Steinberg::Vst::kDistributable, "Fx", "Krate Audio", "0.1.0",
                                    kVstVersionString);
    const PClassInfo2 controllerInfo(Krate::DemoFixture::kFixtureControllerUID.toTUID(), PClassInfo::kManyInstances,
                                     kVstComponentControllerClass, Krate::DemoFixture::kFixtureControllerName, 0, "",
                                     "Krate Audio", "0.1.0", kVstVersionString);
    REQUIRE(factory->registerClass(&processorInfo, &createProbeProcessor, &probe));
    REQUIRE(factory->registerClass(&controllerInfo, &createProbeController, &probe));
    return VST3::Hosting::PluginFactory(owner);
}

// plugin.load's tail over the probe factory (DS15's seam); the session's controller is the probe's.
ParamOrderProbeController& loadProbeFixture(HostSessionFixture& fx, const VST3::Hosting::PluginFactory& factory,
                                            ParamOrderProbe& probe)
{
    auto loaded = HostTestAccess::loadFromFactory(fx.app(), factory, std::nullopt);
    REQUIRE(loaded.ok());
    ParamOrderProbeController* controller = probe.controller.load(std::memory_order_acquire);
    REQUIRE(controller != nullptr);
    REQUIRE(probe.processor.load(std::memory_order_acquire) != nullptr);
    return *controller;
}

} // namespace

// SC-004 (gate half, the fixture's two parameters): each set while processing is read back by param.get and by a
// fresh controller from state.capture after two more blocks; the bypass is stepped (stepCount 1), so it is set to the
// step nearest 0.25 and 0.75 and read back exactly.
TEST_CASE("KrateDemoHost_SetsAndReadsFixtureParameters", "[krate-demo][host][param]")
{
    HostSessionFixture fx("KrateDemoHost_SetsAndReadsFixtureParameters");
    const json loaded = fx.loadFixture();
    REQUIRE(loaded.contains("parameterCount"));
    REQUIRE(loaded.at("parameterCount").get<int>() == 2);
    startRealtimeRun(fx);

    struct Step {
        double gain;
        double bypass; // the bypass step nearest `gain`
    };
    for (const Step step : {Step{.gain = 0.25, .bypass = 0.0}, Step{.gain = 0.75, .bypass = 1.0}}) {
        const std::uint64_t gainBlock = setWhileProcessing(fx, kGainId, step.gain);
        const std::uint64_t bypassBlock = setWhileProcessing(fx, kBypassId, step.bypass);
        REQUIRE(waitForAudioBlock(fx, std::max(gainBlock, bypassBlock) + 2));

        CHECK(std::abs(getValue(fx, kGainId) - step.gain) <= kReadbackTolerance);
        CHECK(getValue(fx, kBypassId) == step.bypass);

        const FixtureReadback readback = readBackThroughFreshController(fx.call("state.capture"));
        CHECK(std::abs(readback.gain - step.gain) <= kReadbackTolerance);
        CHECK(readback.bypass == step.bypass);
    }

    fx.call("process.stop");
}

// SC-005 (gate half, DS15's double: 11 is not automatable, 12 is read-only). Every refusal is made while stopped, so a
// wrongly accepted upload would queue for the run that follows and show up in its delivery log; the run then proves
// the one accepted change, Q15's instant set of 11.
TEST_CASE("KrateDemoHost_RefusesQ15AndBadSets", "[krate-demo][host][param]")
{
    HostSessionFixture fx("KrateDemoHost_RefusesQ15AndBadSets");
    TestDoubleHandle& handle = fx.loadDouble(TestDoubleOptions{});

    // A ramp on the non-automatable parameter: two entries in one transition (FR-036).
    {
        const json entries = json::array({paramEntry(4800, kDoubleNotAutomatableId, 0.2, 0),
                                          paramEntry(9600, kDoubleNotAutomatableId, 0.8, 0)});
        const json error = requireNamedError(fx.request("schedule.upload", {{"baseSample", 0}, {"entries", entries}}),
                                             kRampNotAutomatableCode, "ramp_not_automatable");
        CHECK(error.at("data").at("transition").get<int>() == 0);
    }
    requireNamedError(fx.request("param.set", {{"id", kDoubleReadOnlyId}, {"value", 0.5}}), kParameterReadOnlyCode,
                      "parameter_read_only");
    {
        const json error = requireNamedError(fx.request("param.set", {{"id", kDoubleContinuousId}, {"value", 1.5}}),
                                             kValueOutOfRangeCode, "value_out_of_range");
        CHECK(error.at("data").at("path").get<std::string>() == "/params/value");
    }
    {
        const json error = requireNamedError(fx.request("param.set", {{"id", kAbsentId}, {"value", 0.5}}),
                                             kUnknownParameterCode, "unknown_parameter");
        CHECK(error.at("data").at("id").get<Steinberg::Vst::ParamID>() == kAbsentId);
    }
    // Entry 0 lacks `transition`: the JSON-RPC parameter error naming that entry's path, data {path} only (plan §4).
    {
        const json entries = json::array({json{{"sample", 4800}, {"kind", "param"}, {"id", kDoubleContinuousId},
                                               {"value", 0.5}},
                                          paramEntry(9600, kDoubleContinuousId, 0.6, 0)});
        const json error =
            requireError(fx.request("schedule.upload", {{"baseSample", 0}, {"entries", entries}}), kInvalidParamsCode);
        CHECK(error.at("data").at("path").get<std::string>() == "/params/entries/0/transition");
        CHECK_FALSE(error.at("data").contains("name"));
    }

    // Q15: one instant set of the non-automatable parameter is applied and read back.
    startRealtimeRun(fx);
    const std::uint64_t setBlock = setWhileProcessing(fx, kDoubleNotAutomatableId, 0.6);
    const auto deliveredLivePoint = [&fx] {
        return std::ranges::any_of(HostTestAccess::deliveryRecords(fx.app()), [](const AudioLogRecord& record) {
            return record.kind == kAudioLogLivePoint && record.id == kDoubleNotAutomatableId && record.v == 0.6;
        });
    };
    REQUIRE(waitUntil(deliveredLivePoint));
    REQUIRE(waitForAudioBlock(fx, setBlock + 4)); // a few more blocks: a wrongly queued upload would land by now
    CHECK(std::abs(getValue(fx, kDoubleNotAutomatableId) - 0.6) <= kReadbackTolerance);
    fx.call("process.stop");

    // Nothing of the refused uploads was applied: no scheduled point at all, and the processor saw only the live set.
    std::size_t scheduledApplied = 0;
    std::size_t livePoints = 0;
    for (const AudioLogRecord& record : HostTestAccess::deliveryRecords(fx.app())) {
        if (record.kind == kAudioLogApplyParam)
            ++scheduledApplied;
        if (record.kind == kAudioLogLivePoint) {
            ++livePoints;
            CHECK(record.id == kDoubleNotAutomatableId);
            CHECK(record.offset == 0);
            CHECK(record.transition == 0); // origin host
        }
    }
    CHECK(scheduledApplied == 0u);
    CHECK(livePoints == 1u);

    const std::vector<TestDoubleHandle::ReceivedPoint> points = handle.points();
    REQUIRE(points.size() == 1u);
    CHECK(points.front().id == kDoubleNotAutomatableId);
    CHECK(points.front().sampleOffset == 0);
    CHECK(points.front().value == 0.6);
}

// SC-046 C++ (FR-031, FR-147): the param.set reply is sent after setParamNormalized ran. The watched call holds the UI
// thread; a reply sent before it would reach this thread during the hold and be logged first.
TEST_CASE("KrateDemoHost_SetReplyFollowsController", "[krate-demo][host][param]")
{
    ParamOrderProbe probe;
    const VST3::Hosting::PluginFactory factory = makeProbeFixtureFactory(probe);
    HostSessionFixture fx("KrateDemoHost_SetReplyFollowsController");
    ParamOrderProbeController& controller = loadProbeFixture(fx, factory, probe);

    constexpr double kValue = 0.4;
    probe.arm(kGainId, kValue, "setParamNormalized");
    const HostReply reply = fx.request("param.set", {{"id", kGainId}, {"value", kValue}});
    probe.note("reply");
    // The controller already holds the value when the reply arrives.
    const double heldAtReply = controller.getParamNormalized(kGainId);

    const auto& replyResult = requireValue(reply.result);
    CHECK(replyResult.at("id").get<Steinberg::Vst::ParamID>() == kGainId);
    CHECK(replyResult.at("value").get<double>() == kValue);
    CHECK(replyResult.at("block").is_null()); // stopped (FR-143)
    CHECK(replyResult.at("sample").is_null());
    CHECK(probe.orderLog() == std::vector<std::string>{"setParamNormalized", "reply"});
    CHECK(heldAtReply == kValue);
}

// FR-031: the reply names the block that carries the point, also for a point that arrives after a block's live-point
// fold and before that block is published. The seam holds the audio thread in that window while param.set is sent; a
// reply predicted from the last published block names the held block, which has already folded, one block early.
TEST_CASE("KrateDemoHost_SetReplyNamesTheCarryingBlock", "[krate-demo][host][param]")
{
    HostSessionFixture fx("KrateDemoHost_SetReplyNamesTheCarryingBlock");
    fx.loadFixture();
    startRealtimeRun(fx);
    REQUIRE(waitForAudioBlock(fx, 2));

    struct SeamGuard {
        ~SeamGuard()
        {
            Krate::DemoHost::testSeams().onAfterLiveFold.store(nullptr, std::memory_order_release);
            foldHold().release.store(true, std::memory_order_release);
        }
    } seamGuard;
    FoldHold& hold = foldHold();
    hold.release.store(false);
    hold.held.store(false);
    hold.armed.store(true);
    Krate::DemoHost::testSeams().onAfterLiveFold.store(&holdAfterLiveFold, std::memory_order_release);
    REQUIRE(waitUntil([&hold] { return hold.held.load(std::memory_order_acquire); }));

    constexpr double kValue = 0.3;
    std::thread releaser([&hold] {
        std::this_thread::sleep_for(std::chrono::milliseconds{100});
        hold.release.store(true, std::memory_order_release);
    });
    const json result = fx.call("param.set", {{"id", kGainId}, {"value", kValue}});
    releaser.join();

    REQUIRE(result.at("block").is_number_integer());
    const auto block = result.at("block").get<std::int64_t>();
    CHECK(result.at("sample").get<std::string>() == std::to_string(block * kBlockSize));
    std::optional<std::int64_t> carried;
    REQUIRE(waitUntil([&fx, &carried] {
        for (const AudioLogRecord& record : HostTestAccess::deliveryRecords(fx.app())) {
            if (record.kind == kAudioLogLivePoint && record.id == kGainId && record.v == kValue) {
                carried = record.block;
                return true;
            }
        }
        return false;
    }));
    CHECK(*carried == block);
    fx.call("process.stop");
}

// SC-046 C++ (FR-035, FR-085, FR-147): a ramp's completion (schedule.applied naming its transition) is reported after
// the UI thread's setParamNormalized of its last point. The mirror call of the last point holds the UI thread; a
// completion reported before it would be read here during the hold and logged first.
TEST_CASE("KrateDemoHost_RampCompletionFollowsMirror", "[krate-demo][host][param]")
{
    ParamOrderProbe probe;
    const VST3::Hosting::PluginFactory factory = makeProbeFixtureFactory(probe);
    HostSessionFixture fx("KrateDemoHost_RampCompletionFollowsMirror");
    loadProbeFixture(fx, factory, probe);

    // A PD7 ramp of L = 1024 samples at block 256 (step 64, plan.md PD7): 0.2 → 0.8 from sample 4096, one point at
    // exactly start + L with exactly the target. Uploaded while stopped, it is queued for the run (FR-143).
    constexpr std::int64_t kRampStart = 4096;
    constexpr std::int64_t kRampLength = 1024;
    constexpr std::int64_t kRampStep = 64;
    constexpr double kFrom = 0.2;
    constexpr double kTarget = 0.8;
    json entries = json::array();
    for (std::int64_t t = 0; t < kRampLength; t += kRampStep) {
        const double value = kFrom + ((kTarget - kFrom) * static_cast<double>(t) / static_cast<double>(kRampLength));
        entries.push_back(paramEntry(kRampStart + t, kGainId, value, 0));
    }
    entries.push_back(paramEntry(kRampStart + kRampLength, kGainId, kTarget, 0));

    const json config = fx.call("process.configure",
                                {{"sampleRate", kSampleRate}, {"blockSize", kBlockSize}, {"pacing", "realtime"}});
    REQUIRE(config.at("blockSize").get<int>() == kBlockSize);
    const json upload = fx.call("schedule.upload", {{"baseSample", 0}, {"entries", entries}});
    REQUIRE(upload.contains("uploadId"));
    const auto uploadId = upload.at("uploadId").get<std::uint32_t>();
    CHECK(upload.at("accepted").get<std::size_t>() == entries.size());

    probe.arm(kGainId, kTarget, "setParamNormalized(last point)");
    const json started = fx.call("process.start", {{"wavPath", utf8(fx.path("run.wav"))}, {"startSample", 0}});
    REQUIRE(started.contains("run"));

    const auto completionReported = [&fx, uploadId] {
        for (const json& applied : fx.notifications("schedule.applied")) {
            if (applied.at("uploadId").get<std::uint32_t>() != uploadId)
                continue;
            for (const json& transition : applied.at("completedTransitions"))
                if (transition.get<std::uint32_t>() == 0)
                    return true;
        }
        return false;
    };
    REQUIRE(waitUntil(completionReported));
    probe.note("completed");
    REQUIRE(waitUntil([&probe] { return probe.orderLog().size() >= 2; }));

    CHECK(probe.orderLog() == std::vector<std::string>{"setParamNormalized(last point)", "completed"});
    CHECK(getValue(fx, kGainId) == kTarget); // the target exactly (SC-046 "ramp: exactly the target")

    std::size_t records = 0;
    for (const json& record : HostTestAccess::transitionRecords(fx.app()))
        if (record.at("uploadId").get<std::uint32_t>() == uploadId && record.at("transition").get<std::uint32_t>() == 0)
            ++records;
    CHECK(records == 1u);

    fx.call("process.stop");
}

// FR-035: a scheduled param entry reaches the controller, and its transition is reported complete, only after the
// process() call of the block that carried it has returned. That call holds the audio thread for kHoldInProcess; a
// mirror push made before process() is drained by the UI thread during the hold (setParamNormalized, then the
// completion report) and logged before "process returned".
TEST_CASE("KrateDemoHost_MirrorFollowsCarryingProcess", "[krate-demo][host][param]")
{
    ParamOrderProbe probe;
    const VST3::Hosting::PluginFactory factory = makeProbeFixtureFactory(probe);
    HostSessionFixture fx("KrateDemoHost_MirrorFollowsCarryingProcess");
    loadProbeFixture(fx, factory, probe);

    // One instant param entry in block 2 (offset 64), uploaded while stopped and queued for the run (FR-143).
    constexpr std::int64_t kEntrySample = (2 * kBlockSize) + 64;
    constexpr double kValue = 0.35;
    const json config = fx.call("process.configure",
                                {{"sampleRate", kSampleRate}, {"blockSize", kBlockSize}, {"pacing", "realtime"}});
    REQUIRE(config.at("blockSize").get<int>() == kBlockSize);
    const json entries = json::array({paramEntry(kEntrySample, kGainId, kValue, 0)});
    const json upload = fx.call("schedule.upload", {{"baseSample", 0}, {"entries", entries}});
    REQUIRE(upload.contains("uploadId"));
    const auto uploadId = upload.at("uploadId").get<std::uint32_t>();

    probe.armProcess(kGainId, kValue);
    probe.arm(kGainId, kValue, "setParamNormalized");
    const json started = fx.call("process.start", {{"wavPath", utf8(fx.path("run.wav"))}, {"startSample", 0}});
    REQUIRE(started.contains("run"));

    REQUIRE(waitUntil([&fx, uploadId] {
        for (const json& applied : fx.notifications("schedule.applied")) {
            if (applied.at("uploadId").get<std::uint32_t>() != uploadId)
                continue;
            for (const json& transition : applied.at("completedTransitions"))
                if (transition.get<std::uint32_t>() == 0)
                    return true;
        }
        return false;
    }));
    probe.note("completed");
    REQUIRE(waitUntil([&probe] { return probe.orderLog().size() >= 3; }));

    CHECK(probe.orderLog() == std::vector<std::string>{"process returned", "setParamNormalized", "completed"});
    CHECK(getValue(fx, kGainId) == kValue);

    fx.call("process.stop");
}
