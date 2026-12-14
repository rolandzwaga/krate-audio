// Krate Demo Phase 1 host spike: newline-delimited JSON-RPC 2.0 server (plan §3.3, FR-007, FR-062). Never shipped.
#pragma once

#include <nlohmann/json.hpp>

#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>

namespace KrateDemo::Probe {

class Channel;
class ThreadLog;
class UiDispatcher;
class RpcServer;

// An error reply (plan §3.3 "Error codes"). Also thrown by handlers and helpers; the server turns it into a reply.
struct RpcError { int code; std::string message; nlohmann::json data; };

// The answer slot of one request. Copyable; result or error may be called once, from any thread.
class Reply {
public:
    void result(nlohmann::json value);
    void error(const RpcError& err);

private:
    friend class RpcServer;
    Reply(RpcServer& server, nlohmann::json id);

    // Claims the slot; false (and a log line) when it was already answered.
    bool claim(const char* kind);

    RpcServer* server_ = nullptr;
    nlohmann::json id_;
    std::shared_ptr<std::atomic<bool>> answered_;
    std::string method_;        // for the per-thread answer tally in the log
    bool notification_ = false; // a request without "id": JSON-RPC 2.0 sends no response
};

class RpcServer {
public:
    enum class On : uint8_t { Ipc, Ui };
    using Handler = std::function<void(const nlohmann::json& params, Reply reply)>;

    RpcServer(Channel& channel, UiDispatcher& ui, ThreadLog& log, int probeVersion);
    RpcServer(const RpcServer&) = delete;
    RpcServer& operator=(const RpcServer&) = delete;

    void addMethod(std::string name, On where, Handler handler);
    void notify(std::string_view method, const nlohmann::json& params);
    // The ipc thread's read loop; returns when the channel closes or stopReading() was called.
    void runOnIpcThread();
    void stopReading();

private:
    friend class Reply;

    struct Method {
        On where;
        Handler handler;
    };

    void handleLine(const std::string& line);
    void dispatch(const Method& method, const nlohmann::json& params, Reply reply);
    void sendResponse(const Reply& reply, nlohmann::json body, const char* key);
    void sendErrorTo(const nlohmann::json& id, const RpcError& err);
    void writeMessage(const nlohmann::json& message);
    void countAnswer(const std::string& method);

    Channel& channel_;
    UiDispatcher& ui_;
    ThreadLog& log_;
    const int probeVersion_;

    std::map<std::string, Method, std::less<>> methods_; // filled before reading starts, read-only after
    std::atomic<bool> reading_{false};
    std::atomic<bool> stopRequested_{false};

    std::mutex writeMutex_; // one line at a time on the channel
    std::mutex tallyMutex_;
    std::map<std::pair<std::string, std::string>, uint64_t> answers_; // (method, thread) -> count; guarded by tallyMutex_
};

} // namespace KrateDemo::Probe
