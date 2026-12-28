#if defined(_WIN32)

// Krate Demo Phase 1 host spike: the 26 methods of plan §3.3's method table, their error codes (plan §3.3 "Error
// codes"), and the stop sequence (FR-015, PD16). Never shipped. No plugin name, file name or parameter ID appears here
// (FR-005): every one arrives as a JSON-RPC parameter.

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "client_capture.h"
#include "logging_component_handler.h"
#include "module_path_guard.h"
#include "plugin_session.h"
#include "process_loop.h"
#include "rpc_channels.h"
#include "rpc_server.h"
#include "spike_app.h"
#include "spike_options.h"
#include "spike_window_controller.h"
#include "thread_log.h"
#include "ui_dispatcher.h"

#include "public.sdk/samples/vst-hosting/editorhost/source/platform/iplatform.h"
#include "public.sdk/source/vst/utility/stringconvert.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/vsttypes.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace KrateDemo::Probe {

namespace {

using json = nlohmann::json;
using Steinberg::Vst::ParamID;
using On = RpcServer::On;

// Plan §3.3 "Error codes".
constexpr int kInternalError = -32603;
constexpr int kInvalidParams = -32602;
constexpr int kWrongState = -32010;
constexpr int kUnknownParameter = -32011;
constexpr int kVstCallFailed = -32012;
constexpr int kNeedsWindow = -32013;
constexpr int kModuleMismatch = -32014;
constexpr int kScheduleRefused = -32015;

// The only configuration the loop paces and the WAV writes (plan §3.2.5: k * 256 * 1e9 / 48000, a 48 kHz WAV).
constexpr double kSampleRate = 48000.0;
constexpr int32_t kBlockSize = 256;
constexpr int32_t kStopExtraBlocks = 2;                                   // FR-015 step 2
constexpr uint32_t kLiveEntry = std::numeric_limits<uint32_t>::max();    // a live point belongs to no schedule entry
constexpr std::chrono::milliseconds kApplyTimeout{2000};                 // set_parameter waits for its block

// State shared by the handlers. Never freed on purpose: the ipc thread can outlive static destruction (after `stop`,
// or blocked by simulate_hang), and it locks loopMutex.
struct MethodState {
    std::mutex loopMutex;          // SpikeContext::loop: the UI thread replaces it, the ipc thread uses it, under this lock
    std::vector<ParamID> knownIds; // sorted, every ParameterInfo id; under loopMutex (the ipc thread validates schedules)
    bool loaded = false;           // UI thread only
    int32_t paramCount = 0;        // UI thread only
    std::filesystem::path wavPath; // UI thread only: the running loop's WAV
    int recreateCount = 0;         // UI thread only
    bool stopRan = false;          // UI thread only
    json stopResult;               // UI thread only
    std::atomic<bool> echoLogged{false};
    std::atomic<bool> echoUiLogged{false};
};

MethodState& methodState()
{
    static auto* const state = new MethodState(); // see MethodState: never freed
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

// ---- parameters of a request ------------------------------------------------------------------------------------

bool has(const json& p, const char* name)
{
    return p.is_object() && p.contains(name) && !p.at(name).is_null();
}

const json& member(const json& p, const char* name)
{
    if (!has(p, name))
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

double getNumber(const json& p, const char* name)
{
    const json& v = member(p, name);
    if (!v.is_number())
        invalidParams(std::string("'") + name + "' must be a number");
    return v.get<double>();
}

int64_t getInteger(const json& p, const char* name)
{
    const json& v = member(p, name);
    if (!v.is_number_integer())
        invalidParams(std::string("'") + name + "' must be an integer");
    if (v.is_number_unsigned() && v.get<uint64_t>() > static_cast<uint64_t>(std::numeric_limits<int64_t>::max()))
        invalidParams(std::string("'") + name + "' is out of range");
    return v.get<int64_t>();
}

int64_t getIntegerIn(const json& p, const char* name, int64_t lo, int64_t hi)
{
    const int64_t v = getInteger(p, name);
    if (v < lo || v > hi)
        invalidParams(std::string("'") + name + "' must be in [" + std::to_string(lo) + ", " + std::to_string(hi) + "]");
    return v;
}

bool getBool(const json& p, const char* name)
{
    const json& v = member(p, name);
    if (!v.is_boolean())
        invalidParams(std::string("'") + name + "' must be a boolean");
    return v.get<bool>();
}

double getNormalized(const json& p, const char* name)
{
    const double v = getNumber(p, name);
    if (!(v >= 0.0 && v <= 1.0))
        invalidParams(std::string("'") + name + "' must be a normalized value in [0, 1]");
    return v;
}

ParamID getParamId(const json& p, const char* name)
{
    return static_cast<ParamID>(getIntegerIn(p, name, 0, std::numeric_limits<uint32_t>::max()));
}

std::vector<ParamID> getParamIds(const json& p, const char* name)
{
    const json& v = member(p, name);
    if (!v.is_array())
        invalidParams(std::string("'") + name + "' must be an array of parameter IDs");
    std::vector<ParamID> ids;
    ids.reserve(v.size());
    for (const json& item : v) {
        const json wrapped = {{"id", item}};
        ids.push_back(getParamId(wrapped, "id"));
    }
    return ids;
}

// ---- conversions --------------------------------------------------------------------------------------------------

std::string nsString(int64_t ns)
{
    return std::to_string(ns); // timestamps are decimal strings, as in the log and clock_sync (above 2^53 in JS)
}

std::wstring toWide(const std::string& utf8)
{
    if (utf8.empty())
        return {};
    if (utf8.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
        invalidParams("string too long");
    const int len8 = static_cast<int>(utf8.size());
    const int len = ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), len8, nullptr, 0);
    if (len <= 0)
        invalidParams("string is not valid UTF-8");
    std::wstring out(static_cast<std::size_t>(len), L'\0');
    ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), len8, out.data(), len);
    return out;
}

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

std::string fromString128(const Steinberg::Vst::String128 text)
{
    return Steinberg::Vst::StringConvert::convert(text, 128);
}

