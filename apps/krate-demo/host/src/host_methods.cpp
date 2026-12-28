// Krate Demo host: the methods of protocol v1 (plan §3.20, §3.4 continuations, §3.5 payloads; FR-081, FR-086,
// FR-089). Every request's `params` is checked here field by field before a module sees it: a missing or mistyped
// field is the JSON-RPC -32602 with its JSON pointer, a value outside its range the FR-084 name the plan gives it.
#include "host_methods.h"

#include "editor_window.h"
#include "host_clock.h"
#include "host_log.h"
#include "host_sync.h"
#include "midi_mapping.h"
#include "module_path_guard.h"
#include "plugin_session.h"
#include "preset_loader.h"
#include "process_config.h"
#include "process_loop.h"
#include "rpc_server.h"
#include "state_blob.h"
#include "ui_dispatcher.h"

#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "public.sdk/source/vst/utility/stringconvert.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <filesystem>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace Krate::DemoHost {

namespace {

// True when v lies in [lo, hi]. NaN fails both comparisons, so it is never in range.
[[nodiscard]] constexpr bool inClosedRange(double v, double lo, double hi) { return v >= lo && v <= hi; }

using json = nlohmann::json;

constexpr std::uint32_t kMaxParamId = 0xFFFFFFFFu;
constexpr double kMinContentScale = 0.5; // window.setContentScale (FR-072)
constexpr double kMaxContentScale = 4.0;

[[nodiscard]] Outcome<json> fail(HostErrorName name, std::string message, std::string path, json data = json::object())
{
    return Outcome<json>::failure(HostError{.name = name, .message = std::move(message), .path = std::move(path),
                                            .data = std::move(data)});
}

[[nodiscard]] Outcome<json> invalidParams(std::string message, std::string path)
{
    return fail(HostErrorName::InvalidParams, std::move(message), std::move(path));
}

[[nodiscard]] Outcome<json> noPluginLoaded(const std::string& method)
{
    return fail(HostErrorName::NoPluginLoaded, method + ": no plugin is loaded", "/method");
}

[[nodiscard]] Outcome<json> editorUnavailable(const std::string& method)
{
    return fail(HostErrorName::EditorUnavailable, method + ": no editor is open", "/method");
}

// A module's error without a path names the request field it came from.
[[nodiscard]] Outcome<json> withPath(Outcome<json> outcome, std::string_view path)
{
    if (outcome.error.has_value() && outcome.error->path.empty())
        outcome.error->path = std::string(path);
    return outcome;
}

[[nodiscard]] const json* member(const json& params, const char* name)
{
    if (!params.is_object())
        return nullptr;
    const auto it = params.find(name);
    return it == params.end() ? nullptr : &*it;
}

[[nodiscard]] std::filesystem::path pathFromUtf8(const std::string& text)
{
    return std::u8string(text.begin(), text.end());
}

[[nodiscard]] bool isHex32(const std::string& text)
{
    return text.size() == 32 &&
           std::ranges::all_of(text, [](char c) { return std::isxdigit(static_cast<unsigned char>(c)) != 0; });
}

// A ParamID field: an integer in 0 .. 2^32 - 1, else -32602 at `path`.
[[nodiscard]] std::optional<Steinberg::Vst::ParamID> paramIdOf(const json* value)
{
    if (value == nullptr || !value->is_number_integer())
        return std::nullopt;
    if (value->is_number_unsigned()) {
        const auto id = value->get<std::uint64_t>();
        if (id > kMaxParamId)
            return std::nullopt;
        return static_cast<Steinberg::Vst::ParamID>(id);
    }
    const auto id = value->get<std::int64_t>();
    if (id < 0 || std::cmp_greater(id, kMaxParamId))
        return std::nullopt;
    return static_cast<Steinberg::Vst::ParamID>(id);
}

// DS11 `uiBusyWith`: set for the life of one UI-thread method or continuation step.
class BusyScope {
public:
    BusyScope(RpcServer* server, const std::string& method, const json& id) : server_(server)
    {
        if (server_ != nullptr)
            server_->setUiBusy(RpcServer::Busy{.method = method, .id = id, .startedNs = steadyNowNs()});
    }
    ~BusyScope()
    {
        if (server_ != nullptr)
            server_->setUiBusy(std::nullopt);
    }
    BusyScope(const BusyScope&) = delete;
    BusyScope& operator=(const BusyScope&) = delete;

private:
    RpcServer* server_;
};

[[nodiscard]] const MethodSpec* findSpec(std::string_view method) noexcept
{
    for (const MethodSpec& spec : methodTable()) {
        if (spec.name == method)
            return &spec;
    }
    return nullptr;
}

} // namespace

