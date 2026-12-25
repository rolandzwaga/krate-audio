// Krate Demo host tests: presentation.waitForOperation, and the one use of cancellation (specs/krate-demo-phase12
// tasks.md T013; plan §7.2 row 003, §3.1 "Detach", §3.2 "Wait"; spec SC-003, FR-005, FR-006, FR-011). Red until G4
// (T030 bridge, T031 methods, T032 wiring).
//
// An operation is held open by the fixture's applyDelay seam (60 s) and released by setting that seam to 0, so no case
// depends on how long anything takes: each checks the order of the lines the host wrote, or the outcome of a wait. A
// wait that must stay pending is sent as a raw line under its own identifier, so the test thread never blocks in it.
// Every blocking step has a guard: a hang is a failure, never a stuck run.

#include "host_test_support.h"

#include "fixture_ids.h"
#include "fixture_test_optional.h"
#include "fixture_test_support.h"
#include "protocol.h"

#include "pluginterfaces/base/smartpointer.h"
#include "public.sdk/source/common/pluginview.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace Krate::DemoHost::Test {

using Krate::DemoFixture::FixtureController;
using Krate::DemoFixture::FixtureTestAccess;
using Krate::DemoFixture::Test::requireValue;

namespace {

using json = nlohmann::json;
using namespace std::chrono_literals;

constexpr std::chrono::seconds kGuard{30};          // against a hang, never a time bar
constexpr std::chrono::milliseconds kHold{60'000};  // applyDelay of an operation that must not end by itself
constexpr std::int64_t kLongestWaitMs = 60'000;     // FR-011: longer than kGuard, so an answer to it came early
constexpr std::int64_t kRawWaitId = 900'001;        // outside the identifiers HostSessionFixture::request hands out
constexpr std::string_view kModePopup = "controls.mode_popup";
constexpr std::string_view kAboutTab = "main.about_tab";

bool waitUntil(const std::function<bool()>& predicate, std::chrono::milliseconds guard)
{
    const auto end = std::chrono::steady_clock::now() + guard;
    while (!predicate()) {
        if (std::chrono::steady_clock::now() >= end)
            return false;
        std::this_thread::sleep_for(2ms);
    }
    return true;
}

// Runs `fn` on the host's UI thread and waits for it. After an expired guard it never runs, so it may capture locals.
void runOnUi(HostSessionFixture& fx, std::function<void()> fn)
{
    struct Call {
        std::mutex mutex;
        std::condition_variable ran;
        bool done = false;
        bool cancelled = false;
    };
    auto call = std::make_shared<Call>();
    HostTestAccess::postToUi(fx.app(), [call, fn = std::move(fn)] {
        const std::scoped_lock lock(call->mutex);
        if (call->cancelled)
            return;
        fn();
        call->done = true;
        call->ran.notify_all();
    });
    bool done = false;
    {
        std::unique_lock lock(call->mutex);
        done = call->ran.wait_for(lock, kGuard, [&call] { return call->done; });
        call->cancelled = !done;
    }
    REQUIRE(done);
}

// ------------------------------------------------------------------------------
// The fixture core
// ------------------------------------------------------------------------------

FixtureController& requireController(HostSessionFixture& fx)
{
    FixtureController* controller = fx.newestController();
    REQUIRE(controller != nullptr);
    return *controller;
}

void setApplyDelay(HostSessionFixture& fx, std::chrono::milliseconds delay)
{
    FixtureController& controller = requireController(fx);
    runOnUi(fx, [&controller, delay] { FixtureTestAccess::seams(controller).applyDelay = delay; });
}

std::chrono::milliseconds applyDelay(HostSessionFixture& fx)
{
    FixtureController& controller = requireController(fx);
    std::chrono::milliseconds delay{-1};
    runOnUi(fx, [&controller, &delay] { delay = FixtureTestAccess::seams(controller).applyDelay; });
    return delay;
}

// ------------------------------------------------------------------------------
// Operations and waits
// ------------------------------------------------------------------------------

bool isEndStatus(const json& status)
{
    return status == "completed" || status == "failed" || status == "cancelled";
}

// Starts one action the plugin must accept, not end at once; returns its operation identifier.
std::int64_t startAction(HostSessionFixture& fx, std::string_view elementId, std::string_view action)
{
    const json document{{"elementId", std::string(elementId)}, {"action", std::string(action)}};
    const json result = fx.call("presentation.performAction", json{{"request", document}});
    INFO("performAction answered " << result.dump());
    const json& response = result.at("response");
    REQUIRE_FALSE(isEndStatus(response.at("status")));
    return response.at("operationId").get<std::int64_t>();
}

json waitParams(std::int64_t operationId, std::int64_t timeoutMs)
{
    return json{{"operationId", operationId}, {"timeoutMs", timeoutMs}};
}

// A wait whose answer is awaited here.
json waitFor(HostSessionFixture& fx, std::int64_t operationId, std::int64_t timeoutMs)
{
    return fx.call("presentation.waitForOperation", waitParams(operationId, timeoutMs), kGuard);
}

// The operation has not ended: a wait of 1 ms runs out, and the status it reports is no end status.
void checkUnfinished(HostSessionFixture& fx, std::int64_t operationId)
{
    const json result = waitFor(fx, operationId, 1);
    INFO("a 1 ms wait answered " << result.dump());
    REQUIRE(result.at("outcome") == "timed_out");
    CHECK(result.at("record").at("operationId") == operationId);
    CHECK_FALSE(isEndStatus(result.at("record").at("status")));
}

struct WrittenLine {
    std::size_t index = 0; // in HostSessionFixture::writtenLines
    json message;
};

// Every line the host wrote so far that answers request `id`.
std::vector<WrittenLine> answersTo(const HostSessionFixture& fx, std::int64_t id)
{
    std::vector<WrittenLine> out;
    const std::vector<std::string> lines = fx.writtenLines();
    for (std::size_t i = 0; i < lines.size(); ++i) {
        json message = json::parse(lines[i], nullptr, false);
        if (message.is_object() && message.contains("id") && message.at("id") == id)
            out.push_back({.index = i, .message = std::move(message)});
    }
    return out;
}

// Every line that carries the end event of `operationId`; one entry per event.
std::vector<std::size_t> endEventLines(const HostSessionFixture& fx, std::int64_t operationId)
{
    std::vector<std::size_t> out;
    const std::vector<std::string> lines = fx.writtenLines();
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const json message = json::parse(lines[i], nullptr, false);
        if (!message.is_object() || message.value("method", std::string{}) != "presentation.events")
            continue;
        for (const json& event : message.at("params").at("events")) {
            const std::string type = event.at("type").get<std::string>();
            if ((type == "action_completed" || type == "action_failed") && event.at("operationId") == operationId)
                out.push_back(i);
        }
    }
    return out;
}

// Sends the case's one raw wait, and returns once the host holds it as a pending request.
void startPendingWait(HostSessionFixture& fx, std::int64_t operationId)
{
    const json request{{"jsonrpc", "2.0"},
                       {"protocol", kProtocolMajor},
                       {"id", kRawWaitId},
                       {"method", "presentation.waitForOperation"},
                       {"params", waitParams(operationId, kLongestWaitMs)}};
    fx.sendRawLine(request.dump());
    REQUIRE(waitUntil([&fx] { return HostTestAccess::pendingCount(fx.app()) == 1U; }, 10s));
    REQUIRE(answersTo(fx, kRawWaitId).empty());
}

// The one answer to the raw wait.
WrittenLine awaitPendingWait(HostSessionFixture& fx)
{
    REQUIRE(waitUntil([&fx] { return !answersTo(fx, kRawWaitId).empty(); }, kGuard));
    const std::vector<WrittenLine> answers = answersTo(fx, kRawWaitId);
    REQUIRE(answers.size() == 1U);
    INFO("the wait answered " << answers.front().message.dump());
    CHECK(HostTestAccess::pendingCount(fx.app()) == 0U);
    return answers.front();
}

// ------------------------------------------------------------------------------
// The scripted double: one operation, identifier 1
// ------------------------------------------------------------------------------

constexpr std::int64_t kScriptedOperation = 1;
constexpr std::int64_t kScriptedReset = 7;

json apiVersion()
{
    return json{{"major", 1}, {"minor", 0}};
}

// Loads the double with one accepted action and a reset that ends in its own answer, so the reset itself is never an
// unfinished operation. `endedRecord` is what get_operation_status answers.
TestDoublePresentation& loadScriptedDouble(HostSessionFixture& fx, const json& endedRecord)
{
    TestDoubleOptions options;
    options.presentation = TestDoublePresentationMode::Scripted;
    TestDoublePresentation& plugin = fx.loadDouble(options).presentation();
    plugin.setAnswer("perform_presentation_action", json{{"apiVersion", apiVersion()},
                                                         {"operationId", kScriptedOperation},
                                                         {"status", "accepted"}}
                                                        .dump());
    plugin.setAnswer("cancel_operation", json{{"apiVersion", apiVersion()},
                                              {"operationId", kScriptedOperation},
                                              {"status", "cancelled"},
                                              {"alreadyTerminal", false}}
                                             .dump());
    plugin.setAnswer("reset_presentation_state", json{{"apiVersion", apiVersion()},
                                                      {"operationId", kScriptedReset},
                                                      {"status", "completed"}}
                                                     .dump());
    plugin.setAnswer("get_operation_status", endedRecord.dump());
    REQUIRE(plugin.selfCheck());
    return plugin;
}

json completedRecord()
{
    return json{{"apiVersion", apiVersion()},
                {"operationId", kScriptedOperation},
                {"operation", "perform_presentation_action"},
                {"status", "completed"},
                {"elementId", std::string(kModePopup)},
                {"action", "open"}};
}

json editorClosedRecord()
{
    json record = completedRecord();
    record["status"] = "cancelled";
    record["error"] =
        json{{"code", "operation_cancelled"}, {"message", "the editor closed"}, {"reason", "editor_closed"}};
    return record;
}

void resetPresentation(HostSessionFixture& fx)
{
    const json result = fx.call("presentation.resetState", json{{"request", json::object()}});
    CHECK(result.at("response").at("operationId") == kScriptedReset);
}

} // namespace

