// Krate Demo fixture tests: the shipped VST3 transport end to end (specs/krate-demo-phase3 tasks.md T071; plan §7.1
// rows KrateDemoFixture_SinkReentryRejected and KrateDemoFixture_EndToEndThroughTransport; FR-089, FR-056, FR-052,
// FR-048). The eight transport checks are in fixture_transport_checks_test.cpp (tasks.md "Case files").

#include "fixture_test_optional.h"
#include "fixture_test_support.h"

#include "presentation/presentation_wire_codec.h"
#include "presentation/vst3/presentation_host_adapter.h"

#include "pluginterfaces/vst/ivsteditcontroller.h"

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace Krate::DemoFixture::Test {

namespace {

namespace Wire = Presentation::Wire;

constexpr std::chrono::seconds kHangGuard{10};   // a hang guard, not a timing bar

// ------------------------------------------------------------------------------
// Hang guard
// ------------------------------------------------------------------------------

// The guarded region runs on the UI thread (a drain) or joins a request thread, so a deadlock cannot be failed from
// inside the case. A watchdog thread ends the process with a failing exit code when the region does not finish within
// 10 s; the shard is then red with the reason on stderr.
class HangGuard {
public:
    explicit HangGuard(std::string what) : what_(std::move(what)), watchdog_([this] { watch(); }) {}
    ~HangGuard() {
        {
            const std::scoped_lock lock(mutex_);
            done_ = true;
        }
        wake_.notify_all();
        watchdog_.join();
    }
    HangGuard(const HangGuard&) = delete;
    HangGuard& operator=(const HangGuard&) = delete;
    HangGuard(HangGuard&&) = delete;
    HangGuard& operator=(HangGuard&&) = delete;

private:
    // noexcept: the watchdog thread's body; a watchdog that cannot wait stops the run instead of std::terminate.
    void watch() noexcept {
        try {
            std::unique_lock lock(mutex_);
            if (wake_.wait_for(lock, kHangGuard, [this] { return done_; }))
                return;
            std::cout.flush();
            std::cerr << "HANG GUARD: " << what_ << " did not finish within 10 s\n";
            std::cerr.flush();
        } catch (...) {
            std::fputs("HANG GUARD: the watchdog failed\n", stderr);
        }
        std::_Exit(EXIT_FAILURE);
    }

    std::string what_;
    std::mutex mutex_;
    std::condition_variable wake_;
    bool done_ = false;
    std::thread watchdog_;   // last: started after every member it reads
};

// ------------------------------------------------------------------------------
// Requests and documents
// ------------------------------------------------------------------------------

Presentation::ActionRequest actionRequest(std::string elementId, Presentation::ActionType action) {
    Presentation::ActionRequest request;
    request.elementId = std::move(elementId);
    request.action = action;
    return request;
}

// Runs one call on a new thread (never the UI thread) and returns its result.
template <class Call>
std::invoke_result_t<const Call&> onRequestThread(const Call& call) {
    std::invoke_result_t<const Call&> result{};
    std::thread request([&result, &call] { result = call(); });
    request.join();
    return result;
}

nlohmann::json parseDocument(const std::string& document) {
    return nlohmann::json::parse(document, nullptr, false);
}

// ------------------------------------------------------------------------------
// FR-089: what the sink saw and called, on the delivering thread
// ------------------------------------------------------------------------------

struct SinkCalls {
    Presentation::OperationId outerId = 0;   // the operation whose terminal event triggers the calls
    bool ran = false;
    bool threw = false;
    std::thread::id thread;
    FixtureTransportReply stateBefore;
    FixtureTransportReply rejected;
    FixtureTransportReply stateAfter;
    FixtureTransportReply status;
};

bool isTerminalEventOf(std::string_view document, Presentation::OperationId operationId) {
    const Wire::Decoded<Presentation::PresentationEvent> decoded = Wire::decodePresentationEvent(document);
    if (!decoded.value)
        return false;
    const Presentation::PresentationEvent& event = *decoded.value;
    const bool terminal = event.type == Presentation::EventType::ActionCompleted ||
                          event.type == Presentation::EventType::ActionFailed;
    return terminal && event.operationId == operationId;
}

// A normal query answer: decodes as its response, carries a result and no error, never names reentrant_call.
template <class Response>
Response requireNormalQueryAnswer(const FixtureTransportReply& reply,
                                                 Wire::Decoded<Response> (*decode)(std::string_view) noexcept) {
    INFO("document: " << reply.document);
    REQUIRE(reply.result == Steinberg::kResultOk);
    REQUIRE(reply.document.find("reentrant_call") == std::string::npos);
    Wire::Decoded<Response> decoded = decode(reply.document);
    Response& response = requireValue(decoded.value);
    REQUIRE(response.result.has_value());
    REQUIRE_FALSE(response.error.has_value());
    return std::move(response);
}

// ------------------------------------------------------------------------------
// FR-056: the eight steps
// ------------------------------------------------------------------------------

struct EndToEndStep {
    const char* elementId = nullptr;
    Presentation::ActionType action = Presentation::ActionType::Select;
    bool (*applied)(const Presentation::ElementState&) = nullptr;   // the step's change, read back from the plugin
};

bool isSelected(const Presentation::ElementState& state) {
    return state.selected.value_or(false);
}
bool isOpen(const Presentation::ElementState& state) {
    return state.open.value_or(false);
}
bool isClosed(const Presentation::ElementState& state) {
    return state.open.has_value() && !*state.open;
}
bool isHighlighted(const Presentation::ElementState& state) {
    return state.highlighted.has_value();
}
bool isNotHighlighted(const Presentation::ElementState& state) {
    return !state.highlighted.has_value();
}
bool isTooltipShown(const Presentation::ElementState& state) {
    return state.tooltipVisible.value_or(false);
}
bool isTooltipHidden(const Presentation::ElementState& state) {
    return state.tooltipVisible.has_value() && !*state.tooltipVisible;
}

using Action = Presentation::ActionType;

// main.controls_tab is the default page; the popup, highlight and tooltip steps run while it is shown (FR-037).
constexpr EndToEndStep kEndToEndSteps[] = {
    {.elementId = "main.about_tab", .action = Action::Select, .applied = isSelected},
    {.elementId = "main.controls_tab", .action = Action::Select, .applied = isSelected},
    {.elementId = "controls.mode_popup", .action = Action::Open, .applied = isOpen},
    {.elementId = "controls.mode_popup", .action = Action::Close, .applied = isClosed},
    {.elementId = "controls.gain_control", .action = Action::Highlight, .applied = isHighlighted},
    {.elementId = "controls.gain_control", .action = Action::ClearHighlight, .applied = isNotHighlighted},
    {.elementId = "controls.gain_control.tooltip", .action = Action::ShowTooltip, .applied = isTooltipShown},
    {.elementId = "controls.gain_control.tooltip", .action = Action::HideTooltip, .applied = isTooltipHidden},
};

struct ReceivedEvent {
    std::string document;
    std::thread::id thread;
};

} // namespace

TEST_CASE("KrateDemoFixture_SinkReentryRejected", "[krate-demo][fixture][transport]") {
    FixtureDs7DeltaGuard guard;
    SinkCalls sink;   // before the session: outlives every event the session can deliver
    FixtureSession session;
    FixtureController& controller = session.controller();
    const std::thread::id uiThread = std::this_thread::get_id();
    REQUIRE(FixtureTestAccess::uiThread(controller) == uiThread);
    session.openEditor();

    // The shipped event route is the one under test (plan §3.2): the session's receiver on IPresentationTransport.
    FixtureRecordingReceiver& receiver = session.receiver();
    REQUIRE(controller.setPresentationEventReceiver(static_cast<Presentation::IPresentationEventReceiver*>(
                &receiver)) == Steinberg::kResultOk);

    // From inside onPresentationEventDocument, on the UI thread. No assertion here: the adapter's event bridge is
    // noexcept, so everything is recorded and checked after the drain.
    receiver.onEvent = [&sink, &session](std::string_view document) {
        if (sink.ran || sink.outerId == 0 || !isTerminalEventOf(document, sink.outerId))
            return;
        sink.ran = true;
        sink.thread = std::this_thread::get_id();
        try {
            const std::string stateQuery = Wire::encodePresentationRequest(Presentation::StateQuery{});
            sink.stateBefore = session.call("get_presentation_state", stateQuery);
            sink.rejected = session.call(
                "perform_presentation_action",
                Wire::encodePresentationRequest(actionRequest("main.controls_tab", Presentation::ActionType::Select)));
            sink.stateAfter = session.call("get_presentation_state", stateQuery);
            sink.status = session.call("get_operation_status", Wire::encodeOperationIdRequest(sink.outerId));
        } catch (...) {
            sink.threw = true;
        }
    };

    {
        const HangGuard hang("SinkReentryRejected: the outer select, its drain and the calls from inside the sink");
        const Presentation::ActionResponse outer =
            session.perform(actionRequest("main.about_tab", Presentation::ActionType::Select));
        REQUIRE_FALSE(outer.error.has_value());
        REQUIRE(outer.operationId != 0u);
        sink.outerId = outer.operationId;
        session.drain();   // applies the select and delivers its events; the sink runs inside
        session.drain();   // a rejected call that had been queued anyway would be applied here
    }
    receiver.onEvent = nullptr;

    REQUIRE_FALSE(sink.threw);
    REQUIRE(sink.ran);
    REQUIRE(sink.thread == uiThread);

    // The mutating call: the contract error document (errorResponseV1), action_execution_failed / reentrant_call.
    {
        INFO("rejected: " << sink.rejected.document);
        REQUIRE(sink.rejected.result == Steinberg::kResultOk);
        const nlohmann::json rejected = parseDocument(sink.rejected.document);
        REQUIRE_FALSE(rejected.is_discarded());
        REQUIRE(rejected.is_object());
        REQUIRE(rejected.size() == 2u);   // apiVersion and error only: no operationId, no status
        REQUIRE(rejected.contains("apiVersion"));
        REQUIRE(rejected["apiVersion"].value("major", -1) == static_cast<int>(Presentation::kApiVersion.major));
        REQUIRE(rejected.contains("error"));
        REQUIRE(rejected["error"].is_object());
        REQUIRE(rejected["error"].value("code", "") ==
                Presentation::toWireName(Presentation::ErrorCode::ActionExecutionFailed));
        REQUIRE(rejected["error"].value("reason", "") == "reentrant_call");
    }

    // The queries from inside the sink answer normally, from the snapshot, and the state did not change.
    const Presentation::StateResponse before =
        requireNormalQueryAnswer(sink.stateBefore, &Wire::decodeStateResponse);
    const Presentation::StateResponse after =
        requireNormalQueryAnswer(sink.stateAfter, &Wire::decodeStateResponse);
    const nlohmann::json stateBefore = parseDocument(sink.stateBefore.document);
    const nlohmann::json stateAfter = parseDocument(sink.stateAfter.document);
    // The wire response has no "result" key (get-presentation-state.schema.json:20: apiVersion, schemaRevision,
    // schemaGeneration, state); the whole document is compared.
    REQUIRE(stateBefore.contains("state"));
    REQUIRE(stateBefore == stateAfter);
    REQUIRE(requireValue(after.result).state.selectedTab == std::optional<std::string>{"main.about_tab"});

    const Presentation::OperationStatusResponse status =
        requireNormalQueryAnswer(sink.status, &Wire::decodeOperationStatusResponse);
    const auto& statusResult = requireValue(status.result);
    REQUIRE(statusResult.operationId == sink.outerId);
    REQUIRE(statusResult.status == Presentation::OperationStatus::Completed);

    // Nothing was queued by the rejected call: no operation pending, the about page still selected.
    const Presentation::LifecycleResponse lifecycle = session.lifecycle();
    REQUIRE(requireValue(lifecycle.result).nonTerminalOperations == 0);
    const Presentation::StateResponse state = session.state();
    const auto& stateResult = requireValue(state.result);
    REQUIRE(stateResult.state.selectedTab == std::optional<std::string>{"main.about_tab"});
    REQUIRE(requireValue(before.result).state.selectedTab == stateResult.state.selectedTab);

    requireStateEqualsViews(session);
    guard.requireClean();
}

TEST_CASE("KrateDemoFixture_EndToEndThroughTransport", "[krate-demo][fixture][transport]") {
    using Adapter = Presentation::PresentationHostAdapter;

    FixtureDs7DeltaGuard guard;
    FixtureSession session;
    FixtureController& controller = session.controller();
    const std::thread::id uiThread = std::this_thread::get_id();
    REQUIRE(FixtureTestAccess::uiThread(controller) == uiThread);
    session.openEditor();

    std::vector<ReceivedEvent> events;   // before the adapter: its destructor clears the receiver first
    Adapter adapter(static_cast<Steinberg::Vst::IEditController*>(&controller));
    REQUIRE(adapter.supported());
    REQUIRE(adapter.setEventCallback([&events](std::string_view document) {
        events.push_back({.document = std::string(document), .thread = std::this_thread::get_id()});
    }) == Steinberg::kResultOk);

    for (const EndToEndStep& step : kEndToEndSteps) {
        const std::string_view actionName = Presentation::toWireName(step.action);
        INFO("step: " << actionName << " on " << step.elementId);
        const HangGuard hang(std::string("EndToEndThroughTransport: ") + std::string(actionName) + " on " +
                             step.elementId);

        // The request, from a non-UI thread.
        const Presentation::ActionRequest request = actionRequest(step.elementId, step.action);
        const Adapter::HostResult<Presentation::ActionResponse> reply =
            onRequestThread([&adapter, &request] { return adapter.performPresentationAction(request); });
        REQUIRE_FALSE(reply.failure.has_value());
        REQUIRE(reply.transportResult == Steinberg::kResultOk);
        const Presentation::ActionResponse& response = requireValue(reply.response);
        REQUIRE_FALSE(response.error.has_value());
        REQUIRE((response.status == Presentation::OperationStatus::Accepted ||
                 response.status == Presentation::OperationStatus::Pending));
        const Presentation::OperationId operationId = response.operationId;
        REQUIRE(operationId != 0u);

        // The UI thread applies it.
        events.clear();
        session.drain();
        requireStateEqualsViews(session);

        // Completed, its terminal event on the UI thread, and the change read back, each query from a non-UI thread.
        const Adapter::HostResult<Presentation::OperationStatusResponse> status =
            onRequestThread([&adapter, operationId] { return adapter.getOperationStatus(operationId); });
        REQUIRE_FALSE(status.failure.has_value());
        REQUIRE(requireValue(requireValue(status.response).result).status == Presentation::OperationStatus::Completed);

        int terminalEvents = 0;
        for (const ReceivedEvent& event : events) {
            REQUIRE(event.thread == uiThread);
            if (isTerminalEventOf(event.document, operationId))
                ++terminalEvents;
        }
        REQUIRE(terminalEvents == 1);

        Presentation::StateQuery query;
        query.elementIds = std::vector<std::string>{step.elementId};
        const Adapter::HostResult<Presentation::StateResponse> state =
            onRequestThread([&adapter, &query] { return adapter.getPresentationState(query); });
        REQUIRE_FALSE(state.failure.has_value());
        const std::vector<Presentation::ElementStateEntry>& elements =
            requireValue(requireValue(state.response).result).state.elements;
        REQUIRE(elements.size() == 1u);
        REQUIRE(elements.front().elementId == step.elementId);
        REQUIRE(step.applied(elements.front().state));
    }

    guard.requireClean();
}

} // namespace Krate::DemoFixture::Test
