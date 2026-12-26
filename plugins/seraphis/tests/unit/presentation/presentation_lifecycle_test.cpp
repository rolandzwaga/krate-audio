// Window, session and lifecycle cases: SC-026, SC-028 and SC-039 (specs/krate-demo-phase13/plan.md section 7.2).
//
// The SDK's right-click menu needs a mouse event to open, which no test sends. ForeignMenu shows a menu the same way
// (COptionMenu::popup(frame, where, callback), as vst3editor.cpp does): it is modal, and no element stands for it. The
// zoom menu is an element without `open`, and for the API as foreign as the other one (PD6).

#include "presentation_conformance_checks.h"
#include "presentation_oracle.h"
#include "presentation_session.h"

#include "presentation/presentation_contract.h"
#include "presentation/presentation_wire_codec.h"
#include "presentation/vst3/presentation_response_stream.h"
#include "presentation/vst3/presentation_transport.h"
#include "ui/drawer_container.h"
#include "ui/krate_vst3_editor.h"

#include "test_helpers/editor_zoom_probe.h"  // collectViews; its harness header brings IsWindowVisible

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/base/funknownimpl.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/base/smartpointer.h"
#include "pluginterfaces/gui/iplugview.h"
#include "vstgui/lib/cdatabrowser.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/coptionmenu.h"
#include "vstgui/lib/crect.h"
#include "vstgui/lib/cview.h"
#include "vstgui/lib/cviewcontainer.h"
#include "vstgui/lib/cvstguitimer.h"
#include "vstgui/lib/events.h"
#include "vstgui/lib/platform/iplatformframe.h"
#include "vstgui/lib/vstguibase.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <ios>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#if KRATE_PRESENTATION_API

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace SeraphisTest;