HostMethods::HostMethods(HostLog& log, UiDispatcher& dispatcher, PluginSession& session, ProcessLoop& loop,
                         ShutdownFn beginShutdown)
    : log_(log), dispatcher_(dispatcher), session_(session), loop_(loop), beginShutdown_(std::move(beginShutdown))
{
}

void HostMethods::bind(RpcServer& server, EditorWindow& editor) noexcept
{
    server_ = &server;
    editor_ = &editor;
    presentation_.bind(server);
    bridge_.setSinks([&server](std::string_view method, const json& params) { server.notify(method, params); },
                     [this](Pres::OperationId id) { presentation_.onOperationEnded(id); },
                     [this] { presentation_.failWaiters(); });
}

// ------------------------------------------------------------------------------
// Dispatch
// ------------------------------------------------------------------------------

std::optional<Outcome<nlohmann::json>> HostMethods::handle(const Request& request)
{
    const MethodSpec* spec = findSpec(request.method);
    if (spec == nullptr) // RpcServer answers -32601 before it calls here; this is the defensive answer
        return fail(HostErrorName::Unsupported, "unknown method " + request.method, "/method");
    if (spec->thread == On::Ipc)
        return handleOnIpc(request, *spec);

    const BusyScope busy(server_, request.method, request.id);
    if (spec->needsPlugin && !session_.loaded())
        return noPluginLoaded(request.method);
    return handleOnUi(request);
}

HostMethods::Result HostMethods::handleOnIpc(const Request& request, const MethodSpec& spec)
{
    // The IPC thread reads only the published immutable dump snapshot (plan §3.12), never the UI-owned session.
    if (spec.needsPlugin && session_.dump().snapshot() == nullptr)
        return noPluginLoaded(request.method);

    const std::string& method = request.method;
    if (method == "host.capabilities")
        return Outcome<json>::success(capabilities());
    if (method == "host.ping")
        return ping();
    if (method == "process.stats")
        return Outcome<json>::success(loop_.stats());
    if (method == "schedule.upload")
        return loop_.scheduleUpload(request.params, session_.dump().snapshot());
    if (method == "schedule.clear")
        return Outcome<json>::success(json{{"dropped", loop_.clear()}});
    if (method == "process.start")
        return processStart(request);
    if (method == "process.stop")
        return processStop(request);
    if (method == "transport.panic")
        return transportPanic(request);
    return fail(HostErrorName::Unsupported, "unknown method " + method, "/method");
}

HostMethods::Result HostMethods::handleOnUi(const Request& request)
{
    const std::string& method = request.method;
    const json& params = request.params;
    if (method == "plugin.load")
        return pluginLoad(params);
    if (method == "plugin.unload")
        return pluginUnload(request);
    if (method == "plugin.listParameters")
        return listParameters();
    if (method == "process.configure")
        return processConfigure(params);
    if (method == "param.set")
        return paramSet(params);
    if (method == "param.get")
        return paramGet(params);
    if (method == "preset.load")
        return presetLoad(params);
    if (method == "state.capture")
        return stateCapture();
    if (method == "state.apply")
        return stateApply(params);
    if (method == "state.reset")
        return stateReset();
    if (method == "editor.open")
        return editorOpen(params);
    if (method == "host.shutdown")
        return hostShutdown();
    if (method == "editor.close" || method.starts_with("window."))
        return windowMethod(request);
    if (method.starts_with("presentation."))
        return presentation_.handle(request);
    return fail(HostErrorName::Unsupported, "unknown method " + method, "/method");
}

void HostMethods::pollOnIpc()
{
    loop_.pollOnIpc();
    presentation_.pollOnIpc();
}