// T011's support code: the fixture core loads, newestController is the controller the host holds, and after state.reset
// it is the new instance's.
TEST_CASE("KrateDemoHost_PresentationSupportLoadsFixtureCore", "[krate-demo][host][presentation]")
{
    const RedirectedSettings settings;
    HostSessionFixture fx("KrateDemoHost_PresentationSupportLoadsFixtureCore");
    const json loaded = fx.loadFixtureCore();
    REQUIRE(loaded.is_object());
    CHECK(loaded.at("classInfo").at("name").get<std::string>() == std::string(Krate::DemoFixture::kFixtureName));

    CHECK(applyDelay(fx) == 0ms);
    setApplyDelay(fx, kHold);
    CHECK(applyDelay(fx) == kHold);

    fx.call("state.reset");
    CHECK(applyDelay(fx) == 0ms); // another instance, whose seams hold their defaults
    setApplyDelay(fx, 45s);
    CHECK(applyDelay(fx) == 45s);

    // The host's own calls reach that controller: its editor is the one the host attaches.
    FixtureController& controller = requireController(fx);
    const auto editorOpen = [&fx, &controller] {
        bool open = false;
        runOnUi(fx, [&controller, &open] { open = FixtureTestAccess::views(controller).editorOpen; });
        return open;
    };
    CHECK_FALSE(editorOpen());
    HeadlessEditor editor(fx, settings);
    REQUIRE(editor.isOpen());
    CHECK(editorOpen());
    editor.close();
    CHECK_FALSE(editor.isOpen());
    CHECK_FALSE(editorOpen());
}

