// Krate Demo host: the line transport and the IPC thread (plan §3.6, PD8, PD9, R13; FR-080 to FR-087, DS11).
// The IPC thread never blocks: it polls stdin, dispatches, polls the continuations (HostMethods::pollOnIpc) and writes
// host.heartbeat every 250 ms. UI-thread methods are posted to UiDispatcher and replied by the UI thread. A request
// whose work outlives its handler (process.start, process.stop, transport.panic) is a PendingReply that the thread
// finishing the last step completes; every pending reply is answered on every path (R13).
#pragma once

#include "errors.h"
#include "host_sync.h"

#include <nlohmann/json.hpp>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace Krate::DemoHost {

class HostLog;
class HostMethods;
class UiDispatcher;

// A request that became a continuation (plan §3.4, §11 R13).
struct PendingReply {
    nlohmann::json id;
    std::string method;
    std::int64_t startedNs;
};

// Production: PipeTransport. Tests: InMemoryTransport (tests/host_test_support.h).
class LineTransport {
public:
    virtual ~LineTransport() = default;
    enum class Read : std::uint8_t { Line, NoData, Eof };
    virtual Read tryReadLine(std::string& out) = 0;    // never blocks; Line = one whole line without its '\n'
    virtual bool writeLine(std::string_view line) = 0; // called under RpcServer::writeMutex_; `line` ends in '\n'
};

class RpcServer {
public:
    RpcServer(LineTransport& transport, UiDispatcher& dispatcher, HostMethods& methods, HostLog& log);
    ~RpcServer();
    RpcServer(const RpcServer&) = delete;
    RpcServer& operator=(const RpcServer&) = delete;

    void start();       // creates the ipc thread
    void requestStop(); // the loop leaves at its next iteration (UI thread, from HostApp::terminate)
    void join();        // UI thread

    // Any thread except audio. host.exiting is the last line the host writes: after it, every write is dropped.
    void notify(std::string_view method, const nlohmann::json& params);
    void reply(const nlohmann::json& id, const Outcome<nlohmann::json>& outcome); // any thread except audio
    void replyError(const nlohmann::json& id, const RpcError& error);       // any thread except audio (reserved codes)

    struct Busy {
        std::string method;
        nlohmann::json id;
        std::int64_t startedNs;
    };
    void setUiBusy(std::optional<Busy> busy) noexcept; // UI thread, around each UI method (DS11 `uiBusyWith`)

    // Continuations (plan §11 R13). addPending records the request; completePending answers it once (by id) and
    // removes it; answerAllPending answers every pending request with `error` (the shutdown chain: -32603
    // "host shutting down", no data).
    void addPending(PendingReply pending);
    void completePending(const nlohmann::json& id, const Outcome<nlohmann::json>& outcome);
    [[nodiscard]] std::size_t pendingCount() const noexcept;
    void answerAllPending(const RpcError& error);

private:
    friend struct HostTestAccess;

    void loop(); // ipcIdlePoll 2 ms; read; dispatch; HostMethods::pollOnIpc; heartbeat every 250 ms
    bool readInput();                                   // ipc: one batch of lines; true = a line was handled
    void dispatchLine(const std::string& line);         // ipc
    void closeInput(std::string_view reason);           // ipc: end of file / framing error (plan §3.6)
    void sendHeartbeat(std::int64_t nowNs);             // ipc
    void writeLine(const std::string& line, bool last = false); // any thread except audio, under writeMutex_;
                                                                // last = host.exiting, nothing is written after it
    bool erasePending(const nlohmann::json& id);        // true = a pending record held `id`
    void noteException(std::string_view where, std::string_view what); // host log line + host.error

    LineTransport& transport_;
    UiDispatcher& dispatcher_;
    HostMethods& methods_;
    HostLog& log_;
    sync::Mutex writeMutex_;
    sync::Mutex busyMutex_;
    mutable sync::Mutex pendingMutex_;
    std::vector<PendingReply> pending_;
    std::optional<Busy> busy_;              // under busyMutex_
    bool outputClosed_ = false;             // under writeMutex_: host.exiting was written, nothing follows it
    bool writeFailed_ = false;              // under writeMutex_: the first failed write is logged once
    bool inputClosed_ = false;              // ipc thread only
    std::uint64_t heartbeatSeq_ = 0;        // ipc thread only
    std::atomic<bool> stopRequested_{false};
    std::thread thread_;
};

} // namespace Krate::DemoHost
