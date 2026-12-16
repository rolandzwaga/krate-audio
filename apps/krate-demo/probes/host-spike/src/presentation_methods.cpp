#if defined(_WIN32)

// Krate Demo Phase 3 host spike: the presentation RPC methods and their teardown (specs/krate-demo-phase3 plan 3.6;
// FR-027 to FR-029, FR-062, SC-019). Compiled only with KRATE_PRESENTATION_API ON (the spike's CMakeLists.txt).
// Never shipped. No plugin name, element id or operation name appears here: every one arrives as a JSON-RPC
// parameter, and the plugin answers through the plugin-neutral host adapter. No method takes or returns a coordinate,
// and none synthesises input.

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "plugin_session.h"
#include "rpc_server.h"
#include "spike_app.h"
#include "spike_options.h"
#include "spike_window_controller.h"
#include "thread_log.h"
#include "ui_dispatcher.h"

#include "presentation/vst3/presentation_host_adapter.h"

#include <nlohmann/json.hpp>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <exception>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <string_view>
#include <utility>

namespace KrateDemo::Probe {

namespace {

using json = nlohmann::json;
using On = RpcServer::On;
using Krate::Plugins::Presentation::PresentationHostAdapter;

// Phase 1 plan §3.3 "Error codes" (the same values as rpc_methods.cpp).
constexpr int kInternalError = -32603;
constexpr int kInvalidParams = -32602;
constexpr int kWrongState = -32010;
constexpr int kNeedsWindow = -32013;

constexpr int64_t kCloseTimerMaxMs = 60000;                 // popup_close_timer afterMs: 1..60000
constexpr int64_t kHoldUiMaxMs = 10000;                     // hold_ui ms: 1..10000
constexpr std::chrono::seconds kStopGuard{10};              // teardown step 2's hang guard
constexpr DWORD kStopPollMs = 1;

enum class CloseKind : uint8_t { EndMenu, CloseEditor };

struct PendingClose {
    CloseKind close;
    uint64_t openOperationId; // the last operationId a presentation_call answer carried when the timer was armed; 0 none
};

// State shared by the presentation methods. Never freed on purpose (as rpc_methods.cpp's MethodState): the ipc thread
// and a leaked adapter's event receiver can outlive static destruction.
struct PresentationState {
    SpikeContext* ctx = nullptr;                             // set at registration, before the first request is read
    std::atomic<PresentationHostAdapter*> adapter{nullptr};  // UI thread stores (release), ipc thread loads (acquire)
    std::atomic<int> inFlight{0};                            // presentation_call bodies running (seq_cst with stopping)
    std::atomic<bool> stopping{false};                       // teardown step 1
    std::atomic<uint64_t> lastOperationId{0};                // the last operationId an answer carried; 0 = none yet
    std::mutex eventsMutex;
    std::set<uint64_t> completedOperations;                  // action_completed seen; under eventsMutex
    std::map<UINT_PTR, PendingClose> timers;                 // UI thread only
};

PresentationState& presentationState()
{
    static auto* const state = new PresentationState(); // see PresentationState: never freed
    return *state;
}

[[noreturn]] void fail(int code, std::string message, json data = json::object())
{
    throw RpcError{code, std::move(message), std::move(data)};
}

[[noreturn]] void invalidParams(const std::string& what)
{
    fail(kInvalidParams, "invalid params: " + what);
}

const json& member(const json& p, const char* name)
{
    if (!p.is_object() || !p.contains(name) || p.at(name).is_null())
        invalidParams(std::string("missing '") + name + "'");
    return p.at(name);
}

std::string getString(const json& p, const char* name)
{
    const json& v = member(p, name);
    if (!v.is_string())
        invalidParams(std::string("'") + name + "' must be a string");
    return v.get<std::string>();
}

int64_t getIntegerIn(const json& p, const char* name, int64_t lo, int64_t hi)
{
    const json& v = member(p, name);
    if (!v.is_number_integer())
        invalidParams(std::string("'") + name + "' must be an integer");
    const bool tooBig = v.is_number_unsigned() && v.get<uint64_t>() > static_cast<uint64_t>(hi);
    const int64_t value = tooBig ? hi + 1 : v.get<int64_t>();
    if (value < lo || value > hi)
        invalidParams(std::string("'") + name + "' must be in [" + std::to_string(lo) + ", " + std::to_string(hi) + "]");
    return value;
}

// The operationId of an answer or an event document, when it carries one (an integer of at least 1).
uint64_t operationIdOf(const json& document)
{
    if (!document.is_object())
        return 0;
    const auto it = document.find("operationId");
    if (it == document.end() || !it->is_number_unsigned())
        return 0;
    return it->get<uint64_t>();
}

// Decrements inFlight on every path out of presentation_call, an exception included (plan 3.6 "Teardown").
class InFlightGuard {
public:
    explicit InFlightGuard(std::atomic<int>& count) noexcept : count_(count) { count_.fetch_add(1); }
    ~InFlightGuard() { count_.fetch_sub(1); }
    InFlightGuard(const InFlightGuard&) = delete;
    InFlightGuard& operator=(const InFlightGuard&) = delete;

private:
    std::atomic<int>& count_;
};

// The event receiver's callback: called by the plugin on its UI thread (FR-023). Logs `presentation_event` (the log
// line names the arrival thread) and forwards the document as the `presentation_events` notification.
void onPresentationEventDocument(std::string_view document)
{
    auto& ps = presentationState();
    SpikeContext* const ctx = ps.ctx;
    const int64_t tNs = ThreadLog::nowNs();
    json event = json::parse(document.begin(), document.end(), nullptr, false);
    const bool parsed = !event.is_discarded();
    if (!parsed)
        event = std::string(document); // forwarded as text, so the record shows what the plugin sent
    const std::string type = parsed && event.is_object() && event.contains("type") && event.at("type").is_string()
                                 ? event.at("type").get<std::string>()
                                 : std::string();
    const uint64_t operationId = operationIdOf(event);
    if (type == "action_completed" && operationId != 0) {
        const std::lock_guard<std::mutex> lock(ps.eventsMutex);
        ps.completedOperations.insert(operationId);
    }
    ctx->log->line("presentation_event", {{"type", type}, {"operationId", operationId}, {"parsed", parsed},
                                          {"tNs", tNs}});
    ctx->rpc->notify("presentation_events", {{"event", event}, {"thread", ThreadLog::threadName()}, {"tNs", tNs}});
}

// popup_close_timer's TIMERPROC, on the UI thread: TrackPopupMenu's modal loop dispatches WM_TIMER to it (PD9).
// https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-settimer
void CALLBACK closeTimerProc(HWND, UINT, UINT_PTR timerId, DWORD)
{
    ::KillTimer(nullptr, timerId); // one shot
    auto& ps = presentationState();
    SpikeContext* const ctx = ps.ctx;
    const auto it = ps.timers.find(timerId);
    if (it == ps.timers.end())
        return;
    const PendingClose pending = it->second;
    ps.timers.erase(it);
    try {
        // Read before the close call: whether the open operation had already completed when the timer fired.
        bool popupReturned = false;
        if (pending.openOperationId != 0) {
            const std::lock_guard<std::mutex> lock(ps.eventsMutex);
            popupReturned = ps.completedOperations.count(pending.openOperationId) != 0;
        }
        json result;
        if (pending.close == CloseKind::EndMenu) {
            // https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-endmenu
            const BOOL ended = ::EndMenu();
            result = {{"endMenu", ended != FALSE}, {"lastError", ended != FALSE ? 0ul : ::GetLastError()}};
        } else if (ctx->editor->isOpen()) {
            result = ctx->editor->close(); // removes the view, so CFrame::close() ends every modal view session (PD9)
        } else {
            result = {{"skipped", "editor not open"}};
        }
        ctx->log->line("popup_close_timer_fired",
                       {{"popupReturned", popupReturned},
                        {"close", pending.close == CloseKind::EndMenu ? "end_menu" : "close_editor"},
                        {"openOperationId", pending.openOperationId},
                        {"result", result}});
    } catch (const std::exception& e) {
        ctx->log->line("popup_close_timer_failed", {{"error", e.what()}});
    } catch (const RpcError& e) {
        ctx->log->line("popup_close_timer_failed", {{"error", e.message}});
    } catch (...) {
        ctx->log->line("popup_close_timer_failed", {{"error", "unknown exception"}});
    }
}

} // namespace

// ---- teardown (plan 3.6 "Teardown"); called by runStopSequence before its step 1 ----------------------------------

void presentationStop(SpikeContext& c)
{
    auto& ps = presentationState();
    // 1. Every later presentation_call answers kWrongState.
    ps.stopping.store(true);
    // 2. Wait for the calls already running, with a 10 s hang guard.
    const auto deadline = std::chrono::steady_clock::now() + kStopGuard;
    int inFlight = ps.inFlight.load();
    while (inFlight != 0 && std::chrono::steady_clock::now() < deadline) {
        ::Sleep(kStopPollMs);
        inFlight = ps.inFlight.load();
    }
    const bool timedOut = inFlight != 0;
    if (timedOut)
        c.log->line("presentation_stop_timeout", {{"inFlight", inFlight}});
    // 3. Destroy the adapter only on the UI thread (its destructor clears the plugin's receiver there); otherwise, or
    //    with a call still running, leak it on purpose: the receiver it registered stays alive with it.
    PresentationHostAdapter* const adapter = ps.adapter.exchange(nullptr, std::memory_order_acq_rel);
    const char* fate = "none";
    if (adapter != nullptr) {
        if (timedOut) {
            fate = "abandoned";
            c.log->line("presentation_adapter_abandoned", {{"reason", "a presentation_call is still running"}});
        } else if (!c.ui->isUiThread()) {
            fate = "abandoned";
            c.log->line("presentation_adapter_abandoned", {{"reason", "runStopSequence is not on the UI thread"}});
        } else {
            std::unique_ptr<PresentationHostAdapter>{adapter}.reset();
            fate = "destroyed";
        }
    }
    // 4.
    c.log->line("presentation_stopped", {{"adapter", fate}, {"inFlight", inFlight}, {"timedOut", timedOut}});
}

// ---- the methods (plan 3.6 method table) ---------------------------------------------------------------------------

void registerPresentationMethods(RpcServer& server, SpikeContext& context)
{
    SpikeContext* const ctx = &context;
    presentationState().ctx = ctx;

    // presentation_supported (ui): creates and caches the host adapter after `load` (FR-027).
    server.addMethod("presentation_supported", On::Ui, [ctx](const json&, Reply reply) {
        auto& ps = presentationState();
        if (ps.stopping.load())
            fail(kWrongState, "stop has begun");
        Steinberg::Vst::IEditController* const controller = ctx->session->controller();
        if (controller == nullptr)
            fail(kWrongState, "not loaded");
        PresentationHostAdapter* adapter = ps.adapter.load(std::memory_order_acquire);
        if (adapter == nullptr) {
            auto created = std::make_unique<PresentationHostAdapter>(controller);
            json receiver = nullptr;
            if (created->supported())
                receiver = created->setEventCallback(&onPresentationEventDocument);
            ctx->log->line("presentation_adapter_created", {{"supported", created->supported()},
                                                            {"setEventCallback", receiver}});
            adapter = created.release(); // owned by presentationStop from here on
            ps.adapter.store(adapter, std::memory_order_release);
        }
        reply.result({{"supported", adapter->supported()}});
    });

    // presentation_call (ipc, DS12, FR-029): the entry thread is the RPC thread; the call never waits for the UI
    // thread on the host side.
    server.addMethod("presentation_call", On::Ipc, [ctx](const json& p, Reply reply) {
        auto& ps = presentationState();
        const json operationField = p.is_object() && p.contains("operation") ? p.at("operation") : json(nullptr);
        ctx->log->line("presentation_call_entered", {{"operation", operationField},
                                                     {"entryThread", ThreadLog::threadName()}});
        const InFlightGuard guard(ps.inFlight);
        if (ps.stopping.load())
            fail(kWrongState, "stop has begun");
        const std::string operation = getString(p, "operation");
        const json& request = member(p, "request");
        if (!request.is_object())
            invalidParams("'request' must be an object");
        PresentationHostAdapter* const adapter = ps.adapter.load(std::memory_order_acquire);
        if (adapter == nullptr)
            fail(kWrongState, "no adapter: nothing loaded, or presentation_supported has not run");
        if (!adapter->supported())
            fail(kWrongState, "the plugin does not support the Presentation API");
        const auto raw = adapter->invokeRaw(operation, request.dump());
        if (!raw.response) {
            reply.result({{"transportResult", raw.transportResult}});
            return;
        }
        json response = json::parse(*raw.response, nullptr, false);
        if (response.is_discarded() || !response.is_object())
            fail(kInternalError, "the response document is not a JSON object", {{"responseText", *raw.response}});
        if (const uint64_t operationId = operationIdOf(response); operationId != 0)
            ps.lastOperationId.store(operationId);
        reply.result({{"response", std::move(response)}, {"entryThread", ThreadLog::threadName()}});
    });

    // popup_close_timer (ui, PD9, FR-062): a one-shot thread timer that closes the open popup without any input.
    server.addMethod("popup_close_timer", On::Ui, [ctx](const json& p, Reply reply) {
        // Checked in this order: -32602, then -32013, then -32010 (plan 3.6).
        const int64_t afterMs = getIntegerIn(p, "afterMs", 1, kCloseTimerMaxMs);
        const std::string closeName = getString(p, "close");
        if (closeName != "end_menu" && closeName != "close_editor")
            invalidParams("'close' must be end_menu or close_editor");
        const CloseKind close = closeName == "end_menu" ? CloseKind::EndMenu : CloseKind::CloseEditor;
        if (ctx->options->mode != Mode::Window)
            fail(kNeedsWindow, "needs window mode");
        if (close == CloseKind::CloseEditor && !ctx->editor->isOpen())
            fail(kWrongState, "editor not open");
        auto& ps = presentationState();
        const UINT_PTR timerId = ::SetTimer(nullptr, 0, static_cast<UINT>(afterMs), &closeTimerProc);
        if (timerId == 0)
            fail(kInternalError, "SetTimer failed", {{"lastError", ::GetLastError()}});
        const PendingClose pending{close, ps.lastOperationId.load()};
        ps.timers[timerId] = pending;
        ctx->log->line("popup_close_timer_armed",
                       {{"afterMs", afterMs}, {"close", closeName}, {"openOperationId", pending.openOperationId}});
        reply.result({{"armed", true}});
    });

    // hold_ui (ui, probe-only, SC-019): the UI thread sleeps and runs nothing else meanwhile (plan 3.6 "Why hold_ui").
    server.addMethod("hold_ui", On::Ui, [](const json& p, Reply reply) {
        const int64_t ms = getIntegerIn(p, "ms", 1, kHoldUiMaxMs);
        ::Sleep(static_cast<DWORD>(ms));
        reply.result({{"held", ms}, {"thread", ThreadLog::threadName()}});
    });
}

} // namespace KrateDemo::Probe

#endif // defined(_WIN32)
