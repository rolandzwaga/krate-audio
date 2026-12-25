// Krate Demo host: the 34 methods of protocol v1 mapped to the modules (plan §3.20, §3.4, §3.5, PD3; FR-081, FR-086,
// FR-089). `params` are validated by hand (InvalidParams -32602 or the FR-084 name, with JSON-pointer paths); every UI
// method is wrapped in RpcServer::setUiBusy (DS11); a refused needsPlugin method answers no_plugin_loaded.
//
// Continuations (plan §3.4): process.start, process.stop and transport.panic while processing, and plugin.unload while
// processing, call RpcServer::addPending here and hand the PendingReply on; the thread that finishes the last step
// completes it (ProcessLoop for the first three, this class's stopThen closure for plugin.unload). ProcessLoop never
// calls addPending itself.
//
// Lifecycle lines (plan §3.5 `host.log`): this class writes `load`, `unload` and `dump_reread` (and HostApp, through
// lifecycle(), `shutdown` and the shutdown chain's `unload`), each as one log line and one host.log notification.
#pragma once

#include "errors.h"
#include "presentation_bridge.h"
#include "presentation_methods.h"
#include "protocol.h"

#include "public.sdk/source/vst/hosting/module.h"

#include <nlohmann/json.hpp>

#include <atomic>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace Krate::DemoHost {

class EditorWindow;
class HostLog;
class PluginSession;
class ProcessLoop;
class RpcServer;
class UiDispatcher;
struct StateBlobs;

class HostMethods {
public:
    using ShutdownFn = std::function<void(std::string_view reason)>; // HostApp::beginShutdown, run on the UI thread

    HostMethods(HostLog& log, UiDispatcher& dispatcher, PluginSession& session, ProcessLoop& loop,
                ShutdownFn beginShutdown);
    HostMethods(const HostMethods&) = delete;
    HostMethods& operator=(const HostMethods&) = delete;

    // Once, by HostApp::start, after both exist (the server needs HostMethods, the window needs the server).
    void bind(RpcServer& server, EditorWindow& editor) noexcept;

    // Runs one request on the calling thread: the IPC thread for MethodSpec::thread == On::Ipc, the UI thread for
    // On::Ui. nullopt = the request became a continuation (RpcServer::addPending was called; the finishing thread
    // completes it); otherwise the caller replies with the outcome. An exception thrown here is the caller's -32603.
    [[nodiscard]] std::optional<Outcome<nlohmann::json>> handle(const Request& request);

    void pollOnIpc();                            // IPC loop iteration: continuations finished on the IPC thread
    void onInputClosed(std::string_view reason); // IPC thread, end of file / framing error: posts the shutdown chain
                                                 // with `reason` ("stdin_closed" / "framing_error") to the UI thread

    // DS15 seam: plugin.load's tail over an in-process factory (tests, through HostTestAccess). UI thread.
    Outcome<nlohmann::json> loadFromFactory(const VST3::Hosting::PluginFactory& factory,
                                            const std::optional<std::string>& classId);

    [[nodiscard]] static nlohmann::json capabilities(); // host.capabilities' result (host.ready carries it)
    [[nodiscard]] std::int64_t audioBlock() const noexcept; // the heartbeat's audioBlock

    // UI thread (or before the IPC thread starts): one lifecycle line in the host log and one host.log notification
    // {event, thread, fields} (plan §3.5; fields closed per event, contracts/host-protocol/host-log.schema.json).
    void lifecycle(std::string_view event, nlohmann::json fields);

    // UI thread: what HostApp attaches, detaches and tells of a closed editor (specs/krate-demo-phase12 plan §3.1).
    [[nodiscard]] PresentationBridge& presentationBridge() noexcept { return bridge_; }

private:
    friend struct HostTestAccess;

    using Result = std::optional<Outcome<nlohmann::json>>;

    Result handleOnIpc(const Request& request, const MethodSpec& spec);
    Result handleOnUi(const Request& request);

    // IPC-thread first steps (plan §3.4).
    Result processStart(const Request& request);
    Result processStop(const Request& request);
    Result transportPanic(const Request& request);
    [[nodiscard]] Outcome<nlohmann::json> ping() const;

    // UI-thread methods.
    Outcome<nlohmann::json> pluginLoad(const nlohmann::json& params);
    Result pluginUnload(const Request& request);
    Outcome<nlohmann::json> listParameters();
    Outcome<nlohmann::json> processConfigure(const nlohmann::json& params);
    Outcome<nlohmann::json> paramSet(const nlohmann::json& params);
    Outcome<nlohmann::json> paramGet(const nlohmann::json& params);
    Outcome<nlohmann::json> presetLoad(const nlohmann::json& params);
    Outcome<nlohmann::json> stateCapture();
    Outcome<nlohmann::json> stateApply(const nlohmann::json& params);
    Outcome<nlohmann::json> stateReset();
    Outcome<nlohmann::json> recreate(const StateBlobs* apply); // state.apply / state.reset (FR-064 to FR-066)
    Outcome<nlohmann::json> editorOpen(const nlohmann::json& params);
    Outcome<nlohmann::json> windowMethod(const Request& request);
    Outcome<nlohmann::json> hostShutdown();

    // A successful load: the dump published (when the session has not), the `load` lifecycle line.
    Outcome<nlohmann::json> afterLoad(Outcome<nlohmann::json> loaded, const std::string& path);
    nlohmann::json unloadNow(); // UI thread: editor closed, nothing processing; unload, `unload` line; the steps

    [[nodiscard]] bool editorOpenNow() const noexcept;

    HostLog& log_;
    UiDispatcher& dispatcher_;
    PluginSession& session_;
    ProcessLoop& loop_;
    ShutdownFn beginShutdown_;
    RpcServer* server_ = nullptr;
    EditorWindow* editor_ = nullptr;

    std::string editorTitle_;                       // UI thread: the last editor.open title (FR-066 reopen)
    std::atomic<bool> inputClosed_{false};          // the shutdown chain is posted once from the IPC thread
    std::atomic<std::int64_t> runStartSample_{0};   // the startSample of the run being started (param.set's reply)

    // specs/krate-demo-phase12 plan §3.3. After log_ and dispatcher_, which the bridge keeps references to.
    PresentationBridge bridge_{log_, dispatcher_};
    PresentationMethods presentation_{bridge_, dispatcher_};
};

} // namespace Krate::DemoHost