void HostMethods::onInputClosed(std::string_view reason)
{
    if (inputClosed_.exchange(true))
        return;
    // Never on the IPC thread (plan §3.6): the chain unloads the plugin and closes windows, which is UI work.
    dispatcher_.post([this, why = std::string(reason)] {
        if (beginShutdown_)
            beginShutdown_(why);
    });
}

nlohmann::json HostMethods::capabilities()
{
    json methods = json::array();
    for (const MethodSpec& spec : methodTable())
        methods.push_back(std::string(spec.name));
    return json{{"hostVersion", KRATE_DEMO_HOST_VERSION}, // PD20
                {"methods", std::move(methods)},
                {"midi",
                 {{"supported", json::array({"noteOn", "noteOff", "controlChange", "pitchBend", "channelPressure",
                                             "programChange"})},
                  {"unsupported", json::array()}}}, // specs/krate-demo-phase25 FR-008
                {"sampleRates", json::array({44100, 48000, 88200, 96000, 176400, 192000})},
                {"blockSize", {{"min", 32}, {"max", 4096}}},
                {"pacing", json::array({"realtime", "unpaced"})},
                {"presentation", {{"rung", 2}}}, // specs/krate-demo-phase12 FR-012
                {"slate", {{"version", 1}}}}; // specs/krate-demo-phase9 PD3, FR-033: the slate pattern, format 1 (PD2)
}

std::int64_t HostMethods::audioBlock() const noexcept
{
    return loop_.blockCounter();
}

void HostMethods::lifecycle(std::string_view event, nlohmann::json fields)
{
    log_.line(event, fields);
    if (server_ != nullptr) {
        server_->notify("host.log", json{{"event", std::string(event)},
                                         {"thread", sync::roleName(sync::thisThreadRole())},
                                         {"fields", std::move(fields)}});
    }
}

// ------------------------------------------------------------------------------
// IPC-thread methods (plan §3.4: none of them waits)
// ------------------------------------------------------------------------------

Outcome<nlohmann::json> HostMethods::ping() const
{
    return Outcome<json>::success(json{{"nowNs", std::to_string(steadyNowNs())},
                                       {"audioBlock", std::to_string(loop_.blockCounter())},
                                       {"uiPumpNs", std::to_string(dispatcher_.lastPumpNs())}});
}

HostMethods::Result HostMethods::processStart(const Request& request)
{
    const json* wav = member(request.params, "wavPath");
    if (wav == nullptr || !wav->is_string())
        return invalidParams("process.start needs wavPath, an absolute path", "/params/wavPath");
    const std::filesystem::path wavPath = pathFromUtf8(wav->get<std::string>());
    if (!wavPath.is_absolute())
        return invalidParams("process.start: wavPath is not an absolute path", "/params/wavPath");

    // FR-142: a non-negative integer, default 0; anything else is invalid_configuration.
    std::int64_t startSample = 0;
    if (const json* start = member(request.params, "startSample"); start != nullptr) {
        bool valid = start->is_number_integer();
        if (valid && start->is_number_unsigned())
            valid = start->get<std::uint64_t>() <=
                    static_cast<std::uint64_t>((std::numeric_limits<std::int64_t>::max)());
        else if (valid)
            valid = start->get<std::int64_t>() >= 0;
        if (!valid)
            return fail(HostErrorName::InvalidConfiguration, "startSample must be a non-negative integer",
                        "/params/startSample");
        startSample = start->is_number_unsigned() ? static_cast<std::int64_t>(start->get<std::uint64_t>())
                                                  : start->get<std::int64_t>();
    }

    // Record the pending start; the UI continuation re-checks the run state, the queue and starts the audio thread.
    PendingReply pending{.id = request.id, .method = request.method, .startedNs = steadyNowNs()};
    server_->addPending(pending);
    if (!loop_.processing())
        runStartSample_.store(startSample, std::memory_order_relaxed);
    dispatcher_.post([this, pending, wavPath, startSample] {
        const BusyScope busy(server_, pending.method, pending.id);
        loop_.beginStart(pending, wavPath, startSample);
    });
    return std::nullopt;
}