// PD3, R1: the operation's end event stands before the answer to the wait.
TEST_CASE("KrateDemoHost_PresentationWaitEnds", "[krate-demo][host][presentation]")
{
    const RedirectedSettings settings;
    HostSessionFixture fx("KrateDemoHost_PresentationWaitEnds");
    fx.loadFixtureCore();
    setApplyDelay(fx, kHold);
    const HeadlessEditor editor(fx, settings);

    const std::int64_t operation = startAction(fx, kModePopup, "open");
    startPendingWait(fx, operation);
    CHECK(endEventLines(fx, operation).empty());

    setApplyDelay(fx, 0ms);
    const WrittenLine answer = awaitPendingWait(fx);

    const json& result = answer.message.at("result");
    CHECK(result.at("outcome") == "ended");
    const json& record = result.at("record");
    CHECK(record.at("operationId") == operation);
    CHECK(record.at("operation") == "perform_presentation_action");
    CHECK(record.at("status") == "completed");
    CHECK(record.at("elementId") == std::string(kModePopup));
    CHECK(record.at("action") == "open");

    const std::vector<std::size_t> events = endEventLines(fx, operation);
    REQUIRE(events.size() == 1U);
    CHECK(events.front() < answer.index);
}

// A check of order, not of time: every ping is answered while the wait is still unanswered.
TEST_CASE("KrateDemoHost_PresentationWaitKeepsAnswering", "[krate-demo][host][presentation]")
{
    constexpr int kPings = 20;

    const RedirectedSettings settings;
    HostSessionFixture fx("KrateDemoHost_PresentationWaitKeepsAnswering");
    fx.loadFixtureCore();
    setApplyDelay(fx, kHold);
    const HeadlessEditor editor(fx, settings);

    const std::int64_t operation = startAction(fx, kModePopup, "open");
    startPendingWait(fx, operation);

    int answeredWhilePending = 0;
    for (int i = 0; i < kPings; ++i) {
        const HostReply ping = fx.request("host.ping");
        if (ping.result.has_value() && answersTo(fx, kRawWaitId).empty())
            ++answeredWhilePending;
    }
    CHECK(answeredWhilePending == kPings);

    // host.ping is answered on the request thread; this one needs the UI thread, which the wait must not hold either.
    CHECK(fx.request("presentation.getCapabilities", json{{"request", json::object()}}).result.has_value());
    CHECK(answersTo(fx, kRawWaitId).empty());
    CHECK(HostTestAccess::pendingCount(fx.app()) == 1U);

    setApplyDelay(fx, 0ms);
    const WrittenLine answer = awaitPendingWait(fx);
    CHECK(answer.message.at("result").at("outcome") == "ended");
}

