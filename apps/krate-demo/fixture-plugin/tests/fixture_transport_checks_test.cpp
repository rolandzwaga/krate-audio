// Krate Demo fixture tests: the eight FR-014 transport checks on the shipped transport (specs/krate-demo-phase3
// tasks.md T100; plan §3.5 "Port of candidate (a)", "Per-call fields"; FR-013, FR-014, FR-017 fixture half, SC-013).
// The evaluation's candidate (a) case (T031), renamed and ported: the plugin side is FixtureController's
// IPresentationTransport over the controller adapter and the provider, the host side PresentationHostAdapter. Each
// SECTION is one check and prints one P3-01-ROW line; T100 wrote them into
// specs/krate-demo/probes/records/P3-01/rows.jsonl.

#include "fixture_test_optional.h"
#include "fixture_test_support.h"
#include "fixture_test_thread.h"

#include "presentation/vst3/presentation_host_adapter.h"

#include "public.sdk/source/vst/hosting/connectionproxy.h"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstmessage.h"

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <future>
#include <iostream>
#include <latch>
#include <memory>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace Krate::DemoFixture::Test {

namespace {

using Steinberg::IPtr;
using Steinberg::tresult;
using Steinberg::uint32;
using HostAdapter = Presentation::PresentationHostAdapter;
template <typename R>
using HostResult = HostAdapter::HostResult<R>;

constexpr Presentation::VersionRange kOfferedRange{.min = {.major = 0, .minor = 0}, .max = {.major = 9, .minor = 9}};
constexpr std::string_view kAboutTab = "main.about_tab";
constexpr std::string_view kControlsTab = "main.controls_tab";
constexpr std::chrono::seconds kHangGuard{10};   // FR-014 item 5: a hang guard, not a timing bar

// ------------------------------------------------------------------------------
// Requests, outcomes, rows
// ------------------------------------------------------------------------------

Presentation::ActionRequest selectRequest(std::string_view tab) {
    Presentation::ActionRequest request;
    request.elementId = std::string(tab);
    request.action = Presentation::ActionType::Select;
    return request;
}

std::string_view operationName(Presentation::PresentationOperation operation) {
    return Presentation::toWireName(operation);
}

// A contract response came back: the transport answered kResultOk and the document decoded (with its apiVersion).
template <typename R>
bool answered(const HostResult<R>& call) {
    return call.transportResult == Steinberg::kResultOk && call.response.has_value();
}

std::string_view failureName(HostAdapter::HostCallError failure) {
    switch (failure) {
    case HostAdapter::HostCallError::NotSupported:
        return "not_supported";
    case HostAdapter::HostCallError::TransportFailed:
        return "transport_failed";
    case HostAdapter::HostCallError::MalformedResponse:
        return "malformed_response";
    }
    return "unknown";
}

// The transport result, then why no response exists, if none does.
template <typename R>
std::string outcome(const HostResult<R>& call) {
    std::string text = std::to_string(call.transportResult);
    if (call.failure)
        text += " " + std::string(failureName(*call.failure));
    return text;
}

std::string versionText(const Presentation::ApiVersion& version) {
    return std::to_string(version.major) + "." + std::to_string(version.minor);
}

std::string errorText(const std::optional<Presentation::PresentationError>& error) {
    if (!error)
        return {};
    std::string text = " error=" + std::string(Presentation::toWireName(error->code));
    if (error->reason)
        text += "/" + *error->reason;
    return text;
}

// The operation id of an accepted or pending mutating call, or 0.
std::uint64_t acceptedOperationId(const HostResult<Presentation::ActionResponse>& call) {
    if (!answered(call))
        return 0;
    const Presentation::OperationStatus status = requireValue(call.response).status;
    if (status != Presentation::OperationStatus::Accepted && status != Presentation::OperationStatus::Pending)
        return 0;
    return requireValue(call.response).operationId;
}

std::string describeAction(const HostResult<Presentation::ActionResponse>& call) {
    std::string text = outcome(call);
    if (call.response) {
        text += " apiVersion=" + versionText(call.response->apiVersion) + " status=" +
                std::string(Presentation::toWireName(call.response->status)) +
                " operationId=" + std::to_string(call.response->operationId) + errorText(call.response->error);
    }
    return text;
}

std::string describeLifecycle(const HostResult<Presentation::LifecycleResponse>& call) {
    std::string text = outcome(call);
    if (call.response) {
        text += " apiVersion=" + versionText(call.response->apiVersion);
        if (const auto& status = call.response->result) {
            text += std::string(" editorExists=") + (status->editorExists ? "true" : "false") +
                    " editorVisible=" + (status->editorVisible ? "true" : "false") +
                    " nonTerminalOperations=" + std::to_string(status->nonTerminalOperations);
        }
        text += errorText(call.response->error);
    }
    return text;
}

// plan §3.5 "Per-call fields": one class per thread that a transport call of the row arrived on, in order of first
// arrival, from the controller's counting seam.
std::vector<std::string> takeArrivalThreads(FixtureController& controller, std::thread::id uiThread,
                                            std::thread::id requestThread = {}) {
    std::vector<std::string> classes;
    for (const std::thread::id id : FixtureTestAccess::takeCallThreads(controller)) {
        std::string name = "other";
        if (id == uiThread)
            name = "ui";
        else if (requestThread != std::thread::id{} && id == requestThread)
            name = "request";
        if (std::find(classes.begin(), classes.end(), name) == classes.end())
            classes.push_back(std::move(name));
    }
    return classes;
}

void printRow(int check, bool pass, const std::string& measured, const std::vector<std::string>& arrivalThreads) {
    nlohmann::ordered_json row;
    row["candidate"] = "a";
    row["check"] = check;
    row["pass"] = pass;
    row["measured"] = measured;
    row["arrivalThread"] = arrivalThreads;
    std::cout << "P3-01-ROW " << row.dump() << '\n';
}

template <class I>
IPtr<I> queryOwned(Steinberg::FUnknown* object) {
    void* raw = nullptr;
    if (object == nullptr || object->queryInterface(I::iid, &raw) != Steinberg::kResultOk || raw == nullptr)
        return nullptr;
    return Steinberg::owned(static_cast<I*>(raw));
}

Steinberg::Vst::IEditController* hostPointer(FixtureController& controller) {
    return static_cast<Steinberg::Vst::IEditController*>(&controller);
}

// Checks 1 and 2 on a host pointer (check 8 repeats them behind the connection proxies).
struct DiscoveryResult {
    bool pass = false;
    std::string measured;
};

DiscoveryResult discoverAndCountReferences(FixtureController& controller) {
    controller.addRef();
    const uint32 countBefore = controller.release();   // the count the host sees before its first queryInterface

    void* raw = nullptr;
    const tresult result = hostPointer(controller)->queryInterface(Presentation::IPresentationTransport::iid, &raw);
    auto* transport = static_cast<Presentation::IPresentationTransport*>(raw);
    const uint32 countAfterRelease = transport != nullptr ? transport->release() : 0;   // the host's last release

    const bool supported = HostAdapter(hostPointer(controller)).supported();

    DiscoveryResult discovery;
    discovery.pass =
        result == Steinberg::kResultOk && transport != nullptr && countAfterRelease == countBefore && supported;
    std::ostringstream text;
    text << "queryInterface(IEditController, IPresentationTransport::iid)=" << result
         << " pointer=" << (transport != nullptr ? "non-null" : "null") << " refcount before=" << countBefore
         << " after host release=" << countAfterRelease
         << "; PresentationHostAdapter supported=" << (supported ? "true" : "false");
    discovery.measured = text.str();
    return discovery;
}

DiscoveryResult negotiate(FixtureController& controller) {
    HostAdapter adapter(hostPointer(controller));
    const HostResult<Presentation::NegotiateResponse> call = adapter.negotiatePresentationVersion(kOfferedRange);

    DiscoveryResult discovery;
    std::string text = std::string(operationName(Presentation::PresentationOperation::NegotiatePresentationVersion)) +
                       "=" + outcome(call);
    if (call.response) {
        text += " apiVersion=" + versionText(call.response->apiVersion);
        if (call.response->result)
            text += " agreedVersion=" + versionText(*call.response->result);
        text += errorText(call.response->error);
        discovery.pass = answered(call) && call.response->apiVersion.major == Presentation::kApiVersion.major &&
                         call.response->result.has_value() &&
                         call.response->result->major == Presentation::kApiVersion.major;
    }
    discovery.measured = text + " (kApiVersion=" + versionText(Presentation::kApiVersion) + ")";
    return discovery;
}

// Shared with the request thread of check 5, so a thread left behind by the hang guard never touches a dead frame.
struct OffThreadCalls {
    std::latch released{1};
    std::promise<void> returned;
    HostResult<Presentation::ActionResponse> perform;
    HostResult<Presentation::StateResponse> query;
    bool latchHeldOnReturn = false;
};

// The event documents the host adapter's callback received, each with the thread that delivered it.
struct DeliveredEvents {
    std::mutex mutex;
    std::vector<std::pair<std::string, std::thread::id>> events;
};

// plan §7.1 column DS7: a run whose check applies no view change ends with one applied select, so the default-mode bar
// of FixtureDs7DeltaGuard is never vacuous. Selects the tab the views do not show, then drains it to completion.
void applyOneSelect(FixtureSession& session) {
    session.openEditor();
    const FixtureViewState views = FixtureTestAccess::views(session.controller());
    const std::string_view target = views.selectedTab == kAboutTab ? kControlsTab : kAboutTab;
    const Presentation::ActionResponse response = session.perform(selectRequest(target));
    REQUIRE(response.status == Presentation::OperationStatus::Accepted);
    const Presentation::OperationRecord record = session.waitTerminal(response.operationId);
    REQUIRE(record.status == Presentation::OperationStatus::Completed);
}

} // namespace

