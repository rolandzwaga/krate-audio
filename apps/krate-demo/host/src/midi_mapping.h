// Krate Demo host: which parameter each MIDI controller moves and which one selects a program
// (specs/krate-demo-phase25 plan §3.1; FR-001, FR-002, FR-005, FR-011, DS5). The mapping is read on the plugin's UI
// thread, through PluginUiCalls only, and published inside the immutable DumpSnapshot (plugin_session.h). The IPC thread
// resolves an upload against that snapshot, so the audio thread sees a parameter point and never a controller number.
#pragma once

#include "pluginterfaces/vst/ivstmidicontrollers.h"

#include <nlohmann/json.hpp>

#include <array>
#include <cstddef>
#include <cstdint>

namespace Krate::DemoHost {

class HostLog;
class PluginUiCalls;
struct DumpSnapshot; // plugin_session.h

inline constexpr std::size_t kMidiChannels = 16;
inline constexpr std::size_t kMidiControllers = Steinberg::Vst::kCountCtrlNumber; // 130: 0..127, kAfterTouch, kPitchBend

struct MidiMapping { // immutable once published; read by the IPC thread
    std::array<std::array<std::int32_t, kMidiControllers>, kMidiChannels> controllerIndex; // dump index, -1 = none
    std::array<std::int32_t, kMidiChannels> programIndex;                                  // dump index, -1 = none
    MidiMapping() noexcept;                                                                // every member -1
};

enum class ControllerKind : std::uint8_t { ControlChange, PitchBend, ChannelPressure };

// UI thread. Asks through `ui` only. Writes at most one log line per left-out ParamID.
[[nodiscard]] MidiMapping readMidiMapping(PluginUiCalls& ui, const DumpSnapshot& dump, HostLog& log);

// Pure (any thread). DS5: branches for the default number, 0 and the largest number; the SDK's function otherwise.
[[nodiscard]] std::int32_t maxNumberOf(ControllerKind kind) noexcept; // 127 or 16383
[[nodiscard]] std::int32_t defaultNumberOf(ControllerKind kind, double defaultNormalized) noexcept;
[[nodiscard]] double normalizedOf(ControllerKind kind, std::int32_t number, double defaultNormalized) noexcept;
[[nodiscard]] double normalizedProgram(std::int32_t program, std::int32_t stepCount) noexcept; // 0 -> 0.0, last -> 1.0

// plugin.listParameters' `midi` member, from the published snapshot.
[[nodiscard]] nlohmann::json midiToJson(const DumpSnapshot& dump);

} // namespace Krate::DemoHost