// A deadline ends the wait, never the operation.
TEST_CASE("KrateDemoHost_PresentationWaitTimesOut", "[krate-demo][host][presentation]")
{
    const RedirectedSettings settings;
    HostSessionFixture fx("KrateDemoHost_PresentationWaitTimesOut");
    fx.loadFixtureCore();
    setApplyDelay(fx, kHold);
    const HeadlessEditor editor(fx, settings);

    const std::int64_t operation = startAction(fx, kModePopup, "open");
    const json result = waitFor(fx, operation, 50);
    INFO("the 50 ms wait answered " << result.dump());
    REQUIRE(result.at("outcome") == "timed_out");
    CHECK(result.at("record").at("operationId") == operation);
    CHECK_FALSE(isEndStatus(result.at("record").at("status")));

    checkUnfinished(fx, operation);
    CHECK(endEventLines(fx, operation).empty());

    // Not cancelled by the deadline: once released it completes.
    setApplyDelay(fx, 0ms);
    const json ended = waitFor(fx, operation, kLongestWaitMs);
    CHECK(ended.at("outcome") == "ended");
    CHECK(ended.at("record").at("status") == "completed");
}

// FR-005: the contract sends no event when an editor closes, so the bridge reads the record.
TEST_CASE("KrateDemoHost_PresentationWaitEditorClosed", "[krate-demo][host][presentation]")
{
    const RedirectedSettings settings;
    HostSessionFixture fx("KrateDemoHost_PresentationWaitEditorClosed");
    fx.loadFixtureCore();
    setApplyDelay(fx, kHold);
    HeadlessEditor editor(fx, settings);

    const std::int64_t operation = startAction(fx, kModePopup, "open");
    startPendingWait(fx, operation);
    editor.close();

    const WrittenLine answer = awaitPendingWait(fx);
    const json& result = answer.message.at("result");
    CHECK(result.at("outcome") == "ended");
    const json& record = result.at("record");
    CHECK(record.at("operationId") == operation);
    CHECK(record.at("status") == "cancelled");
    CHECK(record.at("error").at("code") == "operation_cancelled");
    CHECK(record.at("error").at("reason") == "editor_closed");
}

