// Krate Demo host: the plugin's MIDI mapping (specs/krate-demo-phase25 plan §3.1; FR-001, FR-002, FR-011, DS5).
#include "midi_mapping.h"

#include "host_log.h"
#include "plugin_session.h"
#include "plugin_ui_calls.h"

#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/vsttypes.h"
#include "public.sdk/source/vst/utility/midiconvert.h"

#include <algorithm>
#include <map>
#include <utility>
#include <vector>

namespace Krate::DemoHost {

namespace {

using Steinberg::Vst::ParameterInfo;
using Steinberg::Vst::ParamID;
using Steinberg::Vst::UnitID;

constexpr std::int32_t kEventBus = 0; // the one event input the host activates (plugin_session.cpp)

ControllerKind kindOfController(std::size_t controller) noexcept
{
    if (controller == static_cast<std::size_t>(Steinberg::Vst::kPitchBend))
        return ControllerKind::PitchBend;
    if (controller == static_cast<std::size_t>(Steinberg::Vst::kAfterTouch))
        return ControllerKind::ChannelPressure;
    return ControllerKind::ControlChange;
}

const char* wireName(ControllerKind kind) noexcept
{
    switch (kind) {
    case ControllerKind::PitchBend:
        return "pitchBend";
    case ControllerKind::ChannelPressure:
        return "channelPressure";
    case ControllerKind::ControlChange:
        break;
    }
    return "controlChange";
}

void readControllers(PluginUiCalls& ui, const DumpSnapshot& dump, HostLog& log, MidiMapping& mapping)
{
    std::map<ParamID, const char*> dropped; // one log line per ParamID, whatever the number of channels
    for (std::size_t channel = 0; channel < kMidiChannels; ++channel) {
        for (std::size_t controller = 0; controller < kMidiControllers; ++controller) {
            ParamID id = Steinberg::Vst::kNoParamId;
            if (!ui.getMidiControllerAssignment(kEventBus, static_cast<std::int16_t>(channel),
                                                static_cast<std::int16_t>(controller), id))
                continue;
            const auto found = dump.indexOf.find(id);
            if (found == dump.indexOf.end())
                dropped.emplace(id, "not_in_dump");
            else if ((dump.flags[static_cast<std::size_t>(found->second)] & ParameterInfo::kIsReadOnly) != 0)
                dropped.emplace(id, "read_only");
            else
                mapping.controllerIndex[channel][controller] = found->second;
        }
    }
    for (const auto& [id, reason] : dropped)
        log.line("midi_mapping", {{"id", id}, {"reason", reason}});
}

void readPrograms(PluginUiCalls& ui, const DumpSnapshot& dump, MidiMapping& mapping)
{
    std::vector<std::int32_t> programs; // the usable program parameters, in dump order
    for (std::size_t index = 0; index < dump.flags.size(); ++index) {
        const std::int32_t flags = dump.flags[index];
        if ((flags & ParameterInfo::kIsProgramChange) != 0 && (flags & ParameterInfo::kIsReadOnly) == 0 &&
            dump.stepCounts[index] >= 1)
            programs.push_back(static_cast<std::int32_t>(index));
    }

    bool anyUnit = false;
    for (std::size_t channel = 0; channel < kMidiChannels; ++channel) {
        UnitID unit = Steinberg::Vst::kNoParentUnitId;
        if (!ui.getUnitByBus(kEventBus, static_cast<std::int32_t>(channel), unit))
            continue;
        anyUnit = true;
        const auto found = std::ranges::find_if(programs, [&dump, unit](std::int32_t index) {
            return dump.units[static_cast<std::size_t>(index)] == unit;
        });
        if (found != programs.end())
            mapping.programIndex[channel] = *found;
    }
    // FR-002: only a plugin that names no unit at all, with exactly one such parameter.
    if (!anyUnit && programs.size() == 1)
        mapping.programIndex.fill(programs.front());
}

} // namespace

MidiMapping::MidiMapping() noexcept : controllerIndex{}, programIndex{}
{
    for (auto& channel : controllerIndex)
        channel.fill(-1);
    programIndex.fill(-1);
}

MidiMapping readMidiMapping(PluginUiCalls& ui, const DumpSnapshot& dump, HostLog& log)
{
    MidiMapping mapping;
    if (!dump.hasEventBus)
        return mapping; // FR-001: nothing is asked
    if (ui.hasMidiMapping())
        readControllers(ui, dump, log, mapping);
    readPrograms(ui, dump, mapping);
    return mapping;
}

std::int32_t maxNumberOf(ControllerKind kind) noexcept
{
    return kind == ControllerKind::PitchBend ? 16383 : 127;
}

std::int32_t defaultNumberOf(ControllerKind kind, double defaultNormalized) noexcept
{
    if (kind == ControllerKind::PitchBend)
        return Steinberg::Vst::midi14BitFromNormalized<double>(defaultNormalized);
    return Steinberg::Vst::midi7BitFromNormalized<double>(defaultNormalized);
}

double normalizedOf(ControllerKind kind, std::int32_t number, double defaultNormalized) noexcept
{
    // DS5: these three are exact, so they are branches; the host is built with fast floating point.
    if (number == defaultNumberOf(kind, defaultNormalized))
        return defaultNormalized;
    if (number == 0)
        return 0.0;
    if (number == maxNumberOf(kind))
        return 1.0;
    if (kind == ControllerKind::PitchBend)
        return Steinberg::Vst::midi14BitToNormalized<double>(static_cast<std::uint16_t>(number));
    return Steinberg::Vst::midi7BitToNormalized<double>(static_cast<std::uint8_t>(number));
}

double normalizedProgram(std::int32_t program, std::int32_t stepCount) noexcept
{
    if (program == 0)
        return 0.0;
    if (program == stepCount)
        return 1.0;
    return static_cast<double>(program) / static_cast<double>(stepCount);
}

nlohmann::json midiToJson(const DumpSnapshot& dump)
{
    nlohmann::json controllers = nlohmann::json::array();
    nlohmann::json programs = nlohmann::json::array();
    for (std::size_t channel = 0; channel < kMidiChannels; ++channel) {
        for (std::size_t controller = 0; controller < kMidiControllers; ++controller) {
            const std::int32_t mapped = dump.midi.controllerIndex[channel][controller];
            if (mapped < 0)
                continue;
            const auto index = static_cast<std::size_t>(mapped);
            const ControllerKind kind = kindOfController(controller);
            nlohmann::json entry = {{"kind", wireName(kind)},
                                    {"channel", channel},
                                    {"id", dump.ids[index]},
                                    {"default", defaultNumberOf(kind, dump.defaults[index])}};
            if (kind == ControllerKind::ControlChange)
                entry["controller"] = controller;
            controllers.push_back(std::move(entry));
        }
        if (const std::int32_t mapped = dump.midi.programIndex[channel]; mapped >= 0) {
            const auto index = static_cast<std::size_t>(mapped);
            programs.push_back({{"channel", channel}, {"id", dump.ids[index]}, {"count", dump.stepCounts[index] + 1}});
        }
    }
    return {{"controllers", std::move(controllers)}, {"programs", std::move(programs)}};
}

} // namespace Krate::DemoHost
