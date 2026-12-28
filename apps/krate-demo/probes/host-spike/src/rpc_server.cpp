#if defined(_WIN32)

#include "rpc_server.h"

#include "rpc_channels.h"
#include "thread_log.h"
#include "ui_dispatcher.h"

#include <exception>
#include <stdexcept>
#include <utility>

// Plan §3.3: newline-delimited JSON-RPC 2.0, UTF-8, one object per line (nlohmann/json v3.12.0, PD9). Every message the
// spike writes carries "probe": <server version> (FR-062); a request whose "probe" differs is answered with -32001 and
// the spike keeps running. An On::Ipc handler runs on the ipc thread; an On::Ui handler is posted through UiDispatcher
// (a WM_APP message, PD5). No C++ exception leaves a handler: it becomes a -32603 reply (plan §3.2.9).

namespace KrateDemo::Probe {

namespace {

using json = nlohmann::json;

constexpr int kParseError = -32700;
constexpr int kInvalidRequest = -32600;
constexpr int kMethodNotFound = -32601;
constexpr int kInvalidParams = -32602;
constexpr int kInternalError = -32603;
constexpr int kProbeVersionMismatch = -32001;

// Never throws on invalid UTF-8 in a string: it is replaced (U+FFFD), so a reply can always be written.
std::string serialize(const json& message)
{
    return message.dump(-1, ' ', false, json::error_handler_t::replace);
}

json errorObject(const RpcError& err)
{
    json object = {{"code", err.code}, {"message", err.message}};
    if (!err.data.is_null())
        object["data"] = err.data;
    return object;
}

const char* currentThreadName() noexcept
{
    const char* name = ThreadLog::threadName();
    return (name != nullptr && name[0] != '\0') ? name : "unnamed";
}

void invoke(const RpcServer::Handler& handler, const json& params, Reply reply)
{
    try {
        handler(params, reply);
    } catch (const RpcError& err) {
        reply.error(err);
    } catch (const std::exception& e) {
        reply.error(RpcError{kInternalError, e.what(), json()});
    } catch (...) {
        reply.error(RpcError{kInternalError, "non-standard exception in handler", json()});
    }
}

} // namespace

// ---------------------------------------------------------------------------------------------------------------------
// Reply

Reply::Reply(RpcServer& server, nlohmann::json id)
    : server_(&server), id_(std::move(id)), answered_(std::make_shared<std::atomic<bool>>(false))
{
}

bool Reply::claim(const char* kind)
{
    if (!answered_->exchange(true, std::memory_order_acq_rel))
        return true;
    server_->log_.line("rpc_reply_twice", {{"method", method_}, {"id", id_}, {"kind", kind}});
    return false;
}

void Reply::result(nlohmann::json value)
{
    if (claim("result"))
        server_->sendResponse(*this, std::move(value), "result");
}

void Reply::error(const RpcError& err)
{
    if (claim("error"))
        server_->sendResponse(*this, errorObject(err), "error");
}

// ---------------------------------------------------------------------------------------------------------------------
// RpcServer

RpcServer::RpcServer(Channel& channel, UiDispatcher& ui, ThreadLog& log, int probeVersion)
    : channel_(channel), ui_(ui), log_(log), probeVersion_(probeVersion)
{
}

void RpcServer::addMethod(std::string name, On where, Handler handler)
{
    // The table is read without a lock by the ipc thread, so it is complete before reading starts.
    if (reading_.load(std::memory_order_acquire))
        throw std::logic_error("RpcServer::addMethod after runOnIpcThread started: " + name);
    if (methods_.contains(name))
        throw std::logic_error("RpcServer::addMethod: duplicate method " + name);
    methods_.emplace(std::move(name), Method{where, std::move(handler)});
}

void RpcServer::notify(std::string_view method, const nlohmann::json& params)
{
    // The `ready` notification of plan §3.3 is notify("ready", {pid, mode, transport, port, log, threads}).
    writeMessage(json{{"jsonrpc", "2.0"}, {"probe", probeVersion_}, {"method", method}, {"params", params}});
}

void RpcServer::runOnIpcThread()
{
    reading_.store(true, std::memory_order_release);
    const char* reason = "stopped";
    try {
        std::string line;
        while (!stopRequested_.load(std::memory_order_acquire)) {
            if (!channel_.readLine(line)) {
                reason = "channel closed";
                break;
            }
            if (stopRequested_.load(std::memory_order_acquire))
                break; // a line read after stopReading() is not answered
            handleLine(line);
        }
    } catch (const std::exception& e) {
        reason = "read failed";
        try {
            log_.line("rpc_read_failed", {{"what", e.what()}});
        } catch (...) { // NOLINT(bugprone-empty-catch): no exception may leave the ipc thread's entry
        }
    }

    try {
        json totals = json::array();
        {
            std::lock_guard lock(tallyMutex_);
            for (const auto& [key, count] : answers_)
                totals.push_back({{"method", key.first}, {"thread", key.second}, {"answered", count}});
        }
        log_.line("rpc_read_end", {{"reason", reason}, {"answers", std::move(totals)}});
    } catch (...) { // NOLINT(bugprone-empty-catch): no exception may leave the ipc thread's entry
    }
}

void RpcServer::stopReading()
{
    stopRequested_.store(true, std::memory_order_release);
}

void RpcServer::handleLine(const std::string& line)
{
    if (line.find_first_not_of(" \t\r") == std::string::npos)
        return; // a blank line is not a message

    const json request = json::parse(line, nullptr, false);
    if (request.is_discarded()) {
        sendErrorTo(nullptr, RpcError{kParseError, "parse error", json()});
        return;
    }
    if (request.is_array()) {
        sendErrorTo(nullptr, RpcError{kInvalidRequest, "invalid request: batches are not supported", json()});
        return;
    }
    if (!request.is_object()) {
        sendErrorTo(nullptr, RpcError{kInvalidRequest, "invalid request: not an object", json()});
        return;
    }

    const auto idIt = request.find("id");
    if (idIt != request.end() && !(idIt->is_string() || idIt->is_number() || idIt->is_null())) {
        sendErrorTo(nullptr, RpcError{kInvalidRequest, "invalid request: id must be a string, a number or null", json()});
        return;
    }

    Reply reply(*this, idIt != request.end() ? *idIt : json());
    reply.notification_ = idIt == request.end();
    const auto methodIt = request.find("method");
    if (methodIt != request.end() && methodIt->is_string())
        reply.method_ = methodIt->get<std::string>();

    // The version is checked first: a message from another protocol version is refused whatever else it holds.
    const auto probeIt = request.find("probe");
    if (probeIt == request.end() || !probeIt->is_number_integer() || probeIt->get<int64_t>() != probeVersion_) {
        reply.error(RpcError{kProbeVersionMismatch, "probe version mismatch",
                             {{"expected", probeVersion_}, {"got", probeIt != request.end() ? *probeIt : json()}}});
        return;
    }

    const auto versionIt = request.find("jsonrpc");
    if (versionIt == request.end() || !versionIt->is_string() || versionIt->get<std::string>() != "2.0") {
        reply.error(RpcError{kInvalidRequest, "invalid request: jsonrpc must be \"2.0\"", json()});
        return;
    }
    if (methodIt == request.end() || !methodIt->is_string()) {
        reply.error(RpcError{kInvalidRequest, "invalid request: method must be a string", json()});
        return;
    }

    const auto paramsIt = request.find("params");
    if (paramsIt != request.end() && !paramsIt->is_object()) {
        reply.error(RpcError{kInvalidParams, "invalid params: params must be an object", json()});
        return;
    }

    const auto found = methods_.find(reply.method_);
    if (found == methods_.end()) {
        reply.error(RpcError{kMethodNotFound, "method not found", {{"method", reply.method_}}});
        return;
    }

    dispatch(found->second, paramsIt != request.end() ? *paramsIt : json::object(), std::move(reply));
}

void RpcServer::dispatch(const Method& method, const nlohmann::json& params, Reply reply)
{
    if (method.where == On::Ipc) {
        invoke(method.handler, params, std::move(reply));
        return;
    }
    // On::Ui. The table entry outlives the closure: methods_ is never changed once reading has started.
    const Handler* handler = &method.handler;
    try {
        ui_.post([handler, params, reply]() { invoke(*handler, params, reply); });
    } catch (const std::exception& e) {
        reply.error(RpcError{kInternalError, std::string("UI dispatch failed: ") + e.what(), json()});
    }
}

void RpcServer::sendResponse(const Reply& reply, nlohmann::json body, const char* key)
{
    const bool isError = std::string_view(key) == "error";
    if (isError) {
        try {
            log_.line("rpc_error", {{"method", reply.method_}, {"id", reply.id_}, {"error", body}});
        } catch (...) { // NOLINT(bugprone-empty-catch): logging must not stop the reply
        }
    }
    if (!reply.notification_) {
        json message = {{"jsonrpc", "2.0"}, {"probe", probeVersion_}, {"id", reply.id_}};
        message[key] = std::move(body);
        writeMessage(message);
    }
    countAnswer(reply.method_);
}

void RpcServer::sendErrorTo(const nlohmann::json& id, const RpcError& err)
{
    const json body = errorObject(err);
    try {
        log_.line("rpc_error", {{"method", nullptr}, {"id", id}, {"error", body}});
    } catch (...) { // NOLINT(bugprone-empty-catch): logging must not stop the reply
    }
    writeMessage(json{{"jsonrpc", "2.0"}, {"probe", probeVersion_}, {"id", id}, {"error", body}});
}

void RpcServer::writeMessage(const nlohmann::json& message)
{
    const std::string text = serialize(message);
    std::string failure;
    {
        std::lock_guard lock(writeMutex_);
        try {
            channel_.writeLine(text);
        } catch (const std::exception& e) {
            failure = e.what();
        }
    }
    if (!failure.empty()) {
        try {
            log_.line("rpc_write_failed", {{"what", failure}});
        } catch (...) { // NOLINT(bugprone-empty-catch): the caller may be a thread entry
        }
    }
}

// The FR-021 log names the thread that answered each series (FR-064): the first answer of every (method, thread) pair
// is logged, then every 1000th, and the totals at the end of reading. A line per answer would put a flushed file
// write inside every round trip that L5 times.
void RpcServer::countAnswer(const std::string& method)
{
    const char* thread = currentThreadName();
    uint64_t count = 0;
    {
        std::lock_guard lock(tallyMutex_);
        count = ++answers_[{method.empty() ? std::string("(invalid)") : method, std::string(thread)}];
    }
    if (count == 1 || count % 1000 == 0) {
        try {
            log_.line("rpc_answer", {{"method", method}, {"answered", count}});
        } catch (...) { // NOLINT(bugprone-empty-catch): logging must not stop the reply
        }
    }
}

} // namespace KrateDemo::Probe

#endif // defined(_WIN32)
