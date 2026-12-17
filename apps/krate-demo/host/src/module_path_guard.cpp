// Krate Demo host: the system VST3 folder guard (plan §3.8; FR-002, SC-002). The spike's guard
// (apps/krate-demo/probes/host-spike/src/module_path_guard.cpp) is the model, read and not compiled in; the resolution
// is session_env's resolvePath, so both checks resolve paths one way (PD16).
// Docs (read 2026-12-17):
//   CompareStringOrdinal    https://learn.microsoft.com/en-us/windows/win32/api/stringapiset/nf-stringapiset-comparestringordinal
//   LCMapStringEx           https://learn.microsoft.com/en-us/windows/win32/api/winnls/nf-winnls-lcmapstringex
//   GetEnvironmentVariableW https://learn.microsoft.com/en-us/windows/win32/api/processenv/nf-processenv-getenvironmentvariablew
#include "module_path_guard.h"

#include "session_env.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <array>
#include <filesystem>
#include <optional>
#include <utility>

namespace Krate::DemoHost {
namespace {

// plugin.load's `path` (plan §3.3: data.path is a JSON pointer into the request).
constexpr std::string_view kRequestPathPointer = "/params/path";

std::string toUtf8(std::wstring_view text)
{
    if (text.empty())
        return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr,
                                         nullptr);
    if (size <= 0)
        return {};
    std::string out(static_cast<std::size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), size, nullptr, nullptr);
    return out;
}

HostError refused(std::string message, std::string root)
{
    return HostError{.name = HostErrorName::ModulePathRefused, .message = std::move(message),
                     .path = std::string(kRequestPathPointer), .data = nlohmann::json{{"root", std::move(root)}}};
}

// The message of a failed Outcome (empty when none is set).
std::string messageOf(const std::optional<HostError>& error)
{
    return error ? error->message : std::string{};
}

// Unset or empty: nullopt.
std::optional<std::wstring> readEnvironment(const wchar_t* name)
{
    const DWORD needed = GetEnvironmentVariableW(name, nullptr, 0); // size including the null
    if (needed <= 1)
        return std::nullopt;
    std::wstring value(needed, L'\0');
    const DWORD written = GetEnvironmentVariableW(name, value.data(), needed);
    if (written == 0 || written >= needed)
        return std::nullopt;
    value.resize(written);
    return value;
}

// Invariant-locale lower case; the input unchanged when the mapping fails.
std::wstring caseFold(const std::wstring& text)
{
    if (text.empty())
        return text;
    std::wstring out(text.size(), L'\0');
    const int written = LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_LOWERCASE, text.c_str(), static_cast<int>(text.size()),
                                      out.data(), static_cast<int>(out.size()), nullptr, nullptr, 0);
    if (written <= 0)
        return text;
    out.resize(static_cast<std::size_t>(written));
    return out;
}

bool equalsIgnoreCase(std::wstring_view a, std::wstring_view b)
{
    // Ordinal, bIgnoreCase = TRUE; 0 on failure, never CSTR_EQUAL.
    return CompareStringOrdinal(a.data(), static_cast<int>(a.size()), b.data(), static_cast<int>(b.size()), TRUE) ==
           CSTR_EQUAL;
}

// The root itself, or under it at a separator boundary: "...\VST3x" is not under "...\VST3".
bool isSameOrUnder(std::wstring_view path, std::wstring_view root)
{
    if (root.empty())
        return false;
    if (equalsIgnoreCase(path, root))
        return true;
    if (path.size() <= root.size())
        return false;
    const bool rootEndsWithSeparator = root.back() == L'\\'; // a drive root, "C:\"
    if (!rootEndsWithSeparator && path[root.size()] != L'\\')
        return false;
    return equalsIgnoreCase(path.substr(0, root.size()), root);
}

} // namespace

Outcome<SystemRoots> systemRootsFromEnvironment()
{
    // FR-002: the variable and the folder under it (cmake/KratePlugin.cmake's per-user and common VST3 folders).
    static constexpr std::array<std::pair<const wchar_t*, std::wstring_view>, 3> kRoots = {{
        {L"LOCALAPPDATA", LR"(\Programs\Common\VST3)"},
        {L"CommonProgramFiles", LR"(\VST3)"},
        {L"CommonProgramFiles(x86)", LR"(\VST3)"},
    }};
    SystemRoots out;
    for (const auto& [name, suffix] : kRoots) {
        const std::string placeholder = "%" + toUtf8(name) + "%" + toUtf8(suffix);
        auto value = readEnvironment(name);
        if (!value) // fails closed: a root that cannot be named cannot be refused
            return Outcome<SystemRoots>::failure(
                refused(toUtf8(name) + " is not set: the system VST3 folder " + placeholder + " cannot be resolved",
                        placeholder));
        std::wstring base = std::move(*value);
        while (!base.empty() && (base.back() == L'\\' || base.back() == L'/'))
            base.pop_back();
        base += suffix;
        auto resolved = resolvePath(base);
        if (!resolved.ok())
            return Outcome<SystemRoots>::failure(
                refused("the system VST3 folder " + placeholder + " (" + toUtf8(base) +
                            ") cannot be resolved: " + messageOf(resolved.error),
                        placeholder));
        out.roots.push_back(caseFold(resolved.take()));
    }
    return Outcome<SystemRoots>::success(std::move(out));
}

Outcome<std::wstring> checkModulePath(std::wstring_view path, const SystemRoots& roots)
{
    const std::wstring given(path);
    // data.root is required on the wire (contracts/host-protocol/common.schema.json error_module_path_refused); a
    // relative path lies under no root, so it names the rule it broke.
    if (given.empty() || !std::filesystem::path(given).is_absolute())
        return Outcome<std::wstring>::failure(
            refused("refused: " + toUtf8(given) + " is not an absolute path", "(relative path)"));

    auto resolved = resolvePath(given);
    if (!resolved.ok())
        return Outcome<std::wstring>::failure(
            refused("refused: " + toUtf8(given) + " does not resolve: " + messageOf(resolved.error), "(unresolved path)"));
    std::wstring finalPath = resolved.take();
    for (const auto& root : roots.roots)
        if (isSameOrUnder(finalPath, root))
            return Outcome<std::wstring>::failure(refused(
                "refused: " + toUtf8(finalPath) + " is under " + toUtf8(root) + " (system VST3 folder)", toUtf8(root)));
    return Outcome<std::wstring>::success(std::move(finalPath));
}

} // namespace Krate::DemoHost
