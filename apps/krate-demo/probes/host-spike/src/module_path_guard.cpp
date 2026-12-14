#if defined(_WIN32)

#include "module_path_guard.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <array>
#include <string_view>
#include <utility>

// Plan §3.2.4, FR-011, SC-005. Docs (read 2026-12-13):
//   GetFullPathNameW         https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-getfullpathnamew
//   CreateFileW              https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-createfilew
//   GetFinalPathNameByHandleW https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-getfinalpathnamebyhandlew
//   CompareStringOrdinal     https://learn.microsoft.com/en-us/windows/win32/api/stringapiset/nf-stringapiset-comparestringordinal
//   GetEnvironmentVariableW  https://learn.microsoft.com/en-us/windows/win32/api/processenv/nf-processenv-getenvironmentvariablew
//   "\\?\" and "\\?\UNC\"    https://learn.microsoft.com/en-us/windows/win32/fileio/naming-a-file

namespace KrateDemo::Probe {
namespace {

// Drops trailing backslashes, except the one of a drive root ("C:\").
std::wstring trimTrailingSeparators(std::wstring path)
{
    while (path.size() > 1 && path.back() == L'\\' && !(path.size() == 3 && path[1] == L':'))
        path.pop_back();
    return path;
}

// Absolute, "." and ".." collapsed; follows no link and does not check that the path exists (GetFullPathNameW).
// Called with a zero-length buffer first: that returns the size including the terminating null; success returns the
// length without it.
std::wstring lexicalPath(const std::wstring& path)
{
    const DWORD needed = GetFullPathNameW(path.c_str(), 0, nullptr, nullptr);
    if (needed == 0)
        return trimTrailingSeparators(path);
    std::wstring out(needed, L'\0');
    const DWORD written = GetFullPathNameW(path.c_str(), needed, out.data(), nullptr);
    if (written == 0 || written >= needed)
        return trimTrailingSeparators(path);
    out.resize(written);
    return trimTrailingSeparators(std::move(out));
}

// VOLUME_NAME_DOS returns the "\\?\" syntax; a UNC path comes back as "\\?\UNC\server\share\...".
std::wstring stripExtendedPrefix(const std::wstring& path)
{
    constexpr std::wstring_view kUnc = LR"(\\?\UNC\)";
    constexpr std::wstring_view kLocal = LR"(\\?\)";
    const std::wstring_view view(path);
    if (view.substr(0, kUnc.size()) == kUnc)
        return LR"(\\)" + std::wstring(view.substr(kUnc.size()));
    if (view.substr(0, kLocal.size()) == kLocal)
        return std::wstring(view.substr(kLocal.size()));
    return path;
}

// Ordinal, case-insensitive (bIgnoreCase = TRUE). CompareStringOrdinal returns 0 on failure, never CSTR_EQUAL.
bool equalsIgnoreCase(std::wstring_view a, std::wstring_view b)
{
    return CompareStringOrdinal(a.data(), static_cast<int>(a.size()), b.data(), static_cast<int>(b.size()), TRUE) ==
           CSTR_EQUAL;
}

// The root itself, or the root followed by "\": "...\VST3Other" is not under "...\VST3".
bool isSameOrUnder(const std::wstring& path, const std::wstring& root)
{
    if (root.empty())
        return false;
    if (equalsIgnoreCase(path, root))
        return true;
    const bool rootEndsWithSeparator = root.back() == L'\\'; // a drive root, "C:\"
    if (path.size() <= root.size())
        return false;
    if (!rootEndsWithSeparator && path[root.size()] != L'\\')
        return false;
    return equalsIgnoreCase(std::wstring_view(path).substr(0, root.size()), root);
}

// nullopt: unset or empty.
std::optional<std::wstring> readEnvironment(const wchar_t* name)
{
    const DWORD needed = GetEnvironmentVariableW(name, nullptr, 0); // size including the terminating null
    if (needed <= 1)
        return std::nullopt;
    std::wstring value(needed, L'\0');
    const DWORD written = GetEnvironmentVariableW(name, value.data(), needed);
    if (written == 0 || written >= needed)
        return std::nullopt;
    value.resize(written);
    return value;
}

} // namespace

std::optional<std::wstring> resolveFinalPath(const std::wstring& path)
{
    const std::wstring full = lexicalPath(path);
    // Access 0 queries metadata only; FILE_FLAG_BACKUP_SEMANTICS is required to open a directory (a .vst3 bundle is
    // one); without FILE_FLAG_OPEN_REPARSE_POINT a symbolic link opens its target.
    const HANDLE handle = CreateFileW(full.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                      OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
        return std::nullopt;
    constexpr DWORD kFlags = FILE_NAME_NORMALIZED | VOLUME_NAME_DOS;
    std::wstring out;
    // A too-small buffer returns the size including the terminating null; success returns the length without it.
    const DWORD needed = GetFinalPathNameByHandleW(handle, nullptr, 0, kFlags);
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

std::vector<std::wstring> systemVst3Roots(std::vector<std::string>& skippedVars)
{
    // FR-011: the variable and the folder under it. The narrow name is what skippedVars reports.
    static constexpr std::array<std::pair<const char*, const wchar_t*>, 3> kRoots = {{
        {"LOCALAPPDATA", LR"(\Programs\Common\VST3)"}, // cmake/KratePlugin.cmake:374
        {"CommonProgramFiles", LR"(\VST3)"},
        {"CommonProgramFiles(x86)", LR"(\VST3)"},
    }};
    std::vector<std::wstring> roots;
    for (const auto& [name, suffix] : kRoots) {
        const std::string narrow(name);
        const std::wstring wideName(narrow.begin(), narrow.end()); // the names are ASCII
        const auto value = readEnvironment(wideName.c_str());
        if (!value) {
            skippedVars.push_back(narrow);
            continue;
        }
        std::wstring base = *value;
        while (!base.empty() && (base.back() == L'\\' || base.back() == L'/'))
            base.pop_back();
        base += suffix;
        // A root that does not exist keeps its lexical form: nothing can resolve to a path under it.
        roots.push_back(resolveFinalPath(base).value_or(lexicalPath(base)));
    }
    return roots;
}

PathVerdict checkModulePath(const std::wstring& path)
{
    PathVerdict verdict;
    if (auto finalPath = resolveFinalPath(path)) {
        verdict.resolved = std::move(*finalPath);
    } else {
        verdict.resolved = lexicalPath(path); // plan R4
        verdict.lexical = true;
    }
    std::vector<std::string> skipped; // the caller logs them through its own systemVst3Roots call
    for (const std::wstring& root : systemVst3Roots(skipped)) {
        if (isSameOrUnder(verdict.resolved, root)) {
            verdict.refused = true;
            verdict.matchedRoot = root;
            break;
        }
    }
    return verdict;
}

} // namespace KrateDemo::Probe

#endif // defined(_WIN32)