namespace {

constexpr int kDesignWidth = 1000;
constexpr int kDesignHeight = 700;

constexpr PresentationSessionOptions kNoEditor{.editor = SessionEditor::None};

namespace Wire = Presentation::Wire;

using ::Seraphis::UI::DrawerContainer;

using Presentation::ActionType;
using Presentation::ErrorCode;
using Presentation::EventType;
using Presentation::OperationId;
using Presentation::OperationRecord;
using Presentation::OperationStatus;
using Presentation::PresentationOperation;

constexpr std::string_view kDrawer = "drawer";
constexpr std::string_view kDefaultPage = "page.cloud";
constexpr std::string_view kBodyPage = "page.body";
// These show only while the drawer is open on page.body.
constexpr std::string_view kBodyControl = "body.body_drive";
constexpr std::string_view kBodyTooltip = "body.body_drive.tooltip";
constexpr std::string_view kBodyMenu = "body.body_material";
// These show in both positions of the drawer.
constexpr std::string_view kHeaderControl = "header.global_master_gain";
constexpr std::string_view kHeaderMenu = "header.global_polyphony";
constexpr std::string_view kPresetBrowser = "header.preset_browser";
constexpr std::string_view kZoomMenu = "header.zoom";

constexpr PresentationSessionOptions kHeadlessEditor{.editor = SessionEditor::Headless};

constexpr std::chrono::seconds kHangGuard{10};          // stops a hang; not a measured bar
constexpr std::chrono::milliseconds kSeveralTicks{50};  // the presentation timer runs every 10 ms
constexpr std::chrono::milliseconds kHoldDuration{3};   // how long terminate waits for the held call

constexpr int kEditorRounds = 200;
constexpr int kTerminateRounds = 50;
constexpr int kOperationsPerRound = 8;  // far below the 256 operations that may be open at once

/// The value of an optional that the case needs. The second check tells clang-tidy that a failed REQUIRE has thrown.
template <class T>
[[nodiscard]] const T& required(const std::optional<T>& value) {
    REQUIRE(value.has_value());
    if (!value.has_value()) {
        throw std::logic_error("REQUIRE did not end the case");
    }
    return *value;
}
template <class T>
void required(const std::optional<T>&& value) = delete;  // the reference would dangle

/// Waits without dispatching messages, so no presentation tick runs meanwhile. false after the hang guard.
[[nodiscard]] bool waitFor(const std::function<bool()>& predicate) {
    const auto deadline = std::chrono::steady_clock::now() + kHangGuard;
    while (!predicate()) {
        if (std::chrono::steady_clock::now() >= deadline) {
            return false;
        }
        std::this_thread::yield();
    }
    return true;
}

// ------------------------------------------------------------------------------
// Requests and records through the session
// ------------------------------------------------------------------------------

/// The provider answers. Every case asks this first, so that a build without one is red here and nowhere deeper.
void requireReady(PresentationSession& session) {
    const Presentation::NegotiateResponse response = session.negotiate();
    REQUIRE_FALSE(response.error.has_value());
    REQUIRE(response.result.has_value());
}

[[nodiscard]] std::optional<ErrorCode> codeOf(const std::optional<Presentation::PresentationError>& error) {
    return error.has_value() ? std::optional<ErrorCode>(error->code) : std::nullopt;
}

[[nodiscard]] std::string reasonOf(const std::optional<Presentation::PresentationError>& error) {
    return error.has_value() ? error->reason.value_or("") : std::string{};
}

[[nodiscard]] bool hasEnded(OperationStatus status) {
    return status != OperationStatus::Accepted && status != OperationStatus::Pending;
}

[[nodiscard]] OperationRecord recordOf(PresentationSession& session, OperationId id) {
    const Presentation::OperationStatusResponse response = session.operation(id);
    return required(response.result);
}

/// Drains until the operation has ended and returns its record.
[[nodiscard]] OperationRecord finish(PresentationSession& session, OperationId id) {
    const auto deadline = std::chrono::steady_clock::now() + kHangGuard;
    OperationRecord record = recordOf(session, id);
    while (!hasEnded(record.status) && std::chrono::steady_clock::now() < deadline) {
        session.drain();
        record = recordOf(session, id);
    }
    REQUIRE(hasEnded(record.status));
    return record;
}

/// Sends an action that must be admitted.
[[nodiscard]] OperationId start(PresentationSession& session, std::string_view elementId, ActionType action) {
    INFO(Presentation::toWireName(action) << " on " << elementId);
    const Presentation::ActionResponse response = session.perform(elementId, action);
    REQUIRE_FALSE(response.error.has_value());
    REQUIRE(response.operationId >= 1);
    return response.operationId;
}

/// Sends an action and waits until it has completed.
void apply(PresentationSession& session, std::string_view elementId, ActionType action) {
    INFO(Presentation::toWireName(action) << " on " << elementId);
    const OperationRecord record = finish(session, start(session, elementId, action));
    INFO("reason: " << reasonOf(record.error));
    REQUIRE(record.status == OperationStatus::Completed);
}

void applyReset(PresentationSession& session) {
    const Presentation::ActionResponse response = session.reset();
    REQUIRE_FALSE(response.error.has_value());
    const OperationRecord record = finish(session, response.operationId);
    INFO("reason: " << reasonOf(record.error));
    REQUIRE(record.status == OperationStatus::Completed);
}

[[nodiscard]] Presentation::ActionRequest actionRequest(std::string_view elementId, ActionType action) {
    Presentation::ActionRequest request;
    request.elementId = std::string(elementId);
    request.action = action;
    return request;
}

[[nodiscard]] Presentation::StateChangeRequest selectRequest(std::string_view tab) {
    Presentation::StateChangeRequest request;
    request.changes.push_back(
        {.elementId = std::string(tab), .property = Presentation::StateProperty::Selected, .value = true});
    return request;
}

/// What the operation observer saw of one operation: exactly one record when it was resolved once.
[[nodiscard]] std::vector<OperationRecord> endingsOf(const PresentationSession& session, OperationId id) {
    std::vector<OperationRecord> endings = session.endedOperations();
    std::erase_if(endings, [id](const OperationRecord& record) { return record.operationId != id; });
    return endings;
}

void checkEndedByClosing(const OperationRecord& record) {
    INFO("operation " << record.operationId);
    CHECK(record.status == OperationStatus::Cancelled);
    CHECK(codeOf(record.error) == ErrorCode::OperationCancelled);
    CHECK(reasonOf(record.error) == "editor_closed");
}

[[nodiscard]] bool hasTerminalEvent(const std::vector<Presentation::PresentationEvent>& events, OperationId id) {
    return std::ranges::any_of(events, [id](const Presentation::PresentationEvent& event) {
        return (event.type == EventType::ActionCompleted || event.type == EventType::ActionFailed) &&
               event.operationId == id;
    });
}

/// The four facts of get_lifecycle_status at one point.
void checkStatus(PresentationSession& session, std::string_view point, bool editorOpen, std::int64_t notEnded) {
    INFO("get_lifecycle_status, " << point);
    const Presentation::LifecycleResponse response = session.lifecycle();
    const Presentation::LifecycleStatus& status = required(response.result);
    CHECK(status.editorExists == editorOpen);
    CHECK(status.editorVisible == editorOpen);
    CHECK(status.operationsAvailable == editorOpen);
    CHECK(status.nonTerminalOperations == notEnded);
}

/// FR-010: the six editor-independent operations answer in any case; the other five answer, or are refused with
/// `editor_unavailable`. Leaves the default state.
void checkAnswers(PresentationSession& session, std::string_view point, bool editorOpen) {
    INFO("the eleven operations, " << point);

    std::vector<OperationId> operations;
    const auto checkAdmission = [&operations, editorOpen](PresentationOperation operation, const auto& response) {
        INFO(Presentation::toWireName(operation));
        CHECK(response.operationId >= 1);
        if (editorOpen) {
            CHECK_FALSE(response.error.has_value());
        } else {
            CHECK(response.status == OperationStatus::Failed);
            CHECK(codeOf(response.error) == ErrorCode::EditorUnavailable);
        }
        operations.push_back(response.operationId);
    };
    checkAdmission(PresentationOperation::PerformPresentationAction, session.perform(kDefaultPage, ActionType::Select));
    checkAdmission(PresentationOperation::SetPresentationState, session.setState(selectRequest(kDefaultPage)));
    checkAdmission(PresentationOperation::ClearAllHighlights, session.clearAll());
    checkAdmission(PresentationOperation::ResetPresentationState, session.reset());

    const Presentation::StateResponse state = session.state();
    CHECK(state.result.has_value() == editorOpen);
    if (!editorOpen) {
        CHECK(codeOf(state.error) == ErrorCode::EditorUnavailable);
    }

    CHECK(session.negotiate().result.has_value());
    CHECK(session.capabilities().result.has_value());
    CHECK(session.lifecycle().result.has_value());
    CHECK(session.schema().result.has_value());
    for (const OperationId id : operations) {
        INFO("operation " << id);
        CHECK(finish(session, id).status == (editorOpen ? OperationStatus::Completed : OperationStatus::Failed));
        const Presentation::CancelResponse cancelled = session.cancel(id);
        CHECK(required(cancelled.result).alreadyTerminal);
    }
}

[[nodiscard]] std::string documentOf(Presentation::PresentationState state) {
    Presentation::StateReport report;
    report.state = std::move(state);
    Presentation::StateResponse response;
    response.result = std::move(report);
    return Wire::encodePresentationResponse(response);
}

/// FR-050: the drawer collapsed on page.cloud, no popup, no tooltip, no highlight; in the views and in the reported
/// state.
void checkDefaultState(PresentationSession& session) {
    const DrawerContainer* const drawer = session.controller().drawer();
    REQUIRE(drawer != nullptr);
    CHECK_FALSE(drawer->isOpen());
    CHECK(drawer->getViewSize() == DrawerContainer::kCollapsedRect);
    CHECK(drawer->activeTab() == 0);
    CHECK(session.frame()->getModalView() == nullptr);
    CHECK(overlayCount(session.frame()) == 0);
    CHECK(browserCount(session.frame()) == 0);

    const Presentation::StateResponse response = session.state();
    const Presentation::PresentationState& state = required(response.result).state;
    CHECK(documentOf(state) == documentOf(readViews(session)));
    CHECK_FALSE(state.selectedTab.has_value());  // DS2
    for (const Presentation::ElementStateEntry& entry : state.elements) {
        INFO(entry.elementId);
        CHECK_FALSE(entry.state.open.value_or(false));
        CHECK_FALSE(entry.state.expanded.value_or(false));
        CHECK_FALSE(entry.state.tooltipVisible.value_or(false));
        CHECK_FALSE(entry.state.highlighted.has_value());
        CHECK(entry.state.selected.value_or(false) == (entry.elementId == kDefaultPage));
    }
}

// ------------------------------------------------------------------------------
// Requests as documents, for other threads and for a terminated controller
// ------------------------------------------------------------------------------

struct WireRequest {
    PresentationOperation operation = PresentationOperation::GetLifecycleStatus;
    std::string document;
};

[[nodiscard]] WireRequest wireAction(std::string_view elementId, ActionType action) {
    return {.operation = PresentationOperation::PerformPresentationAction,
            .document = Wire::encodePresentationRequest(actionRequest(elementId, action))};
}

/// Each of the eleven operations once, in the order of the contract.
[[nodiscard]] std::vector<WireRequest> everyOperation() {
    const std::string empty = Wire::encodeEmptyRequest();
    const std::string options = Wire::encodePresentationRequest(Presentation::OperationOptions{});
    return {
        {.operation = PresentationOperation::NegotiatePresentationVersion,
         .document = Wire::encodePresentationRequest(
             Presentation::VersionRange{.min = Presentation::kApiVersion, .max = Presentation::kApiVersion})},
        {.operation = PresentationOperation::GetPresentationCapabilities, .document = empty},
        {.operation = PresentationOperation::GetLifecycleStatus, .document = empty},
        {.operation = PresentationOperation::GetPresentationSchema, .document = empty},
        {.operation = PresentationOperation::GetPresentationState,
         .document = Wire::encodePresentationRequest(Presentation::StateQuery{})},
        wireAction(kBodyPage, ActionType::Select),
        {.operation = PresentationOperation::SetPresentationState,
         .document = Wire::encodePresentationRequest(selectRequest(kDefaultPage))},
        {.operation = PresentationOperation::GetOperationStatus, .document = Wire::encodeOperationIdRequest(1)},
        {.operation = PresentationOperation::CancelOperation, .document = Wire::encodeOperationIdRequest(1)},
        {.operation = PresentationOperation::ClearAllHighlights, .document = options},
        {.operation = PresentationOperation::ResetPresentationState, .document = options},
    };
}

/// Every operation, and between them the actions that move the drawer and those that leave a menu, the browser, a
/// highlight or a tooltip for the closing editor.
[[nodiscard]] std::vector<WireRequest> mixedRequests() {
    std::vector<WireRequest> requests = {
        wireAction(kDrawer, ActionType::Expand),
        wireAction(kBodyPage, ActionType::Select),
        wireAction(kBodyControl, ActionType::Highlight),
        wireAction(kBodyTooltip, ActionType::ShowTooltip),
        wireAction(kBodyMenu, ActionType::Open),
        {.operation = PresentationOperation::GetPresentationState,
         .document = Wire::encodePresentationRequest(Presentation::StateQuery{})},
        wireAction(kDrawer, ActionType::Collapse),
        wireAction(kPresetBrowser, ActionType::Open),
        wireAction(kDrawer, ActionType::Expand),
        wireAction(kHeaderMenu, ActionType::Open),
    };
    std::ranges::move(everyOperation(), std::back_inserter(requests));
    return requests;
}

/// One call. No assertion here: it also runs on other threads.
[[nodiscard]] Steinberg::tresult send(Presentation::IPresentationTransport& transport, const WireRequest& request,
                                      Steinberg::IBStream* response) {
    const std::string name(Presentation::toWireName(request.operation));
    return transport.invokePresentationOperation(name.c_str(), request.document.data(),
                                                 static_cast<Steinberg::int32>(request.document.size()), response);
}

struct Answer {
    bool decoded = false;
    std::optional<OperationId> operation{};  // of a request that begins one
};

template <class Response>
[[nodiscard]] Answer answerWithOperation(const Wire::Decoded<Response>& decoded) {
    if (!decoded.value.has_value()) {
        return {};
    }
    return {.decoded = true, .operation = decoded.value->operationId};
}

/// Decodes a response document as the answer to `operation`. No assertion here either.
[[nodiscard]] Answer readAnswer(PresentationOperation operation, const std::string& document) {
    switch (operation) {
        case PresentationOperation::NegotiatePresentationVersion:
            return {.decoded = Wire::decodeNegotiateResponse(document).value.has_value()};
        case PresentationOperation::GetPresentationCapabilities:
            return {.decoded = Wire::decodeCapabilitiesResponse(document).value.has_value()};
        case PresentationOperation::GetLifecycleStatus:
            return {.decoded = Wire::decodeLifecycleResponse(document).value.has_value()};
        case PresentationOperation::GetPresentationSchema:
            return {.decoded = Wire::decodeSchemaResponse(document).value.has_value()};
        case PresentationOperation::GetPresentationState:
            return {.decoded = Wire::decodeStateResponse(document).value.has_value()};
        case PresentationOperation::GetOperationStatus:
            return {.decoded = Wire::decodeOperationStatusResponse(document).value.has_value()};
        case PresentationOperation::CancelOperation:
            return {.decoded = Wire::decodeCancelResponse(document).value.has_value()};
        case PresentationOperation::SetPresentationState:
            return answerWithOperation(Wire::decodeStateChangeResponse(document));
        case PresentationOperation::PerformPresentationAction:
        case PresentationOperation::ClearAllHighlights:
        case PresentationOperation::ResetPresentationState:
            return answerWithOperation(Wire::decodeActionResponse(document));
    }
    return {};
}

[[nodiscard]] bool beginsOperation(PresentationOperation operation) {
    return operation == PresentationOperation::PerformPresentationAction ||
           operation == PresentationOperation::SetPresentationState ||
           operation == PresentationOperation::ClearAllHighlights ||
           operation == PresentationOperation::ResetPresentationState;
}

/// After `terminate`: each of the eleven operations is refused by the transport, and nothing is written.
void checkTransportFails(PresentationSession& session) {
    Presentation::IPresentationTransport* const transport = session.transport();
    REQUIRE(transport != nullptr);
    for (const WireRequest& request : everyOperation()) {
        INFO(Presentation::toWireName(request.operation) << " after terminate");
        const auto response = Steinberg::owned(new Presentation::PresentationResponseStream());
        CHECK(send(*transport, request, response.get()) != Steinberg::kResultOk);
        CHECK(response->bytes().empty());
    }
}

/// Sends one action from a second thread. This thread only waits and dispatches nothing, so the operation is not
/// applied when the function returns.
[[nodiscard]] Presentation::ActionResponse performFromOtherThread(PresentationSession& session,
                                                                  std::string_view elementId, ActionType action) {
    struct Call {
        WireRequest request;
        Steinberg::IPtr<Presentation::IPresentationTransport> transport;
        Steinberg::IPtr<Presentation::PresentationResponseStream> response;
        Steinberg::tresult result = Steinberg::kResultFalse;
        std::atomic<bool> returned{false};
    };
    const auto call = std::make_shared<Call>();  // shared: a thread that hangs must not outlive what it uses
    call->request = wireAction(elementId, action);
    call->transport = session.transport();
    call->response = Steinberg::owned(new Presentation::PresentationResponseStream());
    REQUIRE(call->transport.get() != nullptr);

    std::thread thread([call] {
        call->result = send(*call->transport, call->request, call->response.get());
        call->returned.store(true);
    });
    const bool returned = waitFor([&call] { return call->returned.load(); });
    if (returned) {
        thread.join();
    } else {
        thread.detach();
    }
    REQUIRE(returned);  // a request returns at once, also while the UI thread is busy
    REQUIRE(call->result == Steinberg::kResultOk);
    const Wire::Decoded<Presentation::ActionResponse> decoded = Wire::decodeActionResponse(call->response->bytes());
    return required(decoded.value);
}

/// A second thread that sends the given requests in turn until it is stopped. The case reads its counts after stop().
class RequestThread {
public:
    RequestThread(Presentation::IPresentationTransport& transport, std::vector<WireRequest> requests)
        : transport_(&transport),
          requests_(std::move(requests)),
          thread_([this](const std::stop_token& token) { run(token); }) {}
    ~RequestThread() = default;  // stops and joins the thread

