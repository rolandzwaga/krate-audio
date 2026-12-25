// Krate Demo host: the bridge to the plugin's Presentation API (specs/krate-demo-phase12 plan §3.1; FR-001 to FR-008).
// Everything here runs on the UI thread, so there is no lock. The plugin delivers an event on that thread too, from its
// own timer or from inside a call: the receiver only decodes, marks and queues it, because the contract refuses a
// changing call from inside a delivery (presentation-api.md "Re-entry from the event sink").
#include "presentation_bridge.h"

#include "host_log.h"
#include "ui_dispatcher.h"

#include "presentation/presentation_wire_codec.h"
#include "presentation/vst3/presentation_host_adapter.h"

#include <cstddef>
#include <deque>
#include <map>
#include <optional>
#include <utility>
#include <vector>

namespace Krate::DemoHost {

namespace {

using nlohmann::json;
using Pres::OperationId;
using Pres::OperationStatus;
using Operation = Pres::PresentationOperation;

constexpr std::size_t kMaxQueuedEvents = 8192;    // FR-008: the largest schema, a state and a visibility event each
constexpr std::size_t kMaxEventsPerMessage = 512; // FR-008
constexpr std::size_t kMaxKeptEnds = Pres::PresentationLimits::kMaxKeptOperationRecords; // as many as the plugin keeps

Outcome<json> notSupported()
{
    return Outcome<json>::failure(HostError{.name = HostErrorName::PresentationNotSupported,
                                            .message = "the plugin offers no presentation interface of this version",
                                            .path = "/method"});
}

// `why` is the host's own text, never the plugin's: an answer that is no contract document is not passed on (FR-013).
Outcome<json> transportFailed(std::string_view operation, const std::string& why)
{
    return Outcome<json>::failure(HostError{.name = HostErrorName::PresentationTransportFailed,
                                            .message = std::string(operation) + ": " + why,
                                            .path = "/method"});
}

constexpr bool isEnd(OperationStatus status) noexcept
{
    return status == OperationStatus::Completed || status == OperationStatus::Failed ||
           status == OperationStatus::Cancelled;
}

// What the bridge itself needs from an answer.
struct Reading {
    std::optional<std::string> problem; // set: no valid contract document (the codec's static field name and reason)
    std::optional<OperationId> id;
    std::optional<OperationStatus> status;
};

template <class Response>
Reading readingOf(const Pres::Wire::Decoded<Response>& decoded)
{
    Reading reading;
    if (!decoded.value.has_value()) {
        reading.problem = decoded.error.has_value() ? decoded.error->message : std::string("does not decode");
        return reading;
    }
    [[maybe_unused]] const Response& response = *decoded.value; // unused where neither branch applies
    if constexpr (requires { response.operationId; }) { // the operation this request started
        reading.id = response.operationId;
        reading.status = response.status;
    } else if constexpr (requires { response.result->operationId; }) { // a record, or the result of a cancel
        if (response.result.has_value()) {
            reading.id = response.result->operationId;
            reading.status = response.result->status;
        }
    }
    return reading;
}

Reading readAnswer(Operation operation, std::string_view document)
{
    namespace Wire = Pres::Wire;
    switch (operation) {
    case Operation::NegotiatePresentationVersion:
        return readingOf(Wire::decodeNegotiateResponse(document));
    case Operation::GetPresentationCapabilities:
        return readingOf(Wire::decodeCapabilitiesResponse(document));
    case Operation::GetLifecycleStatus:
        return readingOf(Wire::decodeLifecycleResponse(document));
    case Operation::GetPresentationSchema:
        return readingOf(Wire::decodeSchemaResponse(document));
    case Operation::GetPresentationState:
        return readingOf(Wire::decodeStateResponse(document));
    case Operation::SetPresentationState:
        return readingOf(Wire::decodeStateChangeResponse(document));
    case Operation::GetOperationStatus:
        return readingOf(Wire::decodeOperationStatusResponse(document));
    case Operation::CancelOperation:
        return readingOf(Wire::decodeCancelResponse(document));
    case Operation::PerformPresentationAction:
    case Operation::ClearAllHighlights:
    case Operation::ResetPresentationState:
        return readingOf(Wire::decodeActionResponse(document));
    }
    return Reading{.problem = "no operation of the contract", .id = std::nullopt, .status = std::nullopt};
}

// A text member of a request the host passes on as it is; empty when there is none.
std::string textMember(const json& request, const char* key)
{
    if (!request.is_object())
        return {};
    const auto found = request.find(key);
    return found != request.end() && found->is_string() ? found->get<std::string>() : std::string{};
}

} // namespace

struct PresentationBridge::Impl {
    Impl(PresentationBridge& owner, HostLog& hostLog, UiDispatcher& uiDispatcher)
        : bridge(&owner), log(&hostLog), dispatcher(&uiDispatcher)
    {
    }

