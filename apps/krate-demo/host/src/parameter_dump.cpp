// Krate Demo host: the parameter dump (plan §3.16, §3.12 "immutable snapshot"; FR-030, FR-061, DS13, SC-037).
// Every controller call goes through PluginUiCalls (FR-124); the snapshot pointer is swapped and copied under
// snapshotMutex_ (a sync::Mutex), never through std::atomic<std::shared_ptr> (plan §3.12).
#include "parameter_dump.h"

#include "plugin_session.h"
#include "plugin_ui_calls.h"

#include "public.sdk/source/vst/utility/stringconvert.h"

#include <cstdint>
#include <string>
#include <utility>

namespace Krate::DemoHost {

namespace {

using Steinberg::Vst::ParameterInfo;

// DS13: the step strings are listed for 1 <= stepCount <= kMaxListedSteps.
constexpr Steinberg::int32 kMaxListedSteps = 256;

// A String128 the plugin filled; at most 128 characters even when the plugin wrote no terminator.
std::string utf8(const Steinberg::Vst::TChar* text)
{
    return Steinberg::Vst::StringConvert::convert(text, 128);
}

// getParamStringByValue's text, empty when the call fails.
std::string valueString(PluginUiCalls& ui, Steinberg::Vst::ParamID id, double value)
{
    Steinberg::Vst::String128 text{};
    if (ui.getParamStringByValue(id, value, text) != Steinberg::kResultOk)
        return {};
    return utf8(text);
}

bool hasFlag(Steinberg::int32 flags, Steinberg::int32 flag)
{
    return (flags & flag) != 0;
}

} // namespace

ParameterDump::ParameterDump() = default;

ParameterDump::~ParameterDump() = default;

void ParameterDump::rebuild(PluginUiCalls& ui)
{
    nlohmann::json entries = nlohmann::json::array();
    const Steinberg::int32 count = ui.getParameterCount();
    for (Steinberg::int32 index = 0; index < count; ++index) {
        // FR-030: every index is listed, hidden ones flagged; a failed getParameterInfo lists the zeroed info.
        ParameterInfo info{};
        (void)ui.getParameterInfo(index, info);
        const double value = ui.getParamNormalized(info.id);

        nlohmann::json entry = {
            {"index", index},
            {"id", info.id},
            {"title", utf8(info.title)},
            {"shortTitle", utf8(info.shortTitle)},
            {"units", utf8(info.units)},
            {"stepCount", info.stepCount},
            {"defaultNormalizedValue", info.defaultNormalizedValue},
            {"unitId", info.unitId},
            {"flags", info.flags},
            {"canAutomate", hasFlag(info.flags, ParameterInfo::kCanAutomate)},
            {"isReadOnly", hasFlag(info.flags, ParameterInfo::kIsReadOnly)},
            {"isWrapAround", hasFlag(info.flags, ParameterInfo::kIsWrapAround)},
            {"isList", hasFlag(info.flags, ParameterInfo::kIsList)},
            {"isHidden", hasFlag(info.flags, ParameterInfo::kIsHidden)},
            {"isProgramChange", hasFlag(info.flags, ParameterInfo::kIsProgramChange)},
            {"isBypass", hasFlag(info.flags, ParameterInfo::kIsBypass)},
            {"value", value},
            {"valueString", valueString(ui, info.id, value)},
        };

        // DS13: the display string of every step i / stepCount for 1 <= stepCount <= 256; above that none is asked for.
        if (info.stepCount >= 1 && info.stepCount <= kMaxListedSteps) {
            nlohmann::json steps = nlohmann::json::array();
            for (Steinberg::int32 step = 0; step <= info.stepCount; ++step) {
                const double stepValue = static_cast<double>(step) / static_cast<double>(info.stepCount);
                steps.push_back(valueString(ui, info.id, stepValue));
            }
            entry["valueStrings"] = std::move(steps);
        } else if (info.stepCount > kMaxListedSteps) {
            entry["valueStringsOmitted"] = true;
        }
        entries.push_back(std::move(entry));
    }
    entries_ = std::move(entries);
    stale_.store(false, std::memory_order_relaxed);
}

void ParameterDump::refreshValues(PluginUiCalls& ui)
{
    // FR-030: the current normalized value and its display string, which a param.set, a mirrored schedule entry or a
    // state change moves without marking the dump stale; the rest of each entry stays as rebuild read it.
    for (nlohmann::json& entry : entries_) {
        const auto id = entry.at("id").get<Steinberg::Vst::ParamID>();
        const double value = ui.getParamNormalized(id);
        entry["value"] = value;
        entry["valueString"] = valueString(ui, id, value);
    }
}

void ParameterDump::markStale() noexcept
{
    stale_.store(true, std::memory_order_relaxed);
}

bool ParameterDump::stale() const noexcept
{
    return stale_.load(std::memory_order_relaxed);
}

nlohmann::json ParameterDump::toJson() const
{
    return entries_;
}

void ParameterDump::setHasEventBus(bool hasEventBus) noexcept
{
    hasEventBus_ = hasEventBus;
}

DumpSnapshot ParameterDump::draft() const
{
    DumpSnapshot next;
    next.flags.reserve(entries_.size());
    next.ids.reserve(entries_.size());
    next.defaults.reserve(entries_.size());
    next.stepCounts.reserve(entries_.size());
    next.units.reserve(entries_.size());
    std::int32_t index = 0;
    for (const nlohmann::json& entry : entries_) {
        const auto id = entry.at("id").get<Steinberg::Vst::ParamID>();
        next.indexOf.emplace(id, index);
        next.flags.push_back(entry.at("flags").get<std::int32_t>());
        next.ids.push_back(id);
        next.defaults.push_back(entry.at("defaultNormalizedValue").get<double>());
        next.stepCounts.push_back(entry.at("stepCount").get<std::int32_t>());
        next.units.push_back(entry.at("unitId").get<Steinberg::Vst::UnitID>());
        ++index;
    }
    next.hasEventBus = hasEventBus_;
    return next;
}

void ParameterDump::publish(const MidiMapping& mapping)
{
    auto next = std::make_shared<DumpSnapshot>(draft());
    next->midi = mapping;

    std::shared_ptr<const DumpSnapshot> previous = std::move(next);
    {
        const sync::Lock lock(snapshotMutex_);
        snapshot_.swap(previous);
    }
    // `previous` (the old snapshot, when no reader holds it) is freed here, outside the lock.
}

std::shared_ptr<const DumpSnapshot> ParameterDump::snapshot() const
{
    const sync::Lock lock(snapshotMutex_);
    return snapshot_;
}

void ParameterDump::publishNull()
{
    std::shared_ptr<const DumpSnapshot> previous;
    {
        const sync::Lock lock(snapshotMutex_);
        snapshot_.swap(previous);
    }
}

} // namespace Krate::DemoHost