    RequestThread(const RequestThread&) = delete;
    RequestThread& operator=(const RequestThread&) = delete;
    RequestThread(RequestThread&&) = delete;
    RequestThread& operator=(RequestThread&&) = delete;

    /// How many more operations it may begin; the queries go on without a limit.
    void allowOperations(int count) { allowedOperations_.store(count); }
    /// The thread goes on with this request (modulo their number) after the one it is sending now.
    /// Without this, a slow build resumes each time after the slowest query, and some operations never get a turn.
    void continueAt(int request) { restartAt_.store(request); }
    /// True once `count` more requests have returned.
    [[nodiscard]] bool waitForMore(int count) const {
        const std::int64_t target = sent_.load() + count;
        return waitFor([this, target] { return sent_.load() >= target; });
    }
    /// Call it directly before `terminate`: from then on a transport failure is a right answer.
    void expectRefusals() { refusalsExpected_.store(true); }
    void stop() {
        thread_.request_stop();
        if (thread_.joinable()) {
            thread_.join();
        }
    }

    [[nodiscard]] std::int64_t sent() const { return sent_.load(); }
    /// Transport failures of a live controller.
    [[nodiscard]] int unanswered() const { return unanswered_; }
    /// Response documents that are no answer to their request.
    [[nodiscard]] int malformed() const { return malformed_; }
    [[nodiscard]] const std::vector<OperationId>& operations() const { return operations_; }

private:
    void run(const std::stop_token& token) {
        for (std::size_t next = 0; !token.stop_requested(); ++next) {
            if (const int first = restartAt_.exchange(kNoRestart); first != kNoRestart) {
                next = static_cast<std::size_t>(first);
            }
            const WireRequest& request = requests_[next % requests_.size()];
            if (beginsOperation(request.operation)) {
                if (allowedOperations_.load() <= 0) {
                    continue;
                }
                allowedOperations_.fetch_sub(1);
            }
            const auto response = Steinberg::owned(new Presentation::PresentationResponseStream());
            if (send(*transport_, request, response.get()) == Steinberg::kResultOk) {
                const Answer answer = readAnswer(request.operation, response->bytes());
                if (!answer.decoded) {
                    ++malformed_;
                }
                if (answer.operation.has_value()) {
                    operations_.push_back(*answer.operation);
                }
            } else if (!refusalsExpected_.load()) {
                ++unanswered_;
            }
            sent_.fetch_add(1);
            std::this_thread::yield();
        }
    }

