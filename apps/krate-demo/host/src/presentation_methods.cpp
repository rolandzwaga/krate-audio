// Krate Demo host: the eight presentation.* methods and the wait (specs/krate-demo-phase12 plan §3.2, §3.4; FR-009 to
// FR-011). A contract error is a result (the plugin's own document); only a missing API, a failed transport and
// malformed `params` are errors of the request. What stands inside `request` is judged by the plugin, never here.
#include "presentation_methods.h"

#include "host_clock.h"
#include "rpc_server.h"
#include "ui_dispatcher.h"

#include <algorithm>
#include <array>
#include <string>
#include <string_view>
#include <utility>

namespace Krate::DemoHost {

namespace {

using json = nlohmann::json;

constexpr std::int64_t kNoDeadline = std::numeric_limits<std::int64_t>::max();
constexpr std::uint64_t kMaxWaitMs = 60'000; // FR-011
constexpr std::int64_t kNsPerMs = 1'000'000;

// The methods that hand their document straight to one contract operation (FR-009's table). getSchema (the cache),
// resetState (it cancels first) and waitForOperation have a way of their own.
struct DirectMethod {
    std::string_view method;
    std::string_view operation;
};
constexpr std::array<DirectMethod, 5> kDirectMethods{{
    {.method = "presentation.getState", .operation = "get_presentation_state"},
    {.method = "presentation.getCapabilities", .operation = "get_presentation_capabilities"},
    {.method = "presentation.performAction", .operation = "perform_presentation_action"},
    {.method = "presentation.setState", .operation = "set_presentation_state"},
    {.method = "presentation.clearAllHighlights", .operation = "clear_all_highlights"},
}};

[[nodiscard]] Outcome<json> fail(HostErrorName name, std::string message, std::string path)
{
    return Outcome<json>::failure(HostError{.name = name, .message = std::move(message), .path = std::move(path)});
}

[[nodiscard]] const json* member(const json& object, const char* name)
{
    if (!object.is_object())
        return nullptr;
    const auto it = object.find(name);
    return it == object.end() ? nullptr : &*it;
}

// A whole number in 1 .. max; the JSON parser stores every non-negative integer as unsigned.
[[nodiscard]] std::optional<std::uint64_t> positiveInteger(const json* value, std::uint64_t max)
{
    if (value == nullptr || !value->is_number_unsigned())
        return std::nullopt;
    const auto number = value->get<std::uint64_t>();
    if (number < 1 || number > max)
        return std::nullopt;
    return number;
}

[[nodiscard]] Outcome<json> asResponse(Outcome<json> answer)
{
    if (!answer.ok())
        return answer;
    return Outcome<json>::success(json{{"response", answer.take()}});
}

// What get_operation_status answered: a record has a `status`, the contract's error document has none.
enum class RecordState : std::uint8_t { NoRecord, Unfinished, Ended };

[[nodiscard]] RecordState recordStateOf(const Outcome<json>& answer)
{
    if (!answer.ok())
        return RecordState::NoRecord;
    const json* status = member(*answer.value, "status");
    if (status == nullptr)
        return RecordState::NoRecord;
    const bool ended = *status == "completed" || *status == "failed" || *status == "cancelled";
    return ended ? RecordState::Ended : RecordState::Unfinished;
}

// The answer to a wait: a record goes out under `outcome`, the contract's error document (an unknown identifier) as
// `refused` (PD5), a host error as it is.
[[nodiscard]] Outcome<json> waitAnswer(Outcome<json> answer, std::string_view outcome)
{
    if (!answer.ok())
        return answer;
    if (recordStateOf(answer) == RecordState::NoRecord)
        return Outcome<json>::success(json{{"outcome", "refused"}, {"response", answer.take()}});
    return Outcome<json>::success(json{{"outcome", std::string(outcome)}, {"record", answer.take()}});
}

} // namespace

PresentationMethods::PresentationMethods(PresentationBridge& bridge, UiDispatcher& dispatcher)
    : bridge_(bridge), dispatcher_(dispatcher)
{
}

void PresentationMethods::bind(RpcServer& server) noexcept
{
    server_ = &server;
}

std::optional<Outcome<nlohmann::json>> PresentationMethods::handle(const Request& request)
{
    bridge_.flush(); // PD3: what has happened so far goes out before this request's answer

    const std::string& method = request.method;
    if (method == "presentation.waitForOperation")
        return waitForOperation(request);

    const json* document = member(request.params, "request");
    if (document == nullptr || !document->is_object())
        return fail(HostErrorName::InvalidParams, method + " needs request, an object", "/params/request");

    if (method == "presentation.getSchema") {
        // The contract's request is empty. One that is not goes to the plugin, which refuses it in its own words.
        return asResponse(document->empty() ? bridge_.schema()
                                            : bridge_.invoke("get_presentation_schema", *document));
    }
    if (method == "presentation.resetState")
        return asResponse(bridge_.reset(*document));

    const auto direct = std::find_if(kDirectMethods.begin(), kDirectMethods.end(),
                                     [&method](const DirectMethod& row) { return row.method == method; });
    if (direct == kDirectMethods.end()) // RpcServer answers -32601 before it calls here; this is the defensive answer
        return fail(HostErrorName::Unsupported, "unknown method " + method, "/method");

    const bool isCapabilities = method == "presentation.getCapabilities";
    if (isCapabilities) { // FR-010: a plugin without the API is an answer, not an error
        const PresentationBridge::Support support = bridge_.support();
        if (support == PresentationBridge::Support::NoInterface)
            return Outcome<json>::success(json{{"supported", false}, {"reason", "no_interface"}});
        if (support == PresentationBridge::Support::UnsupportedApiVersion)
            return Outcome<json>::success(json{{"supported", false}, {"reason", "unsupported_api_version"}});
    }
    Outcome<json> answer = asResponse(bridge_.invoke(direct->operation, *document));
    if (isCapabilities && answer.ok())
        (*answer.value)["supported"] = true;
    return answer;
}

// ------------------------------------------------------------------------------
// The wait (FR-011)
// ------------------------------------------------------------------------------

std::optional<Outcome<nlohmann::json>> PresentationMethods::waitForOperation(const Request& request)
{
    const std::optional<std::uint64_t> id =
        positiveInteger(member(request.params, "operationId"), std::numeric_limits<Pres::OperationId>::max());
    if (!id.has_value())
        return fail(HostErrorName::InvalidParams, request.method + " needs operationId, an integer from 1",
                    "/params/operationId");
    const std::optional<std::uint64_t> timeoutMs = positiveInteger(member(request.params, "timeoutMs"), kMaxWaitMs);
    if (!timeoutMs.has_value())
        return fail(HostErrorName::InvalidParams, request.method + " needs timeoutMs, an integer 1 .. 60000",
                    "/params/timeoutMs");

    const PresentationBridge::Tracked* tracked = bridge_.find(*id);
    const bool untracked = tracked == nullptr;
    if (untracked || tracked->ended) {
        Outcome<json> status = bridge_.operationStatus(*id);
        // An operation the bridge does not track but the plugin still runs has not ended: it is waited for below.
        if (!untracked || recordStateOf(status) != RecordState::Unfinished)
            return waitAnswer(std::move(status), "ended");
    }

    const std::int64_t nowNs = steadyNowNs();
    const std::int64_t deadlineNs = nowNs + static_cast<std::int64_t>(*timeoutMs) * kNsPerMs;
    server_->addPending(PendingReply{.id = request.id, .method = request.method, .startedNs = nowNs});
    waiters_.push_back(Waiter{.requestId = request.id, .operation = *id, .deadlineNs = deadlineNs});
    earliestDeadlineNs_.store(std::min(earliestDeadlineNs_.load(std::memory_order_relaxed), deadlineNs),
                              std::memory_order_relaxed); // written on the UI thread only
    return std::nullopt;
}

void PresentationMethods::onOperationEnded(Pres::OperationId id)
{
    const std::vector<Waiter> waiting = takeWaiters([id](const Waiter& waiter) { return waiter.operation == id; });
    if (waiting.empty())
        return; // nobody waits, so the plugin is not asked
    const Outcome<json> answer = waitAnswer(bridge_.operationStatus(id), "ended");
    for (const Waiter& waiter : waiting)
        server_->completePending(waiter.requestId, answer);
}

void PresentationMethods::pollOnIpc()
{
    // Relaxed: only a time is compared here. The waiters themselves are read on the UI thread, behind the post.
    if (steadyNowNs() < earliestDeadlineNs_.load(std::memory_order_relaxed))
        return;
    if (expiryPosted_.exchange(true))
        return; // one post in flight at most, however long the UI thread is busy
    dispatcher_.post([this] { expireWaiters(); });
}

void PresentationMethods::expireWaiters()
{
    expiryPosted_.store(false); // first, so that nothing below can stop later deadlines; a second post is harmless
    bridge_.flush();            // an end that is already queued answers its wait as ended, after its event (PD3)

    const std::int64_t nowNs = steadyNowNs();
    const std::vector<Waiter> expired =
        takeWaiters([nowNs](const Waiter& waiter) { return waiter.deadlineNs <= nowNs; });
    for (const Waiter& waiter : expired) {
        Outcome<json> status = bridge_.operationStatus(waiter.operation);
        const std::string_view outcome = recordStateOf(status) == RecordState::Ended ? "ended" : "timed_out";
        server_->completePending(waiter.requestId, waitAnswer(std::move(status), outcome));
    }
}

void PresentationMethods::failWaiters()
{
    const std::vector<Waiter> left = takeWaiters([](const Waiter& /*waiter*/) { return true; });
    for (const Waiter& waiter : left)
        server_->completePending(waiter.requestId,
                                 fail(HostErrorName::PresentationTransportFailed,
                                      "the plugin instance was released before the operation ended", "/method"));
}

std::vector<PresentationMethods::Waiter>
PresentationMethods::takeWaiters(const std::function<bool(const Waiter&)>& matches)
{
    std::vector<Waiter> taken;
    std::vector<Waiter> kept;
    std::int64_t earliest = kNoDeadline;
    for (Waiter& waiter : waiters_) {
        if (matches(waiter)) {
            taken.push_back(std::move(waiter));
            continue;
        }
        earliest = std::min(earliest, waiter.deadlineNs);
        kept.push_back(std::move(waiter));
    }
    waiters_ = std::move(kept);
    earliestDeadlineNs_.store(earliest, std::memory_order_relaxed);
    return taken;
}

} // namespace Krate::DemoHost
