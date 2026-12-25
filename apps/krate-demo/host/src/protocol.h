// Krate Demo host: line framing and the method table of protocol v1 (plan §3.4, §3.5, PD3; FR-080 to FR-089).
// Every emitted object holds "jsonrpc": "2.0" and "protocol": 1. Lines are '\n'-terminated UTF-8; a trailing '\r' is
// dropped; the maximum line length is 64 MiB (longer is a framing error).
#pragma once

#include "errors.h"

#include <nlohmann/json.hpp>

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <variant>

namespace Krate::DemoHost {

inline constexpr int kProtocolMajor = 1;
inline constexpr std::size_t kMaxLineBytes = std::size_t{64} * 1024 * 1024;

enum class On : std::uint8_t { Ipc, Ui };

struct MethodSpec {
    std::string_view name;
    On thread;        // where the request's handler (its first step, for the continuations) runs
    bool needsPlugin; // refused no_plugin_loaded without a loaded plugin
};

[[nodiscard]] std::span<const MethodSpec> methodTable() noexcept; // PD3's 26 in order, then phase 12's 8

struct Request {
    nlohmann::json id;
    std::string method;
    nlohmann::json params;
};

// Checks the JSON (-32700), the envelope (-32600: `jsonrpc` missing or not "2.0", `id` of a wrong type) and the
// protocol major (-32001, data.expected = 1, data.got). A client notification (no `id`) is a Request with a null id.
[[nodiscard]] std::variant<Request, RpcError> parseRequestLine(std::string_view line);
[[nodiscard]] std::string responseLine(const nlohmann::json& id, const nlohmann::json& result);
[[nodiscard]] std::string errorLine(const nlohmann::json& id, const RpcError& error);
[[nodiscard]] std::string notificationLine(std::string_view method, const nlohmann::json& params);

} // namespace Krate::DemoHost
