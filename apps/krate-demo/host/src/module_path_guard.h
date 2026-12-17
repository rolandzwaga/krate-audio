// Krate Demo host: refuses a plugin module inside a system VST3 folder before Module::create (plan §3.8; FR-002,
// SC-002). Resolution: refuse a relative path; GetFullPathNameW; CreateFileW(FILE_FLAG_BACKUP_SEMANTICS) +
// GetFinalPathNameByHandleW(FILE_NAME_NORMALIZED) on the deepest existing ancestor (junctions); strip the \\?\ and
// \\?\UNC\ prefixes; CompareStringOrdinal(..., TRUE) prefix test at a separator boundary against each resolved root.
// Thread: UI (inside plugin.load).
#pragma once

#include "errors.h"

#include <string>
#include <string_view>
#include <vector>

namespace Krate::DemoHost {

struct SystemRoots {
    std::vector<std::wstring> roots; // resolved, case-folded, no \\?\ prefix
};

// LOCALAPPDATA\Programs\Common\VST3, CommonProgramFiles\VST3, CommonProgramFiles(x86)\VST3; a missing variable
// fails closed.
[[nodiscard]] Outcome<SystemRoots> systemRootsFromEnvironment();

// The resolved path when allowed; module_path_refused (data.root = the root it lies under) when not, invalid
// relative paths included.
[[nodiscard]] Outcome<std::wstring> checkModulePath(std::wstring_view path, const SystemRoots& roots);

} // namespace Krate::DemoHost