    PresentationBridge* bridge; // the three are never null
    HostLog* log;
    UiDispatcher* dispatcher;
    Notify notify;
    EndSink onEnd;
    DetachSink onDetach;

    Support support = Support::Detached;
    std::optional<json> cachedSchema;        // FR-003: the document, with its revision and generation
    std::map<OperationId, Tracked> tracked;  // FR-005: the unfinished ones and the last kMaxKeptEnds ended ones
    std::deque<OperationId> ends;            // the ended ones, oldest first
    std::vector<OperationId> unreportedEnds; // ended, and not yet given to onEnd
    std::deque<std::string> events;          // FR-008: the documents not sent yet
    std::uint64_t dropped = 0;               // events lost since the last notification
    bool flushPosted = false;

    // Last, so it goes first: its destructor clears the receiver, whose callback uses everything above.
    std::unique_ptr<Pres::PresentationHostAdapter> adapter;

    // FR-004, PD6: one line per call into the plugin, in the log file only. HostLog adds the thread.
    void logCall(Operation operation) const
    {
        log->line("presentation_call", json{{"operation", std::string(Pres::toWireName(operation))}});
    }

    // An attach that ends without a session: the receiver is cleared and the adapter goes.
    void refuse(Support why)
    {
        (void)adapter->setEventCallback(nullptr);
        adapter.reset();
        support = why;
    }

    void postFlush()
    {
        if (flushPosted)
            return;
        dispatcher->post([this] {
            flushPosted = false;
            bridge->flush();
        });
        flushPosted = true;
    }

    // An operation's events can arrive before the call that started it has returned, so either makes the entry.
    Tracked& entryOf(OperationId id)
    {
        Tracked& entry = tracked[id];
        entry.id = id;
        return entry;
    }

    void markEnded(Tracked& entry, OperationStatus status)
    {
        if (entry.ended)
            return;
        entry.status = Pres::toWireName(status);
        entry.ended = true;
        ends.push_back(entry.id);
        unreportedEnds.push_back(entry.id);
        postFlush();
    }

    // FR-007: runs inside a delivery, so nothing here calls the plugin.
    void onEvent(std::string_view document)
    {
        if (support != Support::Supported)
            return; // the contract: an event before a successful negotiation is dropped
        const auto decoded = Pres::Wire::decodePresentationEvent(document);
        if (!decoded.value.has_value()) {
            log->line("presentation_event_refused",
                      json{{"problem", decoded.error.has_value() ? decoded.error->message : std::string{}}});
            return;
        }
        const Pres::PresentationEvent& event = *decoded.value;
        if (event.type == Pres::EventType::SchemaChanged)
            cachedSchema.reset();
        // Before the queue, so that a dropped event never hides an end (FR-008).
        const bool terminal =
            event.type == Pres::EventType::ActionCompleted || event.type == Pres::EventType::ActionFailed;
        if (terminal && event.operationId.has_value() && event.status.has_value())
            markEnded(entryOf(*event.operationId), *event.status);

        if (events.size() < kMaxQueuedEvents)
            events.emplace_back(document);
        else
            ++dropped;
        postFlush();
    }

