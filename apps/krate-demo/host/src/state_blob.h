// Krate Demo host: component and controller state (plan §3.18; FR-063 to FR-066, FR-144, DS4). Read and written
// through Steinberg::MemoryStream and the PluginComponentCalls / PluginUiCalls wrappers. state.capture runs any time
// (FR-144); state.apply / state.reset are refused processing_active while a run processes (FR-066) and close and reopen
// the editor around PluginSession::recreate (HostMethods orchestrates). Thread: UI.
#pragma once

#include "errors.h"

#include <nlohmann/json.hpp>

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Krate::DemoHost {

class PluginSession;

struct StateBlobs {
    std::vector<std::byte> component;
    std::vector<std::byte> controller;
};

// IComponent::getState and IEditController::getState of the loaded plugin. Each call is accepted as PresetFile accepts
// it (kResultOk or kNotImplemented, vstpresetfile.cpp:53-56); kNotImplemented gives an empty blob.
[[nodiscard]] Outcome<StateBlobs> captureState(PluginSession& session);
// component setState, controller setComponentState (the same component bytes), controller setState (in that order) on
// the loaded plugin; a refusal is `unsupported` at /params/component or /params/controller.
[[nodiscard]] Outcome<void> applyState(PluginSession& session, const StateBlobs& blobs);
// {base64, sha256, bytes} of one blob (plan §3.5 state.capture).
[[nodiscard]] nlohmann::json blobJson(std::span<const std::byte> blob);
[[nodiscard]] std::string base64Encode(std::span<const std::byte> bytes);
[[nodiscard]] std::optional<std::vector<std::byte>> base64Decode(std::string_view text); // nullopt = not base64

} // namespace Krate::DemoHost
