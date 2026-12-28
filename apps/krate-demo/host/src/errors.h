// Krate Demo host: error names, codes and the Outcome type (plan §3.3; FR-084). No exception crosses a module boundary:
// a fallible call returns Outcome<T>. Every host error answers with `data.name` and `data.path` (a JSON pointer into
// the request, e.g. `/params/entries/3/value`) plus the extras of plan §3.3's table in `data`.
#pragma once

#include <nlohmann/json.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Krate::DemoHost {

// The 20 FR-084 names, codes -32001 to -32020 in this order (plan §3.3's table), the two presentation names of
// specs/krate-demo-phase12 (FR-010), codes -32021 and -32022, controller_not_mapped of specs/krate-demo-phase25
// (FR-005), code -32023, then InvalidParams: the JSON-RPC
// reserved -32602 (a missing `transition`, SC-005; an unknown `kind`; a malformed field), which a validator such as
// validateUpload returns through the same Outcome. Its error answers `data` = {path} only, no `name` (plan §4: `data`
// of a reserved code is `{path}` closed).
enum class HostErrorName : std::uint8_t {
    ProtocolVersionMismatch, // -32001 (data.expected, data.got)
    ModulePathRefused,       // -32002 (data.root)
    ModuleLoadFailed,        // -32003 (data.reason)
    ClassNotFound,           // -32004
    NoPluginLoaded,          // -32005
    PluginAlreadyLoaded,     // -32006
    UnknownParameter,        // -32007 (data.id)
    ValueOutOfRange,         // -32008
    ParameterReadOnly,       // -32009
    RampNotAutomatable,      // -32010 (data.transition)
    UnsupportedEventType,    // -32011
    NoEventBus,              // -32012
    ScheduleInPast,          // -32013 (data.index, data.sample, data.loopSample)
    BlockCapacityExceeded,   // -32014 (data.index, data.limit; data.uploadId from process.configure)
    NotProcessing,           // -32015 (reserved; no host method answers it)
    ProcessingActive,        // -32016
    PresetRefused,           // -32017 (data.reason: missing, unreadable, foreign_class, not_vstpreset, load_failed)
    EditorUnavailable,       // -32018
    Unsupported,             // -32019
    InvalidConfiguration,    // -32020
    PresentationNotSupported,    // -32021 (the plugin has no Presentation API of major 1)
    PresentationTransportFailed, // -32022 (no valid contract document came back, or the instance is gone)
    ControllerNotMapped,     // -32023 (data.kind, data.controller for controlChange, data.channel)
    InvalidParams,           // -32602 (JSON-RPC reserved; data = {path})
};

// JSON-RPC reserved codes (https://www.jsonrpc.org/specification).
inline constexpr int kRpcParseError = -32700;     // and a framing error (plan §3.3)
inline constexpr int kRpcInvalidRequest = -32600; // missing `jsonrpc`, `id` of a wrong type
inline constexpr int kRpcMethodNotFound = -32601;
inline constexpr int kRpcInvalidParams = -32602;
inline constexpr int kRpcInternalError = -32603;

struct HostError {
    HostErrorName name;
    std::string message;
    std::string path;                                    // JSON pointer into the request
    nlohmann::json data = nlohmann::json::object();      // the table's extras (not name / path)
};

struct RpcError {      // the wire error object; reserved codes too
    int code;
    std::string message;
    nlohmann::json data;
};

template <class T>
struct Outcome {
    std::optional<T> value;
    std::optional<HostError> error;

    [[nodiscard]] bool ok() const noexcept { return value.has_value() && !error.has_value(); }
    [[nodiscard]] T take() { return std::move(*value); } // only when ok()

    [[nodiscard]] static Outcome success(T v)
    {
        Outcome out;
        out.value.emplace(std::move(v));
        return out;
    }
    [[nodiscard]] static Outcome failure(HostError e)
    {
        Outcome out;
        out.error.emplace(std::move(e));
        return out;
    }
};

template <>
struct Outcome<void> {
    std::optional<HostError> error;

    [[nodiscard]] bool ok() const noexcept { return !error.has_value(); }

    [[nodiscard]] static Outcome success() { return {}; }
    [[nodiscard]] static Outcome failure(HostError e)
    {
        Outcome out;
        out.error.emplace(std::move(e));
        return out;
    }
};

[[nodiscard]] int codeOf(HostErrorName name) noexcept;              // the table above
[[nodiscard]] std::string_view nameOf(HostErrorName name) noexcept; // "protocol_version_mismatch", ... ("invalid_params")
// The wire error of a HostError: code, message, data = {name, path, ...extras} (InvalidParams: data = {path}).
[[nodiscard]] RpcError toRpcError(const HostError& error);

} // namespace Krate::DemoHost
