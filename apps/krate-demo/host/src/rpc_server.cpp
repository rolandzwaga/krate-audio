// Krate Demo host: the IPC thread (plan §3.6, PD8, R13; FR-080 to FR-087, DS11).
//
// One loop on the ipc thread: read the lines stdin holds (LineTransport::tryReadLine never blocks), dispatch each,
// poll the continuations finished on the ipc thread (HostMethods::pollOnIpc), write host.heartbeat every 250 ms, and
// idle 2 ms (sync::ipcIdlePoll, the one uncounted ipc wait) when no line came in. IPC-thread methods run here to
// completion without waiting on another thread; UI-thread methods are posted to the UiDispatcher and replied by the UI
// thread when done (the host never times a request out, FR-086). End of file and a framing error only hand the
// shutdown chain to the UI thread (HostMethods::onInputClosed); the loop stops reading and keeps its heartbeat until
// HostApp::terminate calls requestStop.
#include "rpc_server.h"

#include "host_clock.h"
#include "host_log.h"
#include "host_methods.h"
#include "protocol.h"
#include "ui_dispatcher.h"

#include <algorithm>
#include <chrono>
#include <exception>
#include <string>
#include <utility>
#include <variant>

namespace Krate::DemoHost {

namespace {

using nlohmann::json;

constexpr std::int64_t kHeartbeatPeriodNs = 250'000'000;    // DS11
constexpr std::chrono::milliseconds kIdlePoll{2};          // PD8 `ipcIdlePoll`
constexpr int kMaxLinesPerIteration = 64;                  // a burst of requests never starves the heartbeat check

// Nanosecond times and 64-bit counters are decimal strings (plan §3.5; common.schema.json `decimalString`).
[[nodiscard]] std::string decimal(std::int64_t value)
{
    return std::to_string(std::max<std::int64_t>(value, 0));
}

// The id of a line parseRequestLine refused for its envelope or its protocol major, so the error answers the request
// it belongs to (FR-082: -32001 carries the request's id). null when the id cannot be read (JSON-RPC 2.0, "Response
// object": "If there was an error in detecting the id in the Request object ... it MUST be Null").
[[nodiscard]] json idOfRefusedLine(std::string_view line)
{
    if (!line.empty() && line.back() == '\r')
        line.remove_suffix(1);
    const json message = json::parse(line.begin(), line.end(), nullptr, false);
    if (message.is_discarded() || !message.is_object())
        return {};
    const auto it = message.find("id");
    if (it == message.end() || !(it->is_string() || it->is_number()))
        return {};
    return *it;
}

[[nodiscard]] const MethodSpec* findMethod(std::string_view name) noexcept
{
    for (const MethodSpec& spec : methodTable())
        if (spec.name == name)
            return &spec;
    return nullptr;
}

} // namespace

RpcServer::RpcServer(LineTransport& transport, UiDispatcher& dispatcher, HostMethods& methods, HostLog& log)
    : transport_(transport), dispatcher_(dispatcher), methods_(methods), log_(log)
{
}

RpcServer::~RpcServer()
{
    requestStop();
    sync::joinThread(thread_);
}

void RpcServer::start()
{
    if (thread_.joinable())
        return;
    stopRequested_.store(false, std::memory_order_release);
    thread_ = std::thread([this] { loop(); });
}

void RpcServer::requestStop()
{
    stopRequested_.store(true, std::memory_order_release);
}

void RpcServer::join()
{
    sync::joinThread(thread_);
}

void RpcServer::notify(std::string_view method, const nlohmann::json& params)
{
    // host.exiting is the last line (FR-087): a heartbeat or a late reply between it and requestStop is dropped.
    writeLine(notificationLine(method, params), method == "host.exiting");
}

void RpcServer::reply(const nlohmann::json& id, const Outcome<nlohmann::json>& outcome)
{
    if (outcome.error.has_value()) {
        writeLine(errorLine(id, toRpcError(*outcome.error)));
        return;
    }
    if (!outcome.value.has_value()) { // neither set: a handler bug, answered rather than left unanswered (R13)
        writeLine(errorLine(id, RpcError{.code = kRpcInternalError, .message = "the handler returned no result",
                                         .data = json()}));
        return;
    }
    writeLine(responseLine(id, *outcome.value));
}

void RpcServer::replyError(const nlohmann::json& id, const RpcError& error)
{
    writeLine(errorLine(id, error));
}

void RpcServer::setUiBusy(std::optional<Busy> busy) noexcept
{
    const sync::Lock lock(busyMutex_);
    busy_ = std::move(busy);
}

void RpcServer::addPending(PendingReply pending)
{
    const sync::Lock lock(pendingMutex_);
    pending_.push_back(std::move(pending));
}

void RpcServer::completePending(const nlohmann::json& id, const Outcome<nlohmann::json>& outcome)
{
    // Answered once (R13): a record answerAllPending already answered is gone, so its completion writes nothing.
    if (!erasePending(id)) {
        log_.line("pending_not_found", json{{"id", id}});
        return;
    }
    reply(id, outcome);
}

std::size_t RpcServer::pendingCount() const noexcept
{
    const sync::Lock lock(pendingMutex_);
    return pending_.size();
}

void RpcServer::answerAllPending(const RpcError& error)
{
    std::vector<PendingReply> pending;
    {
        const sync::Lock lock(pendingMutex_);
        pending.swap(pending_);
    }
    for (const PendingReply& record : pending)
        replyError(record.id, error);
}

bool RpcServer::erasePending(const nlohmann::json& id)
{
    const sync::Lock lock(pendingMutex_);
    const auto it = std::find_if(pending_.begin(), pending_.end(), [&id](const PendingReply& p) { return p.id == id; });
    if (it == pending_.end())
        return false;
    pending_.erase(it);
    return true;
}

void RpcServer::writeLine(const std::string& line, bool last)
{
    const sync::Lock lock(writeMutex_);
    if (outputClosed_)
        return;
    if (!transport_.writeLine(line) && !writeFailed_) {
        // stdout is gone (the orchestrator closed it): logged once; end of file on stdin ends the session.
        writeFailed_ = true;
        log_.line("stdout_write_failed", json::object());
    }
    outputClosed_ = last;
}

void RpcServer::noteException(std::string_view where, std::string_view what)
{
    log_.line("exception", json{{"where", std::string(where)}, {"what", std::string(what)}});
    std::string message(where);
    message += ": ";
    message += what;
    notify("host.error", json{{"name", "handler_exception"}, {"message", std::move(message)}});
}

void RpcServer::loop()
{
    sync::setThisThreadRole(sync::ThreadRole::Ipc, L"krate-demo-host ipc");
    // The first heartbeat one period after the start, so host.ready (written by HostApp::start) stays the first line.
    std::int64_t nextHeartbeatNs = steadyNowNs() + kHeartbeatPeriodNs;

    while (!stopRequested_.load(std::memory_order_acquire)) {
        bool handledLine = false;
        // No exception leaves the thread (it would end the process): each step reports its own and the loop goes on.
        try {
            handledLine = readInput();
        } catch (const std::exception& e) {
            noteException("dispatch", e.what());
        } catch (...) {
            noteException("dispatch", "unknown exception");
        }
        try {
            methods_.pollOnIpc();
        } catch (const std::exception& e) {
            noteException("pollOnIpc", e.what());
        } catch (...) {
            noteException("pollOnIpc", "unknown exception");
        }

        const std::int64_t nowNs = steadyNowNs();
        if (nowNs >= nextHeartbeatNs) {
            try {
                sendHeartbeat(nowNs);
            } catch (const std::exception& e) {
                noteException("heartbeat", e.what());
            } catch (...) {
                noteException("heartbeat", "unknown exception");
            }
            // Keep the 250 ms period; after a late iteration the next beat is one period from now.
            nextHeartbeatNs += kHeartbeatPeriodNs;
            if (nextHeartbeatNs <= nowNs)
                nextHeartbeatNs = nowNs + kHeartbeatPeriodNs;
        }

        if (!handledLine)
            sync::ipcIdlePoll(kIdlePoll);
    }
}

bool RpcServer::readInput()
{
    bool handled = false;
    std::string line;
    for (int i = 0; i < kMaxLinesPerIteration && !inputClosed_; ++i) {
        const LineTransport::Read read = transport_.tryReadLine(line);
        if (read == LineTransport::Read::NoData)
            break;
        if (read == LineTransport::Read::Eof) {
            closeInput("stdin_closed"); // FR-087
            break;
        }
        handled = true;
        dispatchLine(line);
    }
    return handled;
}

void RpcServer::dispatchLine(const std::string& line)
{
    std::variant<Request, RpcError> parsed = parseRequestLine(line);
    if (const RpcError* error = std::get_if<RpcError>(&parsed)) {
        if (error->code == kRpcParseError) {
            // A line that is not JSON, or over 64 MiB: the stream can no longer be trusted (plan §3.3, FR-054).
            replyError(json(), *error);
            closeInput("framing_error");
            return;
        }
        replyError(idOfRefusedLine(line), *error); // -32600, -32001: the server keeps running (FR-082)
        return;
    }

    Request request = std::get<Request>(std::move(parsed));
    if (request.id.is_null()) {
        // A client notification gets no reply (JSON-RPC 2.0, "Notification"); the protocol defines none (plan §3.4).
        log_.line("client_notification", json{{"method", request.method}});
        return;
    }

    const MethodSpec* spec = findMethod(request.method);
    if (spec == nullptr) {
        replyError(request.id,
                   RpcError{.code = kRpcMethodNotFound, .message = "unknown method " + request.method,
                            .data = json{{"path", "/method"}}});
        return;
    }

    // Runs one request on the calling thread and answers it unless it became a continuation (HostMethods::handle).
    // An exception is answered -32603 with host.error (plan §3), and a pending record the handler made before it threw
    // is dropped so the request is answered exactly once (R13).
    auto run = [this](const Request& req) {
        try {
            std::optional<Outcome<json>> outcome = methods_.handle(req);
            if (outcome.has_value())
                reply(req.id, *outcome);
            return;
        } catch (const std::exception& e) {
            noteException(req.method, e.what());
        } catch (...) {
            noteException(req.method, "unknown exception");
        }
        if (sync::thisThreadRole() == sync::ThreadRole::Ui)
            setUiBusy(std::nullopt); // the handler's busy mark may be left behind by the throw (DS11)
        (void)erasePending(req.id); // whether or not the handler had recorded one, the reply below is the only answer
        replyError(req.id, RpcError{.code = kRpcInternalError, .message = "internal error in " + req.method,
                                    .data = json()});
    };

    if (spec->thread == On::Ipc) {
        run(request); // never waits on another thread (PD8)
        return;
    }
    dispatcher_.post([run, req = std::move(request)] { run(req); }); // answered in arrival order by the UI thread
}

void RpcServer::closeInput(std::string_view reason)
{
    if (inputClosed_)
        return;
    inputClosed_ = true; // stdin is never read again; the heartbeat goes on until requestStop
    log_.line("input_closed", json{{"reason", std::string(reason)}});
    // Posts the shutdown chain to the UI thread (plan §3.6, §3.20): never run here, where Platform::quit would post
    // WM_QUIT to the wrong thread and unload the plugin off the UI thread.
    methods_.onInputClosed(reason);
}

void RpcServer::sendHeartbeat(std::int64_t nowNs)
{
    json busy; // null when the UI thread runs no request (DS11)
    {
        const sync::Lock lock(busyMutex_);
        if (busy_.has_value())
            busy = json{{"method", busy_->method}, {"id", busy_->id}, {"startedNs", decimal(busy_->startedNs)}};
    }
    notify("host.heartbeat", json{{"seq", heartbeatSeq_++},
                                  {"nowNs", decimal(nowNs)},
                                  {"audioBlock", decimal(methods_.audioBlock())},
                                  {"uiPumpNs", decimal(dispatcher_.lastPumpNs())},
                                  {"uiBusyWith", std::move(busy)}});
}

} // namespace Krate::DemoHost
