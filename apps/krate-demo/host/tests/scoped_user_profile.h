#pragma once
// Krate Demo host tests: ScopedUserProfile (specs/krate-demo-phase5 plan §6 rules 1 and 2; FR-127; tasks.md T003
// item 6). Sets USERPROFILE to a given directory for its lifetime and restores the previous value in its destructor,
// through readEnv / writeEnv of tests/test_helpers/scoped_settings_dir.h (:29, :51). Paired with that header's
// ScopedSettingsDirRedirect (APPDATA) by every in-process case that loads a product plugin or opens an editor, and,
// like it, declared before every object in its scope that can start a settings thread, so their destructors join
// before the restore. It never creates or removes the directory: the caller owns it.

#include "scoped_settings_dir.h"

#include <filesystem>
#include <optional>
#include <string>

namespace Krate::DemoHost::Test {

class ScopedUserProfile {
public:
    static constexpr const char* kEnvVar = "USERPROFILE";

    explicit ScopedUserProfile(const std::filesystem::path& directory)
        : previous_(Krate::TestSupport::readEnv(kEnvVar))
    {
        Krate::TestSupport::writeEnv(kEnvVar, directory.string());
    }

    ~ScopedUserProfile() { Krate::TestSupport::writeEnv(kEnvVar, previous_); }

    ScopedUserProfile(const ScopedUserProfile&) = delete;
    ScopedUserProfile& operator=(const ScopedUserProfile&) = delete;
    ScopedUserProfile(ScopedUserProfile&&) = delete;
    ScopedUserProfile& operator=(ScopedUserProfile&&) = delete;

private:
    std::optional<std::string> previous_;
};

} // namespace Krate::DemoHost::Test