constexpr std::string_view kBase64Alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::string base64Encode(const std::vector<uint8_t>& bytes)
{
    std::string out;
    out.reserve(((bytes.size() + 2) / 3) * 4);
    std::size_t i = 0;
    for (; i + 3 <= bytes.size(); i += 3) {
        const uint32_t v = (uint32_t{bytes[i]} << 16) | (uint32_t{bytes[i + 1]} << 8) | uint32_t{bytes[i + 2]};
        out += kBase64Alphabet[(v >> 18) & 63u];
        out += kBase64Alphabet[(v >> 12) & 63u];
        out += kBase64Alphabet[(v >> 6) & 63u];
        out += kBase64Alphabet[v & 63u];
    }
    const std::size_t rest = bytes.size() - i;
    if (rest > 0) {
        uint32_t v = uint32_t{bytes[i]} << 16;
        if (rest == 2)
            v |= uint32_t{bytes[i + 1]} << 8;
        out += kBase64Alphabet[(v >> 18) & 63u];
        out += kBase64Alphabet[(v >> 12) & 63u];
        out += rest == 2 ? kBase64Alphabet[(v >> 6) & 63u] : '=';
        out += '=';
    }
    return out;
}

std::vector<uint8_t> base64Decode(const std::string& text)
{
    if (text.size() % 4 != 0)
        invalidParams("bytesBase64 is not base64 (length)");
    std::array<int, 256> table{};
    table.fill(-1);
    for (std::size_t k = 0; k < kBase64Alphabet.size(); ++k)
        table[static_cast<unsigned char>(kBase64Alphabet[k])] = static_cast<int>(k);
    std::vector<uint8_t> out;
    out.reserve(text.size() / 4 * 3);
    for (std::size_t i = 0; i < text.size(); i += 4) {
        const bool last = i + 4 == text.size();
        uint32_t v = 0;
        int pad = 0;
        for (std::size_t k = 0; k < 4; ++k) {
            const char c = text[i + k];
            if (c == '=' && last && k >= 2) {
                ++pad;
                v <<= 6;
                continue;
            }
            const int d = table[static_cast<unsigned char>(c)];
            if (d < 0 || pad > 0)
                invalidParams("bytesBase64 is not base64");
            v = (v << 6) | static_cast<uint32_t>(d);
        }
        out.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
        if (pad < 2)
            out.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
        if (pad < 1)
            out.push_back(static_cast<uint8_t>(v & 0xFFu));
    }
    return out;
}

bool isClassUid(const std::string& s)
{
    return s.size() == 32 && std::all_of(s.begin(), s.end(), [](char c) {
               return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
           });
}

// The same file after resolution (module_path_guard), compared case-insensitively; the raw text when it does not
// resolve.
bool samePath(const std::wstring& a, const std::wstring& b)
{
    const std::wstring ra = resolveFinalPath(a).value_or(a);
    const std::wstring rb = resolveFinalPath(b).value_or(b);
    return ::CompareStringOrdinal(ra.c_str(), static_cast<int>(ra.size()), rb.c_str(), static_cast<int>(rb.size()),
                                  TRUE) == CSTR_EQUAL;
}

std::filesystem::path appDataDir()
{
    const DWORD needed = ::GetEnvironmentVariableW(L"APPDATA", nullptr, 0);
    if (needed == 0)
        return {};
    std::wstring value(needed, L'\0');
    const DWORD len = ::GetEnvironmentVariableW(L"APPDATA", value.data(), needed);
    if (len == 0 || len >= needed)
        return {};
    value.resize(len);
    return std::filesystem::path(value);
}

// ---- records ------------------------------------------------------------------------------------------------------

json callRecord(const std::string& call, Steinberg::tresult result)
{
    return {{"call", call}, {"tresult", result}, {"thread", ThreadLog::threadName()},
            {"ns", nsString(ThreadLog::nowNs())}};
}

void requireOk(const std::string& call, Steinberg::tresult result)
{
    // Plan §3.2.9: anything but kResultOk / kResultTrue (both 0) is -32012 {call, tresult}.
    if (result != Steinberg::kResultOk)
        fail(kVstCallFailed, "VST call failed: " + call, {{"call", call}, {"tresult", result}});
}

json handlerCalls(LoggingComponentHandler& handler)
{
    json calls = json::array();
    for (const auto& c : handler.takeCalls())
        calls.push_back({{"call", c.call}, {"id", c.id}, {"value", c.value}, {"flags", c.flags}, {"thread", c.thread},
                         {"ns", nsString(c.ns)}});
    return calls;
}

json paramInfoJson(const Steinberg::Vst::ParameterInfo& info)
{
    using PI = Steinberg::Vst::ParameterInfo;
    return {{"id", info.id},
            {"title", fromString128(info.title)},
            {"shortTitle", fromString128(info.shortTitle)},
            {"units", fromString128(info.units)},
            {"stepCount", info.stepCount},
            {"defaultNormalizedValue", info.defaultNormalizedValue},
            {"unitId", info.unitId},
            {"flags", info.flags},
            {"canAutomate", (info.flags & PI::kCanAutomate) != 0},
            {"isList", (info.flags & PI::kIsList) != 0},
            {"isReadOnly", (info.flags & PI::kIsReadOnly) != 0},
            {"isHidden", (info.flags & PI::kIsHidden) != 0}};
}

json valuesJson(const std::map<ParamID, double>& values)
{
    json out = json::object();
    for (const auto& [id, value] : values)
        out[std::to_string(id)] = value;
    return out;
}

// ---- state checks -------------------------------------------------------------------------------------------------

void requireLoaded(SpikeContext& c)
{
    if (!methodState().loaded || c.session->controller() == nullptr)
        fail(kWrongState, "not loaded");
}

void requireWindowMode(const SpikeContext& c)
{
    if (c.options->mode != Mode::Window)
        fail(kNeedsWindow, "needs window mode");
}

void requireEditorOpen(const SpikeContext& c)
{
    if (!c.editor->isOpen())
        fail(kWrongState, "editor not open");
}

// Edge case "Unknown parameter ID": refused before any process() (plan §3.3 -32011).
Steinberg::Vst::ParameterInfo requireKnownParameter(SpikeContext& c, ParamID id)
{
    auto info = c.session->paramInfo(id);
    if (!info)
        fail(kUnknownParameter, "unknown parameter " + std::to_string(id), {{"id", id}});
    return *info;
}

json readbackJson(SpikeContext& c, const std::vector<ParamID>& ids)
{
    const auto values = c.session->freshReadback(ids);
    const auto state = c.session->getState();
    return {{"values", valuesJson(values)}, {"stateSha256", sha256Hex(state)}, {"stateBytes", state.size()}};
}

