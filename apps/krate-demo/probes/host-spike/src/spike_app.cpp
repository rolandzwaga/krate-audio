#if defined(_WIN32)

// Krate Demo Phase 1 host spike: startup (plan §3.2.3 steps 1 to 6), the ipc thread, and every exit (plan §3.2.9).
// Never shipped.

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "spike_app.h"

#include "module_path_guard.h"

#include "public.sdk/samples/vst-hosting/editorhost/source/platform/appinit.h"
#include "public.sdk/samples/vst-hosting/editorhost/source/platform/iplatform.h"
#include "public.sdk/source/vst/hosting/plugprovider.h"

#include <cstdlib>
#include <exception>
#include <memory>
#include <string>
#include <system_error>
#include <thread>
#include <utility>

// Common Controls v6 (user report 2026-12-14): VSTGUI's Win32Frame::showTooltip creates a TOOLTIPS_CLASS window and
// sends TTM_POPUP, which exists only in comctl32 v6, and initTooltip drops the tooltip when TTM_ADDTOOL fails
// (vstgui4/vstgui/lib/platform/win32/win32frame.cpp:237-270, :468-494). A process gets v6 only when its manifest
// names it, as every DAW's does; the spike's manifest held only trustInfo, so tooltips never showed in the spike while
// they did in a DAW. https://learn.microsoft.com/windows/win32/controls/cookbook-overview
#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

