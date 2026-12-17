// Krate Demo host tests: the host's component handler (specs/krate-demo-phase5 tasks.md T025; plan §3.17, §7.1 rows
// SC-020, FR-061 / PD6; spec FR-060, FR-061). Red until G6 (T058 fills the fixture support and the test double, T071
// the handler), by assertion.
//
// KrateDemoHost_ForwardsPluginEdits calls the host's handler as the plugin would: it needs the fixture controller
// object, whose getComponentHandler() is the handler the host set. It loads the fixture's own classes, compiled into
// this executable from krate_demo_fixture_core, through an in-process factory and HostTestAccess::loadFromFactory
// (DS15's seam, the same session code as plugin.load), and makes every handler call on the host's UI thread
// (HostTestAccess::postToUi), as a plugin's controller does. The other two cases drive DS15's test double.
//
// The handler's log lines are read by event name: "beginEdit", "performEdit", "endEdit" (plan §3.17: fields
// {id, value, thread, tNs, origin: "plugin"}; the line's own "thread" is the thread that wrote it), "restart" (the
// host.log lifecycle event, plan §3.5) and "handler_call_on_audio_thread" (plan §3.17).

#include "host_test_support.h"

#include "host_sync.h"

// kGainId, kFixture*UID, the fixture classes: fixture-plugin/src, a public include of krate_demo_fixture_core
#include "fixture_controller.h"
#include "fixture_ids.h"
#include "fixture_processor.h"
// FixtureTestAccess::received (DS5): fixture-plugin/tests (PD13)
#include "fixture_test_support.h"

#include "pluginterfaces/base/ipluginbase.h"
#include "pluginterfaces/base/smartpointer.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/vsttypes.h"
#include "public.sdk/source/main/pluginfactory.h"

#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace {

using Krate::DemoFixture::FixtureController;
using Krate::DemoFixture::FixtureProcessor;
using Krate::DemoFixture::FixtureReceivedRecord;
using Krate::DemoFixture::FixtureTestAccess;
using Krate::DemoFixture::kGainId;
using Krate::DemoHost::AudioLogRecord;
using Krate::DemoHost::HostApp;
using Krate::DemoHost::HostTestAccess;
using Krate::DemoHost::kAudioLogLivePoint;
using Krate::DemoHost::Test::HostSessionFixture;
using Krate::DemoHost::Test::TestDoubleHandle;
using Krate::DemoHost::Test::TestDoubleOptions;
using nlohmann::json;

namespace sync = Krate::DemoHost::sync;

constexpr int kSampleRate = 48000;
constexpr int kBlockSize = 256;
constexpr auto kGuard = std::chrono::seconds{10}; // a safety guard against a hang, never a time bar

// AudioLogRecord::transition of a live_point (host_log.h): its origin.
constexpr std::uint32_t kOriginPlugin = 1;
constexpr std::uint32_t kOriginPluginFromAudio = 2;

constexpr Steinberg::Vst::ParamID kDoubleContinuousId = 10; // DS15, defaultTestDoubleParams

// ------------------------------------------------------------------------------
// Small helpers
// ------------------------------------------------------------------------------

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

// Runs `fn` on the host's UI thread and waits for it; false when it did not run inside the guard.
bool runOnUi(HostApp& app, std::function<void()> fn)
{
    auto done = std::make_shared<std::atomic<bool>>(false);
    HostTestAccess::postToUi(app, [fn = std::move(fn), done] {
        fn();
        done->store(true, std::memory_order_release);
    });
    return waitUntil([&done] { return done->load(std::memory_order_acquire); });
}

// process.configure (48000 / 256, realtime: a handful of blocks per case, no time bar) and process.start at sample 0.
void startRealtimeRun(HostSessionFixture& fx)
{
    const json config = fx.call("process.configure",
                                {{"sampleRate", kSampleRate}, {"blockSize", kBlockSize}, {"pacing", "realtime"}});
    REQUIRE(config.at("blockSize").get<int>() == kBlockSize);
    const json started = fx.call("process.start", {{"wavPath", utf8(fx.path("run.wav"))}, {"startSample", 0}});
    REQUIRE(started.contains("run"));
}

bool waitForMoreBlocks(HostSessionFixture& fx, std::uint64_t blocks)
{
    const std::uint64_t target = fx.audioBlock() + blocks;
    return waitUntil([&fx, target] { return fx.audioBlock() >= target; });
}

std::vector<json> parsedLogLines(const HostSessionFixture& fx, std::string_view event)
{
    std::vector<json> lines;
    for (const std::string& line : fx.hostLogEvents(event))
        lines.push_back(json::parse(line));
    return lines;
}