HostMethods::Result HostMethods::processStop(const Request& request)
{
    // Plan §3.4: refused when not running. not_processing is answered by no host method (FR-084), so the refusal is
    // `unsupported` naming the state.
    if (!loop_.processing())
        return fail(HostErrorName::Unsupported, "process.stop: no run is processing", "/method");
    PendingReply pending{.id = request.id, .method = request.method, .startedNs = steadyNowNs()};
    server_->addPending(pending);
    loop_.requestStop(std::move(pending));
    return std::nullopt;
}

HostMethods::Result HostMethods::transportPanic(const Request& request)
{
    // FR-143: while stopped the queued entries are dropped and no note is released.
    if (!loop_.processing()) {
        (void)loop_.clear();
        return Outcome<json>::success(json{{"released", json::array()}});
    }
    PendingReply pending{.id = request.id, .method = request.method, .startedNs = steadyNowNs()};
    server_->addPending(pending);
    loop_.requestPanic(std::move(pending));
    return std::nullopt;
}

// ------------------------------------------------------------------------------
// UI-thread methods
// ------------------------------------------------------------------------------

Outcome<nlohmann::json> HostMethods::pluginLoad(const nlohmann::json& params)
{
    const json* path = member(params, "path");
    if (path == nullptr || !path->is_string() || path->get_ref<const std::string&>().empty())
        return invalidParams("plugin.load needs path, an absolute .vst3 path", "/params/path");
    std::optional<std::string> classId;
    if (const json* id = member(params, "classId"); id != nullptr) {
        if (!id->is_string() || !isHex32(id->get<std::string>()))
            return invalidParams("classId must be 32 hexadecimal digits", "/params/classId");
        classId = id->get<std::string>();
    }
    if (session_.loaded()) // FR-006
        return fail(HostErrorName::PluginAlreadyLoaded, "a plugin is already loaded; unload it first", "/method");

    // FR-002: the module path is checked before Module::create, which a refusal never reaches (SC-002).
    Outcome<SystemRoots> roots = systemRootsFromEnvironment();
    if (!roots.ok())
        return withPath(Outcome<json>::failure(*roots.error), "/params/path");
    const std::string utf8 = path->get<std::string>();
    Outcome<std::wstring> checked = checkModulePath(pathFromUtf8(utf8).wstring(), *roots.value);
    if (!checked.ok())
        return withPath(Outcome<json>::failure(*checked.error), "/params/path");

    Outcome<json> loaded = afterLoad(session_.loadFromModule(checked.take(), classId), utf8);
    if (loaded.error.has_value() && loaded.error->name == HostErrorName::ClassNotFound)
        return withPath(std::move(loaded), "/params/classId");
    return withPath(std::move(loaded), "/params/path");
}

Outcome<nlohmann::json> HostMethods::loadFromFactory(const VST3::Hosting::PluginFactory& factory,
                                                     const std::optional<std::string>& classId)
{
    if (session_.loaded())
        return fail(HostErrorName::PluginAlreadyLoaded, "a plugin is already loaded; unload it first", "/method");
    return afterLoad(session_.loadFromFactory(factory, classId), "in-process factory");
}

Outcome<nlohmann::json> HostMethods::afterLoad(Outcome<nlohmann::json> loaded, const std::string& path)
{
    if (!loaded.ok())
        return loaded;
    // The IPC thread validates uploads against the published snapshot (plan §3.12); publish one if the load did not.
    if (session_.dump().snapshot() == nullptr)
        session_.rebuildDump();
    json result = loaded.take();
    std::string classId;
    if (const auto info = result.find("classInfo"); info != result.end() && info->is_object()) {
        if (const auto id = info->find("classId"); id != info->end() && id->is_string())
            classId = id->get<std::string>();
    }
    lifecycle("load", json{{"path", path}, {"classId", classId}, {"result", static_cast<int>(Steinberg::kResultOk)}});
    return Outcome<json>::success(std::move(result));
}

nlohmann::json HostMethods::unloadNow()
{
    session_.unload();
    json steps = session_.unloadSteps();
    lifecycle("unload", json{{"steps", steps}});
    return steps;
}

