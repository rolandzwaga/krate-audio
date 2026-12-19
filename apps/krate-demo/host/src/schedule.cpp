// Krate Demo host: schedule validation (plan §3.12; specs/krate-demo-phase9 PD3 for the slate entry).
#include "schedule.h"

#include "capacity_ledger.h"
#include "plugin_session.h"

#include "pluginterfaces/vst/ivsteditcontroller.h"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace Krate::DemoHost {

namespace {

// True when v lies in [lo, hi]. NaN fails both comparisons, so it is never in range.
[[nodiscard]] constexpr bool inClosedRange(double v, double lo, double hi) { return v >= lo && v <= hi; }

using nlohmann::json;
using Result = Outcome<std::unique_ptr<ScheduleBatch>>;

constexpr std::int64_t kMaxSample = std::numeric_limits<std::int64_t>::max();
constexpr std::int64_t kMinSlateHoldMs = 100;  // FR-030
constexpr std::int64_t kMaxSlateHoldMs = 5000; // FR-030

std::string entryPath(std::size_t index)
{
    return "/params/entries/" + std::to_string(index);
}

Result refuse(HostErrorName name, std::string message, std::string path, json data = json::object())
{
    return Result::failure(HostError{.name = name, .message = std::move(message), .path = std::move(path),
                                     .data = std::move(data)});
}

Result invalidParams(std::string path, std::string message)
{
    return refuse(HostErrorName::InvalidParams, std::move(message), std::move(path));
}

// A transport sample (common.schema.json sampleCount): a non-negative integer, or a decimal string of 1 to 19 digits,
// at most INT64_MAX.
bool parseSampleCount(const json& value, std::int64_t& out)
{
    if (value.is_number_unsigned()) {
        const auto v = value.get<std::uint64_t>();
        if (v > static_cast<std::uint64_t>(kMaxSample))
            return false;
        out = static_cast<std::int64_t>(v);
        return true;
    }
    if (value.is_number_integer()) {
        const auto v = value.get<std::int64_t>();
        if (v < 0)
            return false;
        out = v;
        return true;
    }
    if (value.is_string()) {
        const auto& text = value.get_ref<const std::string&>();
        if (text.empty() || text.size() > 19 ||
            !std::all_of(text.begin(), text.end(), [](char c) { return c >= '0' && c <= '9'; }))
            return false;
        std::uint64_t v = 0;
        const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), v);
        if (ec != std::errc{} || end != text.data() + text.size() || v > static_cast<std::uint64_t>(kMaxSample))
            return false;
        out = static_cast<std::int64_t>(v);
        return true;
    }
    return false;
}

// A JSON integer (signed or unsigned) as int64; false for any other type or an unsigned above INT64_MAX.
bool parseInteger(const json& value, std::int64_t& out)
{
    if (value.is_number_unsigned()) {
        const auto v = value.get<std::uint64_t>();
        if (v > static_cast<std::uint64_t>(kMaxSample))
            return false;
        out = static_cast<std::int64_t>(v);
        return true;
    }
    if (value.is_number_integer()) {
        out = value.get<std::int64_t>();
        return true;
    }
    return false;
}

// A non-negative integer of at most `max` (transition, ParamID).
bool parseCount(const json& value, std::int64_t max, std::int64_t& out)
{
    return parseInteger(value, out) && out >= 0 && out <= max;
}

std::string sampleString(std::int64_t sample)
{
    return std::to_string(sample);
}

} // namespace

