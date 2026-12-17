// Krate Demo host: the settings-directory marker check and SHA-256 (plan §3.9, PD16; FR-148, FR-083).
// APPDATA and USERPROFILE are accepted only when each is a directory whose base name starts kSessionDirPrefix, lies
// directly under one of the process's temp roots and holds a marker (kSessionMarkerName) that passes the session-marker
// v1 contract (schemaVersion 1; createdEpochSeconds and adapterPid non-negative integers; no other key). Both sides are
// resolved by one function, resolvePath; the comparison is CompareStringOrdinal(..., TRUE).
#pragma once

#include "errors.h"

#include <cstddef>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Krate::DemoHost {

inline constexpr std::wstring_view kSessionDirPrefix = L"krate-demo-session-";
inline constexpr std::wstring_view kSessionMarkerName = L".krate-demo-session";

// GetFullPathNameW, then CreateFileW(FILE_FLAG_BACKUP_SEMANTICS) + GetFinalPathNameByHandleW(FILE_NAME_NORMALIZED)
// on the deepest existing ancestor (long names, junctions followed; the missing components below it appended as given),
// then the \\?\ and \\?\UNC\ prefixes stripped. A relative path, or one with no existing ancestor, fails
// (invalid_configuration). checkModulePath (plan §3.8) resolves through it too.
[[nodiscard]] Outcome<std::wstring> resolvePath(std::wstring_view path);
// resolvePath(GetTempPathW()), resolvePath(%TEMP%), resolvePath(%TMP%), each when set and existing.
[[nodiscard]] std::vector<std::wstring> tempRootsFromEnvironment();
// PD16, the testable core (session_env_test.cpp drives it without touching the process environment).
[[nodiscard]] Outcome<void> checkSessionDirectories(std::wstring_view appData, std::wstring_view userProfile,
                                                    std::span<const std::wstring> tempRoots);
// Reads APPDATA, USERPROFILE and the temp roots, then the above.
[[nodiscard]] Outcome<void> checkSessionDirectories();
// The session-marker v1 fields, checked by hand.
[[nodiscard]] Outcome<void> checkSessionMarker(const std::filesystem::path& markerFile);
// Lower-case hex SHA-256 through BCryptHash(BCRYPT_SHA256_ALG_HANDLE).
[[nodiscard]] std::string sha256Hex(std::span<const std::byte> bytes);

} // namespace Krate::DemoHost