HostMethods::Result HostMethods::pluginUnload(const Request& request)
{
    // FR-006 / FR-070: the editor closes (editor.closed byUser false), processing stops (FR-027), then the unload.
    if (editorOpenNow())
        (void)editor_->close();
    if (!loop_.processing())
        return Outcome<json>::success(json{{"steps", unloadNow()}});

    PendingReply pending{.id = request.id, .method = request.method, .startedNs = steadyNowNs()};
    server_->addPending(pending);
    loop_.stopThen([this, pending] {
        const BusyScope busy(server_, pending.method, pending.id);
        Outcome<json> outcome = session_.loaded() ? Outcome<json>::success(json{{"steps", unloadNow()}})
                                                  : noPluginLoaded(pending.method);
        server_->completePending(pending.id, outcome);
    });
    return std::nullopt;
}

Outcome<nlohmann::json> HostMethods::listParameters()
{
    // FR-061, SC-037: a dump marked stale by restartComponent is re-read once, logged, and published.
    ParameterDump& dump = session_.dump();
    if (dump.stale()) {
        session_.rebuildDump();
        lifecycle("dump_reread", json{{"count", dump.toJson().size()}});
    } else {
        dump.refreshValues(session_.ui()); // FR-030: the current values, not the load-time ones
    }
    return Outcome<json>::success(json{{"parameters", dump.toJson()}, {"midi", midiToJson(*dump.snapshot())}});
}

Outcome<nlohmann::json> HostMethods::processConfigure(const nlohmann::json& params)
{
    Outcome<ProcessConfig> parsed = parseConfigure(params, loop_.config());
    if (!parsed.ok())
        return Outcome<json>::failure(*parsed.error);
    return loop_.configure(session_, parsed.take());
}

Outcome<nlohmann::json> HostMethods::paramSet(const nlohmann::json& params)
{
    const std::optional<Steinberg::Vst::ParamID> id = paramIdOf(member(params, "id"));
    if (!id.has_value())
        return invalidParams("param.set needs id, an integer 0 .. 4294967295", "/params/id");
    const json* valueField = member(params, "value");
    if (valueField == nullptr || !valueField->is_number())
        return invalidParams("param.set needs value, a number", "/params/value");
    const double value = valueField->get<double>();

    // FR-031: validated against the dump, as an upload is (plan §3.12's order).
    const std::shared_ptr<const DumpSnapshot> dump = session_.dump().snapshot();
    if (dump == nullptr)
        return noPluginLoaded("param.set");
    const auto found = dump->indexOf.find(*id);
    if (found == dump->indexOf.end())
        return fail(HostErrorName::UnknownParameter, "parameter " + std::to_string(*id) + " is not in the dump",
                    "/params/id", json{{"id", *id}});
    if (!inClosedRange(value, 0.0, 1.0)) // JSON carries no NaN; the range test also refuses one
        return fail(HostErrorName::ValueOutOfRange, "value " + valueField->dump() + " is outside [0, 1]",
                    "/params/value");
    const std::int32_t dumpIndex = found->second;
    const auto flagIndex = static_cast<std::size_t>(dumpIndex);
    if (dumpIndex >= 0 && flagIndex < dump->flags.size() &&
        (dump->flags[flagIndex] & Steinberg::Vst::ParameterInfo::kIsReadOnly) != 0)
        return fail(HostErrorName::ParameterReadOnly, "parameter " + std::to_string(*id) + " is read-only",
                    "/params/id");

    // The controller first, then the live point; the reply after both (FR-031, FR-147).
    PluginUiCalls& uiCalls = session_.ui();
    (void)uiCalls.setParamNormalized(*id, value);
    // The block that carries the point, as the audio thread reports it when it takes the point (null when the point
    // waits for the next start, FR-143); its first absolute sample is startSample + block · blockSize (FR-142).
    const std::optional<std::int64_t> carried = loop_.enqueueHostLivePointForReply(dumpIndex, *id, value);
    json block = nullptr;
    json sample = nullptr;
    if (carried.has_value()) {
        const std::int64_t blockSize = loop_.config().blockSize;
        block = *carried;
        sample = std::to_string(runStartSample_.load(std::memory_order_relaxed) + *carried * blockSize);
    }
    return Outcome<json>::success(json{{"id", *id}, {"value", value}, {"block", block}, {"sample", sample}});
}