std::vector<AudioLogRecord> livePoints(HostSessionFixture& fx, std::uint32_t origin)
{
    std::vector<AudioLogRecord> out;
    for (const AudioLogRecord& record : HostTestAccess::deliveryRecords(fx.app()))
        if (record.kind == kAudioLogLivePoint && record.transition == origin)
            out.push_back(record);
    return out;
}

// ------------------------------------------------------------------------------
// The in-process fixture (ForwardsPluginEdits)
// ------------------------------------------------------------------------------

// The instances the factory created for the session. Outlives the session (declared before the HostSessionFixture).
struct HandlerFixtureCapture {
    std::atomic<FixtureProcessor*> processor{nullptr};
    std::atomic<FixtureController*> controller{nullptr};
};

Steinberg::FUnknown* createCapturedProcessor(void* context)
{
    auto* processor = new FixtureProcessor(); // the SDK factory pattern: the caller adopts the one reference
    static_cast<HandlerFixtureCapture*>(context)->processor.store(processor, std::memory_order_release);
    return static_cast<Steinberg::Vst::IAudioProcessor*>(processor);
}

Steinberg::FUnknown* createCapturedController(void* context)
{
    auto* controller = new FixtureController(); // the SDK factory pattern, as createCapturedProcessor
    static_cast<HandlerFixtureCapture*>(context)->controller.store(controller, std::memory_order_release);
    return static_cast<Steinberg::Vst::IEditController*>(controller);
}

// The fixture's two classes (fixture_entry.cpp's class infos) over the capturing create functions.
VST3::Hosting::PluginFactory makeCapturedFixtureFactory(HandlerFixtureCapture& capture)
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
    REQUIRE(factory->registerClass(&processorInfo, &createCapturedProcessor, &capture));
    REQUIRE(factory->registerClass(&controllerInfo, &createCapturedController, &capture));
    return VST3::Hosting::PluginFactory(owner);
}

} // namespace

// SC-020 (FR-060): beginEdit, five performEdit (each in its own block) and endEdit, made on the UI thread through the
// handler the host gave the fixture controller: seven log lines and seven plugin.edit notifications with origin
// "plugin", and the five values reach the processor at offset 0 of following blocks (the delivery log's live points and
// the fixture's DS5 received record).
TEST_CASE("KrateDemoHost_ForwardsPluginEdits", "[krate-demo][host][handler]")
{
    HandlerFixtureCapture capture;
    const VST3::Hosting::PluginFactory factory = makeCapturedFixtureFactory(capture);
    HostSessionFixture fx("KrateDemoHost_ForwardsPluginEdits");
    REQUIRE(HostTestAccess::loadFromFactory(fx.app(), factory, std::nullopt).ok());
    FixtureController* controller = capture.controller.load(std::memory_order_acquire);
    FixtureProcessor* processor = capture.processor.load(std::memory_order_acquire);
    REQUIRE(controller != nullptr);
    REQUIRE(processor != nullptr);
    Steinberg::Vst::IComponentHandler* handler = controller->getComponentHandler();
    REQUIRE(handler != nullptr);

    startRealtimeRun(fx);
    REQUIRE(waitForMoreBlocks(fx, 2));

    static constexpr std::array<double, 5> kValues{0.1, 0.2, 0.3, 0.4, 0.5};
    REQUIRE(runOnUi(fx.app(), [handler] { handler->beginEdit(kGainId); }));
    for (const double value : kValues) {
        REQUIRE(runOnUi(fx.app(), [handler, value] { handler->performEdit(kGainId, value); }));
        REQUIRE(waitForMoreBlocks(fx, 2)); // the next edit lands in a later block, so none is folded (PD6)
    }
    REQUIRE(runOnUi(fx.app(), [handler] { handler->endEdit(kGainId); }));
    REQUIRE(waitUntil([&fx] { return livePoints(fx, kOriginPlugin).size() >= kValues.size(); }));
    REQUIRE(waitUntil([&fx] { return fx.notifications("plugin.edit").size() >= kValues.size() + 2; }));
    fx.call("process.stop");

    // The log: six calls plus endEdit, on the UI thread, origin plugin.
    const std::vector<json> begins = parsedLogLines(fx, "beginEdit");
    const std::vector<json> performs = parsedLogLines(fx, "performEdit");
    const std::vector<json> ends = parsedLogLines(fx, "endEdit");
    REQUIRE(begins.size() == 1u);
    REQUIRE(performs.size() == kValues.size());
    REQUIRE(ends.size() == 1u);
    for (const std::vector<json>* lines : {&begins, &performs, &ends}) {
        for (const json& line : *lines) {
            CHECK(line.at("thread").get<std::string>() == "ui");
            CHECK(line.at("fields").at("id").get<Steinberg::Vst::ParamID>() == kGainId);
            CHECK(line.at("fields").at("thread").get<std::string>() == "ui");
            CHECK(line.at("fields").at("origin").get<std::string>() == "plugin");
        }
    }
    for (std::size_t i = 0; i < kValues.size(); ++i)
        CHECK(performs[i].at("fields").at("value").get<double>() == kValues[i]);

    // The notifications, in call order.
    const std::vector<json> edits = fx.notifications("plugin.edit");
    REQUIRE(edits.size() == kValues.size() + 2);
    CHECK(edits.front().at("phase").get<std::string>() == "begin");
    CHECK(edits.back().at("phase").get<std::string>() == "end");
    for (std::size_t i = 0; i < kValues.size(); ++i) {
        CHECK(edits[i + 1].at("phase").get<std::string>() == "perform");
        CHECK(edits[i + 1].at("value").get<double>() == kValues[i]);
    }
    for (const json& edit : edits) {
        CHECK(edit.at("id").get<Steinberg::Vst::ParamID>() == kGainId);
        CHECK(edit.at("thread").get<std::string>() == "ui");
        CHECK(edit.at("origin").get<std::string>() == "plugin");
    }

    // The delivery log: one live point per value, origin plugin, at offset 0, each in a later block than the last.
    const std::vector<AudioLogRecord> delivered = livePoints(fx, kOriginPlugin);
    REQUIRE(delivered.size() == kValues.size());
    for (std::size_t i = 0; i < kValues.size(); ++i) {
        CHECK(delivered[i].id == kGainId);
        CHECK(delivered[i].offset == 0);
        CHECK(delivered[i].v == kValues[i]);
        if (i > 0)
            CHECK(delivered[i].block > delivered[i - 1].block);
    }

    // The processor's own record (DS5): the same five values at offset 0, in five process() calls.
    const FixtureReceivedRecord& received = FixtureTestAccess::received(*processor);
    std::vector<Krate::DemoFixture::FixtureReceivedPoint> gainPoints;
    const std::uint32_t pointCount = received.pointCount.load(std::memory_order_acquire);
    for (std::uint32_t i = 0; i < pointCount && i < received.points.size(); ++i)
        if (received.points[i].id == kGainId)
            gainPoints.push_back(received.points[i]);
    CHECK(received.overflow.load(std::memory_order_acquire) == 0);
    REQUIRE(gainPoints.size() == kValues.size());
    for (std::size_t i = 0; i < kValues.size(); ++i) {
        CHECK(gainPoints[i].offset == 0);
        CHECK(gainPoints[i].value == kValues[i]);
        if (i > 0)
            CHECK(gainPoints[i].processCall > gainPoints[i - 1].processCall);
    }
}

