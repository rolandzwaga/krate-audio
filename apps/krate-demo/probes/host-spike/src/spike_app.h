// Krate Demo Phase 1 host spike: the application, its exit codes and the context the RPC methods share (plan §3.2.3,
// §3.2.9). Never shipped.
#pragma once

#include "process_loop.h"

// Complete types for SpikeApp's owning members (T016).
#include "logging_component_handler.h"
#include "plugin_session.h"
#include "rpc_channels.h"
#include "rpc_server.h"
#include "spike_options.h"
#include "spike_window_controller.h"
#include "thread_log.h"
#include "ui_dispatcher.h"

#include "public.sdk/samples/vst-hosting/editorhost/source/platform/iapplication.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"

#include <nlohmann/json.hpp>

#include <atomic>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace KrateDemo::Probe {

struct SpikeOptions;
class ThreadLog;
class UiDispatcher;
class RpcServer;
class PluginSession;
class LoggingComponentHandler;
class EditorSession;
class StdoutGuard;

// Plan §3.2.9.
enum class ExitCode : int { Ok = 0, Usage = 2, PathRefused = 3, ModuleNotFound = 4, Internal = 5, NotProbeAppData = 6 };
inline constexpr unsigned long kSimulatedCrashCode = 0xC0DE0001ul; // FR-063

// What the RPC methods share. Owned by SpikeApp; every pointer is set before the first request is read.
struct SpikeContext {
    const SpikeOptions* options = nullptr;
    ThreadLog* log = nullptr;
    UiDispatcher* ui = nullptr;
    RpcServer* rpc = nullptr;
    PluginSession* session = nullptr;
    LoggingComponentHandler* handler = nullptr;
    std::unique_ptr<ProcessLoop> loop; // null until process_start
    EditorSession* editor = nullptr;
    StdoutGuard* stdoutGuard = nullptr;
    std::filesystem::path probeRoot;   // the parent of the redirected APPDATA (PD10)
    Steinberg::Vst::HostApplication* hostApp = nullptr;
};

// One handler per method of plan §3.3's method table; implemented in rpc_methods.cpp.
void registerRpcMethods(RpcServer& server, SpikeContext& context);

// UI thread. FR-015's six steps in order, each logged with its thread, then the listing of the redirected APPDATA
// (PD16). Returns {steps, appDataListing, ...}. Idempotent: a second call returns the first call's result. Shared by
// `stop`, the channel-closed exit and every other exit after startup (T016); implemented in rpc_methods.cpp.
nlohmann::json runStopSequence(SpikeContext& context);

// UI thread. Runs the stop sequence, deletes the probe root (PD10, only with its marker) and ends the process with
// `code` through std::exit (PD4: never IPlatform::kill). Implemented in spike_app.cpp.
[[noreturn]] void exitAfterHygiene(ExitCode code, std::string_view reason);

class SpikeApp final : public Steinberg::Vst::EditorHost::IApplication {
public:
    void init(const std::vector<std::string>& cmdArgs) override;
    void terminate() override;

private:
    friend void exitAfterHygiene(ExitCode code, std::string_view reason);

    void startUp(const std::vector<std::string>& cmdArgs);
    void runIpcThread();
    [[noreturn]] void exitImpl(ExitCode code, std::string_view reason);
    void finishForExit(ExitCode code);
    void deleteProbeRoot();
    void abandonForExit() noexcept;

    // Declaration order is destruction order reversed: the log outlives everything that writes to it.
    std::unique_ptr<SpikeOptions> options_;
    std::unique_ptr<ThreadLog> log_;
    std::unique_ptr<Steinberg::Vst::HostApplication> hostApp_;
    std::unique_ptr<LoggingComponentHandler> handler_;
    std::unique_ptr<PluginSession> session_;
    std::unique_ptr<EditorSession> editor_;
    std::unique_ptr<StdoutGuard> stdoutGuard_;
    std::unique_ptr<UiDispatcher> ui_;
    std::unique_ptr<StdioChannel> stdioChannel_;   // the stdio transport, and the socket transport's `ready` line
    std::unique_ptr<SocketChannel> socketChannel_; // the socket transport only
    std::unique_ptr<RpcServer> rpc_;
    std::unique_ptr<SpikeContext> context_;
    std::filesystem::path probeRoot_;
    std::atomic<bool> ipcDone_{false}; // set as the ipc thread's last action
    bool quitting_ = false;             // UI thread only
    unsigned long uiTid_ = 0;
    unsigned long ipcTid_ = 0;
};

} // namespace KrateDemo::Probe