Outcome<nlohmann::json> HostMethods::paramGet(const nlohmann::json& params)
{
    const std::optional<Steinberg::Vst::ParamID> id = paramIdOf(member(params, "id"));
    if (!id.has_value())
        return invalidParams("param.get needs id, an integer 0 .. 4294967295", "/params/id");
    const std::shared_ptr<const DumpSnapshot> dump = session_.dump().snapshot();
    if (dump == nullptr)
        return noPluginLoaded("param.get");
    if (!dump->indexOf.contains(*id))
        return fail(HostErrorName::UnknownParameter, "parameter " + std::to_string(*id) + " is not in the dump",
                    "/params/id", json{{"id", *id}});

    // FR-032: read on the UI thread.
    PluginUiCalls& uiCalls = session_.ui();
    const double value = uiCalls.getParamNormalized(*id);
    Steinberg::Vst::String128 text{};
    std::string valueString;
    if (uiCalls.getParamStringByValue(*id, value, text) == Steinberg::kResultOk)
        valueString = Steinberg::Vst::StringConvert::convert(text, 128); // stringconvert.h:87
    return Outcome<json>::success(json{{"id", *id}, {"value", value}, {"valueString", valueString}});
}

Outcome<nlohmann::json> HostMethods::presetLoad(const nlohmann::json& params)
{
    const json* path = member(params, "path");
    if (path == nullptr || !path->is_string() || path->get_ref<const std::string&>().empty())
        return invalidParams("preset.load needs path, an absolute .vstpreset path", "/params/path");
    Outcome<json> loaded = withPath(loadPresetFile(session_, pathFromUtf8(path->get<std::string>())), "/params/path");
    if (loaded.ok())
        loop_.dropStoppedLivePoints("preset.load"); // spec B-4: the preset supersedes values set while stopped
    return loaded;
}

Outcome<nlohmann::json> HostMethods::stateCapture()
{
    // Spec B-4: values set while stopped reach the processor before its state is read.
    loop_.flushStoppedLivePoints();
    Outcome<StateBlobs> blobs = captureState(session_); // FR-144: allowed at any time
    if (!blobs.ok())
        return Outcome<json>::failure(*blobs.error);
    const StateBlobs state = blobs.take();
    return Outcome<json>::success(json{{"component", blobJson(state.component)},
                                       {"controller", blobJson(state.controller)},
                                       {"lastBlock", loop_.lastBlock()}});
}

Outcome<nlohmann::json> HostMethods::stateApply(const nlohmann::json& params)
{
    StateBlobs blobs;
    for (const char* name : {"component", "controller"}) {
        const std::string path = std::string("/params/") + name;
        const json* field = member(params, name);
        if (field == nullptr || !field->is_string())
            return invalidParams(std::string("state.apply needs ") + name + ", a base64 string", path);
        std::optional<std::vector<std::byte>> bytes = base64Decode(field->get_ref<const std::string&>());
        if (!bytes.has_value())
            return invalidParams(std::string(name) + " is not base64", path);
        if (std::string_view(name) == "component")
            blobs.component = std::move(*bytes);
        else
            blobs.controller = std::move(*bytes);
    }
    return recreate(&blobs);
}

Outcome<nlohmann::json> HostMethods::stateReset()
{
    return recreate(nullptr);
}