TEST_CASE("KrateDemoFixture_TransportChecks", "[krate-demo][fixture][transport]") {
    FixtureDs7DeltaGuard guard;   // default mode: check 5's select, and every run's closing select, are applied
    FixtureSession session;
    FixtureController& controller = session.controller();
    Steinberg::Vst::IEditController* host = hostPointer(controller);
    const std::thread::id uiThread = std::this_thread::get_id();
    REQUIRE(FixtureTestAccess::uiThread(controller) == uiThread);
    static_cast<void>(FixtureTestAccess::takeCallThreads(controller));   // drops the session's receiver registration

    SECTION("check 1: discovery through queryInterface on the IEditController") {
        const DiscoveryResult discovery = discoverAndCountReferences(controller);
        printRow(1, discovery.pass, discovery.measured, takeArrivalThreads(controller, uiThread));
        REQUIRE(discovery.pass);
    }

    SECTION("check 2: API version read") {
        const DiscoveryResult discovery = negotiate(controller);
        printRow(2, discovery.pass, discovery.measured, takeArrivalThreads(controller, uiThread));
        REQUIRE(discovery.pass);
    }

    SECTION("check 3: a plain EditControllerEx1 answers kNoInterface") {
        const IPtr<Steinberg::Vst::EditControllerEx1> plain = Steinberg::owned(new Steinberg::Vst::EditControllerEx1());
        auto* plainHost = static_cast<Steinberg::Vst::IEditController*>(plain.get());
        void* raw = nullptr;
        const tresult result = plainHost->queryInterface(Presentation::IPresentationTransport::iid, &raw);
        const bool supported = HostAdapter(plainHost).supported();
        const bool pass = result == Steinberg::kNoInterface && raw == nullptr && !supported;
        printRow(3, pass,
                 "queryInterface(plain EditControllerEx1, IPresentationTransport::iid)=" + std::to_string(result) +
                     " pointer=" + (raw != nullptr ? "non-null" : "null") +
                     "; PresentationHostAdapter supported=" + (supported ? "true" : "false"),
                 takeArrivalThreads(controller, uiThread));
        REQUIRE(result == Steinberg::kNoInterface);
        REQUIRE(raw == nullptr);
        REQUIRE_FALSE(supported);
    }

    SECTION("check 4: the six editor-independent operations with no editor") {
        REQUIRE_FALSE(session.editorOpen());
        HostAdapter adapter(host);
        REQUIRE(adapter.supported());

        bool pass = true;
        std::string measured;
        const auto note = [&pass, &measured](Presentation::PresentationOperation operation, const auto& call) {
            const bool ok = answered(call);
            pass = pass && ok;
            measured += std::string(measured.empty() ? "" : "; ") + std::string(operationName(operation)) + "=" +
                        outcome(call) + (ok ? " apiVersion " + versionText(call.response->apiVersion) : "");
            CHECK(ok);
        };
        using Op = Presentation::PresentationOperation;
        note(Op::NegotiatePresentationVersion, adapter.negotiatePresentationVersion(kOfferedRange));
        note(Op::GetPresentationCapabilities, adapter.getPresentationCapabilities());
        note(Op::GetLifecycleStatus, adapter.getLifecycleStatus());
        note(Op::GetPresentationSchema, adapter.getPresentationSchema());
        note(Op::GetOperationStatus, adapter.getOperationStatus(1));
        note(Op::CancelOperation, adapter.cancelOperation(1));
        printRow(4, pass, measured, takeArrivalThreads(controller, uiThread));
        REQUIRE(pass);
    }

    SECTION("check 5: a call off the UI thread returns while the UI thread is held") {
        session.openEditor();
        const auto adapter = std::make_shared<HostAdapter>(host);
        REQUIRE(adapter->supported());
        static_cast<void>(FixtureTestAccess::takeCallThreads(controller));   // only this row's calls from here

        auto calls = std::make_shared<OffThreadCalls>();
        std::future<void> returned = calls->returned.get_future();
        std::thread request([calls, adapter] {
            try {
                calls->perform = adapter->performPresentationAction(selectRequest(kAboutTab));
                calls->query = adapter->getPresentationState(Presentation::StateQuery{});
                calls->latchHeldOnReturn = !calls->released.try_wait();
                calls->returned.set_value();
            } catch (...) {
                passExceptionTo(calls->returned);
            }
            calls->released.count_down();   // after a throw too: the UI thread waits on it below
        });
        const std::thread::id requestThread = request.get_id();

        // The UI thread is held from here until the request thread releases the latch: no drain can run.
        if (returned.wait_for(kHangGuard) != std::future_status::ready) {
            request.detach();   // it holds its own references (calls, adapter)
            printRow(5, false, "no return within the 10 s hang guard", {});
            FAIL("check 5: the off-thread call did not return within the 10 s hang guard");
        }
        calls->released.wait();
        request.join();
        returned.get();   // rethrows what the request thread threw

        const std::uint64_t operationId = acceptedOperationId(calls->perform);
        const bool queryAnswered = answered(calls->query) && requireValue(calls->query.response).result.has_value();
        std::string queryText = outcome(calls->query);
        if (calls->query.response) {
            queryText += " apiVersion=" + versionText(calls->query.response->apiVersion);
            if (const auto& report = calls->query.response->result) {
                queryText += " selectedTab=" + report->state.selectedTab.value_or("none") +
                             " elements=" + std::to_string(report->state.elements.size());
            }
            queryText += errorText(calls->query.response->error);
        }
        const bool pass = operationId != 0 && queryAnswered && calls->latchHeldOnReturn;
        printRow(5, pass,
                 "perform_presentation_action(select main.about_tab)=" + describeAction(calls->perform) +
                     "; get_presentation_state=" + queryText + "; returned while the latch was held=" +
                     (calls->latchHeldOnReturn ? "yes" : "no"),
                 takeArrivalThreads(controller, uiThread, requestThread));
        REQUIRE(operationId != 0u);
        REQUIRE(queryAnswered);
        REQUIRE(calls->latchHeldOnReturn);

        // The UI thread applies the select now, after the latch.
        const Presentation::OperationRecord record = session.waitTerminal(operationId);
        REQUIRE(record.status == Presentation::OperationStatus::Completed);
    }

    SECTION("check 6: events reach the host's receiver on the UI thread after the drain") {
        session.openEditor();
        HostAdapter adapter(host);
        REQUIRE(adapter.supported());
        auto delivered = std::make_shared<DeliveredEvents>();
        const tresult registered = adapter.setEventCallback([delivered](std::string_view document) {
            const std::scoped_lock lock(delivered->mutex);
            delivered->events.emplace_back(std::string(document), std::this_thread::get_id());
        });

        const HostResult<Presentation::ActionResponse> perform =
            adapter.performPresentationAction(selectRequest(kAboutTab));
        const std::uint64_t operationId = acceptedOperationId(perform);
        std::size_t eventsBeforeDrain = 0;
        {
            const std::scoped_lock lock(delivered->mutex);
            eventsBeforeDrain = delivered->events.size();
        }
        session.drain();

        bool completedOnUi = false;
        std::string seen;
        {
            const std::scoped_lock lock(delivered->mutex);
            for (const auto& [document, thread] : delivered->events) {
                const nlohmann::json event = nlohmann::json::parse(document, nullptr, false);
                const bool onUi = thread == uiThread;
                seen += (seen.empty() ? "" : " ") + document + (onUi ? "@ui" : "@other");
                if (!event.is_discarded() && event.is_object() && event.value("type", "") == "action_completed" &&
                    event.contains("operationId") && event["operationId"].is_number_unsigned() &&
                    event["operationId"].get<std::uint64_t>() == operationId && onUi)
                    completedOnUi = true;
            }
        }
        const bool pass =
            registered == Steinberg::kResultOk && operationId != 0 && eventsBeforeDrain == 0 && completedOnUi;
        printRow(6, pass,
                 "setEventCallback (setPresentationEventReceiver)=" + std::to_string(registered) +
                     "; perform=" + describeAction(perform) + "; events before drain=" +
                     std::to_string(eventsBeforeDrain) + "; after drain: " + (seen.empty() ? "none" : seen),
                 takeArrivalThreads(controller, uiThread));
        REQUIRE(registered == Steinberg::kResultOk);
        REQUIRE(operationId != 0u);
        REQUIRE(eventsBeforeDrain == 0u);
        REQUIRE(completedOnUi);
    }

    SECTION("check 7: editor destroyed with an operation queued, then recreated") {
        session.openEditor();
        HostAdapter adapter(host);
        REQUIRE(adapter.supported());

        const HostResult<Presentation::ActionResponse> queued =
            adapter.performPresentationAction(selectRequest(kAboutTab));
        const std::uint64_t firstId = acceptedOperationId(queued);
        session.closeEditor();   // the operation is still queued: no drain ran

        const HostResult<Presentation::LifecycleResponse> closed = adapter.getLifecycleStatus();
        session.openEditor();
        const HostResult<Presentation::LifecycleResponse> reopened = adapter.getLifecycleStatus();
        const HostResult<Presentation::ActionResponse> again =
            adapter.performPresentationAction(selectRequest(kControlsTab));
        const std::uint64_t secondId = acceptedOperationId(again);

        const bool closedAnswered =
            answered(closed) && requireValue(closed.response).result.has_value() && !requireValue(requireValue(closed.response).result).editorExists;
        const bool reopenedOpen =
            answered(reopened) && requireValue(reopened.response).result.has_value() && requireValue(requireValue(reopened.response).result).editorExists;
        const bool pass = firstId != 0 && closedAnswered && reopenedOpen && secondId > firstId;
        printRow(7, pass,
                 "queued select id=" + std::to_string(firstId) + "; after close get_lifecycle_status=" +
                     describeLifecycle(closed) + "; after reopen get_lifecycle_status=" + describeLifecycle(reopened) +
                     "; select again=" + describeAction(again),
                 takeArrivalThreads(controller, uiThread));
        REQUIRE(firstId != 0u);
        REQUIRE(closedAnswered);
        REQUIRE(reopenedOpen);
        REQUIRE(secondId > firstId);
        session.drain();
    }

    SECTION("check 8: checks 1 and 2 behind the SDK's PlugProvider connection proxies") {
        // plugprovider.cpp:226-237: one ConnectionProxy per side, component -> controller, then controller -> component.
        const IPtr<Steinberg::Vst::IConnectionPoint> componentPoint = queryOwned<Steinberg::Vst::IConnectionPoint>(
            static_cast<Steinberg::Vst::IComponent*>(&session.processor()));
        const IPtr<Steinberg::Vst::IConnectionPoint> controllerPoint =
            queryOwned<Steinberg::Vst::IConnectionPoint>(host);
        REQUIRE(componentPoint.get() != nullptr);
        REQUIRE(controllerPoint.get() != nullptr);
        const IPtr<Steinberg::Vst::ConnectionProxy> componentProxy =
            Steinberg::owned(new Steinberg::Vst::ConnectionProxy(componentPoint.get()));
        const IPtr<Steinberg::Vst::ConnectionProxy> controllerProxy =
            Steinberg::owned(new Steinberg::Vst::ConnectionProxy(controllerPoint.get()));
        const tresult componentConnected = componentProxy->connect(controllerPoint.get());
        const tresult controllerConnected = controllerProxy->connect(componentPoint.get());

        const DiscoveryResult discovery = discoverAndCountReferences(controller);
        const DiscoveryResult version = negotiate(controller);

        componentProxy->disconnect(controllerPoint.get());
        controllerProxy->disconnect(componentPoint.get());

        const bool connected =
            componentConnected == Steinberg::kResultTrue && controllerConnected == Steinberg::kResultTrue;
        const bool pass = connected && discovery.pass && version.pass;
        printRow(8, pass,
                 "proxies connect component=" + std::to_string(componentConnected) + " controller=" +
                     std::to_string(controllerConnected) + "; " + discovery.measured + "; " + version.measured,
                 takeArrivalThreads(controller, uiThread));
        REQUIRE(connected);
        REQUIRE(discovery.pass);
        REQUIRE(version.pass);
    }

    applyOneSelect(session);
    guard.requireClean();
}

} // namespace Krate::DemoFixture::Test
