// Krate Demo Phase 1 host spike: refuses a module under a system VST3 folder (plan §3.2.4, FR-011). Never shipped.
#pragma once

#include <optional>
#include <string>
#include <vector>

namespace KrateDemo::Probe {

struct PathVerdict {
    bool refused = false;
    std::wstring resolved;
    std::wstring matchedRoot;
    // T010 addition (plan R4): true when the handle path failed and `resolved` is the GetFullPathNameW form; the
    // caller logs it as "resolution": "lexical".
    bool lexical = false;
};
[[nodiscard]] PathVerdict checkModulePath(const std::wstring& path);
// nullopt: the handle path failed (the path does not exist, or cannot be opened; plan R4).
[[nodiscard]] std::optional<std::wstring> resolveFinalPath(const std::wstring& path);

// The three system VST3 roots of FR-011, each resolved like a module path. A root whose environment variable is
// unset is skipped, and the variable's name is appended to skippedVars.
[[nodiscard]] std::vector<std::wstring> systemVst3Roots(std::vector<std::string>& skippedVars);

} // namespace KrateDemo::Probe