Outcome<nlohmann::json> HostMethods::recreate(const StateBlobs* apply)
{
    // FR-066: refused unless stopped (the run state is the UI thread's, plan §3.15).
    if (!loop_.stopped())
        return fail(HostErrorName::ProcessingActive, "stop processing before state.apply / state.reset", "/method");

    // The open editor closes before the recreation and reopens after it at the same content scale (FR-066).
    const bool reopen = editorOpenNow();
    const double scale = reopen ? editor_->contentScale() : 1.0;
    if (reopen)
        (void)editor_->close();

    const Outcome<void> recreated = session_.recreate(apply); // DS4; `apply` set: its states applied
    bool reopened = false;
    if (reopen) {
        Outcome<json> opened = editor_->open(editorTitle_);
        reopened = opened.ok();
        if (reopened && scale != 1.0)
            (void)editor_->setContentScale(scale); // ScaleOrigin::HostRequest (plan §3.16)
    }
    if (!recreated.ok())
        return Outcome<json>::failure(*recreated.error);
    // Spec B-4: the applied (or default) state supersedes values set while stopped.
    loop_.dropStoppedLivePoints(apply != nullptr ? "state.apply" : "state.reset");

    Outcome<StateBlobs> blobs = captureState(session_); // the state read back (FR-064, FR-065)
    if (!blobs.ok())
        return Outcome<json>::failure(*blobs.error);
    const StateBlobs state = blobs.take();
    return Outcome<json>::success(json{{"component", blobJson(state.component)},
                                       {"controller", blobJson(state.controller)},
                                       {"editorReopened", reopened}});
}

Outcome<nlohmann::json> HostMethods::editorOpen(const nlohmann::json& params)
{
    const json* title = member(params, "title");
    if (title == nullptr || !title->is_string())
        return invalidParams("editor.open needs title, a string", "/params/title");
    if (editor_ == nullptr)
        return editorUnavailable("editor.open");
    Outcome<json> opened = editor_->open(title->get<std::string>());
    if (opened.ok())
        editorTitle_ = title->get<std::string>();
    return opened;
}

Outcome<nlohmann::json> HostMethods::windowMethod(const Request& request)
{
    const std::string& method = request.method;
    const json& params = request.params;

    // The fields first, then the open editor (FR-076: none of these opens one).
    double factor = 1.0;
    std::int32_t width = 0;
    std::int32_t height = 0;
    if (method == "window.setContentScale") {
        const json* field = member(params, "factor");
        if (field == nullptr || !field->is_number())
            return invalidParams("window.setContentScale needs factor, a number", "/params/factor");
        factor = field->get<double>();
        if (!inClosedRange(factor, kMinContentScale, kMaxContentScale))
            return fail(HostErrorName::ValueOutOfRange, "factor " + field->dump() + " is outside [0.5, 4.0]",
                        "/params/factor");
    } else if (method == "window.setSize") {
        for (const char* name : {"width", "height"}) {
            const json* field = member(params, name);
            if (field == nullptr || !field->is_number_integer() || field->get<std::int64_t>() < 1 ||
                field->get<std::int64_t>() > (std::numeric_limits<std::int32_t>::max)())
                return invalidParams(std::string("window.setSize needs ") + name + ", a positive integer",
                                     std::string("/params/") + name);
        }
        width = params.at("width").get<std::int32_t>();
        height = params.at("height").get<std::int32_t>();
    } else if (method == "window.setTheme") {
        if (const json* theme = member(params, "theme"); theme != nullptr && !theme->is_string())
            return invalidParams("theme must be a string", "/params/theme");
    }

    if (!editorOpenNow())
        return editorUnavailable(method);
    if (method == "editor.close")
        return editor_->close();
    if (method == "window.focus")
        return editor_->focus();
    if (method == "window.setContentScale")
        return editor_->setContentScale(factor);
    if (method == "window.setSize")
        return editor_->setSize(width, height);
    if (method == "window.info")
        return Outcome<json>::success(editor_->info());
    if (method == "window.setTheme") // FR-075
        return fail(HostErrorName::Unsupported, "window.setTheme is unsupported",
                    member(params, "theme") != nullptr ? "/params/theme" : "/method");
    return fail(HostErrorName::Unsupported, "unknown method " + method, "/method");
}

Outcome<nlohmann::json> HostMethods::hostShutdown()
{
    // The reply {exiting: true} is written when this returns; the chain runs in the next UI closure, after it (FR-087).
    dispatcher_.post([this] {
        if (beginShutdown_)
            beginShutdown_("shutdown");
    });
    return Outcome<json>::success(json{{"exiting", true}});
}

bool HostMethods::editorOpenNow() const noexcept
{
    return editor_ != nullptr && editor_->isOpen();
}

} // namespace Krate::DemoHost