namespace KrateDemo::Probe {

namespace {

using json = nlohmann::json;

// PD10: the probe root's name prefix and the marker file beside APPDATA.
constexpr std::wstring_view kProbeRootPrefix = L"krate-demo-appdata-";
constexpr std::wstring_view kMarkerName = L".krate-demo-probe-appdata";
// Plan §3.2.8: the stray-stdout file sits in the probe root, beside APPDATA, so the APPDATA listings hold only what
// the plugin wrote.
constexpr std::wstring_view kStrayStdoutName = L"stray-stdout.bin";

SpikeApp* gApp = nullptr; // set at the start of init; UI thread

std::string toUtf8(std::wstring_view text)
{
    if (text.empty())
        return {};
    const int wideLen = static_cast<int>(text.size());
    const int len = ::WideCharToMultiByte(CP_UTF8, 0, text.data(), wideLen, nullptr, 0, nullptr, nullptr);
    if (len <= 0)
        return {};
    std::string out(static_cast<std::size_t>(len), '\0');
    ::WideCharToMultiByte(CP_UTF8, 0, text.data(), wideLen, out.data(), len, nullptr, nullptr);
    return out;
}

// A GUI-subsystem process (wWinMain, win32/platform.cpp:148): write through the inherited Win32 handle, not the CRT
// stream, which may not be bound to it (plan R5).
void writeStderr(std::string_view text)
{
    const HANDLE h = ::GetStdHandle(STD_ERROR_HANDLE);
    if (h == nullptr || h == INVALID_HANDLE_VALUE)
        return;
    std::string line(text);
    line += '\n';
    DWORD written = 0;
    ::WriteFile(h, line.data(), static_cast<DWORD>(line.size()), &written, nullptr);
}

std::wstring environmentVariable(const wchar_t* name)
{
    const DWORD needed = ::GetEnvironmentVariableW(name, nullptr, 0);
    if (needed == 0)
        return {};
    std::wstring value(needed, L'\0');
    const DWORD len = ::GetEnvironmentVariableW(name, value.data(), needed);
    if (len == 0 || len >= needed)
        return {};
    value.resize(len);
    return value;
}

bool hasProbeRootName(const std::filesystem::path& root)
{
    const std::wstring name = root.filename().wstring();
    return name.size() > kProbeRootPrefix.size() && name.compare(0, kProbeRootPrefix.size(), kProbeRootPrefix) == 0;
}

// PD10: APPDATA's parent must be named krate-demo-appdata-* and hold the marker file. Returns the probe root, or an
// empty path when APPDATA is not a probe directory.
std::filesystem::path probeRootOfAppData()
{
    const std::wstring appDataVar = environmentVariable(L"APPDATA");
    if (appDataVar.empty())
        return {};
    std::error_code ec;
    std::filesystem::path appData = std::filesystem::absolute(std::filesystem::path(appDataVar), ec).lexically_normal();
    if (ec)
        return {};
    if (!appData.has_filename()) // a trailing separator
        appData = appData.parent_path();
    const std::filesystem::path root = appData.parent_path();
    if (root.empty() || !hasProbeRootName(root))
        return {};
    if (!std::filesystem::is_regular_file(root / kMarkerName, ec) || !std::filesystem::is_directory(appData, ec))
        return {};
    return root;
}

const char* modeName(Mode m)
{
    return m == Mode::Window ? "window" : "headless";
}

const char* transportName(Transport t)
{
    return t == Transport::Socket ? "socket" : "stdio";
}

} // namespace

// The six startup steps of plan §3.2.3, in order. Steps 1 to 3 end the process with their own exit code and load
// nothing (SC-005: no Module::create before the guard).
void SpikeApp::startUp(const std::vector<std::string>& cmdArgs)
{
    // 1. Options (plan §3.2.2). No log yet: --log is one of them.
    std::string error;
    auto parsed = parseOptions(cmdArgs, error);
    if (!parsed) {
        writeStderr("usage: " + error);
        std::exit(static_cast<int>(ExitCode::Usage));
    }
    options_ = std::make_unique<SpikeOptions>(std::move(*parsed));

    try {
        log_ = std::make_unique<ThreadLog>(options_->logPath);
    } catch (const std::exception& e) {
        writeStderr(std::string("internal: cannot open the log: ") + e.what());
        std::exit(static_cast<int>(ExitCode::Internal));
    }
    log_->line("start", {{"pid", ::GetCurrentProcessId()},
                         {"args", cmdArgs},
                         {"mode", modeName(options_->mode)},
                         {"transport", transportName(options_->transport)},
                         {"probeVersion", options_->probeVersion},
                         {"stdoutGuard", options_->stdoutGuard},
                         {"module", toUtf8(options_->modulePath)}});

    // 2. The APPDATA marker (PD10). ThreadLog flushes every line, so the log is complete before std::exit.
    probeRoot_ = probeRootOfAppData();
    if (probeRoot_.empty()) {
        log_->line("refused", {{"reason", "APPDATA is not a probe directory"},
                               {"APPDATA", toUtf8(environmentVariable(L"APPDATA"))}});
        writeStderr("refused: APPDATA is not a probe directory");
        std::exit(static_cast<int>(ExitCode::NotProbeAppData));
    }

    // 3. The path guard (FR-011), before any Module::create.
    std::vector<std::string> skippedVars;
    json roots = json::array();
    for (const auto& root : systemVst3Roots(skippedVars))
        roots.push_back(toUtf8(root));
    log_->line("vst3_roots", {{"roots", roots}, {"skippedVars", skippedVars}});
    PathVerdict verdict;
    try {
        verdict = checkModulePath(options_->modulePath);
    } catch (const std::exception& e) {
        log_->line("internal_error", {{"where", "checkModulePath"}, {"what", e.what()}});
        writeStderr(std::string("internal: the module path guard failed: ") + e.what());
        std::exit(static_cast<int>(ExitCode::Internal));
    }
    if (verdict.refused) {
        const std::string resolved = toUtf8(verdict.resolved);
        const std::string root = toUtf8(verdict.matchedRoot);
        log_->line("refused", {{"reason", "system VST3 folder"}, {"resolved", resolved}, {"root", root}});
        writeStderr("refused: " + resolved + " is under " + root + " (system VST3 folder)");
        std::exit(static_cast<int>(ExitCode::PathRefused));
    }
    log_->line("module_path_ok", {{"resolved", toUtf8(verdict.resolved)}});

    // 4. No critical-error box and no WER dialog for the whole run (plan §1.2:
    // https://learn.microsoft.com/en-us/windows/win32/api/errhandlingapi/nf-errhandlingapi-seterrormode).
    ::SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);

