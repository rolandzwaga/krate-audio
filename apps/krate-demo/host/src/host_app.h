// Krate Demo host: the application (plan §3.20, §3.9 exit codes, PD2, PD9; FR-083, FR-087, FR-148; tasks correction 4).
// Startup is split in two: checkStartup (the --log argument, stdin is a pipe, the session-directory check; returns the
// exit code, writing one stderr line on refusal and nothing on stdout) and start (thread role ui, dispatcher, log,
// server, writer, host.ready as the first stdout line). IApplication::init calls both; HostSessionFixture calls only
// start, through HostTestAccess. The core receives its transport and quit function from app_main.cpp, so it never
// names the editorhost platform singleton (PD2).
//
// The shutdown chain (always on the UI thread): beginShutdown(reason) marks UI busy, logs `shutdown`, closes the editor
// with a host close pending, stops a processing run (ProcessLoop::stopThen; the note-offs are the stop's first step)
// and resumes from the stop's last UI step: unload, stop and join the IPC and writer threads (no line follows), answer
// every pending request -32603, write host.exiting {reason} as the last stdout line and call the QuitFn. terminate() is
// idempotent: after the chain it joins what is left and closes the log; without the chain it runs the chain's steps
// first, pumping the UI thread's messages until the stop's last step has run (30 s guard).
#pragma once

#include "component_handler.h"
#include "editor_window.h"
#include "host_log.h"
#include "host_methods.h"
#include "plugin_session.h"
#include "process_loop.h"
#include "rpc_server.h"
#include "ui_dispatcher.h"
#include "writer_thread.h"

#include "public.sdk/samples/vst-hosting/editorhost/source/platform/iapplication.h"

#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace Krate::DemoHost {

// Exit codes (plan §3.9).
inline constexpr int kExitOk = 0;
inline constexpr int kExitUsage = 2;      // bad arguments, stdin not a pipe
inline constexpr int kExitInternal = 5;
inline constexpr int kExitSessionDir = 6; // APPDATA / USERPROFILE not a marked session directory (FR-148)

struct StartOptions {
    std::filesystem::path logPath; // from --log <abs path>
};

class HostApp final : public Steinberg::Vst::EditorHost::IApplication {
public:
    using TransportFactory = std::function<std::unique_ptr<LineTransport>()>;
    using QuitFn = std::function<void()>;

    HostApp(TransportFactory makeTransport, QuitFn quit);
    ~HostApp() noexcept override;
    HostApp(const HostApp&) = delete;
    HostApp& operator=(const HostApp&) = delete;

    // `args` as IApplication::init receives them. kExitOk fills `out`; any other code has written its stderr line.
    [[nodiscard]] static int checkStartup(const std::vector<std::string>& args, StartOptions& out);
    // On the UI thread. false = nothing could start (the caller exits kExitInternal).
    [[nodiscard]] bool start(const StartOptions& options);

    // IApplication (iapplication.h:30-37)
    void init(const std::vector<std::string>& cmdArgs) override; // checkStartup (std::exit(code) on refusal), start
    void terminate() override;

    void beginShutdown(std::string_view reason); // UI thread: "shutdown" | "stdin_closed" | "framing_error"

private:
    friend struct HostTestAccess;

    void finishShutdown(bool callQuit); // UI thread: the chain after the stop (idempotent)
    void runChainSynchronously();       // UI thread: terminate() without the chain
    void stopThreads();                 // UI thread: requestStop + join of the IPC and writer threads (idempotent)

    TransportFactory makeTransport_;
    QuitFn quit_;
    StartOptions options_;
    HostLog log_;               // constructed with the app (its ring is sized at construction)
    UiDispatcher dispatcher_;   // its window is created in start(), on the UI thread
    std::unique_ptr<LineTransport> transport_;
    std::unique_ptr<HostComponentHandler> handler_;
    std::unique_ptr<PluginSession> session_;
    std::unique_ptr<ProcessLoop> loop_;
    std::unique_ptr<HostMethods> methods_;
    std::unique_ptr<RpcServer> server_;
    std::unique_ptr<EditorWindow> editor_;
    std::unique_ptr<WriterThread> writer_;
    std::string shutdownReason_ = "shutdown"; // host.exiting {reason}
    bool started_ = false;
    bool shutdownBegun_ = false;
    bool shutdownDone_ = false;  // finishShutdown ran
    bool threadsStopped_ = false;
    bool terminated_ = false;
};

} // namespace Krate::DemoHost