std::vector<ParamID> enumerateParameterIds(Steinberg::Vst::IEditController& controller)
{
    std::vector<ParamID> ids;
    const Steinberg::int32 count = controller.getParameterCount();
    for (Steinberg::int32 index = 0; index < count; ++index) {
        Steinberg::Vst::ParameterInfo info{};
        if (controller.getParameterInfo(index, info) == Steinberg::kResultOk)
            ids.push_back(info.id);
    }
    std::sort(ids.begin(), ids.end());
    return ids;
}

void refreshKnownIds(SpikeContext& c)
{
    auto& st = methodState();
    auto ids = enumerateParameterIds(*c.session->controller());
    const std::lock_guard<std::mutex> lock(st.loopMutex);
    st.knownIds = std::move(ids);
}

// ---- the process loop (UI thread owns it) -------------------------------------------------------------------------

void startLoop(SpikeContext& c, const std::filesystem::path& wavPath)
{
    auto& st = methodState();
    auto* processor = c.session->processor();
    auto* component = c.session->component();
    if (processor == nullptr || component == nullptr)
        fail(kWrongState, "the loaded instance has no processor or component");
    auto loop = std::make_unique<ProcessLoop>(*processor, *component, *c.log, *c.ui, kSampleRate, kBlockSize,
                                              st.paramCount);
    loop->setController(c.session->controller()); // PD7: the controller half of a toController schedule entry
    loop->start(wavPath);
    {
        const std::lock_guard<std::mutex> lock(st.loopMutex);
        c.loop = std::move(loop);
    }
    st.wavPath = wavPath;
}

// FR-015 steps 1 to 4 through ProcessLoop (T014: note offs, two blocks, WAV finalised, setProcessing(false) and
// setActive(false) on the UI thread after the audio thread joined; each logged there with its thread). The loop
// leaves the context first, so the ipc thread never reaches a stopping loop. False when no loop ran.
bool stopLoop(SpikeContext& c)
{
    std::unique_ptr<ProcessLoop> loop;
    {
        const std::lock_guard<std::mutex> lock(methodState().loopMutex);
        loop = std::move(c.loop);
    }
    if (!loop)
        return false;
    loop->requestNoteOffsAndStop(kStopExtraBlocks);
    loop.reset();
    return true;
}

std::filesystem::path recreateWavPath(const std::filesystem::path& previous, int n)
{
    return previous.parent_path() /
           (previous.stem().wstring() + L"-recreate" + std::to_wstring(n) + previous.extension().wstring());
}

// FR-031 check 5: a performEdit the plugin sends on the UI thread becomes an input parameter change of the next block.
// The handler refuses the call on any other thread (T013), so this runs on the UI thread, the only producer.
void forwardGesture(SpikeContext& c, ParamID id, double value)
{
    if (!c.loop) {
        c.log->line("perform_edit_dropped", {{"id", id}, {"value", value}, {"reason", "no process loop"}});
        return;
    }
    const ProbeParamPoint point{.id = id, .value = value, .targetSample = 0, .entryIndex = kLiveEntry,
                                .toController = false};
    const bool queued = c.loop->queueParam(point);
    c.log->line("perform_edit_forwarded", {{"id", id}, {"value", value}, {"queued", queued}});
}

double currentContentScale(const EditorSession& editor)
{
    // FR-047: nothing forwards the monitor scale, so 1.0 until an explicit content_scale call succeeded.
    const auto& calls = editor.scaleCalls();
    for (auto it = calls.rbegin(); it != calls.rend(); ++it)
        if (it->result == Steinberg::kResultOk)
            return static_cast<double>(it->value);
    return 1.0;
}

// The redirected APPDATA, every file: path relative to APPDATA with '/' separators, size, SHA-256 (PD16, FR-046).
json listAppData(const std::filesystem::path& appData, json& errors)
{
    json files = json::array();
    std::error_code ec;
    if (appData.empty() || !std::filesystem::is_directory(appData, ec)) {
        errors.push_back("APPDATA is not a directory");
        return files;
    }
    std::vector<std::pair<std::string, std::filesystem::path>> found;
    for (std::filesystem::recursive_directory_iterator it(
             appData, std::filesystem::directory_options::skip_permission_denied, ec),
         end;
         !ec && it != end; it.increment(ec)) {
        std::error_code typeEc;
        if (!it->is_regular_file(typeEc))
            continue;
        std::string rel = toUtf8(it->path().lexically_relative(appData).wstring());
        std::replace(rel.begin(), rel.end(), '\\', '/');
        found.emplace_back(std::move(rel), it->path());
    }
    if (ec)
        errors.push_back("listing stopped: " + ec.message());
    std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const auto& [rel, path] : found) {
        json entry = {{"relPath", rel}};
        std::error_code sizeEc;
        const auto size = std::filesystem::file_size(path, sizeEc);
        entry["size"] = sizeEc ? json(nullptr) : json(static_cast<uint64_t>(size));
        try {
            entry["sha256"] = sha256File(path);
        } catch (const std::exception& e) {
            entry["sha256"] = nullptr;
            entry["error"] = e.what();
        }
        files.push_back(std::move(entry));
    }
    return files;
}

} // namespace

#if KRATE_PRESENTATION_API
// Krate Demo Phase 3 (specs/krate-demo-phase3 plan 3.6): implemented in presentation_methods.cpp, which only a
// presentation build compiles.
void registerPresentationMethods(RpcServer& server, SpikeContext& context);
void presentationStop(SpikeContext& context);
#endif

// ---- the stop sequence (FR-015, PD16) -----------------------------------------------------------------------------