    static constexpr int kNoRestart = -1;

    Presentation::IPresentationTransport* transport_;
    std::vector<WireRequest> requests_;
    std::atomic<int> allowedOperations_{0};
    std::atomic<int> restartAt_{kNoRestart};
    std::atomic<bool> refusalsExpected_{false};
    std::atomic<std::int64_t> sent_{0};
    int unanswered_ = 0;
    int malformed_ = 0;
    std::vector<OperationId> operations_;
    std::jthread thread_;  // last: it uses all the others
};

/// SC-028: a response stream whose write() does not return before letGo(), so the call stays inside the adapter.
class HeldResponseStream final
    : public Steinberg::U::Implements<Steinberg::U::Directly<Steinberg::IBStream, Steinberg::ISizeableStream>> {
public:
    [[nodiscard]] bool isHolding() const { return holding_.load(); }
    /// The write has returned to the adapter, or is about to.
    [[nodiscard]] bool hasLeft() const { return left_.load(); }
    void letGo() {
        released_.store(true);
        released_.notify_all();
    }
    [[nodiscard]] const std::string& bytes() const { return document_->bytes(); }

    Steinberg::tresult PLUGIN_API read(void* buffer, Steinberg::int32 numBytes,
                                       Steinberg::int32* numBytesRead) override {
        return document_->read(buffer, numBytes, numBytesRead);
    }
    Steinberg::tresult PLUGIN_API write(void* buffer, Steinberg::int32 numBytes,
                                        Steinberg::int32* numBytesWritten) override {
        holding_.store(true);
        released_.wait(false);
        const Steinberg::tresult result = document_->write(buffer, numBytes, numBytesWritten);
        left_.store(true);
        return result;
    }
    Steinberg::tresult PLUGIN_API seek(Steinberg::int64 pos, Steinberg::int32 mode,
                                       Steinberg::int64* result) override {
        return document_->seek(pos, mode, result);
    }
    Steinberg::tresult PLUGIN_API tell(Steinberg::int64* pos) override { return document_->tell(pos); }
    Steinberg::tresult PLUGIN_API getStreamSize(Steinberg::int64& size) override {
        return document_->getStreamSize(size);
    }
    Steinberg::tresult PLUGIN_API setStreamSize(Steinberg::int64 size) override {
        return document_->setStreamSize(size);
    }

private:
    Steinberg::IPtr<Presentation::PresentationResponseStream> document_ =
        Steinberg::owned(new Presentation::PresentationResponseStream());
    std::atomic<bool> holding_{false};
    std::atomic<bool> released_{false};
    std::atomic<bool> left_{false};
};

/// One call on a thread of its own that stays inside the adapter until letGo(). A failed assertion lets it go as well.
class HeldCall {
public:
    HeldCall(Presentation::IPresentationTransport& transport, WireRequest request)
        : request_(std::move(request)),
          thread_([this, &transport] { result_ = send(transport, request_, stream_.get()); }) {}
    ~HeldCall() { stream_->letGo(); }  // then thread_ joins

    HeldCall(const HeldCall&) = delete;
    HeldCall& operator=(const HeldCall&) = delete;
    HeldCall(HeldCall&&) = delete;
    HeldCall& operator=(HeldCall&&) = delete;

