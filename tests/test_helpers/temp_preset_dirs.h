#pragma once

// ==============================================================================
// TempPresetDirs - a user and a factory preset folder for one test
// ==============================================================================

#include <filesystem>
#include <random>
#include <sstream>
#include <system_error>

namespace Krate::TestSupport {

/// A unique temporary directory with user/ and factory/ inside, removed on destruction.
class TempPresetDirs {
public:
    TempPresetDirs() {
        std::random_device rd;
        std::ostringstream name;
        name << "krate_preset_dirs_" << std::uniform_int_distribution<>(100000, 999999)(rd);
        root_ = std::filesystem::temp_directory_path() / name.str();
        std::filesystem::create_directories(root_ / "user");
        std::filesystem::create_directories(root_ / "factory");
    }
    ~TempPresetDirs() {
        std::error_code ec;
        std::filesystem::remove_all(root_, ec);
    }
    TempPresetDirs(const TempPresetDirs&) = delete;
    TempPresetDirs& operator=(const TempPresetDirs&) = delete;
    TempPresetDirs(TempPresetDirs&&) = delete;
    TempPresetDirs& operator=(TempPresetDirs&&) = delete;

    [[nodiscard]] std::filesystem::path user() const { return root_ / "user"; }
    [[nodiscard]] std::filesystem::path factory() const { return root_ / "factory"; }

private:
    std::filesystem::path root_;
};

} // namespace Krate::TestSupport
