#pragma once

// ==============================================================================
// ScopedSettingsDirRedirect - point getAppSettingsDirectory at a temp directory
// ==============================================================================
// Krate::Plugins::Platform::getAppSettingsDirectory (plugins/shared/src/platform/preset_paths.cpp) reads one
// environment variable per OS. A test that reads or writes a per-plugin settings file (update_state.json,
// ui_state.json) declares one of these first, so it never touches the user's real settings. The destructor restores
// the variable and removes the temp directory.
// ==============================================================================

#include <cstdlib>
#include <filesystem>
#include <optional>
#include <random>
#include <string>
#include <system_error>

namespace Krate::TestSupport {

#ifdef _WIN32
inline constexpr const char* kSettingsEnvVar = "APPDATA";          // preset_paths.cpp: getAppSettingsDirectory, _WIN32
#elif defined(__APPLE__)
inline constexpr const char* kSettingsEnvVar = "HOME";             // preset_paths.cpp: getAppSettingsDirectory, __APPLE__
#else
inline constexpr const char* kSettingsEnvVar = "XDG_CONFIG_HOME";  // preset_paths.cpp: getAppSettingsDirectory, Linux
#endif

[[nodiscard]] inline std::optional<std::string> readEnv(const char* name) {
#ifdef _MSC_VER
    // getenv_s instead of std::getenv avoids C4996.
    std::size_t len = 0;
    if (getenv_s(&len, nullptr, 0, name) != 0 || len == 0u) {
        return std::nullopt;
    }
    std::string value(len, '\0');
    if (getenv_s(&len, value.data(), value.size(), name) != 0 || len == 0u) {
        return std::nullopt;
    }
    value.resize(len - 1u);  // len counts the terminating null
    return value;
#else
    const char* v = std::getenv(name);
    if (v == nullptr) {
        return std::nullopt;
    }
    return std::string(v);
#endif
}

inline void writeEnv(const char* name, const std::optional<std::string>& value) {
#ifdef _WIN32
    // An empty value removes the variable.
    _putenv_s(name, value ? value->c_str() : "");
#else
    if (value) {
        setenv(name, value->c_str(), 1);
    } else {
        unsetenv(name);
    }
#endif
}

/// Redirects the settings root that getAppSettingsDirectory reads to a fresh temp directory for its lifetime.
class ScopedSettingsDirRedirect {
public:
    ScopedSettingsDirRedirect() {
        std::random_device rd;
        constexpr const char* kHex = "0123456789abcdef";
        std::string suffix;
        for (int i = 0; i < 16; ++i) {
            suffix += kHex[rd() & 0xFu];
        }
        root_ = std::filesystem::temp_directory_path() / ("krate-settings-test-" + suffix);
        std::filesystem::create_directories(root_);
        previous_ = readEnv(kSettingsEnvVar);
        writeEnv(kSettingsEnvVar, root_.string());
    }

    // Declare it before every object in its scope that reads or writes settings from another thread (an
    // UpdateChecker), so their destructors join before the restore.
    ~ScopedSettingsDirRedirect() {
        writeEnv(kSettingsEnvVar, previous_);
        std::error_code ec;
        std::filesystem::remove_all(root_, ec);
    }

    ScopedSettingsDirRedirect(const ScopedSettingsDirRedirect&) = delete;
    ScopedSettingsDirRedirect& operator=(const ScopedSettingsDirRedirect&) = delete;
    ScopedSettingsDirRedirect(ScopedSettingsDirRedirect&&) = delete;
    ScopedSettingsDirRedirect& operator=(ScopedSettingsDirRedirect&&) = delete;

    [[nodiscard]] const std::filesystem::path& root() const { return root_; }

private:
    std::filesystem::path root_;
    std::optional<std::string> previous_;
};

}  // namespace Krate::TestSupport
