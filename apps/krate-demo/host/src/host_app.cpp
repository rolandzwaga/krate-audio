// Krate Demo host: the application (plan §3.20, §3.9 exit codes, PD9, PD20; FR-081, FR-083, FR-087, FR-148).
#include "host_app.h"

#include "host_clock.h"
#include "host_sync.h"
#include "pipe_transport.h"
#include "session_env.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <chrono>
#include <cstdlib>
#include <exception>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

namespace Krate::DemoHost {

namespace {

// A startup refusal is one stderr line and nothing on stdout (stdout is the protocol's; tasks.md T076).
void writeStderrLine(std::string_view text) noexcept
{
    HANDLE err = GetStdHandle(STD_ERROR_HANDLE);
    if (err == nullptr || err == INVALID_HANDLE_VALUE)
        return;
    DWORD written = 0;
    (void)WriteFile(err, text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
    (void)WriteFile(err, "\n", 1, &written, nullptr);
}

// terminate() without the chain waits this long for a processing run's stop to reach its last UI step.
constexpr std::int64_t kSynchronousStopGuardNs = std::int64_t{30} * 1'000'000'000;

// DS11 `uiBusyWith.method` of the chain: host.shutdown, or the IPC thread's reason (host-heartbeat.schema.json).
[[nodiscard]] std::string busyMethodOf(std::string_view reason)
{
    return reason == "shutdown" ? std::string("host.shutdown") : std::string(reason);
}

} // namespace

HostApp::HostApp(TransportFactory makeTransport, QuitFn quit)
    : makeTransport_(std::move(makeTransport)), quit_(std::move(quit))
{
}

HostApp::~HostApp() noexcept
{
    // terminate() has normally run (the QuitFn calls it on the UI thread); no host thread may outlive the app.
    try {
        if (started_ && !terminated_)
            terminate();
        else
            stopThreads();
    } catch (...) {
        try {
            log_.line("teardown_threw", nlohmann::json::object()); // FR-083: the log, never stderr after host.ready
        } catch (...) { // NOLINT(bugprone-empty-catch) a destructor must not throw
        }
    }
    // The members die in reverse order, methods_ (the bridge) before session_: a session that is still loaded, because
    // the teardown threw, must not call the bridge from its destructor.
    if (session_ != nullptr)
        session_->setInstanceHooks(nullptr, nullptr);
}

int HostApp::checkStartup(const std::vector<std::string>& args, StartOptions& out)
{
    // Plan §3.20 order: `--log <abs path>` (the only argument), then stdin is a pipe (PD9), then the session
    // directories (FR-148). The arguments arrive as UTF-8 (editorhost win32/platform.cpp:113-117 converts them).
    if (args.size() != 2 || args[0] != "--log" || args[1].empty()) {
        writeStderrLine("krate_demo_host: usage: krate_demo_host --log <absolute path>");
        return kExitUsage;
    }
    const std::filesystem::path logPath{std::u8string(args[1].begin(), args[1].end())};
    if (!logPath.is_absolute()) {
        writeStderrLine("krate_demo_host: --log needs an absolute path");
        return kExitUsage;
    }
    if (!PipeTransport::isPipe(GetStdHandle(STD_INPUT_HANDLE))) {
        writeStderrLine("krate_demo_host: stdin is not a pipe");
        return kExitUsage;
    }
    if (const Outcome<void> dirs = checkSessionDirectories(); dirs.error.has_value()) {
        writeStderrLine("krate_demo_host: " + dirs.error->message);
        return kExitSessionDir;
    }
    out.logPath = logPath;
    return kExitOk;
}

bool HostApp::start(const StartOptions& options)
{
    if (started_)
        return false;
    sync::setThisThreadRole(sync::ThreadRole::Ui, L"krate-demo-host ui");
    options_ = options;
    if (!log_.open(options.logPath))
        return false;
    // FR-083: after host.ready nothing goes to stderr; the dispatcher's diagnostics are host log lines.
    dispatcher_.setDiagnosticSink(
        [this](std::string_view message) { log_.line("ui_dispatcher", nlohmann::json{{"message", std::string(message)}}); });
    dispatcher_.createOnUiThread(); // throws with the Win32 error; the caller turns it into a failed start
    transport_ = makeTransport_ ? makeTransport_() : nullptr;
    if (transport_ == nullptr) {
        log_.line("start_failed", nlohmann::json{{"reason", "no transport"}});
        return false;
    }

    // Construction order follows the references each module keeps (plan §3.20); the binds close the cycles.
    handler_ = std::make_unique<HostComponentHandler>(log_, dispatcher_);
    session_ = std::make_unique<PluginSession>(log_, *handler_);
    loop_ = std::make_unique<ProcessLoop>(log_, dispatcher_, *session_);
    methods_ = std::make_unique<HostMethods>(log_, dispatcher_, *session_, *loop_,
                                             [this](std::string_view reason) { beginShutdown(reason); });
    server_ = std::make_unique<RpcServer>(*transport_, dispatcher_, *methods_, log_);
    editor_ = std::make_unique<EditorWindow>(session_->ui(), *server_, log_, GetModuleHandleW(nullptr));
    // specs/krate-demo-phase9 PD6: the editor window is the loop's slate target before any run (tasks correction 5).
    loop_->bindSlateTarget(editor_.get());
    editor_->bindLoop(*loop_);
    handler_->bind(*server_, *loop_, *session_);
    loop_->bindServer(*server_);
    methods_->bind(*server_, *editor_);
    // specs/krate-demo-phase12 plan §3.1: the bridge follows every controller from its birth to its release. An unload
    // of the shutdown chain passes here too, so waits end before answerAllPending.
    PresentationBridge& bridge = methods_->presentationBridge();
    session_->setInstanceHooks([&bridge](Steinberg::Vst::IEditController* controller) { bridge.attach(controller); },
                               [&bridge] { bridge.detach(); });
    session_->ui().setRemovedObserver([&bridge] { bridge.editorRemoved(); });
    writer_ = std::make_unique<WriterThread>(log_, *loop_);

    // FR-081: host.ready is the first stdout line, written before the IPC thread (and its heartbeat) exists.
    const auto pid = static_cast<std::uint32_t>(GetCurrentProcessId());
    server_->notify("host.ready", nlohmann::json{{"hostVersion", KRATE_DEMO_HOST_VERSION}, // PD20
                                                 {"pid", pid},
                                                 {"capabilities", HostMethods::capabilities()}});
    log_.line("ready", nlohmann::json{{"hostVersion", KRATE_DEMO_HOST_VERSION}, {"pid", pid}});

    writer_->start();
    server_->start();
    started_ = true;
    return true;
}

void HostApp::init(const std::vector<std::string>& cmdArgs)
{
    // Plan §3.9: a refusal is one stderr line, nothing on stdout, then std::exit(code) (the spike's route).
    StartOptions options;
    const int code = checkStartup(cmdArgs, options);
    if (code != kExitOk)
        std::exit(code);
    bool ok = false;
    try {
        ok = start(options);
    } catch (const std::exception& error) {
        writeStderrLine(std::string("krate_demo_host: start failed: ") + error.what());
    }
    if (!ok) {
        writeStderrLine("krate_demo_host: the host could not start");
        std::exit(kExitInternal);
    }
}

void HostApp::beginShutdown(std::string_view reason)
{
    if (!started_ || shutdownBegun_)
        return;
    shutdownBegun_ = true;
    shutdownReason_ = std::string(reason);
    server_->setUiBusy(RpcServer::Busy{.method = busyMethodOf(reason), .id = nlohmann::json(),
                                       .startedNs = steadyNowNs()});
    methods_->lifecycle("shutdown", nlohmann::json{{"reason", shutdownReason_}});

    // A host close (byUser false, plan §3.19), so Platform::quit's closeImmediately loop finds no host window.
    if (editor_->isOpen())
        (void)editor_->close();
    // FR-087 / FR-027: a processing run stops first (note-offs, tail, WAV, setProcessing / setActive false); the chain
    // resumes from the stop's last UI step, so the UI loop keeps pumping and the IPC thread keeps its heartbeat.
    loop_->stopThen([this] { finishShutdown(true); });
}

void HostApp::finishShutdown(bool callQuit)
{
    if (shutdownDone_)
        return;
    shutdownDone_ = true;

    if (session_->loaded()) {
        session_->unload(); // stop, terminate, release, setPluginContext(nullptr), each step on this thread
        methods_->lifecycle("unload", nlohmann::json{{"steps", session_->unloadSteps()}});
    }
    // No request arrives once the IPC thread has joined, so every pending one is answered here (plan §11 R13).
    stopThreads();
    server_->answerAllPending(RpcError{.code = kRpcInternalError, .message = "host shutting down",
                                       .data = nlohmann::json()});
    server_->notify("host.exiting", nlohmann::json{{"reason", shutdownReason_}}); // the last stdout line
    server_->setUiBusy(std::nullopt);
    if (callQuit && quit_)
        quit_(); // production: Platform::quit (terminate, then WM_QUIT to this thread); tests: TestUiThread
}

void HostApp::runChainSynchronously()
{
    // terminate() reached without the chain (a quit that did not come through it): the chain's steps, now.
    if (!shutdownBegun_) {
        shutdownBegun_ = true;
        server_->setUiBusy(RpcServer::Busy{.method = busyMethodOf(shutdownReason_), .id = nlohmann::json(),
                                           .startedNs = steadyNowNs()});
        methods_->lifecycle("shutdown", nlohmann::json{{"reason", shutdownReason_}});
        if (editor_->isOpen())
            (void)editor_->close();
    }

    // The stop's last step is posted to this thread: pump its messages until it ran (a WM_QUIT seen is put back).
    auto stopped = std::make_shared<bool>(false);
    loop_->stopThen([stopped] { *stopped = true; });
    const std::int64_t deadline = steadyNowNs() + kSynchronousStopGuardNs;
    bool sawQuit = false;
    WPARAM quitCode = 0;
    while (!*stopped && steadyNowNs() < deadline) {
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE) != 0) {
            if (message.message == WM_QUIT) {
                sawQuit = true;
                quitCode = message.wParam;
                continue;
            }
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        if (!*stopped)
            sync::sleepFor(std::chrono::milliseconds{1});
    }
    if (sawQuit)
        PostQuitMessage(static_cast<int>(quitCode));
    if (!*stopped)
        log_.line("shutdown_stop_timeout", nlohmann::json::object());

    finishShutdown(false);
}

void HostApp::stopThreads()
{
    if (threadsStopped_)
        return;
    threadsStopped_ = true;
    if (server_ != nullptr) {
        server_->requestStop();
        server_->join();
    }
    if (writer_ != nullptr) {
        writer_->requestStop(); // the writer drains once more before it leaves
        writer_->join();
    }
}

void HostApp::terminate()
{
    if (terminated_)
        return;
    terminated_ = true;
    if (started_ && !shutdownDone_)
        runChainSynchronously();
    stopThreads();
    dispatcher_.destroyOnUiThread(); // closures still queued are dropped, and logged while the log is open (FR-083)
    log_.close();                    // after the IPC and writer threads joined (FR-087)
}

} // namespace Krate::DemoHost