    // 5. StdoutGuard, UiDispatcher, the channel, RpcServer, the ipc thread.
    stdoutGuard_ = std::make_unique<StdoutGuard>(options_->stdoutGuard, probeRoot_ / kStrayStdoutName);
    ui_ = std::make_unique<UiDispatcher>();
    stdioChannel_ = std::make_unique<StdioChannel>(stdoutGuard_->protocolHandle());
    Channel* channel = stdioChannel_.get();
    if (options_->transport == Transport::Socket) {
        // WSAStartup, bind 127.0.0.1:0, listen (plan §3.2.8). A failure is exit 5, before `ready`.
        socketChannel_ = std::make_unique<SocketChannel>();
        channel = socketChannel_.get();
    }
    rpc_ = std::make_unique<RpcServer>(*channel, *ui_, *log_, options_->probeVersion);

    hostApp_ = std::make_unique<Steinberg::Vst::HostApplication>();
    handler_ = std::make_unique<LoggingComponentHandler>(*log_);
    session_ = std::make_unique<PluginSession>(*log_, *handler_, *hostApp_);
    editor_ = std::make_unique<EditorSession>(*log_);

    context_ = std::make_unique<SpikeContext>();
    context_->options = options_.get();
    context_->log = log_.get();
    context_->ui = ui_.get();
    context_->rpc = rpc_.get();
    context_->session = session_.get();
    context_->handler = handler_.get();
    context_->editor = editor_.get();
    context_->stdoutGuard = stdoutGuard_.get();
    context_->probeRoot = probeRoot_;
    context_->hostApp = hostApp_.get();

    // Before any load, as editorhost.cpp:272 does: PlugProvider::initialize reads it (plugprovider.cpp:61-68).
    Steinberg::Vst::PluginContextFactory::instance().setPluginContext(hostApp_.get());

    registerRpcMethods(*rpc_, *context_);

    // Detached at once: a thread blocked in ReadFile cannot be joined, and a joinable std::thread at exit terminates
    // the process. ipcDone_ tells the exit paths whether the thread is gone.
    std::thread ipc([this] { runIpcThread(); });
    ipcTid_ = ::GetThreadId(static_cast<HANDLE>(ipc.native_handle()));
    ipc.detach();

    // 6. The `ready` notification (plan §3.3). The plugin is not loaded yet; `load` loads it.
    const bool socket = socketChannel_ != nullptr;
    const json params = {{"pid", ::GetCurrentProcessId()},
                         {"mode", modeName(options_->mode)},
                         {"transport", transportName(options_->transport)},
                         {"port", socket ? json(socketChannel_->port()) : json(nullptr)},
                         {"log", toUtf8(options_->logPath.wstring())},
                         {"threads", {{"ui", uiTid_}, {"ipc", ipcTid_}}}};
    if (socket) {
        // The socket transport announces its port on stdout; all later traffic uses the socket (plan §3.2.8).
        const json message = {{"jsonrpc", "2.0"}, {"probe", options_->probeVersion}, {"method", "ready"},
                              {"params", params}};
        stdioChannel_->writeLine(message.dump());
    } else {
        rpc_->notify("ready", params);
    }
    log_->line("ready", params);
}

void SpikeApp::init(const std::vector<std::string>& cmdArgs)
{
    gApp = this;
    ThreadLog::nameThisThread("ui");
    uiTid_ = ::GetCurrentThreadId();
    try {
        startUp(cmdArgs);
    } catch (const RpcError& e) {
        writeStderr("internal: " + e.message);
        exitImpl(ExitCode::Internal, e.message);
    } catch (const std::exception& e) {
        writeStderr(std::string("internal: ") + e.what());
        exitImpl(ExitCode::Internal, e.what());
    }
}

void SpikeApp::runIpcThread()
{
    ThreadLog::nameThisThread("ipc");
    std::string why = "channel closed before stop";
    try {
        if (socketChannel_) {
            socketChannel_->acceptOne(); // one client, 127.0.0.1 only (FR-082)
            log_->line("socket_accepted", json::object());
        }
        rpc_->runOnIpcThread();
    } catch (const RpcError& e) {
        why = e.message;
    } catch (const std::exception& e) {
        why = e.what();
    } catch (...) {
        why = "unknown exception on the ipc thread";
    }
    try {
        log_->line("ipc_end", {{"reason", why}});
        // On the UI thread, after any `stop` posted before it: `stop` quits first and sets quitting_, so this closure
        // then does nothing. Otherwise the channel closed before `stop`: hygiene steps, then exit 5 (plan §3.2.9).
        ui_->post([this, why] {
            if (quitting_)
                return;
            exitAfterHygiene(ExitCode::Internal, why);
        });
    } catch (...) {
        // Nothing left to tell: the log or the dispatcher failed.
    }
    ipcDone_.store(true, std::memory_order_release);
}