    // The answer to one of the four operations that start something.
    void trackStarted(std::string_view operation, const json& request, OperationId id, OperationStatus status)
    {
        Tracked& entry = entryOf(id);
        entry.operation = operation;
        entry.elementId = textMember(request, "elementId");
        entry.action = textMember(request, "action");
        if (entry.ended)
            return; // its end event came first
        entry.status = Pres::toWireName(status);
        // Ended in its own answer: that is final, and without an open editor its event may never be delivered.
        if (isEnd(status))
            markEnded(entry, status);
    }

    [[nodiscard]] std::vector<OperationId> unfinished() const
    {
        std::vector<OperationId> ids;
        for (const auto& [id, entry] : tracked)
            if (!entry.ended)
                ids.push_back(id);
        return ids;
    }
};

PresentationBridge::PresentationBridge(HostLog& log, UiDispatcher& dispatcher)
    : impl_(std::make_unique<Impl>(*this, log, dispatcher))
{
}

PresentationBridge::~PresentationBridge() = default;

void PresentationBridge::setSinks(Notify notify, EndSink onEnd, DetachSink onDetach)
{
    impl_->notify = std::move(notify);
    impl_->onEnd = std::move(onEnd);
    impl_->onDetach = std::move(onDetach);
}

void PresentationBridge::attach(Steinberg::Vst::IEditController* controller)
{
    Impl& impl = *impl_;
    impl.adapter = std::make_unique<Pres::PresentationHostAdapter>(controller);
    if (!impl.adapter->supported()) {
        impl.refuse(Support::NoInterface);
        return;
    }

    // Without the receiver no end would ever be seen, so its refusal counts as the transport failure below does.
    const Steinberg::tresult registered =
        impl.adapter->setEventCallback([this](std::string_view document) { impl_->onEvent(document); });
    if (registered != Steinberg::kResultOk) {
        impl.log->line("presentation_attach_failed", json{{"step", "event_receiver"}, {"result", registered}});
        impl.refuse(Support::NoInterface);
        return;
    }

    impl.logCall(Operation::NegotiatePresentationVersion);
    const auto answer = impl.adapter->negotiatePresentationVersion(
        Pres::VersionRange{.min = Pres::kApiVersion, .max = Pres::kApiVersion});
    if (!answer.response.has_value()) {
        impl.log->line("presentation_attach_failed",
                       json{{"step", "negotiation"}, {"result", answer.transportResult}});
        impl.refuse(Support::NoInterface);
        return;
    }
    const std::optional<Pres::ApiVersion>& agreed = answer.response->result;
    if (!agreed.has_value() || agreed->major != Pres::kApiVersion.major) {
        impl.refuse(Support::UnsupportedApiVersion);
        return;
    }
    impl.support = Support::Supported;
}

void PresentationBridge::detach()
{
    // The five steps of plan §3.1 "Detach". Identifiers start at 1 again in the next instance, so nothing keyed by one
    // may be left. The adapter goes last: onEnd reads the records of the ended operations through it.
    Impl& impl = *impl_;
    if (impl.adapter != nullptr)
        (void)impl.adapter->setEventCallback(nullptr);
    flush();
    impl.onDetach();
    impl.tracked.clear();
    impl.ends.clear();
    impl.unreportedEnds.clear();
    impl.cachedSchema.reset();
    impl.events.clear();
    impl.dropped = 0;
    impl.adapter.reset();
    impl.support = Support::Detached;
}

PresentationBridge::Support PresentationBridge::support() const noexcept
{
    return impl_->support;
}

Outcome<nlohmann::json> PresentationBridge::invoke(std::string_view operation, const nlohmann::json& request)
{
    Impl& impl = *impl_;
    if (impl.support != Support::Supported)
        return notSupported();
    const std::optional<Operation> known = Pres::parseWireName<Operation>(operation);
    if (!known.has_value())
        return transportFailed(operation, "no operation of the contract");

    impl.logCall(*known);
    const auto answer = impl.adapter->invokeRaw(operation, request.dump());
    if (!answer.response.has_value()) {
        if (answer.failure == Pres::PresentationHostAdapter::HostCallError::NotSupported)
            return notSupported();
        return transportFailed(operation, "the plugin gave no answer");
    }
    const std::string& document = *answer.response;
    const Reading reading = readAnswer(*known, document);
    if (reading.problem.has_value())
        return transportFailed(operation, "the answer is no contract document (" + *reading.problem + ")");

    if (reading.id.has_value() && reading.status.has_value()) {
        if (Pres::parseWireName<Pres::OperationKind>(operation).has_value()) {
            impl.trackStarted(operation, request, *reading.id, *reading.status);
        } else if (const auto found = impl.tracked.find(*reading.id);
                   found != impl.tracked.end() && !found->second.ended) {
            // A record or a cancel tells the status only. The end is taken from the event (FR-005), which may still be
            // on its way: ending the operation here would answer a wait before that event was sent (PD3).
            found->second.status = Pres::toWireName(*reading.status);
        }
    }
    return Outcome<json>::success(json::parse(document));
}

Outcome<nlohmann::json> PresentationBridge::schema()
{
    if (impl_->cachedSchema.has_value())
        return Outcome<json>::success(*impl_->cachedSchema);
    Outcome<json> answer = invoke(Pres::toWireName(Operation::GetPresentationSchema), json::object());
    if (answer.value.has_value() && !answer.value->contains("error"))
        impl_->cachedSchema = answer.value;
    return answer;
}

Outcome<nlohmann::json> PresentationBridge::reset(const nlohmann::json& request)
{
    // The answers to the cancels decide nothing: the reset follows either way, and each end comes as its event.
    for (const OperationId id : impl_->unfinished())
        (void)invoke(Pres::toWireName(Operation::CancelOperation), json{{"operationId", id}});
    return invoke(Pres::toWireName(Operation::ResetPresentationState), request);
}

Outcome<nlohmann::json> PresentationBridge::operationStatus(Pres::OperationId id)
{
    return invoke(Pres::toWireName(Operation::GetOperationStatus), json{{"operationId", id}});
}

void PresentationBridge::editorRemoved()
{
    // The one end without an event (presentation-api.md "Events", rule 5), so here the record ends the operation.
    Impl& impl = *impl_;
    for (const OperationId id : impl.unfinished()) {
        (void)operationStatus(id); // leaves the record's status in the entry
        Tracked& entry = impl.entryOf(id);
        const std::optional<OperationStatus> status = Pres::parseWireName<OperationStatus>(entry.status);
        if (status.has_value() && isEnd(*status))
            impl.markEnded(entry, *status);
    }
}

void PresentationBridge::flush()
{
    Impl& impl = *impl_;
    std::deque<std::string> events = std::exchange(impl.events, {});
    const std::uint64_t dropped = std::exchange(impl.dropped, 0);
    const std::vector<OperationId> ended = std::exchange(impl.unreportedEnds, {});

    while (!events.empty()) {
        json batch = json::array();
        while (!events.empty() && batch.size() < kMaxEventsPerMessage) {
            batch.push_back(json::parse(events.front()));
            events.pop_front();
        }
        json params = json::object();
        params["events"] = std::move(batch);
        // The lost events came after every queued one, so their count goes with the last of these.
        if (events.empty() && dropped > 0)
            params["dropped"] = dropped;
        impl.notify("presentation.events", params);
    }

    // PD3: only now, so the client has an operation's events before the answer to a wait for it.
    for (const OperationId id : ended)
        impl.onEnd(id);

    while (impl.ends.size() > kMaxKeptEnds) {
        impl.tracked.erase(impl.ends.front());
        impl.ends.pop_front();
    }
}

const PresentationBridge::Tracked* PresentationBridge::find(Pres::OperationId id) const noexcept
{
    const auto found = impl_->tracked.find(id);
    return found != impl_->tracked.end() ? &found->second : nullptr;
}

} // namespace Krate::DemoHost