    [[nodiscard]] bool waitUntilHeld() const {
        return waitFor([this] { return stream_->isHolding(); });
    }
    [[nodiscard]] bool hasLeft() const { return stream_->hasLeft(); }
    void letGo() { stream_->letGo(); }
    /// Waits for the call to return.
    [[nodiscard]] Steinberg::tresult finish() {
        stream_->letGo();
        thread_.join();
        return result_;
    }
    [[nodiscard]] Answer answer() const { return readAnswer(request_.operation, stream_->bytes()); }

private:
    WireRequest request_;
    Steinberg::IPtr<HeldResponseStream> stream_ = Steinberg::owned(new HeldResponseStream());
    Steinberg::tresult result_ = Steinberg::kResultFalse;
    std::jthread thread_;  // last: it uses all the others
};

/// The current reference count, read from the return value of release() after one addRef().
template <class Object>
[[nodiscard]] Steinberg::uint32 referenceCount(Object& object) {
    object.addRef();
    return object.release();
}

// ------------------------------------------------------------------------------
// Menus
// ------------------------------------------------------------------------------

/// Dismisses the topmost menu of the frame. In process; no input is injected. Returns while it is still fading out.
void pressEscape(VSTGUI::CFrame& frame) {
    VSTGUI::CView* const modal = frame.getModalView();
    REQUIRE(modal != nullptr);
    std::vector<VSTGUI::CDataBrowser*> lists;
    Krate::TestSupport::collectViews(modal->asViewContainer(), lists);
    REQUIRE(lists.size() == 1);
    VSTGUI::KeyboardEvent event(VSTGUI::EventType::KeyDown);
    event.virt = VSTGUI::VirtualKey::Escape;
    lists.front()->dispatchEvent(event);
    REQUIRE(static_cast<bool>(event.consumed));
}

/// Begins and ends an empty modal session and returns its identifier. CFrame numbers them with a counter.
[[nodiscard]] std::int64_t nextModalSession(VSTGUI::CFrame& frame) {
    auto* const view = new VSTGUI::CView(VSTGUI::CRect());  // the frame takes the reference
    const auto session = frame.beginModalViewSession(view);
    if (!session) {
        view->forget();
        FAIL("the frame refuses a modal session");
    }
    const VSTGUI::ModalViewSessionID identifier = *session;
    REQUIRE(frame.endModalViewSession(identifier));
    return static_cast<std::int64_t>(identifier);
}

/// How many modal sessions one opening of a menu by a user begins. The menu begins one. While the presentation listener
/// is on the menu, it begins and ends another one before that (plan 3.7). COptionMenu does not tell its listeners, so
/// this is how a case sees that they are gone.
[[nodiscard]] std::int64_t sessionsPerUserOpening(PresentationSession& session, std::string_view elementId) {
    VSTGUI::CFrame* const frame = session.frame();
    REQUIRE(frame != nullptr);
    const std::int64_t before = nextModalSession(*frame);
    userOpenMenu(session, elementId);
    pressEscape(*frame);
    REQUIRE(pumpUntil([frame] { return frame->getModalView() == nullptr; }));
    return nextModalSession(*frame) - before - 1;
}

/// Makes the frame draw its menus itself, as the presentation build does anyway. A native menu would wait for the
/// user's mouse, so a case that opens a menu past the API does not leave this to the code under test.
void useMenusInTheFrame(VSTGUI::CFrame& frame) {
    VSTGUI::IPlatformFrame* const platformFrame = frame.getPlatformFrame();
    REQUIRE(platformFrame != nullptr);
    REQUIRE(platformFrame->setupGenericOptionMenu(true));
}

enum class ForeignKind : std::uint8_t { Zoom, RightClick };

/// An open menu that the API neither reports nor closes: the zoom menu, opened as a click does, or a menu that is no
/// element, shown as the SDK shows its right-click menu.
class ForeignMenu {
public:
    ForeignMenu(PresentationSession& session, ForeignKind kind) : frame_(session.frame()) {
        REQUIRE(frame_ != nullptr);
        useMenusInTheFrame(*frame_);
        const auto report = [closings = closings_](VSTGUI::COptionMenu* /*menu*/) { ++*closings; };
        bool opened = false;
        if (kind == ForeignKind::Zoom) {
            auto* const zoomMenu = dynamic_cast<VSTGUI::COptionMenu*>(viewOf(session, kZoomMenu));
            REQUIRE(zoomMenu != nullptr);
            opened = zoomMenu->popup(report);
        } else {
            rightClickMenu_ = VSTGUI::makeOwned<VSTGUI::COptionMenu>();
            rightClickMenu_->addEntry("First");
            rightClickMenu_->addEntry("Second");
            rightClickMenu_->setStyle(VSTGUI::COptionMenu::kPopupStyle | VSTGUI::COptionMenu::kMultipleCheckStyle);
            opened = rightClickMenu_->popup(frame_, frame_->getViewSize().getCenter(), report);
        }
        REQUIRE(opened);
        view_ = frame_->getModalView();
        REQUIRE(view_ != nullptr);
    }

