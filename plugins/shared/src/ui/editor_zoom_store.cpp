// ==============================================================================
// Editor zoom store - ui_state.json per plugin (specs/ui-zoom/plan.md section 3.2)
// ==============================================================================

#include "ui/editor_zoom.h"

#include "platform/preset_paths.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>

namespace Krate::Plugins {

namespace {

constexpr const char* kUiStateFile = "ui_state.json";
constexpr const char* kZoomPercentKey = "zoom_percent";

// UI thread only, like every caller (editor zoom controls, KrateVST3Editor).
bool& inMemoryMode() {
    // editor-window-ok: test mode only; the zoom is per computer
    static bool on = false;
    return on;
}

std::map<std::string, int>& inMemorySteps() {
    // editor-window-ok: test mode only; the zoom is per computer
    static std::map<std::string, int> steps;
    return steps;
}

std::filesystem::path uiStatePath(const std::string& pluginName) {
    const auto dir = Platform::getAppSettingsDirectory(pluginName);
    if (dir.empty())
        return {};
    return dir / kUiStateFile;
}

/// The file's JSON object, or an empty object when the file is missing, unreadable or not an object.
nlohmann::json readUiState(const std::filesystem::path& path) {
    std::ifstream file(path);
    if (!file.is_open())
        return nlohmann::json::object();
    try {
        auto json = nlohmann::json::parse(file);
        return json.is_object() ? json : nlohmann::json::object();
    } catch (...) {
        return nlohmann::json::object();
    }
}

int clampStep(int step) {
    return std::clamp(step, 0, kEditorZoomStepCount - 1);
}

}  // namespace

int loadEditorZoomStep(const std::string& pluginName) {
    if (inMemoryMode()) {
        const auto& steps = inMemorySteps();
        const auto it = steps.find(pluginName);
        return it == steps.end() ? 0 : it->second;
    }
    const auto path = uiStatePath(pluginName);
    if (path.empty())
        return 0;
    const auto json = readUiState(path);
    const auto it = json.find(kZoomPercentKey);
    if (it == json.end() || !it->is_number_integer())
        return 0;
    return nearestEditorZoomStep(static_cast<double>(it->get<long long>()) / 100.0);
}

void saveEditorZoomStep(const std::string& pluginName, int step) {
    step = clampStep(step);
    if (inMemoryMode()) {
        inMemorySteps()[pluginName] = step;
        return;
    }
    const auto path = uiStatePath(pluginName);
    if (path.empty())
        return;
    Platform::ensureDirectoryExists(path.parent_path());
    auto json = readUiState(path);
    json[kZoomPercentKey] = static_cast<int>(kEditorZoomSteps[static_cast<std::size_t>(step)] * 100.0 + 0.5);
    std::ofstream file(path);
    if (file.is_open())
        file << json.dump(2);
}

void useInMemoryEditorZoomStoreForTest(bool on) {
    inMemoryMode() = on;
    inMemorySteps().clear();
}

}  // namespace Krate::Plugins
