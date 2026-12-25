// Krate Demo host: line framing and the method table (plan §3.4).
#include "protocol.h"

#include <array>
#include <utility>

namespace Krate::DemoHost {

namespace {

using nlohmann::json;

// PD3's 26 methods in order. On::Ipc: the five IPC-thread methods and the IPC first step of process.start,
// process.stop and transport.panic (plan §3.4); every other method runs on the UI thread. needsPlugin: refused
// no_plugin_loaded without a loaded plugin. transport.panic answers {released: []} while stopped and schedule.clear
// drops an empty queue, so neither needs one; window.info reports a closed editor; window.setTheme always answers
// `unsupported`. The last eight are the Presentation API's (specs/krate-demo-phase12 plan §3.4, FR-009).
constexpr std::array<MethodSpec, 34> kMethods = {{
    {.name = "host.capabilities", .thread = On::Ipc, .needsPlugin = false},
    {.name = "host.ping", .thread = On::Ipc, .needsPlugin = false},
    {.name = "plugin.load", .thread = On::Ui, .needsPlugin = false},
    {.name = "plugin.unload", .thread = On::Ui, .needsPlugin = true},
    {.name = "plugin.listParameters", .thread = On::Ui, .needsPlugin = true},
    {.name = "process.configure", .thread = On::Ui, .needsPlugin = true},
    {.name = "process.start", .thread = On::Ipc, .needsPlugin = true},
    {.name = "process.stop", .thread = On::Ipc, .needsPlugin = true},
    {.name = "process.stats", .thread = On::Ipc, .needsPlugin = false},
    {.name = "param.set", .thread = On::Ui, .needsPlugin = true},
    {.name = "param.get", .thread = On::Ui, .needsPlugin = true},
    {.name = "schedule.upload", .thread = On::Ipc, .needsPlugin = true},
    {.name = "schedule.clear", .thread = On::Ipc, .needsPlugin = false},
    {.name = "transport.panic", .thread = On::Ipc, .needsPlugin = false},
    {.name = "preset.load", .thread = On::Ui, .needsPlugin = true},
    {.name = "state.capture", .thread = On::Ui, .needsPlugin = true},
    {.name = "state.apply", .thread = On::Ui, .needsPlugin = true},
    {.name = "state.reset", .thread = On::Ui, .needsPlugin = true},
    {.name = "editor.open", .thread = On::Ui, .needsPlugin = true},
    {.name = "editor.close", .thread = On::Ui, .needsPlugin = true},
    {.name = "window.focus", .thread = On::Ui, .needsPlugin = true},
    {.name = "window.setContentScale", .thread = On::Ui, .needsPlugin = true},
    {.name = "window.setSize", .thread = On::Ui, .needsPlugin = true},
    {.name = "window.info", .thread = On::Ui, .needsPlugin = false},
    {.name = "window.setTheme", .thread = On::Ui, .needsPlugin = false},
    {.name = "host.shutdown", .thread = On::Ui, .needsPlugin = false},
    {.name = "presentation.getSchema", .thread = On::Ui, .needsPlugin = true},
    {.name = "presentation.getState", .thread = On::Ui, .needsPlugin = true},
    {.name = "presentation.getCapabilities", .thread = On::Ui, .needsPlugin = true},
    {.name = "presentation.performAction", .thread = On::Ui, .needsPlugin = true},
    {.name = "presentation.setState", .thread = On::Ui, .needsPlugin = true},
    {.name = "presentation.clearAllHighlights", .thread = On::Ui, .needsPlugin = true},
    {.name = "presentation.resetState", .thread = On::Ui, .needsPlugin = true},
    {.name = "presentation.waitForOperation", .thread = On::Ui, .needsPlugin = true},
}};

[[nodiscard]] RpcError invalidRequest(std::string message, std::string_view path)
{
    return RpcError{.code = kRpcInvalidRequest, .message = std::move(message),
                    .data = json{{"path", std::string(path)}}};
}

// A JSON-RPC 2.0 id is a string, a number or null (https://www.jsonrpc.org/specification, "Request object").
[[nodiscard]] bool isValidId(const json& id) noexcept
{
    return id.is_string() || id.is_number() || id.is_null();
}

// Never throws: a message from a plugin (Module::create's text, say) may hold bytes that are not UTF-8.
[[nodiscard]] std::string toLine(const json& message)
{
    std::string line = message.dump(-1, ' ', false, json::error_handler_t::replace);
    line.push_back('\n');
    return line;
}

[[nodiscard]] json envelope()
{
    return json{{"jsonrpc", "2.0"}, {"protocol", kProtocolMajor}};
}

} // namespace

std::span<const MethodSpec> methodTable() noexcept
{
    return kMethods;
}

std::variant<Request, RpcError> parseRequestLine(std::string_view line)
{
    if (!line.empty() && line.back() == '\r')
        line.remove_suffix(1);
    if (line.size() > kMaxLineBytes)
        return RpcError{.code = kRpcParseError, .message = "line exceeds 64 MiB", .data = json()};

    json message = json::parse(line.begin(), line.end(), nullptr, false);
    if (message.is_discarded())
        return RpcError{.code = kRpcParseError, .message = "Parse error", .data = json()};
    if (!message.is_object())
        return invalidRequest("a request is a JSON object", "");

    const auto jsonrpc = message.find("jsonrpc");
    if (jsonrpc == message.end() || !jsonrpc->is_string() || *jsonrpc != "2.0")
        return invalidRequest("jsonrpc must be \"2.0\"", "/jsonrpc");

    json id; // absent: a client notification
    if (const auto it = message.find("id"); it != message.end()) {
        if (!isValidId(*it))
            return invalidRequest("id must be a string, a number or null", "/id");
        id = *it;
    }

    const auto protocol = message.find("protocol");
    if (protocol == message.end() || !protocol->is_number_integer() || protocol->get<std::int64_t>() != kProtocolMajor) {
        // `got`: the member when it is a scalar, null when absent or structured (common.schema.json).
        json got;
        if (protocol != message.end() && !protocol->is_structured())
            got = *protocol;
        return RpcError{.code = codeOf(HostErrorName::ProtocolVersionMismatch),
                        .message = "protocol " + (protocol == message.end() ? std::string("missing") : protocol->dump()) +
                            " is not " + std::to_string(kProtocolMajor),
                        .data = json{{"name", std::string(nameOf(HostErrorName::ProtocolVersionMismatch))},
                             {"path", "/protocol"},
                             {"expected", kProtocolMajor},
                             {"got", std::move(got)}}};
    }

    const auto method = message.find("method");
    if (method == message.end() || !method->is_string())
        return invalidRequest("method must be a string", "/method");

    json params = json::object();
    if (const auto it = message.find("params"); it != message.end()) {
        if (!it->is_object()) // protocol v1 passes every method's params by name
            return invalidRequest("params must be an object", "/params");
        params = std::move(*it);
    }

    return Request{.id = std::move(id), .method = method->get<std::string>(), .params = std::move(params)};
}

std::string responseLine(const nlohmann::json& id, const nlohmann::json& result)
{
    json message = envelope();
    message["id"] = id;
    message["result"] = result;
    return toLine(message);
}

std::string errorLine(const nlohmann::json& id, const RpcError& error)
{
    json object{{"code", error.code}, {"message", error.message}};
    // A reserved code may carry no data (e.g. a parse error, whose request has no path to name).
    if (!error.data.is_null() && !(error.data.is_object() && error.data.empty()))
        object["data"] = error.data;

    json message = envelope();
    message["id"] = id;
    message["error"] = std::move(object);
    return toLine(message);
}

std::string notificationLine(std::string_view method, const nlohmann::json& params)
{
    json message = envelope();
    message["method"] = std::string(method);
    message["params"] = params;
    return toLine(message);
}

} // namespace Krate::DemoHost
