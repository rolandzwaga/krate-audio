// Krate Demo host: preset.load (plan §3.18; FR-062, SC-012). Refusal order and preset_refused reasons: a path not
// ending .vstpreset (case-insensitive) -> not_vstpreset; FileStream::open(path, "rb") (vstpresetfile.h:216) null ->
// missing when GetFileAttributesW says absent, else unreadable; PresetFile::readChunkList (:118) false -> load_failed;
// getClassID (:109) not the loaded class -> foreign_class; then loadPreset's state steps (vstpresetfile.cpp:142-153)
// through PluginComponentCalls / PluginUiCalls (preset_loader.cpp says why), a refused one -> load_failed. Nothing is
// written; no preset save path exists. Thread: UI.
#pragma once

#include "errors.h"

#include <nlohmann/json.hpp>

#include <filesystem>

namespace Krate::DemoHost {

class PluginSession;

// The result is preset.load's ({loaded: true}).
[[nodiscard]] Outcome<nlohmann::json> loadPresetFile(PluginSession& session, const std::filesystem::path& path);

} // namespace Krate::DemoHost
