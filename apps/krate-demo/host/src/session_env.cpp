// Krate Demo host: the settings-directory marker check and SHA-256 (plan §3.9, PD16; FR-148, FR-083).
// Docs (read 2026-12-17):
//   GetFullPathNameW          https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-getfullpathnamew
//   CreateFileW               https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-createfilew
//   GetFinalPathNameByHandleW https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-getfinalpathnamebyhandlew
//   CompareStringOrdinal      https://learn.microsoft.com/en-us/windows/win32/api/stringapiset/nf-stringapiset-comparestringordinal
//   GetTempPathW              https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-gettemppathw
//   BCryptHash                https://learn.microsoft.com/en-us/windows/win32/api/bcrypt/nf-bcrypt-bcrypthash
//   "\\?\" and "\\?\UNC\"     https://learn.microsoft.com/en-us/windows/win32/fileio/naming-a-file
#include "session_env.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h> // BCryptHash, BCRYPT_SHA256_ALG_HANDLE (Windows 10+, bcrypt.h:1061, :1640 of SDK 10.0.26100.0)

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <optional>
#include <ranges>
#include <utility>

namespace Krate::DemoHost {
namespace {

HostError configurationError(std::string message)
{
    return HostError{.name = HostErrorName::InvalidConfiguration, .message = std::move(message), .path = {},
                     .data = nlohmann::json::object()};
}

// The message of a failed Outcome (empty when none is set).
std::string messageOf(const std::optional<HostError>& error)
{
    return error ? error->message : std::string{};
}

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

bool isDriveRoot(std::wstring_view path)
{
    return path.size() == 3 && path[1] == L':' && path[2] == L'\\';
}

// Drops trailing backslashes, except the one of a drive root ("C:\").
std::wstring trimTrailingSeparators(std::wstring path)
{
    while (path.size() > 1 && path.back() == L'\\' && !isDriveRoot(path))
        path.pop_back();
    return path;
}

// GetFinalPathNameByHandleW with VOLUME_NAME_DOS answers "\\?\C:\..." or "\\?\UNC\server\share\...".
std::wstring stripExtendedPrefix(std::wstring_view path)
{
    constexpr std::wstring_view kUnc = LR"(\\?\UNC\)";
    constexpr std::wstring_view kLocal = LR"(\\?\)";
    if (path.starts_with(kUnc))
        return LR"(\\)" + std::wstring(path.substr(kUnc.size()));
    if (path.starts_with(kLocal))
        return std::wstring(path.substr(kLocal.size()));
    return std::wstring(path);
}

// Absolute, "." and ".." collapsed, '/' as '\'; follows no link (GetFullPathNameW). A zero-length buffer answers the
// size including the null; success answers the length without it.
std::optional<std::wstring> fullPath(const std::wstring& path)
{
    const DWORD needed = GetFullPathNameW(path.c_str(), 0, nullptr, nullptr);
    if (needed == 0)
        return std::nullopt;
    std::wstring out(needed, L'\0');
    const DWORD written = GetFullPathNameW(path.c_str(), needed, out.data(), nullptr);
    if (written == 0 || written >= needed)
        return std::nullopt;
    out.resize(written);
    return trimTrailingSeparators(std::move(out));
}

// The final path of an existing file or directory: long names, junctions and symbolic links followed. Access 0 reads
// metadata only; FILE_FLAG_BACKUP_SEMANTICS opens a directory (a .vst3 bundle is one).
std::optional<std::wstring> finalPathOfExisting(const std::wstring& path)
{
    HANDLE handle = CreateFileW(path.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                      OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
        return std::nullopt;
    constexpr DWORD kFlags = FILE_NAME_NORMALIZED | VOLUME_NAME_DOS;
    std::wstring out;
    const DWORD needed = GetFinalPathNameByHandleW(handle, nullptr, 0, kFlags); // size including the null
    if (needed != 0) {
        out.assign(needed, L'\0');
        const DWORD written = GetFinalPathNameByHandleW(handle, out.data(), needed, kFlags);
        if (written == 0 || written >= needed)
            out.clear();
        else
            out.resize(written);
    }
    CloseHandle(handle);
    if (out.empty())
        return std::nullopt;
    return trimTrailingSeparators(stripExtendedPrefix(out));
}

bool equalsIgnoreCase(std::wstring_view a, std::wstring_view b)
{
    // Ordinal, bIgnoreCase = TRUE; 0 on failure, never CSTR_EQUAL.
    return CompareStringOrdinal(a.data(), static_cast<int>(a.size()), b.data(), static_cast<int>(b.size()), TRUE) ==
           CSTR_EQUAL;
}

bool isDirectory(const std::wstring& path)
{
    const DWORD attributes = GetFileAttributesW(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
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

// A JSON integer >= 0, or a number with no fractional part (JSON Schema's "integer", draft 2020-12 §6.1.1).
bool isNonNegativeInteger(const nlohmann::json& value)
{
    if (value.is_number_unsigned())
        return true;
    if (value.is_number_integer())
        return value.get<std::int64_t>() >= 0;
    if (value.is_number_float()) {
        const double d = value.get<double>();
        return d >= 0.0 && d <= 9007199254740992.0 && std::floor(d) == d;
    }
    return false;
}

// One side of PD16: `variable` names it in the refusal.
Outcome<void> checkSessionDirectory(std::string_view variable, std::wstring_view candidate,
                                    const std::vector<std::wstring>& resolvedTempRoots)
{
    const std::string name(variable);
    auto resolved = resolvePath(candidate);
    if (!resolved.ok())
        return Outcome<void>::failure(
            configurationError(name + " (" + toUtf8(candidate) + ") does not resolve: " + messageOf(resolved.error)));
    const std::wstring dir = resolved.take();
    if (!isDirectory(dir))
        return Outcome<void>::failure(configurationError(name + " (" + toUtf8(dir) + ") is not a directory"));

    const std::size_t sep = dir.find_last_of(L'\\');
    if (sep == std::wstring::npos || isDriveRoot(dir))
        return Outcome<void>::failure(configurationError(name + " (" + toUtf8(dir) + ") has no parent directory"));
    const std::wstring_view base = std::wstring_view(dir).substr(sep + 1);
    if (base.size() <= kSessionDirPrefix.size() ||
        !equalsIgnoreCase(base.substr(0, kSessionDirPrefix.size()), kSessionDirPrefix))
        return Outcome<void>::failure(configurationError(name + " (" + toUtf8(dir) + ") is not named " +
                                                         toUtf8(kSessionDirPrefix) + "*"));

    std::wstring parent = dir.substr(0, sep);
    if (parent.size() == 2 && parent[1] == L':')
        parent += L'\\';
    if (std::none_of(resolvedTempRoots.begin(), resolvedTempRoots.end(),
                     [&](const std::wstring& root) { return equalsIgnoreCase(parent, root); }))
        return Outcome<void>::failure(
            configurationError(name + " (" + toUtf8(dir) + ") does not lie directly under a temp root"));

    auto marker = checkSessionMarker(std::filesystem::path(dir) / kSessionMarkerName);
    if (!marker.ok())
        return Outcome<void>::failure(
            configurationError(name + " (" + toUtf8(dir) + ") carries no valid session marker: " +
                               messageOf(marker.error)));
    return Outcome<void>::success();
}

} // namespace

Outcome<std::wstring> resolvePath(std::wstring_view path)
{
    const std::wstring given(path);
    if (given.empty() || !std::filesystem::path(given).is_absolute())
        return Outcome<std::wstring>::failure(configurationError("not an absolute path: " + toUtf8(given)));
    auto full = fullPath(given);
    if (!full)
        return Outcome<std::wstring>::failure(configurationError("GetFullPathNameW failed: " + toUtf8(given)));

    // The deepest existing ancestor is resolved (junctions, long names); the components below it are appended as
    // GetFullPathNameW left them, since nothing below a missing directory can be a link.
    std::wstring current = std::move(*full);
    std::vector<std::wstring> missing; // innermost first
    for (;;) {
        if (auto finalPath = finalPathOfExisting(current)) {
            std::wstring out = std::move(*finalPath);
            for (const auto& part : std::views::reverse(missing)) {
                if (out.back() != L'\\')
                    out += L'\\';
                out += part;
            }
            return Outcome<std::wstring>::success(std::move(out));
        }
        const std::size_t sep = current.find_last_of(L'\\');
        if (sep == std::wstring::npos || sep == 0 || isDriveRoot(current))
            return Outcome<std::wstring>::failure(configurationError("no existing ancestor: " + toUtf8(given)));
        missing.push_back(current.substr(sep + 1));
        std::wstring parent = current.substr(0, sep);
        if (parent.size() == 2 && parent[1] == L':')
            parent += L'\\';
        current = std::move(parent);
    }
}

std::vector<std::wstring> tempRootsFromEnvironment()
{
    std::vector<std::wstring> candidates;
    // GetTempPathW: a zero-length buffer answers the size including the null; success, the length without it (the
    // path ends with a backslash). MAX_PATH + 1 is the documented maximum.
    std::array<wchar_t, MAX_PATH + 1> buffer{};
    const DWORD written = GetTempPathW(static_cast<DWORD>(buffer.size()), buffer.data());
    if (written != 0 && written < buffer.size())
        candidates.emplace_back(buffer.data(), written);
    for (const wchar_t* name : {L"TEMP", L"TMP"})
        if (auto value = readEnvironment(name))
            candidates.push_back(std::move(*value));

    std::vector<std::wstring> roots;
    for (const auto& candidate : candidates) {
        if (!isDirectory(candidate))
            continue;
        if (auto resolved = resolvePath(candidate); resolved.ok())
            roots.push_back(resolved.take());
    }
    return roots;
}

Outcome<void> checkSessionDirectories(std::wstring_view appData, std::wstring_view userProfile,
                                      std::span<const std::wstring> tempRoots)
{
    std::vector<std::wstring> resolvedRoots;
    for (const auto& root : tempRoots)
        if (auto resolved = resolvePath(root); resolved.ok())
            resolvedRoots.push_back(resolved.take());

    if (auto app = checkSessionDirectory("APPDATA", appData, resolvedRoots); !app.ok())
        return app;
    return checkSessionDirectory("USERPROFILE", userProfile, resolvedRoots);
}

Outcome<void> checkSessionDirectories()
{
    const auto appData = readEnvironment(L"APPDATA");
    if (!appData)
        return Outcome<void>::failure(configurationError("APPDATA is not set"));
    const auto userProfile = readEnvironment(L"USERPROFILE");
    if (!userProfile)
        return Outcome<void>::failure(configurationError("USERPROFILE is not set"));
    const auto tempRoots = tempRootsFromEnvironment();
    return checkSessionDirectories(*appData, *userProfile, tempRoots);
}

Outcome<void> checkSessionMarker(const std::filesystem::path& markerFile)
{
    std::ifstream in(markerFile, std::ios::binary);
    if (!in)
        return Outcome<void>::failure(configurationError("cannot read " + toUtf8(markerFile.wstring())));
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};

    // apps/krate-demo/contracts/host-session/session-marker.schema.json, field by field: a closed object with
    // schemaVersion const 1 and createdEpochSeconds, adapterPid integers >= 0, all three required.
    const auto marker = nlohmann::json::parse(text, nullptr, /*allow_exceptions=*/false);
    if (marker.is_discarded() || !marker.is_object())
        return Outcome<void>::failure(configurationError("the marker is not a JSON object"));
    for (const auto& item : marker.items()) {
        const std::string& key = item.key();
        if (key != "schemaVersion" && key != "createdEpochSeconds" && key != "adapterPid")
            return Outcome<void>::failure(configurationError("the marker has an unknown key: " + key));
    }
    // A number equal to 1 (json's == compares integer and float numbers by value; true is not a number).
    const auto version = marker.find("schemaVersion");
    if (version == marker.end() || !version->is_number() || *version != 1)
        return Outcome<void>::failure(configurationError("the marker's schemaVersion is not 1"));
    for (const char* field : {"createdEpochSeconds", "adapterPid"}) {
        const auto it = marker.find(field);
        if (it == marker.end() || !isNonNegativeInteger(*it))
            return Outcome<void>::failure(
                configurationError(std::string("the marker's ") + field + " is missing or not an integer >= 0"));
    }
    return Outcome<void>::success();
}

std::string sha256Hex(std::span<const std::byte> bytes)
{
    // One call over the whole input (ULONG length): the host hashes its own exe and WAV files, both < 4 GiB.
    if (bytes.size() > ULONG_MAX)
        return {};
    std::array<UCHAR, 32> digest{};
    auto* input = const_cast<UCHAR*>(reinterpret_cast<const UCHAR*>(bytes.data())); // NOLINT(cppcoreguidelines-pro-type-const-cast): BCryptHash's pbInput is non-const but read-only
    const NTSTATUS status = BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, input, static_cast<ULONG>(bytes.size()),
                                       digest.data(), static_cast<ULONG>(digest.size()));
    if (!BCRYPT_SUCCESS(status))
        return {};
    constexpr std::string_view kHex = "0123456789abcdef";
    std::string out;
    out.reserve(digest.size() * 2);
    for (const UCHAR b : digest) {
        out += kHex[b >> 4];
        out += kHex[b & 0x0F];
    }
    return out;
}

} // namespace Krate::DemoHost
