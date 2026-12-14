// Krate Demo Phase 1 host spike: command-line options (plan §3.2.2). Never shipped.
#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace KrateDemo::Probe {
enum class Mode : uint8_t { Headless, Window };
enum class Transport : uint8_t { Stdio, Socket };
struct SpikeOptions {
    std::wstring modulePath;               // --module (required; FR-005, FR-010)
    std::optional<std::string> classUid;   // --uid (32 hex digits; editorhost.cpp:243-248 form)
    Mode mode = Mode::Headless;            // --mode headless|window
    Transport transport = Transport::Stdio;// --transport stdio|socket
    std::filesystem::path logPath;         // --log <file.jsonl> (required)
    bool stdoutGuard = true;               // --stdout-guard on|off (FR-061)
    int probeVersion = 1;                  // --probe-version (FR-062 test switch; 2 makes replies carry "probe": 2)
    std::wstring windowTitle;              // --title (window mode; default L"KrateDemoProbe-<pid>")
};
[[nodiscard]] std::optional<SpikeOptions> parseOptions(const std::vector<std::string>& args, std::string& error);
}