// IPlatform::quit calls this on the UI thread before PostQuitMessage (win32/platform.cpp:78-91); `stop` reaches it
// after its reply. Any other quit still runs the hygiene steps (runStopSequence is idempotent).
void SpikeApp::terminate()
{
    if (quitting_)
        return;
    quitting_ = true;
    if (context_) {
        try {
            static_cast<void>(runStopSequence(*context_));
        } catch (...) {
            // runStopSequence logs each step's failure itself.
        }
    }
    finishForExit(ExitCode::Ok);
    // wWinMain returns 0 after the message loop ends (win32/platform.cpp:155-159). If the ipc thread is still blocked
    // on its channel, nothing it can touch may be destroyed during static destruction.
    if (!ipcDone_.load(std::memory_order_acquire))
        abandonForExit();
}

void SpikeApp::exitImpl(ExitCode code, std::string_view reason)
{
    quitting_ = true;
    if (log_)
        log_->line("exit_requested", {{"code", static_cast<int>(code)}, {"reason", std::string(reason)}});
    if (context_) {
        try {
            static_cast<void>(runStopSequence(*context_));
        } catch (...) {
            // runStopSequence logs each step's failure itself.
        }
    }
    finishForExit(code);
    // std::exit runs static destructors on this stack, possibly inside a UiDispatcher closure and with the ipc thread
    // alive, so nothing that either can touch is destroyed (a deliberate leak at process exit).
    abandonForExit();
    std::exit(static_cast<int>(code));
}

void SpikeApp::finishForExit(ExitCode code)
{
    // The stray-stdout file is in the probe root: the guard closes it before the root is deleted. The protocol
    // replies were already written.
    try {
        stdoutGuard_.reset();
        if (context_)
            context_->stdoutGuard = nullptr;
    } catch (...) {
        if (log_)
            log_->line("internal_error", {{"where", "~StdoutGuard"}});
    }
    deleteProbeRoot();
    if (log_)
        log_->line("exit", {{"code", static_cast<int>(code)}}); // ThreadLog flushes every line
}

// PD10: delete the whole probe root, and only when its marker is there.
void SpikeApp::deleteProbeRoot()
{
    if (probeRoot_.empty())
        return;
    std::error_code ec;
    if (!hasProbeRootName(probeRoot_) || !std::filesystem::is_regular_file(probeRoot_ / kMarkerName, ec)) {
        if (log_)
            log_->line("probe_root_kept", {{"path", toUtf8(probeRoot_.wstring())}, {"reason", "no marker"}});
        return;
    }
    const auto removed = std::filesystem::remove_all(probeRoot_, ec);
    std::error_code existsEc;
    const bool stillThere = std::filesystem::exists(probeRoot_, existsEc);
    if (log_)
        log_->line("probe_root_deleted", {{"path", toUtf8(probeRoot_.wstring())},
                                          {"removedEntries", ec ? json(nullptr) : json(static_cast<uint64_t>(removed))},
                                          {"error", ec ? json(ec.message()) : json(nullptr)},
                                          {"exists", stillThere}});
}

void SpikeApp::abandonForExit() noexcept
{
    static_cast<void>(rpc_.release());
    static_cast<void>(socketChannel_.release());
    static_cast<void>(stdioChannel_.release());
    static_cast<void>(ui_.release());
    static_cast<void>(stdoutGuard_.release());
    static_cast<void>(editor_.release());
    static_cast<void>(session_.release());
    static_cast<void>(handler_.release());
    static_cast<void>(hostApp_.release());
    static_cast<void>(context_.release());
    static_cast<void>(log_.release());
    static_cast<void>(options_.release());
}

[[noreturn]] void exitAfterHygiene(ExitCode code, std::string_view reason)
{
    if (gApp != nullptr)
        gApp->exitImpl(code, reason);
    std::exit(static_cast<int>(code));
}

} // namespace KrateDemo::Probe

static Steinberg::Vst::EditorHost::AppInit gInit(std::make_unique<KrateDemo::Probe::SpikeApp>());

#endif // defined(_WIN32)