// SC-020, FR-061: restartComponent(kParamValuesChanged | kLatencyChanged | 1 << 30) from the double's controller on the
// UI thread: one plugin.restart naming the two known flags in the enum's order, the third bit in `unhandled`.
TEST_CASE("KrateDemoHost_ReportsRestartFlags", "[krate-demo][host][handler]")
{
    HostSessionFixture fx("KrateDemoHost_ReportsRestartFlags");
    TestDoubleHandle& handle = fx.loadDouble(TestDoubleOptions{});

    constexpr Steinberg::int32 kUnknownBit = Steinberg::int32{1} << 30;
    constexpr Steinberg::int32 kFlags =
        Steinberg::Vst::kParamValuesChanged | Steinberg::Vst::kLatencyChanged | kUnknownBit;
    REQUIRE(runOnUi(fx.app(), [&handle] { handle.restart(kFlags); }));
    REQUIRE(waitUntil([&fx] { return !fx.notifications("plugin.restart").empty(); }));

    const std::vector<json> restarts = fx.notifications("plugin.restart");
    REQUIRE(restarts.size() == 1u);
    const json& restart = restarts.front();
    CHECK(restart.at("flags").get<Steinberg::int32>() == kFlags);
    CHECK(restart.at("named") == json::array({"kParamValuesChanged", "kLatencyChanged"}));
    CHECK(restart.at("unhandled") == json::array({1073741824}));

    const std::vector<json> logged = parsedLogLines(fx, "restart");
    REQUIRE(logged.size() == 1u);
    CHECK(logged.front().at("fields").at("flags").get<Steinberg::int32>() == kFlags);
    CHECK(logged.front().at("fields").at("named") == json::array({"kParamValuesChanged", "kLatencyChanged"}));
}