json runStopSequence(SpikeContext& c)
{
    auto& st = methodState();
    if (st.stopRan)
        return st.stopResult;
    st.stopRan = true;

#if KRATE_PRESENTATION_API
    // Phase 3 plan 3.6 "Teardown": before step 1, so before the editor close (step 5) and the controller's terminate
    // (step 6). It logs its own lines; Phase 1's stop_step entries are unchanged.
    presentationStop(c);
#endif

    json steps = json::array();
    auto record = [&](int step, const char* name, json fields) {
        json entry = {{"step", step}, {"name", name}, {"thread", ThreadLog::threadName()},
                      {"ns", nsString(ThreadLog::nowNs())}};
        entry.update(fields);
        c.log->line("stop_step", entry);
        steps.push_back(std::move(entry));
    };
    auto attempt = [&](int step, const char* name, auto&& body) {
        try {
            body();
        } catch (const RpcError& e) {
            record(step, name, {{"error", e.message}, {"data", e.data}});
        } catch (const std::exception& e) {
            record(step, name, {{"error", e.what()}});
        } catch (...) {
            record(step, name, {{"error", "unknown exception"}});
        }
    };

    // Steps 1 to 4.
    bool loopHandled = false;
    attempt(1, "note_offs", [&] {
        const int64_t requestedNs = ThreadLog::nowNs();
        const std::filesystem::path wav = st.wavPath;
        if (!stopLoop(c))
            return;
        loopHandled = true;
        const json via = {{"via", "ProcessLoop::requestNoteOffsAndStop"},
                          {"requestedNs", nsString(requestedNs)},
                          {"detail", "ns is when the call returned; the loop logs each step with its own thread"}};
        record(1, "note_offs", via);
        record(2, "two_blocks", via);
        json wavFields = via;
        wavFields["wavPath"] = toUtf8(wav.wstring());
        record(3, "wav_closed", wavFields);
        record(4, "processing_off_inactive", via);
    });
    if (!loopHandled) {
        const bool loaded = st.loaded && c.session->component() != nullptr;
        const bool step1Failed = !steps.empty(); // attempt() recorded step 1's error
        const char* why = step1Failed ? "the loop stop failed (step 1)"
                          : loaded    ? "no process loop ran: no note sent, no block, no WAV"
                                      : "nothing loaded";
        if (!step1Failed)
            record(1, "note_offs", {{"skipped", why}});
        record(2, "two_blocks", {{"skipped", why}});
        record(3, "wav_closed", {{"skipped", why}});
        attempt(4, "processing_off_inactive", [&] {
            if (!loaded) {
                record(4, "processing_off_inactive", {{"skipped", why}});
                return;
            }
            // load ran setActive(true) and setProcessing(true) (FR-020 step 5); undo them on the UI thread.
            const auto processing = c.session->processor()->setProcessing(false);
            const auto active = c.session->component()->setActive(false);
            record(4, "processing_off_inactive", {{"setProcessing", processing}, {"setActive", active}});
        });
    }

    // Step 5.
    attempt(5, "editor_closed", [&] {
        if (!c.editor->isOpen()) {
            record(5, "editor_closed", {{"skipped", "editor not open"}});
            return;
        }
        record(5, "editor_closed", {{"result", c.editor->close()}});
    });

    // Step 6.
    attempt(6, "plug_provider_released", [&] {
        if (!st.loaded) {
            record(6, "plug_provider_released", {{"skipped", "nothing loaded"}});
            return;
        }
        c.handler->setPerformEditSink({});
        st.loaded = false;
        c.session->terminate();
        record(6, "plug_provider_released", json::object());
    });

    // PD16: with no plugin code left running, list the redirected APPDATA before the probe root is deleted.
    json errors = json::array();
    const std::filesystem::path appData = appDataDir();
    json listing = json::array();
    try {
        listing = listAppData(appData, errors);
    } catch (const std::exception& e) {
        errors.push_back(std::string("listing failed: ") + e.what());
    }
    json stray = nullptr;
    try {
        if (c.stdoutGuard != nullptr)
            stray = c.stdoutGuard->divertedBytes(); // P1-21's diverted bytes (plan §3.2.8)
    } catch (const std::exception& e) {
        errors.push_back(std::string("divertedBytes failed: ") + e.what());
    }

    st.stopResult = {{"steps", steps},
                     {"appData", toUtf8(appData.wstring())},
                     {"appDataListing", listing},
                     {"strayStdoutBytes", stray},
                     {"errors", errors}};
    c.log->line("appdata_listing", {{"appData", toUtf8(appData.wstring())}, {"files", listing}, {"errors", errors}});
    c.log->line("stray_stdout", {{"bytes", stray}});
    return st.stopResult;
}

// ---- the methods (plan §3.3 method table, 26 entries) -------------------------------------------------------------