// "At once": the limit of the waits below is 60 s and the guard of the request 30 s, so an answer did not wait for it.
TEST_CASE("KrateDemoHost_PresentationWaitUnknownAndEnded", "[krate-demo][host][presentation]")
{
    constexpr std::int64_t kNeverGivenOut = 4711;

    const RedirectedSettings settings;
    HostSessionFixture fx("KrateDemoHost_PresentationWaitUnknownAndEnded");
    fx.loadFixtureCore();
    const HeadlessEditor editor(fx, settings);

    // The contract's own error document: apiVersion and error, nothing added.
    const json refused = waitFor(fx, kNeverGivenOut, kLongestWaitMs);
    INFO("the wait on an unknown identifier answered " << refused.dump());
    REQUIRE(refused.at("outcome") == "refused");
    CHECK_FALSE(refused.contains("record"));
    const json& document = refused.at("response");
    CHECK(document.size() == 2U);
    CHECK(document.at("apiVersion").at("major") == 1);
    CHECK(document.at("error").at("code") == "invalid_action_arguments");
    CHECK(document.at("error").at("operationId") == kNeverGivenOut);

    const std::int64_t operation = startAction(fx, kAboutTab, "select");
    const json ended = waitFor(fx, operation, kLongestWaitMs);
    REQUIRE(ended.at("outcome") == "ended");
    REQUIRE(ended.at("record").at("status") == "completed");
    REQUIRE(endEventLines(fx, operation).size() == 1U); // ended before the waits below are sent

    // Both ends of the range are accepted, and answer with the same record.
    for (const std::int64_t timeoutMs : {std::int64_t{1}, kLongestWaitMs}) {
        INFO("timeoutMs " << timeoutMs);
        CHECK(waitFor(fx, operation, timeoutMs) == ended);
    }
    // One outside each end is refused, on the same ended operation.
    for (const std::int64_t timeoutMs : {std::int64_t{0}, kLongestWaitMs + 1}) {
        INFO("timeoutMs " << timeoutMs);
        const HostReply reply = fx.request("presentation.waitForOperation", waitParams(operation, timeoutMs), kGuard);
        const json& error = requireValue(reply.error);
        CHECK(error.at("code") == kRpcInvalidParams);
        CHECK(error.at("data").at("path") == "/params/timeoutMs");
    }
    CHECK(HostTestAccess::pendingCount(fx.app()) == 0U);
}

// R14: identifiers start at 1 again in every plugin instance, so nothing keyed by one may outlive its instance.
TEST_CASE("KrateDemoHost_PresentationWaitAfterStateReset", "[krate-demo][host][presentation]")
{
    const RedirectedSettings settings;
    HostSessionFixture fx("KrateDemoHost_PresentationWaitAfterStateReset");
    fx.loadFixtureCore();
    HeadlessEditor oldEditor(fx, settings);

    const std::int64_t firstOfOld = startAction(fx, kAboutTab, "select");
    const json ended = waitFor(fx, firstOfOld, kLongestWaitMs);
    REQUIRE(ended.at("outcome") == "ended");
    REQUIRE(ended.at("record").at("status") == "completed");

    setApplyDelay(fx, kHold);
    const std::int64_t held = startAction(fx, kAboutTab, "highlight");
    REQUIRE(held != firstOfOld);
    startPendingWait(fx, held);

    // The old view stays attached over the reset on purpose: closing it first would end the operation as editor_closed,
    // and no wait would be left for the detach. The view holds its own reference to the old controller, and a close
    // after that controller's terminate is what KrateDemoFixture_ShutdownResolves covers.
    fx.call("state.reset");

    // Answered before state.reset was (plan §3.1 "Detach"), so nothing is awaited here.
    const std::vector<WrittenLine> answers = answersTo(fx, kRawWaitId);
    REQUIRE(answers.size() == 1U);
    INFO("the held wait answered " << answers.front().message.dump());
    REQUIRE(answers.front().message.contains("error"));
    const json& error = answers.front().message.at("error");
    CHECK(error.at("code") == codeOf(HostErrorName::PresentationTransportFailed));
    CHECK(error.at("data").at("name") == "presentation_transport_failed");
    CHECK(HostTestAccess::pendingCount(fx.app()) == 0U);
    oldEditor.close();

    setApplyDelay(fx, kHold); // the new instance's seam
    const HeadlessEditor newEditor(fx, settings);
    const std::int64_t firstOfNew = startAction(fx, kAboutTab, "select");
    REQUIRE(firstOfNew == firstOfOld); // else the case proves nothing
    checkUnfinished(fx, firstOfNew);
    CHECK(answersTo(fx, kRawWaitId).size() == 1U); // the old wait was not answered twice
}

