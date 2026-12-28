#if defined(_WIN32)

#include "spike_options.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <charconv>
#include <set>

// Plan §3.2.2. The arguments arrive as UTF-8: the editorhost platform layer converts each wide argument with
// StringConvert::convert (extern/vst3sdk/public.sdk/samples/vst-hosting/editorhost/source/platform/win32/platform.cpp:113-117).

namespace KrateDemo::Probe {
namespace {

// UTF-8 to UTF-16; nullopt on invalid UTF-8 (MB_ERR_INVALID_CHARS).
// https://learn.microsoft.com/en-us/windows/win32/api/stringapiset/nf-stringapiset-multibytetowidechar
std::optional<std::wstring> utf8ToWide(const std::string& text)
{
    if (text.empty())
        return std::wstring{};
    const int length = static_cast<int>(text.size());
    const int needed = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), length, nullptr, 0);
    if (needed <= 0)
        return std::nullopt;
    std::wstring out(static_cast<size_t>(needed), L'\0');
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), length, out.data(), needed) != needed)
        return std::nullopt;
    return out;
}

// 32 hex digits: the length UID::fromString requires (extern/vst3sdk/public.sdk/source/vst/utility/uid.h:207-208),
// which itself checks no digit ("no input validation checks", uid.h:209), so the spike does.
bool isUidText(const std::string& text)
{
    if (text.size() != 32)
        return false;
    for (const char c : text) {
        const bool hex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
        if (!hex)
            return false;
    }
    return true;
}

} // namespace

std::optional<SpikeOptions> parseOptions(const std::vector<std::string>& args, std::string& error)
{
    static const std::set<std::string> kFlags = {"--module", "--uid",           "--mode",          "--transport",
                                                 "--log",    "--stdout-guard", "--probe-version", "--title"};
    SpikeOptions options;
    std::set<std::string> seen;
    for (size_t i = 0; i < args.size(); ++i) {
        const std::string& flag = args[i];
        if (!kFlags.contains(flag)) {
            error = "unknown argument: " + flag;
            return std::nullopt;
        }
        if (!seen.insert(flag).second) {
            error = flag + " given twice";
            return std::nullopt;
        }
        if (i + 1 >= args.size()) {
            error = flag + " needs a value";
            return std::nullopt;
        }
        const std::string& value = args[++i];
        if (flag == "--module" || flag == "--log" || flag == "--title") {
            const auto wide = utf8ToWide(value);
            if (!wide || wide->empty()) {
                error = flag + " needs a non-empty UTF-8 value";
                return std::nullopt;
            }
            if (flag == "--module")
                options.modulePath = *wide;
            else if (flag == "--log")
                options.logPath = std::filesystem::path(*wide);
            else
                options.windowTitle = *wide;
        } else if (flag == "--uid") {
            if (!isUidText(value)) {
                error = "--uid needs 32 hex digits: " + value;
                return std::nullopt;
            }
            options.classUid = value;
        } else if (flag == "--mode") {
            if (value == "headless")
                options.mode = Mode::Headless;
            else if (value == "window")
                options.mode = Mode::Window;
            else {
                error = "--mode needs headless or window: " + value;
                return std::nullopt;
            }
        } else if (flag == "--transport") {
            if (value == "stdio")
                options.transport = Transport::Stdio;
            else if (value == "socket")
                options.transport = Transport::Socket;
            else {
                error = "--transport needs stdio or socket: " + value;
                return std::nullopt;
            }
        } else if (flag == "--stdout-guard") {
            if (value == "on")
                options.stdoutGuard = true;
            else if (value == "off")
                options.stdoutGuard = false;
            else {
                error = "--stdout-guard needs on or off: " + value;
                return std::nullopt;
            }
        } else { // --probe-version
            int version = 0;
            const char* const end = value.data() + value.size();
            const auto [ptr, ec] = std::from_chars(value.data(), end, version);
            if (ec != std::errc{} || ptr != end || version < 1) {
                error = "--probe-version needs a positive integer: " + value;
                return std::nullopt;
            }
            options.probeVersion = version;
        }
    }
    if (options.modulePath.empty()) {
        error = "--module is required";
        return std::nullopt;
    }
    if (options.logPath.empty()) {
        error = "--log is required";
        return std::nullopt;
    }
    if (options.windowTitle.empty())
        options.windowTitle = L"KrateDemoProbe-" + std::to_wstring(GetCurrentProcessId());
    return options;
}

} // namespace KrateDemo::Probe

#endif // defined(_WIN32)