void registerRpcMethods(RpcServer& server, SpikeContext& context)
{
    SpikeContext* const ctx = &context;

    // 1. load (ui): FR-010, FR-020.
    server.addMethod("load", On::Ui, [ctx](const json& p, Reply reply) {
        auto& st = methodState();
        if (st.loaded)
            fail(kWrongState, "already loaded");
        const std::wstring requested = toWide(getString(p, "modulePath"));
        if (!samePath(requested, ctx->options->modulePath))
            fail(kModuleMismatch, "modulePath is not the --module path",
                 {{"modulePath", toUtf8(requested)}, {"module", toUtf8(ctx->options->modulePath)}});
        std::optional<std::string> uid = ctx->options->classUid;
        if (has(p, "classId")) {
            const std::string classId = getString(p, "classId");
            if (!isClassUid(classId))
                invalidParams("'classId' must be 32 hex digits");
            uid = classId;
        }
        const double sampleRate = has(p, "sampleRate") ? getNumber(p, "sampleRate") : kSampleRate;
        const int64_t blockSize = has(p, "blockSize") ? getInteger(p, "blockSize") : kBlockSize;
        if (sampleRate < kSampleRate || sampleRate > kSampleRate || blockSize != kBlockSize)
            invalidParams("the spike runs 48000 Hz and 256-sample blocks only (plan §3.2.5)");

        // Exit 4 (plan §3.2.9): module absent, Module::create failed or no matching class. The reply goes out first.
        std::error_code ec;
        if (!std::filesystem::exists(ctx->options->modulePath, ec)) {
            const std::string message = "module not found: " + toUtf8(ctx->options->modulePath);
            reply.error(RpcError{kWrongState, message, {{"module", toUtf8(ctx->options->modulePath)}}});
            exitAfterHygiene(ExitCode::ModuleNotFound, message);
        }
        const auto result = [&] {
            try {
                return ctx->session->load(ctx->options->modulePath, uid, sampleRate, kBlockSize);
            } catch (const RpcError& e) {
                // PluginSession::load answers a failed VST call with -32012 {call, tresult}; any other RpcError, and
                // a -32012 for Module::create itself, is a module or class that cannot be loaded.
                const bool moduleFailure =
                    e.code != kVstCallFailed ||
                    (e.data.is_object() && e.data.contains("call") && e.data.at("call") == "Module::create");
                if (moduleFailure) {
                    reply.error(e);
                    exitAfterHygiene(ExitCode::ModuleNotFound, e.message);
                }
                throw;
            }
        }();

        st.loaded = true;
        st.paramCount = result.paramCount;
        refreshKnownIds(*ctx);
        ctx->handler->setPerformEditSink([ctx](ParamID id, double value) { forwardGesture(*ctx, id, value); });

        json setup = json::array();
        for (const auto& call : result.setup)
            setup.push_back({{"call", call.call}, {"tresult", call.result}, {"thread", call.thread},
                             {"ns", nsString(call.ns)}});
        reply.result({{"loadNs", result.loadNs},
                      {"classInfo",
                       {{"cid", result.info.ID().toString()},
                        {"name", result.info.name()},
                        {"vendor", result.info.vendor()},
                        {"version", result.info.version()},
                        {"sdkVersion", result.info.sdkVersion()},
                        {"category", result.info.category()}}},
                      {"controllerCid", result.controllerCid},
                      {"moduleInfoPath", result.moduleInfoPath ? json(*result.moduleInfoPath) : json(nullptr)},
                      {"paramCount", result.paramCount},
                      {"setupCalls", setup}});
    });

    // 2. param_info (ui): the "unknown ID" edge case, FR-040.
    server.addMethod("param_info", On::Ui, [ctx](const json& p, Reply reply) {
        requireLoaded(*ctx);
        const ParamID id = getParamId(p, "id");
        reply.result(paramInfoJson(requireKnownParameter(*ctx, id)));
    });

    // 3. process_start (ui -> audio, writer): FR-022 to FR-024.
    server.addMethod("process_start", On::Ui, [ctx](const json& p, Reply reply) {
        requireLoaded(*ctx);
        if (ctx->loop)
            fail(kWrongState, "process loop already running");
        const std::filesystem::path wavPath(toWide(getString(p, "wavPath")));
        const int64_t startNs = ThreadLog::nowNs();
        startLoop(*ctx, wavPath);
        reply.result({{"startNs", nsString(startNs)}, {"startSample", 0}, {"wavPath", toUtf8(wavPath.wstring())}});
    });

    // 4. process_stats (ipc, atomics): FR-022, SC-010.
    server.addMethod("process_stats", On::Ipc, [ctx](const json&, Reply reply) {
        const std::lock_guard<std::mutex> lock(methodState().loopMutex);
        if (!ctx->loop)
            fail(kWrongState, "process loop not running");
        const auto s = ctx->loop->stats();
        reply.result({{"blocks", s.blocks},
                      {"samples", s.samples},
                      {"wavFrames", s.wavFrames},
                      {"ringOverflow", s.ringOverflow},
                      {"lateBlocksProvisional", s.lateBlocks},
                      {"lastLatenessNsProvisional", s.lastLatenessNs},
                      {"currentSample", s.currentSample},
                      {"droppedRecords", ctx->log->droppedRecords()}});
    });

    // 5. set_parameter (ui + audio): FR-030, FR-032, FR-040. The reply waits for the block that carried the point.
    server.addMethod("set_parameter", On::Ui, [ctx](const json& p, Reply reply) {
        requireLoaded(*ctx);
        const ParamID id = getParamId(p, "id");
        const double value = getNormalized(p, "value");
        const std::string path = getString(p, "path");
        if (path != "both" && path != "processor" && path != "controller")
            invalidParams("'path' must be both, processor or controller");
        const std::string order = has(p, "order") ? getString(p, "order") : std::string("processor_first");
        if (order != "processor_first" && order != "controller_first")
            invalidParams("'order' must be processor_first or controller_first");
        const int64_t sampleOffset = has(p, "sampleOffset") ? getIntegerIn(p, "sampleOffset", 0, kBlockSize - 1) : 0;
        requireKnownParameter(*ctx, id); // -32011 before any process()
        const bool toProcessor = path != "controller";
        const bool toController = path != "processor";
        if (toProcessor && !ctx->loop)
            fail(kWrongState, "process loop not running (the processor path needs it)");

        json pending = handlerCalls(*ctx->handler);
        json calls = json::array();
        std::optional<uint64_t> ticket;
        auto viaProcessor = [&] {
            uint64_t t = 0;
            const ProbeParamPoint point{.id = id, .value = value, .targetSample = sampleOffset,
                                        .entryIndex = kLiveEntry, .toController = false};
            const bool queued = ctx->loop->queueParam(point, t);
            calls.push_back({{"call", "IParameterChanges point (next block)"}, {"queued", queued},
                             {"sampleOffset", sampleOffset}, {"thread", ThreadLog::threadName()},
                             {"ns", nsString(ThreadLog::nowNs())}});
            if (!queued)
                fail(kWrongState, "parameter queue full");
            ticket = t;
        };
        auto viaController = [&] {
            const auto r = ctx->session->controller()->setParamNormalized(id, value);
            calls.push_back(callRecord("IEditController::setParamNormalized", r));
            requireOk("IEditController::setParamNormalized", r);
        };
        if (order == "controller_first") {
            if (toController)
                viaController();
            if (toProcessor)
                viaProcessor();
        } else {
            if (toProcessor)
                viaProcessor();
            if (toController)
                viaController();
        }

        json result = {{"id", id}, {"value", value}, {"path", path}, {"order", order}, {"sampleOffset", sampleOffset},
                       {"calls", calls}, {"appliedBlock", nullptr}, {"appliedSample", nullptr},
                       {"pendingHandlerCalls", pending}};
        if (ticket) {
            const auto applied = ctx->loop->waitApplied(*ticket, kApplyTimeout);
            if (!applied)
                fail(kWrongState, "the point was not applied within 2000 ms", {{"ticket", *ticket}});
            result["appliedBlock"] = applied->block;
            result["appliedSample"] = applied->sample;
        }
        result["handlerCalls"] = handlerCalls(*ctx->handler); // FR-030: expected none for a host-originated change
        reply.result(result);
    });

    // 6. get_parameter (ui): FR-032.
    server.addMethod("get_parameter", On::Ui, [ctx](const json& p, Reply reply) {
        requireLoaded(*ctx);
        const ParamID id = getParamId(p, "id");
        requireKnownParameter(*ctx, id);
        reply.result({{"id", id}, {"value", ctx->session->controller()->getParamNormalized(id)}});
    });

    // 7. readback (ui, fresh controller): FR-031 check 1, FR-040, FR-041.
    server.addMethod("readback", On::Ui, [ctx](const json& p, Reply reply) {
        requireLoaded(*ctx);
        const auto ids = getParamIds(p, "ids");
        for (const ParamID id : ids)
            requireKnownParameter(*ctx, id);
        reply.result(readbackJson(*ctx, ids));
    });

    // 8. param_string (ui): FR-031 check 4.
    server.addMethod("param_string", On::Ui, [ctx](const json& p, Reply reply) {
        requireLoaded(*ctx);
        const ParamID id = getParamId(p, "id");
        const double value = getNormalized(p, "value");
        requireKnownParameter(*ctx, id);
        Steinberg::Vst::String128 text{};
        const auto r = ctx->session->controller()->getParamStringByValue(id, value, text);
        requireOk("IEditController::getParamStringByValue", r);
        reply.result({{"id", id}, {"value", value}, {"text", fromString128(text)}});
    });

    // 9. note (ipc -> audio): untimed use only (stop hygiene, manual). The ipc thread is the note queue's only producer.
    server.addMethod("note", On::Ipc, [ctx](const json& p, Reply reply) {
        const bool on = getBool(p, "on");
        const int64_t channel = has(p, "channel") ? getIntegerIn(p, "channel", 0, 15) : 0;
        const int64_t pitch = getIntegerIn(p, "pitch", 0, 127);
        const double velocity = on ? getNormalized(p, "velocity") : (has(p, "velocity") ? getNormalized(p, "velocity") : 0.0);
        const int64_t sampleOffset = has(p, "sampleOffset") ? getIntegerIn(p, "sampleOffset", 0, kBlockSize - 1) : 0;
        const std::lock_guard<std::mutex> lock(methodState().loopMutex);
        if (!ctx->loop)
            fail(kWrongState, "process loop not running");
        const ProbeNoteEvent event{.on = on, .channel = static_cast<int16_t>(channel),
                                   .pitch = static_cast<int16_t>(pitch), .velocity = static_cast<float>(velocity),
                                   .targetSample = sampleOffset, .entryIndex = kLiveEntry};
        if (!ctx->loop->queueNote(event))
            fail(kWrongState, "note queue full");
        // No ticket exists for a note: the audio thread logs the sample it applied it at.
        reply.result({{"queued", true}, {"queuedAtSample", ctx->loop->stats().currentSample},
                      {"appliedSample", nullptr}});
    });

    // 10. upload_schedule (ipc -> audio): FR-007, FR-035, FR-036, FR-037, SC-032, PD15.
    server.addMethod("upload_schedule", On::Ipc, [ctx](const json& p, Reply reply) {
        const bool anchored = has(p, "anchorSample");
        if (anchored == has(p, "startDelaySamples"))
            invalidParams("give exactly one of 'startDelaySamples' and 'anchorSample'");
        const int64_t base = anchored ? getInteger(p, "anchorSample") : getInteger(p, "startDelaySamples");
        if (base < 0 || base % kBlockSize != 0)
            fail(kScheduleRefused, std::string(anchored ? "anchorSample" : "startDelaySamples") +
                                       " is not a non-negative multiple of 256",
                 {{"value", base}});
        const json& entries = member(p, "entries");
        if (!entries.is_array() || entries.empty())
            invalidParams("'entries' must be a non-empty array");

        auto& st = methodState();
        const std::lock_guard<std::mutex> lock(st.loopMutex);
        if (!ctx->loop)
            fail(kWrongState, "process loop not running");

        auto schedule = std::make_unique<TimedSchedule>();
        // Anchored: the absolute base. Relative: startDelaySamples, which uploadSchedule adds to the next block
        // boundary (plan §3.2.5 "Schedule"). Every sample below is relative to the base.
        schedule->baseSample = base;
        schedule->entries.reserve(entries.size());
        for (std::size_t i = 0; i < entries.size(); ++i) {
            const json& e = entries[i];
            const std::string where = "entries[" + std::to_string(i) + "]";
            if (!e.is_object())
                invalidParams(where + " must be an object");
            const int64_t offset = getInteger(e, "offset");
            if (offset < 0)
                fail(kScheduleRefused, where + ".offset is negative", {{"entry", i}});
            const auto entryIndex = static_cast<uint32_t>(i);
            const std::string op = getString(e, "op");
            TimedEntry entry{};
            entry.sample = offset;
            if (op == "param") {
                const ParamID id = getParamId(e, "id");
                if (!std::binary_search(st.knownIds.begin(), st.knownIds.end(), id))
                    fail(kUnknownParameter, "unknown parameter " + std::to_string(id), {{"id", id}, {"entry", i}});
                entry.op = TimedEntry::Op::Param;
                entry.param = ProbeParamPoint{.id = id, .value = getNormalized(e, "value"), .targetSample = offset,
                                              .entryIndex = entryIndex,
                                              .toController = has(e, "toController") && getBool(e, "toController")};
            } else if (op == "note_on" || op == "note_off") {
                const bool on = op == "note_on";
                const double velocity =
                    on ? getNormalized(e, "velocity") : (has(e, "velocity") ? getNormalized(e, "velocity") : 0.0);
                entry.op = on ? TimedEntry::Op::NoteOn : TimedEntry::Op::NoteOff;
                entry.note = ProbeNoteEvent{
                    .on = on,
                    .channel = static_cast<int16_t>(has(e, "channel") ? getIntegerIn(e, "channel", 0, 15) : 0),
                    .pitch = static_cast<int16_t>(getIntegerIn(e, "pitch", 0, 127)),
                    .velocity = static_cast<float>(velocity),
                    .targetSample = offset,
                    .entryIndex = entryIndex};
            } else {
                invalidParams(where + ".op must be param, note_on or note_off");
            }
            schedule->entries.push_back(entry);
        }
        std::stable_sort(schedule->entries.begin(), schedule->entries.end(),
                         [](const TimedEntry& a, const TimedEntry& b) { return a.sample < b.sample; });
        const std::size_t count = schedule->entries.size();
        const std::optional<int64_t> anchor = anchored ? std::optional<int64_t>(base) : std::nullopt;
        // Throws -32010 (a schedule still runs) or -32015 (in the past, more than 5 points per parameter per block).
        const int64_t baseSample = ctx->loop->uploadSchedule(std::move(schedule), anchor);
        reply.result({{"baseSample", baseSample}, {"count", count}, {"anchored", anchored}});
    });

    // 11. get_tail_samples (ui): FR-036.
    server.addMethod("get_tail_samples", On::Ui, [ctx](const json&, Reply reply) {
        requireLoaded(*ctx);
        reply.result({{"tailSamples", ctx->session->processor()->getTailSamples()}});
    });

    // 12. get_state (ui): FR-042, FR-043.
    server.addMethod("get_state", On::Ui, [ctx](const json&, Reply reply) {
        requireLoaded(*ctx);
        const auto bytes = ctx->session->getState();
        reply.result({{"bytesBase64", base64Encode(bytes)}, {"sha256", sha256Hex(bytes)}, {"size", bytes.size()}});
    });

    // 13. reset (ui, + audio restart for recreate): FR-042. `ns` is the route's duration.
    server.addMethod("reset", On::Ui, [ctx](const json& p, Reply reply) {
        requireLoaded(*ctx);
        auto& st = methodState();
        const std::string route = getString(p, "route");
        json pending = handlerCalls(*ctx->handler);
        json calls = json::array();
        json result = json::object();
        const int64_t t0 = ThreadLog::nowNs();
        if (route == "set_state") {
            const auto bytes = base64Decode(getString(p, "bytesBase64"));
            const auto r = ctx->session->setState(bytes, true); // component setState, then controller setComponentState
            calls.push_back(callRecord("PluginSession::setState", r));
            requireOk("PluginSession::setState", r);
        } else if (route == "preset") {
            const auto preset = ctx->session->loadPreset(toWide(getString(p, "presetPath")));
            for (const auto& call : preset.calls)
                calls.push_back({{"call", call}});
            result["ok"] = preset.ok;
            if (!preset.ok)
                fail(kVstCallFailed, "PresetFile::loadPreset returned false",
                     {{"call", "PresetFile::loadPreset"}, {"result", false}, {"calls", calls}});
        } else if (route == "recreate") {
            if (ctx->editor->isOpen())
                fail(kWrongState, "close the editor before recreate");
            const bool hadLoop = stopLoop(*ctx);
            calls.push_back({{"call", "ProcessLoop::requestNoteOffsAndStop"}, {"ran", hadLoop},
                             {"thread", ThreadLog::threadName()}, {"ns", nsString(ThreadLog::nowNs())}});
            ctx->session->recreate();
            calls.push_back({{"call", "PluginSession::recreate"}, {"thread", ThreadLog::threadName()},
                             {"ns", nsString(ThreadLog::nowNs())}});
            refreshKnownIds(*ctx);
            if (hadLoop) {
                const auto wavPath = recreateWavPath(st.wavPath, ++st.recreateCount);
                startLoop(*ctx, wavPath); // the new instance's sample count starts at 0 (PD15)
                result["wavPath"] = toUtf8(wavPath.wstring());
            } else {
                result["wavPath"] = nullptr;
            }
        } else {
            invalidParams("'route' must be set_state, preset or recreate");
        }
        const int64_t elapsed = ThreadLog::nowNs() - t0;
        const auto state = ctx->session->getState();
        result["route"] = route;
        result["ns"] = elapsed;
        result["stateSha256"] = sha256Hex(state);
        result["stateBytes"] = state.size();
        result["calls"] = calls;
        result["pendingHandlerCalls"] = pending;
        result["handlerCalls"] = handlerCalls(*ctx->handler);
        reply.result(result);
    });

    // 14. load_preset (ui): FR-041. A false return is a result (a preset of another class must return false).
    server.addMethod("load_preset", On::Ui, [ctx](const json& p, Reply reply) {
        requireLoaded(*ctx);
        const std::string path = getString(p, "path");
        json pending = handlerCalls(*ctx->handler);
        const auto preset = ctx->session->loadPreset(toWide(path));
        json result = {{"path", path}, {"ok", preset.ok}, {"calls", preset.calls}, {"thread", ThreadLog::threadName()},
                       {"pendingHandlerCalls", pending}, {"handlerCalls", handlerCalls(*ctx->handler)}};
        if (has(p, "readback")) {
            const auto ids = getParamIds(p, "readback");
            for (const ParamID id : ids)
                requireKnownParameter(*ctx, id);
            result["readback"] = readbackJson(*ctx, ids);
        }
        reply.result(result);
    });

    // 15. thread_check (ui + audio): FR-031 check 6. The audio thread is held between two blocks; the fresh readback
    // before the carrying block shows the old value, after it the new one.
    server.addMethod("thread_check", On::Ui, [ctx](const json& p, Reply reply) {
        requireLoaded(*ctx);
        const ParamID id = getParamId(p, "id");
        const double value = getNormalized(p, "value");
        requireKnownParameter(*ctx, id);
        if (!ctx->loop)
            fail(kWrongState, "process loop not running");
        ProcessLoop& loop = *ctx->loop;
        const std::vector<ParamID> ids{id};
        const int64_t t0 = ThreadLog::nowNs();
        uint64_t ticket = 0;
        std::map<ParamID, double> before;
        std::map<ParamID, double> after;
        ProcessLoop::HoldResult hold{};
        try {
            loop.holdAtNextBoundary();
            const ProbeParamPoint point{.id = id, .value = value, .targetSample = 0, .entryIndex = kLiveEntry,
                                        .toController = false};
            if (!loop.queueParam(point, ticket))
                fail(kWrongState, "parameter queue full");
            before = ctx->session->freshReadback(ids);
            hold = loop.releaseOneBlockAndHold();
            after = ctx->session->freshReadback(ids);
            loop.releaseHold();
        } catch (...) {
            loop.releaseHold(); // never leave the audio thread held
            throw;
        }
        const int64_t heldNs = ThreadLog::nowNs() - t0;
        const auto applied = loop.waitApplied(ticket, kApplyTimeout);
        reply.result({{"id", id},
                      {"value", value},
                      {"before", valuesJson(before)},
                      {"after", valuesJson(after)},
                      {"carryingBlock", hold.carryingBlock},
                      {"appliedBlock", applied ? json(applied->block) : json(nullptr)},
                      {"heldNs", heldNs},
                      {"thread", ThreadLog::threadName()},
                      {"handlerCalls", handlerCalls(*ctx->handler)}});
    });

    // 16. editor_open (ui): FR-044, FR-047. The monitor scale is never forwarded (SpikeWindowController). Phase 3 PD11
    // (FR-108): an optional boolean `topmost` keeps the window above others for lane W's recording; no coordinate.
    server.addMethod("editor_open", On::Ui, [ctx](const json& p, Reply reply) {
        requireWindowMode(*ctx);
        const bool topmost = p.contains("topmost") && getBool(p, "topmost"); // null too is -32602
        requireLoaded(*ctx);
        if (ctx->editor->isOpen())
            fail(kWrongState, "editor already open");
        std::string title;
        if (has(p, "title"))
            title = getString(p, "title");
        else if (!ctx->options->windowTitle.empty())
            title = toUtf8(ctx->options->windowTitle);
        else
            title = "KrateDemoProbe-" + std::to_string(::GetCurrentProcessId()); // plan §3.2.2 default
        json result = ctx->editor->open(*ctx->session->controller(), title);
        if (result.is_object())
            result["title"] = title;
        if (topmost) {
            // https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-setwindowpos: z-order only.
            const BOOL placed = ::SetWindowPos(static_cast<HWND>(ctx->editor->hwnd()), HWND_TOPMOST, 0, 0, 0, 0,
                                               SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            const DWORD error = placed ? 0 : ::GetLastError();
            ctx->log->line("editor_topmost", {{"ok", placed != FALSE}, {"lastError", error}});
            if (result.is_object())
                result["topmost"] = placed != FALSE;
        }
        reply.result(result);
    });

    // 17. editor_close (ui): edge case "Editor closed during a run"; the loop keeps running.
    server.addMethod("editor_close", On::Ui, [ctx](const json&, Reply reply) {
        requireWindowMode(*ctx);
        requireEditorOpen(*ctx);
        json result = ctx->editor->close();
        if (!result.is_object())
            result = {{"editor", result}};
        result["closed"] = !ctx->editor->isOpen();
        result["loopRunning"] = ctx->loop != nullptr;
        reply.result(result);
    });

    // 18. window_info (ui): FR-050, FR-052, SC-033. No screen coordinates.
    server.addMethod("window_info", On::Ui, [ctx](const json&, Reply reply) {
        requireWindowMode(*ctx);
        requireEditorOpen(*ctx);
        reply.result(ctx->editor->info());
    });

    // 19. capture (ui): FR-031 checks 3 and 4, FR-034. -32016 comes from captureClientArea.
    server.addMethod("capture", On::Ui, [ctx](const json& p, Reply reply) {
        requireWindowMode(*ctx);
        requireEditorOpen(*ctx);
        const std::string path = getString(p, "path");
        const std::string label = getString(p, "label");
        const double scale = currentContentScale(*ctx->editor);
        const auto shot = captureClientArea(ctx->editor->hwnd(), std::filesystem::path(toWide(path)), scale);
        reply.result({{"width", shot.width}, {"height", shot.height}, {"contentScale", shot.contentScale},
                      {"sha256", shot.sha256}, {"path", path}, {"label", label}});
    });

    // 20. content_scale (ui): FR-044, FR-047, SC-033. Explicit calls only.
    server.addMethod("content_scale", On::Ui, [ctx](const json& p, Reply reply) {
        requireWindowMode(*ctx);
        requireEditorOpen(*ctx);
        const double factor = getNumber(p, "factor");
        if (!(factor > 0.0 && factor <= 8.0))
            invalidParams("'factor' must be in (0, 8]");
        reply.result(ctx->editor->contentScale(static_cast<float>(factor)));
    });

    // 21. clock_sync (ipc): FR-008. The spike's steady_clock (QueryPerformanceCounter) in ns, as a decimal string.
    server.addMethod("clock_sync", On::Ipc, [](const json& p, Reply reply) {
        const int64_t s = ThreadLog::nowNs(); // read first: the bound is half the round trip
        const std::string t0 = getString(p, "t0");
        reply.result({{"t0", t0}, {"s", nsString(s)}});
    });

    // 22. echo (ipc): FR-064, the transport only.
    server.addMethod("echo", On::Ipc, [ctx](const json& p, Reply reply) {
        const json& payload = member(p, "payload");
        if (!methodState().echoLogged.exchange(true)) // names the answering thread in the log once, not per round trip
            ctx->log->line("echo_answered", {{"method", "echo"}});
        reply.result({{"payload", payload}, {"thread", ThreadLog::threadName()}});
    });

    // 23. echo_ui (ui): FR-064, the transport plus the WM_APP hop to the UI thread (PD5).
    server.addMethod("echo_ui", On::Ui, [ctx](const json& p, Reply reply) {
        const json& payload = member(p, "payload");
        if (!methodState().echoUiLogged.exchange(true))
            ctx->log->line("echo_answered", {{"method", "echo_ui"}});
        reply.result({{"payload", payload}, {"thread", ThreadLog::threadName()}});
    });

    // 24. simulate_hang (ipc): FR-063. The ipc thread stops reading and never answers.
    server.addMethod("simulate_hang", On::Ipc, [ctx](const json&, Reply) {
        ctx->log->line("simulate_hang", json::object());
        for (;;)
            ::Sleep(INFINITE);
    });

    // 25. simulate_crash (ipc): FR-063. Under SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX) (startup
    // step 4): no dialog, no WER. https://learn.microsoft.com/en-us/windows/win32/api/processthreadsapi/nf-processthreadsapi-terminateprocess
    server.addMethod("simulate_crash", On::Ipc, [ctx](const json&, Reply reply) {
        ctx->log->line("simulate_crash", {{"exitCode", kSimulatedCrashCode}}); // flushed per line
        ::TerminateProcess(::GetCurrentProcess(), static_cast<UINT>(kSimulatedCrashCode));
        reply.error(RpcError{kInternalError, "TerminateProcess failed", {{"lastError", ::GetLastError()}}});
    });

    // 26. stop (ui + audio): FR-015, FR-044, FR-046, PD16. The reply carries the steps and the APPDATA listing; then
    // the probe root is deleted (SpikeApp::terminate, PD10) and the message loop ends (win32/platform.cpp:78-91),
    // so wWinMain returns 0.
    server.addMethod("stop", On::Ui, [ctx](const json&, Reply reply) {
        const json result = runStopSequence(*ctx);
        reply.result(result);
        ctx->rpc->stopReading();
        Steinberg::Vst::EditorHost::IPlatform::instance().quit();
    });

#if KRATE_PRESENTATION_API
    // Phase 3 plan 3.6: presentation_supported, presentation_call, popup_close_timer, hold_ui.
    registerPresentationMethods(server, context);
#endif
}

} // namespace KrateDemo::Probe

#endif // defined(_WIN32)