    /// How often it has reported its end.
    [[nodiscard]] int closings() const { return *closings_; }
    /// It is open and the topmost modal view. Not after the editor has closed.
    [[nodiscard]] bool isOnTop() const { return *closings_ == 0 && frame_->getModalView() == view_; }

private:
    VSTGUI::CFrame* frame_;
    /// Null for the zoom menu: that one belongs to the editor and must go with it.
    VSTGUI::SharedPointer<VSTGUI::COptionMenu> rightClickMenu_;
    std::shared_ptr<int> closings_ = std::make_shared<int>(0);
    const VSTGUI::CView* view_ = nullptr;  // compared only
};

/// PD6: such a menu is open while the API opens and closes a menu, moves the drawer, changes the page and resets, and
/// while the editor closes.
void checkForeignMenu(ForeignKind kind) {
    PresentationSession session;
    requireReady(session);
    session.setZoom(150);  // not the first row of the zoom menu, so a pick that nobody made would show
    const int zoomStep = session.editor()->zoomStep();
    REQUIRE(zoomStep > 0);
    VSTGUI::CFrame* const frame = session.frame();
    const std::uint32_t viewsBefore = frame->getNbViews();

    {
        const ForeignMenu foreign(session, kind);
        apply(session, kHeaderMenu, ActionType::Open);
        CHECK_FALSE(foreign.isOnTop());  // the API's menu lies above it
        CHECK(foreign.closings() == 0);
        apply(session, kHeaderMenu, ActionType::Close);
        CHECK(foreign.isOnTop());

        apply(session, kDrawer, ActionType::Expand);
        apply(session, kBodyPage, ActionType::Select);
        CHECK(foreign.isOnTop());
        applyReset(session);
        CHECK(foreign.isOnTop());

        // Nothing is reported as open.
        const Presentation::StateResponse response = session.state();
        const Presentation::PresentationState& state = required(response.result).state;
        CHECK(std::ranges::none_of(state.elements, [](const Presentation::ElementStateEntry& entry) {
            return entry.state.open.value_or(false);
        }));

        pressEscape(*frame);
        REQUIRE(pumpUntil([&foreign] { return foreign.closings() == 1; }));
        CHECK(frame->getModalView() == nullptr);
        CHECK(frame->getNbViews() == viewsBefore);
    }

    {
        const ForeignMenu foreign(session, kind);
        pressEscape(*frame);
        REQUIRE(foreign.closings() == 0);  // its fade has not run yet
        const OperationId opening = start(session, kHeaderMenu, ActionType::Open);
        session.drain();
        CHECK(foreign.closings() == 1);  // ended by the open: later it could not end any more
        CHECK(finish(session, opening).status == OperationStatus::Completed);
        apply(session, kHeaderMenu, ActionType::Close);
        CHECK(frame->getModalView() == nullptr);
        CHECK(frame->getNbViews() == viewsBefore);  // no invisible modal view either
        CHECK(foreign.closings() == 1);
    }
    CHECK(session.editor()->zoomStep() == zoomStep);

    const ForeignMenu foreign(session, kind);
    session.closeEditor();
    CHECK(foreign.closings() == 1);
    checkStatus(session, "closed with a menu that is not the API's", false, 0);
    REQUIRE(session.openEditor());
    session.drain();
    checkDefaultState(session);
    CHECK(session.editor()->zoomStep() == zoomStep);
    CHECK(session.edits().empty());
}

// ------------------------------------------------------------------------------
// Files
// ------------------------------------------------------------------------------

[[nodiscard]] std::string readText(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    REQUIRE(in.is_open());
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void writeText(const std::filesystem::path& file, const std::string& text) {
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out << text;
    out.close();
    REQUIRE(out.good());
}

}  // namespace

// ==============================================================================
// The window (tasks.md, correction 4)
// ==============================================================================

TEST_CASE("Seraphis_PresentationTestWindow", "[seraphis][presentation]") {
    PresentationSession session;
    REQUIRE(session.frame() != nullptr);
    VSTGUI::IPlatformFrame* const platformFrame = session.frame()->getPlatformFrame();
    REQUIRE(platformFrame != nullptr);

    Steinberg::IPlugView* const view = session.editor();
    Steinberg::ViewRect viewSize;
    REQUIRE(view->getSize(&viewSize) == Steinberg::kResultTrue);
    CHECK(viewSize.getWidth() == kDesignWidth);
    CHECK(viewSize.getHeight() == kDesignHeight);
    VSTGUI::CRect frameSize;
    REQUIRE(platformFrame->getSize(frameSize));
    CHECK(frameSize.getWidth() == kDesignWidth);
    CHECK(frameSize.getHeight() == kDesignHeight);

    // The platform frame is a child of the never-shown window, and a child is visible only when its parent is.
    auto* const window = static_cast<HWND__*>(platformFrame->getPlatformRepresentation());
    REQUIRE(window != nullptr);
    CHECK(IsWindowVisible(window) == 0);

    int fired = 0;
    const auto timer = VSTGUI::makeOwned<VSTGUI::CVSTGUITimer>([&fired](VSTGUI::CVSTGUITimer*) { ++fired; }, 1);
    const bool ticked = pumpUntil([&fired] { return fired >= 2; });
    timer->stop();
    CHECK(ticked);
    CHECK(IsWindowVisible(window) == 0);  // nor did the messages of that time show it

    CHECK(session.transport() != nullptr);
}

// ==============================================================================
// SC-026
// ==============================================================================

TEST_CASE("Seraphis_PresentationLifecycle", "[seraphis][presentation][lifecycle]") {
    SECTION("the conformance check") {
        PresentationSession session(kNoEditor);
        requireReady(session);
        checkLifecycle({.openEditor = [&session] { REQUIRE(session.openEditor()); },
                        .closeEditor = [&session] { session.closeEditor(); },
                        .drain = [&session] { session.drain(); },
                        .transport = [&session] { return session.transport(); },
                        .readViews = [&session] { return readViews(session); },
                        .takeEvents = [&session] { return decodeEvents(session.takeEvents()); },
                        .observeEvents = {},  // for checkPanel only
                        .forbiddenText = {}});
    }

    SECTION("before, during and after an editor") {
        PresentationSession session(kNoEditor);
        requireReady(session);
        checkStatus(session, "before the first editor", false, 0);
        checkAnswers(session, "before the first editor", false);

        REQUIRE(session.openEditor());
        session.drain();
        checkStatus(session, "editor open", true, 0);
        checkAnswers(session, "editor open", true);

        // Away from the default state, so that the new editor has something to forget.
        apply(session, kDrawer, ActionType::Expand);
        apply(session, kBodyPage, ActionType::Select);
        apply(session, kBodyControl, ActionType::Highlight);
        apply(session, kBodyTooltip, ActionType::ShowTooltip);
        REQUIRE(overlayCount(session.frame()) == 2);

        const Presentation::ActionResponse waiting =
            performFromOtherThread(session, kHeaderControl, ActionType::Highlight);
        REQUIRE_FALSE(waiting.error.has_value());
        REQUIRE_FALSE(hasEnded(waiting.status));
        checkStatus(session, "one request that is not drained yet", true, 1);

        REQUIRE_FALSE(session.takeEvents().empty());  // a receiver is registered, so "no event" says something
        session.closeEditor();
        checkStatus(session, "editor closed", false, 0);
        CHECK(session.takeEvents().empty());  // no terminal event, and no state event either
        checkEndedByClosing(recordOf(session, waiting.operationId));
        checkAnswers(session, "editor closed", false);

        REQUIRE(session.openEditor());
        session.drain();
        checkStatus(session, "editor reopened", true, 0);
        checkDefaultState(session);
        checkEndedByClosing(recordOf(session, waiting.operationId));
        CHECK(endingsOf(session, waiting.operationId).size() == 1);
        checkAnswers(session, "editor reopened", true);
        CHECK_FALSE(hasTerminalEvent(decodeEvents(session.takeEvents()), waiting.operationId));

        session.terminateController();
        checkTransportFails(session);
    }

    SECTION("terminate with the editor closed") {
        PresentationSession session;
        requireReady(session);
        apply(session, kHeaderControl, ActionType::Highlight);
        session.closeEditor();
        checkStatus(session, "before terminate", false, 0);

        REQUIRE_FALSE(session.takeEvents().empty());
        const std::size_t endings = session.endedOperations().size();
        REQUIRE(endings > 0);
        session.terminateController();
        CHECK(session.endedOperations().size() == endings);  // nothing was open
        checkTransportFails(session);
        CHECK_FALSE(pumpUntil([] { return false; }, kSeveralTicks));
        CHECK(session.takeEvents().empty());
    }

    SECTION("terminate with the editor open") {
        PresentationSession session;
        requireReady(session);
        VSTGUI::CFrame* const frame = session.frame();
        REQUIRE(frame != nullptr);
        apply(session, kDrawer, ActionType::Expand);
        apply(session, kBodyPage, ActionType::Select);
        useMenusInTheFrame(*frame);
        REQUIRE(sessionsPerUserOpening(session, kHeaderMenu) == 2);  // the listener is on the menus
        REQUIRE(sessionsPerUserOpening(session, kBodyMenu) == 2);
        session.drain();

        apply(session, kBodyControl, ActionType::Highlight);
        apply(session, kBodyTooltip, ActionType::ShowTooltip);
        REQUIRE(overlayCount(frame) == 2);
        // Two operations that have not ended: a menu that is still fading in, and a request that is not drained.
        const OperationId opening = start(session, kBodyMenu, ActionType::Open);
        session.drain();
        REQUIRE(frame->getModalView() != nullptr);
        const Presentation::ActionResponse waiting =
            performFromOtherThread(session, kHeaderControl, ActionType::Highlight);
        REQUIRE_FALSE(waiting.error.has_value());
        checkStatus(session, "before terminate", true, 2);
        const DrawerContainer* const drawer = session.controller().drawer();
        REQUIRE(drawer != nullptr);
        REQUIRE(drawer->isOpen());

        REQUIRE_FALSE(session.takeEvents().empty());
        session.terminateController();
        const std::vector<Presentation::PresentationEvent> events = decodeEvents(session.takeEvents());
        for (const OperationId id : {opening, waiting.operationId}) {
            INFO("operation " << id);
            const std::vector<OperationRecord> endings = endingsOf(session, id);
            REQUIRE(endings.size() == 1);
            checkEndedByClosing(endings.front());
            CHECK_FALSE(hasTerminalEvent(events, id));
        }
        checkTransportFails(session);

        CHECK(frame->getModalView() == nullptr);
        CHECK(overlayCount(frame) == 0);
        useMenusInTheFrame(*frame);
        CHECK(sessionsPerUserOpening(session, kHeaderMenu) == 1);  // the menu's own session, and no listener's
        CHECK(sessionsPerUserOpening(session, kBodyMenu) == 1);
        CHECK_FALSE(pumpUntil([] { return false; }, kSeveralTicks));

        session.closeEditor();
        CHECK(session.takeEvents().empty());
        CHECK(session.edits().empty());
        checkTransportFails(session);
    }

    SECTION("the editor closes with a menu or the browser open") {
        PresentationSession session;
        requireReady(session);

        // A menu of the open drawer, still fading in.
        apply(session, kDrawer, ActionType::Expand);
        apply(session, kBodyPage, ActionType::Select);
        const OperationId opening = start(session, kBodyMenu, ActionType::Open);
        session.drain();
        REQUIRE(session.frame()->getModalView() != nullptr);
        session.closeEditor();
        checkEndedByClosing(recordOf(session, opening));
        CHECK(session.edits().empty());

        // Fully drawn.
        REQUIRE(session.openEditor());
        apply(session, kHeaderMenu, ActionType::Open);
        REQUIRE(session.frame()->getModalView() != nullptr);
        session.closeEditor();
        CHECK(session.edits().empty());

        // Opened by a user.
        REQUIRE(session.openEditor());
        useMenusInTheFrame(*session.frame());
        userOpenMenu(session, kHeaderMenu);
        REQUIRE(session.frame()->getModalView() != nullptr);
        session.closeEditor();
        CHECK(session.edits().empty());

        // The preset browser.
        REQUIRE(session.openEditor());
        apply(session, kPresetBrowser, ActionType::Open);
        REQUIRE(browserCount(session.frame()) == 1);
        session.closeEditor();

        // The next editor works.
        REQUIRE(session.openEditor());
        session.drain();
        checkDefaultState(session);
        apply(session, kHeaderMenu, ActionType::Open);
        apply(session, kHeaderMenu, ActionType::Close);
        CHECK(session.frame()->getModalView() == nullptr);
        CHECK(session.edits().empty());
    }

    SECTION("the zoom menu is open") { checkForeignMenu(ForeignKind::Zoom); }

    SECTION("a right-click menu is open") { checkForeignMenu(ForeignKind::RightClick); }

    SECTION("an editor without a platform frame") {
        PresentationSession session(kHeadlessEditor);
        requireReady(session);
        REQUIRE(session.frame() != nullptr);
        REQUIRE(session.frame()->getPlatformFrame() == nullptr);
        checkStatus(session, "headless editor open", true, 0);

        const OperationRecord record = finish(session, start(session, kHeaderMenu, ActionType::Open));
        CHECK(record.status == OperationStatus::Failed);
        CHECK(codeOf(record.error) == ErrorCode::ActionExecutionFailed);
        CHECK(reasonOf(record.error) == "popup_not_shown");
        CHECK(session.frame()->getModalView() == nullptr);

        const Presentation::StateResponse response = session.state({std::string(kHeaderMenu)});
        const Presentation::PresentationState& state = required(response.result).state;
        REQUIRE(state.elements.size() == 1);
        CHECK_FALSE(state.elements.front().state.open.value_or(true));
        CHECK(session.edits().empty());

        session.closeEditor();
        checkStatus(session, "headless editor closed", false, 0);
        REQUIRE(session.openEditor());
        session.drain();
        checkStatus(session, "headless editor reopened", true, 0);
        session.closeEditor();
    }
}

// ==============================================================================
// SC-028
// ==============================================================================

TEST_CASE("Seraphis_PresentationDestroyDuringRequests", "[seraphis][presentation][lifecycle]") {
    SECTION("the editor opens and closes") {
        PresentationSession session(kNoEditor);
        requireReady(session);
        REQUIRE(session.transport() != nullptr);
        const Steinberg::uint32 referencesAtStart = referenceCount(session.controller());

        RequestThread requests(*session.transport(), mixedRequests());
        std::ptrdiff_t requestedMoves = 0;  // of the drawer, besides the one by the test in every round
        for (int round = 1; round <= kEditorRounds; ++round) {
            INFO("round " << round);
            requests.allowOperations(kOperationsPerRound);
            REQUIRE(session.openEditor());
            // Again: while the editor opens, the thread can use up the first ones, each refused (editor_unavailable).
            // Each round starts with another request, so each of them is applied in some rounds, however slow the build.
            requests.continueAt(round);
            requests.allowOperations(kOperationsPerRound);
            const DrawerContainer* const drawer = session.controller().drawer();
            REQUIRE(drawer != nullptr);
            REQUIRE_FALSE(drawer->isOpen());  // no message has been dispatched, so no request has been applied
            userPressHandle(session);
            CHECK(drawer->isOpen());
            // The second of two answers belongs to a request that was sent after this line.
            REQUIRE(requests.waitForMore(2));
            session.drain();
            session.closeEditor();
            REQUIRE(requests.waitForMore(2));
            checkStatus(session, "editor closed", false, 0);  // nothing slipped in behind the closing editor
            requestedMoves += std::ranges::count_if(
                decodeEvents(session.takeEvents()), [](const Presentation::PresentationEvent& event) {
                    return event.elementId.value_or("") == kDrawer && event.operationId.has_value() &&
                           event.state.has_value() && event.state->expanded.has_value();
                });
        }
        CHECK(requestedMoves > 0);

        requests.allowOperations(kOperationsPerRound);
        REQUIRE(session.openEditor());
        session.drain();
        requests.expectRefusals();
        session.terminateController();
        session.takeEvents();
        CHECK_FALSE(pumpUntil([] { return false; }, kSeveralTicks));
        session.closeEditor();
        requests.stop();
        CHECK(session.takeEvents().empty());
        CHECK(referenceCount(session.controller()) == referencesAtStart);

        CHECK(requests.sent() >= std::int64_t{4} * kEditorRounds);
        CHECK(requests.unanswered() == 0);
        CHECK(requests.malformed() == 0);

        // Every operation that got an identifier ended, and ended once.
        std::map<OperationId, int> endings;
        for (const OperationRecord& record : session.endedOperations()) {
            ++endings[record.operationId];
        }
        CHECK(std::ranges::all_of(endings, [](const auto& ending) { return ending.second == 1; }));
        REQUIRE_FALSE(requests.operations().empty());
        CHECK(std::ranges::all_of(requests.operations(),
                                  [&endings](OperationId id) { return endings.contains(id); }));
    }

    SECTION("terminate waits for a call inside the adapter") {
        for (int round = 1; round <= kTerminateRounds; ++round) {
            INFO("round " << round);
            const bool editorOpen = round % 2 == 0;
            PresentationSession session(
                PresentationSessionOptions{.editor = editorOpen ? SessionEditor::Real : SessionEditor::None});
            requireReady(session);
            Presentation::IPresentationTransport* const transport = session.transport();
            REQUIRE(transport != nullptr);

            RequestThread requests(*transport, mixedRequests());
            requests.allowOperations(kOperationsPerRound);
            HeldCall held(*transport, wireAction(kHeaderControl, ActionType::Highlight));
            REQUIRE(held.waitUntilHeld());
            REQUIRE(requests.waitForMore(2));

            std::atomic<bool> terminating{false};
            std::atomic<bool> terminated{false};
            bool returnedEarly = false;
            bool callHadLeft = false;
            {
                // terminate blocks this thread, so another one lets the call go.
                const std::jthread releaser([&] {
                    terminating.wait(false);
                    std::this_thread::sleep_for(kHoldDuration);
                    returnedEarly = terminated.load();
                    held.letGo();
                });
                requests.expectRefusals();
                terminating.store(true);
                terminating.notify_all();
                session.terminateController();
                callHadLeft = held.hasLeft();
                terminated.store(true);
            }
            CHECK_FALSE(returnedEarly);
            CHECK(callHadLeft);
            session.takeEvents();

            // The held call began on a live controller, so it is answered; its operation ended with the editor.
            CHECK(held.finish() == Steinberg::kResultOk);
            const Answer answer = held.answer();
            CHECK(answer.decoded);
            const std::vector<OperationRecord> endings = endingsOf(session, required(answer.operation));
            REQUIRE(endings.size() == 1);
            if (editorOpen) {
                checkEndedByClosing(endings.front());
            } else {
                CHECK(codeOf(endings.front().error) == ErrorCode::EditorUnavailable);
            }

            checkTransportFails(session);
            requests.stop();
            CHECK(requests.unanswered() == 0);
            CHECK(requests.malformed() == 0);
            session.closeEditor();
            CHECK(session.takeEvents().empty());
        }
    }
}

// ==============================================================================
// SC-039
// ==============================================================================

TEST_CASE("Seraphis_PresentationSessionIsolation", "[seraphis][presentation]") {
    PresentationSession session(kNoEditor);  // the seed is read before an editor could change it
    const std::filesystem::path pluginFolder = std::filesystem::path("Krate Audio") / "Seraphis";
    const std::filesystem::path stateFile = pluginFolder / "update_state.json";
    const std::string seed = readText(session.redirectedFolder() / stateFile);
    REQUIRE(seed.find("last_check_epoch") != std::string::npos);
    CHECK(compareSettings(seed, session.redirectedFolder()).empty());

    SECTION("a session that opens and closes real editors changes nothing") {
        REQUIRE(session.openEditor());
        REQUIRE(session.frame()->getPlatformFrame() != nullptr);
        session.setZoom(150);  // the step is remembered in memory, not in ui_state.json
        REQUIRE(session.openSecondEditor());
        REQUIRE(session.frame(WhichEditor::Second) != nullptr);
        CHECK(session.frame(WhichEditor::Second) != session.frame());
        CHECK(session.frame(WhichEditor::Second)->getPlatformFrame() != nullptr);
        CHECK(session.editor(WhichEditor::Second)->zoomStep() == session.editor()->zoomStep());

        session.closeEditor();
        CHECK(session.editor() == nullptr);
        CHECK(session.editor(WhichEditor::Second) != nullptr);
        session.closeEditor(WhichEditor::Second);
        CHECK(session.editor(WhichEditor::Second) == nullptr);
        CHECK(compareSettings(seed, session.redirectedFolder()).empty());

        session.reinitialize();
        REQUIRE(session.openEditor());
        session.closeEditor();
        CHECK(compareSettings(seed, session.redirectedFolder()).empty());
        CHECK(session.edits().empty());
    }

    SECTION("compareSettings names each fault") {
        // On a copy: the session compares its own folder when it ends.
        const std::filesystem::path copy = session.presetFolder() / "settings-copy";
        std::filesystem::copy(session.redirectedFolder(), copy, std::filesystem::copy_options::recursive);
        REQUIRE(compareSettings(seed, copy).empty());

        writeText(copy / stateFile, seed + " ");
        const std::vector<std::string> changedSeed = compareSettings(seed, copy);
        REQUIRE(changedSeed.size() == 1);
        CHECK(changedSeed.front().find("update_state.json") != std::string::npos);

        writeText(copy / stateFile, seed);
        REQUIRE(compareSettings(seed, copy).empty());
        writeText(copy / pluginFolder / "ui_state.json", "{}");
        const std::vector<std::string> extraFile = compareSettings(seed, copy);
        REQUIRE(extraFile.size() == 1);
        CHECK(extraFile.front().find("ui_state.json") != std::string::npos);

        writeText(copy / stateFile, seed + " ");
        CHECK(compareSettings(seed, copy).size() == 2);

        std::filesystem::remove(copy / pluginFolder / "ui_state.json");
        std::filesystem::remove(copy / stateFile);
        CHECK(compareSettings(seed, copy).size() == 1);  // a seed that is gone is a changed seed
    }
}

}}  // namespace KRATE_UNITY_ID

#endif  // KRATE_PRESENTATION_API