Outcome<std::unique_ptr<ScheduleBatch>> validateUpload(const nlohmann::json& params, const UploadContext& context,
                                                       CapacityLedger& ledger)
{
    // The snapshot is taken once per upload by the caller (ParameterDump::snapshot) and read only here.
    if (context.dump == nullptr)
        return refuse(HostErrorName::NoPluginLoaded, "no plugin is loaded", "/params");
    const DumpSnapshot& dump = *context.dump;

    if (!params.is_object())
        return invalidParams("/params", "params must be an object");
    const auto baseIt = params.find("baseSample");
    std::int64_t baseSample = 0;
    if (baseIt == params.end() || !parseSampleCount(*baseIt, baseSample))
        return invalidParams("/params/baseSample", "baseSample must be a non-negative integer or a decimal string");
    const auto entriesIt = params.find("entries");
    if (entriesIt == params.end() || !entriesIt->is_array())
        return invalidParams("/params/entries", "entries must be an array");
    const json& list = *entriesIt;

    std::vector<ScheduleEntry> entries;
    entries.reserve(list.size());
    std::set<std::pair<Steinberg::Vst::ParamID, std::uint32_t>> nonAutomatableSeen; // (id, transition)

    for (std::size_t i = 0; i < list.size(); ++i) {
        const json& item = list[i];
        const std::string path = entryPath(i);
        if (!item.is_object())
            return invalidParams(path, "an entry must be an object");

        const auto kindIt = item.find("kind");
        if (kindIt == item.end() || !kindIt->is_string())
            return invalidParams(path + "/kind", "kind must be a string");
        const std::string_view kind = kindIt->get_ref<const std::string&>();

        ScheduleEntry entry;
        entry.uploadOrder = static_cast<std::uint32_t>(i);

        if (kind == "param") {
            // A param entry names its transition (FR-033): -32602 at its path before anything else.
            const auto transitionIt = item.find("transition");
            std::int64_t transition = 0;
            if (transitionIt == item.end() ||
                !parseCount(*transitionIt, std::numeric_limits<std::uint32_t>::max(), transition))
                return invalidParams(path + "/transition", "a param entry needs a non-negative integer transition");
            entry.kind = ScheduleEntry::Kind::Param;
            entry.transition = static_cast<std::uint32_t>(transition);
        } else if (kind == "controlChange" || kind == "pitchBend") {
            return refuse(HostErrorName::UnsupportedEventType,
                          "event type " + std::string(kind) + " is not supported (noteOn and noteOff only)",
                          path + "/kind");
        } else if (kind == "noteOn") {
            entry.kind = ScheduleEntry::Kind::NoteOn;
        } else if (kind == "noteOff") {
            entry.kind = ScheduleEntry::Kind::NoteOff;
        } else if (kind == "slate") {
            // PD3: a slate is drawn on the open editor; without one the upload is refused before anything else.
            if (!context.editorOpen)
                return refuse(HostErrorName::EditorUnavailable, "a slate needs an open editor; none is open",
                              path + "/kind");
            entry.kind = ScheduleEntry::Kind::Slate;
        } else {
            return invalidParams(path + "/kind", "unknown entry kind " + std::string(kind));
        }

        const auto sampleIt = item.find("sample");
        std::int64_t sample = 0;
        if (sampleIt == item.end() || !parseSampleCount(*sampleIt, sample))
            return invalidParams(path + "/sample", "sample must be a non-negative integer or a decimal string");
        if (sample > kMaxSample - baseSample)
            return invalidParams(path + "/sample", "baseSample + sample exceeds the transport range");
        entry.sample = baseSample + sample;

        if (entry.kind == ScheduleEntry::Kind::Param) {
            const auto idIt = item.find("id");
            std::int64_t id = 0;
            if (idIt == item.end() || !parseCount(*idIt, std::numeric_limits<Steinberg::Vst::ParamID>::max(), id))
                return invalidParams(path + "/id", "id must be a ParamID (a non-negative 32-bit integer)");
            const auto valueIt = item.find("value");
            if (valueIt == item.end() || !valueIt->is_number())
                return invalidParams(path + "/value", "value must be a number");
            entry.id = static_cast<Steinberg::Vst::ParamID>(id);
            entry.value = valueIt->get<double>();

            const auto indexIt = dump.indexOf.find(entry.id);
            if (indexIt == dump.indexOf.end())
                return refuse(HostErrorName::UnknownParameter,
                              "parameter " + std::to_string(entry.id) + " is not in the dump", path + "/id",
                              json{{"id", entry.id}});
            entry.dumpIndex = indexIt->second;
            if (!inClosedRange(entry.value, 0.0, 1.0)) // NaN fails both
                return refuse(HostErrorName::ValueOutOfRange, "value is outside [0, 1]", path + "/value");

            const auto dumpIndex = static_cast<std::size_t>(entry.dumpIndex);
            const std::int32_t flags = dumpIndex < dump.flags.size() ? dump.flags[dumpIndex] : 0;
            if ((flags & Steinberg::Vst::ParameterInfo::kIsReadOnly) != 0)
                return refuse(HostErrorName::ParameterReadOnly,
                              "parameter " + std::to_string(entry.id) + " is read-only", path + "/id");
            // Q15 / FR-036: one instant set of a non-automatable parameter per transition, never a ramp.
            if ((flags & Steinberg::Vst::ParameterInfo::kCanAutomate) == 0 &&
                !nonAutomatableSeen.insert({entry.id, entry.transition}).second)
                return refuse(HostErrorName::RampNotAutomatable,
                              "parameter " + std::to_string(entry.id) + " is not automatable: transition " +
                                  std::to_string(entry.transition) + " gives it more than one entry",
                              path, json{{"transition", entry.transition}});
        } else if (entry.kind == ScheduleEntry::Kind::Slate) {
            // PD3: no dump and no event-bus check; slateId and token are 32-bit unsigned, holdMs 100..5000.
            constexpr std::int64_t kMaxU32 = std::numeric_limits<std::uint32_t>::max();
            const auto slateIdIt = item.find("slateId");
            std::int64_t slateId = 0;
            if (slateIdIt == item.end() || !parseCount(*slateIdIt, kMaxU32, slateId))
                return invalidParams(path + "/slateId", "slateId must be an integer in 0..4294967295");
            const auto tokenIt = item.find("token");
            std::int64_t token = 0;
            if (tokenIt == item.end() || !parseCount(*tokenIt, kMaxU32, token))
                return invalidParams(path + "/token", "token must be an integer in 0..4294967295");
            const auto holdIt = item.find("holdMs");
            std::int64_t holdMs = 0;
            if (holdIt == item.end() || !parseInteger(*holdIt, holdMs))
                return invalidParams(path + "/holdMs", "holdMs must be an integer");
            if (holdMs < kMinSlateHoldMs || holdMs > kMaxSlateHoldMs)
                return refuse(HostErrorName::ValueOutOfRange, "holdMs is outside 100..5000", path + "/holdMs");
            entry.slateId = static_cast<std::uint32_t>(slateId);
            entry.token = static_cast<std::uint32_t>(token);
            entry.holdMs = static_cast<std::uint32_t>(holdMs);
        } else {
            if (!dump.hasEventBus)
                return refuse(HostErrorName::NoEventBus, "the plugin has no event input bus", path + "/kind");

            // DS10: channel 0..15 (default 0), note 0..127, velocity 1..127 for noteOn, 0..127 for noteOff
            // (default 0).
            std::int64_t channel = 0;
            const auto channelIt = item.find("channel");
            if (channelIt != item.end() && !parseInteger(*channelIt, channel))
                return invalidParams(path + "/channel", "channel must be an integer");
            if (channel < 0 || channel > 15)
                return refuse(HostErrorName::ValueOutOfRange, "channel is outside 0..15", path + "/channel");

            const auto noteIt = item.find("note");
            std::int64_t note = 0;
            if (noteIt == item.end() || !parseInteger(*noteIt, note))
                return invalidParams(path + "/note", "note must be an integer");
            if (note < 0 || note > 127)
                return refuse(HostErrorName::ValueOutOfRange, "note is outside 0..127", path + "/note");

            const bool on = entry.kind == ScheduleEntry::Kind::NoteOn;
            const auto velocityIt = item.find("velocity");
            std::int64_t velocity = 0;
            if (velocityIt == item.end()) {
                if (on)
                    return invalidParams(path + "/velocity", "a noteOn needs a velocity");
            } else if (!parseInteger(*velocityIt, velocity)) {
                return invalidParams(path + "/velocity", "velocity must be an integer");
            }
            if (velocity < (on ? 1 : 0) || velocity > 127)
                return refuse(HostErrorName::ValueOutOfRange,
                              on ? "a noteOn velocity is outside 1..127" : "a noteOff velocity is outside 0..127",
                              path + "/velocity");

            entry.channel = static_cast<std::int16_t>(channel);
            entry.pitch = static_cast<std::int16_t>(note);
            entry.velocity = static_cast<float>(velocity) / 127.0f;
        }
        entries.push_back(entry);
    }

    // FR-033: while processing, at least one block ahead of the loop.
    if (context.loopSample.has_value() &&
        baseSample < *context.loopSample + static_cast<std::int64_t>(context.blockSize))
        return refuse(HostErrorName::ScheduleInPast,
                      "baseSample " + sampleString(baseSample) + " is less than one block ahead of the loop at " +
                          sampleString(*context.loopSample),
                      "/params/baseSample",
                      json{{"index", 0}, {"sample", sampleString(baseSample)},
                           {"loopSample", sampleString(*context.loopSample)}});

    // PD5: windows of blockSize samples against the run's or the queue's committed entries.
    const std::uint32_t pointLimit = context.maxPointsPerBlock > 0 ? context.maxPointsPerBlock - 1 : 0;
    const std::uint32_t eventLimit = context.maxEventsPerBlock / 2;
    if (const std::optional<std::size_t> over =
            ledger.firstOverflow(entries, context.blockSize, pointLimit, eventLimit)) {
        const bool param = entries[*over].kind == ScheduleEntry::Kind::Param;
        const std::uint32_t limit = param ? pointLimit : eventLimit;
        return refuse(HostErrorName::BlockCapacityExceeded,
                      "more than " + std::to_string(limit) +
                          (param ? " points of one parameter" : " events") + " inside " +
                          std::to_string(context.blockSize) + " consecutive samples",
                      entryPath(*over), json{{"index", *over}, {"limit", limit}});
    }

    // PD3 / FR-030: a slateId is unique within the run, and no two slate holds overlap (in the upload, or against the
    // slates committed for the run or the start queue).
    if (const std::optional<std::size_t> duplicate = ledger.firstDuplicateSlateId(entries))
        return invalidParams(entryPath(*duplicate) + "/slateId",
                             "slateId " + std::to_string(entries[*duplicate].slateId) + " already used in this run");
    if (const std::optional<CapacityLedger::SlateConflict> conflict =
            ledger.firstSlateOverlap(entries, context.sampleRate))
        return invalidParams(entryPath(conflict->index) + "/sample",
                             "slate hold overlaps slate " + std::to_string(conflict->otherSlateId));

    ledger.commit(entries);

    auto batch = std::make_unique<ScheduleBatch>();
    std::stable_sort(entries.begin(), entries.end(),
                     [](const ScheduleEntry& a, const ScheduleEntry& b) { return a.sample < b.sample; });

    // The upload's transition indices, ascending; lastOfTransition on the last param entry of each (sorted order).
    std::map<std::uint32_t, std::size_t> lastOf; // transition -> index into the sorted entries
    for (std::size_t i = 0; i < entries.size(); ++i) {
        if (entries[i].kind == ScheduleEntry::Kind::Param)
            lastOf[entries[i].transition] = i;
    }
    batch->transitionIndices.reserve(lastOf.size());
    for (const auto& [transition, last] : lastOf) {
        batch->transitionIndices.push_back(transition);
        entries[last].lastOfTransition = true;
    }

    const std::size_t transitions = batch->transitionIndices.size();
    batch->transitionApplied = std::make_unique<std::atomic<std::uint8_t>[]>(transitions); // value-initialised: 0
    batch->firstAppliedSample = std::make_unique<std::int64_t[]>(transitions);
    batch->lastAppliedSample = std::make_unique<std::int64_t[]>(transitions);
    std::fill_n(batch->firstAppliedSample.get(), transitions, std::int64_t{-1}); // -1 = not applied
    std::fill_n(batch->lastAppliedSample.get(), transitions, std::int64_t{-1});
    batch->entries = std::move(entries);
    return Result::success(std::move(batch));
}

} // namespace Krate::DemoHost