// FR-006: a reset cancels what is unfinished first. That is the only use of cancellation.
TEST_CASE("KrateDemoHost_PresentationResetCancelsUnfinished", "[krate-demo][host][presentation]")
{
    HostSessionFixture fx("KrateDemoHost_PresentationResetCancelsUnfinished");

    SECTION("one unfinished operation: one cancel, before the reset")
    {
        const TestDoublePresentation& plugin = loadScriptedDouble(fx, completedRecord());
        REQUIRE(startAction(fx, kModePopup, "open") == kScriptedOperation);
        REQUIRE(plugin.callCount("cancel_operation") == 0U);
        resetPresentation(fx);

        CHECK(plugin.callCount("cancel_operation") == 1U);
        CHECK(plugin.callCount("reset_presentation_state") == 1U);
        const std::vector<TestDoublePresentation::Call> calls = plugin.calls();
        const auto positionOf = [&calls](std::string_view operation) {
            const auto found = std::find_if(calls.begin(), calls.end(), [operation](const auto& call) {
                return call.operation == operation;
            });
            return std::distance(calls.begin(), found);
        };
        CHECK(positionOf("cancel_operation") < positionOf("reset_presentation_state"));
        CHECK(plugin.errors().empty());
    }

    SECTION("nothing unfinished: no cancel")
    {
        TestDoublePresentation& plugin = loadScriptedDouble(fx, completedRecord());
        resetPresentation(fx); // no operation was ever started
        CHECK(plugin.callCount("reset_presentation_state") == 1U);
        CHECK(plugin.callCount("cancel_operation") == 0U);

        REQUIRE(startAction(fx, kModePopup, "open") == kScriptedOperation);
        const std::string endEvent = json{{"type", "action_completed"},
                                          {"sequence", 1}, // the double writes the real one
                                          {"operationId", kScriptedOperation},
                                          {"status", "completed"}}
                                         .dump();
        runOnUi(fx, [&plugin, &endEvent] { plugin.sendEvent(endEvent); });
        resetPresentation(fx); // the one started has ended
        CHECK(plugin.callCount("reset_presentation_state") == 2U);
        CHECK(plugin.callCount("cancel_operation") == 0U);
        CHECK(plugin.errors().empty());
    }

    SECTION("a closing editor: no cancel")
    {
        const TestDoublePresentation& plugin = loadScriptedDouble(fx, editorClosedRecord());
        REQUIRE(startAction(fx, kModePopup, "open") == kScriptedOperation);
        const std::size_t statusCallsBefore = plugin.callCount("get_operation_status");

        // The double has no editor view; a plain SDK view goes through the call every close passes (FR-005).
        PluginUiCalls* ui = HostTestAccess::uiCalls(fx.app());
        REQUIRE(ui != nullptr);
        runOnUi(fx, [ui] {
            const Steinberg::IPtr<Steinberg::CPluginView> view = Steinberg::owned(new Steinberg::CPluginView());
            (void)ui->removed(view);
        });

        // The bridge saw the close: it read the record of the unfinished operation, and cancelled nothing.
        CHECK(plugin.callCount("get_operation_status") > statusCallsBefore);
        CHECK(plugin.callCount("cancel_operation") == 0U);
        const json ended = waitFor(fx, kScriptedOperation, kLongestWaitMs);
        CHECK(ended.at("outcome") == "ended");
        CHECK(ended.at("record").at("status") == "cancelled");
        CHECK(plugin.callCount("cancel_operation") == 0U);
        CHECK(plugin.errors().empty());
    }
}

} // namespace Krate::DemoHost::Test