// FR-061, PD6 (plan §3.17 "Thread of a handler call"): a performEdit from a thread the double starts is counted
// (handlerCallsOffUi 1), posted to the UI thread (its log line written there, naming thread "other"), notified and
// delivered at offset 0 of a later block; a performEdit from inside process() is counted (handlerCallsOnAudio 1),
// logged once as handler_call_on_audio_thread with one host.error, never notified, never forwarded, and the audio
// thread never waits.
TEST_CASE("KrateDemoHost_HandlerCallsFromOtherThreads", "[krate-demo][host][handler]")
{
    HostSessionFixture fx("KrateDemoHost_HandlerCallsFromOtherThreads");
    TestDoubleHandle& handle = fx.loadDouble(TestDoubleOptions{});
    startRealtimeRun(fx);
    REQUIRE(waitForMoreBlocks(fx, 2));

    // From the double's own thread.
    constexpr double kFromOther = 0.3;
    handle.performEditFromOwnThread(kDoubleContinuousId, kFromOther);
    const auto notifiedFromOther = [&fx] {
        return std::ranges::any_of(fx.notifications("plugin.edit"), [](const json& edit) {
            return edit.at("phase") == "perform" && edit.at("value").get<double>() == kFromOther;
        });
    };
    REQUIRE(waitUntil(notifiedFromOther));
    REQUIRE(waitUntil([&fx] { return !livePoints(fx, kOriginPlugin).empty(); }));

    // From inside process().
    constexpr double kFromAudio = 0.7;
    handle.performEditFromProcessOnce(kDoubleContinuousId, kFromAudio);
    REQUIRE(waitUntil([&fx] { return !fx.hostLogEvents("handler_call_on_audio_thread").empty(); }));
    REQUIRE(waitUntil([&fx] { return !fx.notifications("host.error").empty(); }));
    REQUIRE(waitForMoreBlocks(fx, 4)); // a forwarded value would have reached the processor by now
    fx.call("process.stop");

    // The off-UI call: posted, so the log line is written on the UI thread and names the calling thread.
    std::size_t otherNotifications = 0;
    for (const json& edit : fx.notifications("plugin.edit")) {
        if (edit.contains("value"))
            CHECK(edit.at("value").get<double>() != kFromAudio); // the audio-thread call is never notified
        if (edit.at("phase") == "perform" && edit.at("value").get<double>() == kFromOther) {
            ++otherNotifications;
            CHECK(edit.at("id").get<Steinberg::Vst::ParamID>() == kDoubleContinuousId);
            CHECK(edit.at("thread").get<std::string>() == "other");
            CHECK(edit.at("origin").get<std::string>() == "plugin");
        }
    }
    CHECK(otherNotifications == 1u);
    const std::vector<json> performs = parsedLogLines(fx, "performEdit");
    REQUIRE(performs.size() == 1u);
    CHECK(performs.front().at("thread").get<std::string>() == "ui");
    CHECK(performs.front().at("fields").at("thread").get<std::string>() == "other");
    CHECK(performs.front().at("fields").at("value").get<double>() == kFromOther);

    const std::vector<AudioLogRecord> forwarded = livePoints(fx, kOriginPlugin);
    REQUIRE(forwarded.size() == 1u);
    CHECK(forwarded.front().id == kDoubleContinuousId);
    CHECK(forwarded.front().offset == 0);
    CHECK(forwarded.front().v == kFromOther);
    CHECK(livePoints(fx, kOriginPluginFromAudio).size() == 1u); // the POD record, nothing more

    // The processor received the off-UI value at offset 0 and never the audio-thread one.
    std::size_t fromOtherPoints = 0;
    for (const TestDoubleHandle::ReceivedPoint& point : handle.points()) {
        if (point.id != kDoubleContinuousId)
            continue;
        CHECK(point.value != kFromAudio);
        if (point.value == kFromOther) {
            ++fromOtherPoints;
            CHECK(point.sampleOffset == 0);
        }
    }
    CHECK(fromOtherPoints == 1u);

    // The audio-thread call: one log line and one host.error.
    CHECK(fx.hostLogEvents("handler_call_on_audio_thread").size() == 1u);
    const std::vector<json> errors = fx.notifications("host.error");
    REQUIRE(errors.size() == 1u);
    CHECK(errors.front().at("name").get<std::string>() == "handler_call_on_audio_thread");

    const sync::SeamCounts counts = sync::seamCounts();
    CHECK(counts.handlerCallsOffUi == 1u);
    CHECK(counts.handlerCallsOnAudio == 1u);
    CHECK(counts.audioWaits == 0u);
    CHECK(counts.ipcWaits == 0u);
    CHECK(counts.offUiCalls == 0u);
    // This case raised the two handler counters on purpose; the fixture's teardown CHECKs every counter at 0.
    sync::resetSeamCounts();
}
