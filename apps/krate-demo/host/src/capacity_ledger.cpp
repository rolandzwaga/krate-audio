// Krate Demo host: block capacity validated without the block grid (plan §3.12, PD5).
#include "capacity_ledger.h"

#include <algorithm>
#include <cstddef>
#include <limits>

namespace Krate::DemoHost {

namespace {

using Samples = std::multiset<std::int64_t>;

std::int64_t saturatingAdd(std::int64_t a, std::int64_t b) noexcept // b >= 0
{
    return a > std::numeric_limits<std::int64_t>::max() - b ? std::numeric_limits<std::int64_t>::max() : a + b;
}

// The most samples any window of `width` consecutive samples that holds `at` contains, over `committed` (may be null)
// and `added` together. Only windows holding `at` change when `at` is added, so checking them after each insertion
// finds the first overflow. `scratch` is reused between calls.
std::size_t busiestWindowHolding(std::int64_t at, std::int64_t width, const Samples* committed, const Samples& added,
                                 std::vector<std::int64_t>& scratch)
{
    const std::int64_t lo = at - (width - 1); // samples are >= 0, width <= 2^32: never underflows
    const std::int64_t hi = saturatingAdd(at, width - 1);
    scratch.clear();
    const auto collect = [&](const Samples& samples) {
        for (auto it = samples.lower_bound(lo); it != samples.end() && *it <= hi; ++it)
            scratch.push_back(*it);
    };
    if (committed != nullptr)
        collect(*committed);
    const auto middle = static_cast<std::ptrdiff_t>(scratch.size());
    collect(added);
    std::inplace_merge(scratch.begin(), scratch.begin() + middle, scratch.end());

    // A busiest window can always start on a sample: slide its start over every sample in [lo, at].
    std::size_t busiest = 0;
    std::size_t end = 0;
    for (std::size_t start = 0; start < scratch.size() && scratch[start] <= at; ++start) {
        end = std::max(end, start);
        const std::int64_t last = saturatingAdd(scratch[start], width - 1);
        while (end < scratch.size() && scratch[end] <= last)
            ++end;
        busiest = std::max(busiest, end - start);
    }
    return busiest;
}

// A slate's hold in samples (PD3): holdMs * sampleRate / 1000, at most 5000 * 192000 / 1000 for a validated entry.
std::int64_t holdSamples(std::uint32_t holdMs, std::uint32_t sampleRate) noexcept
{
    return static_cast<std::int64_t>(holdMs) * static_cast<std::int64_t>(sampleRate) / 1000;
}

// Two half-open holds [start, start + length) share a sample.
bool holdsOverlap(std::int64_t aStart, std::int64_t aLength, std::int64_t bStart, std::int64_t bLength) noexcept
{
    return aStart < saturatingAdd(bStart, bLength) && bStart < saturatingAdd(aStart, aLength);
}

} // namespace

std::optional<std::size_t> CapacityLedger::firstOverflow(const std::vector<ScheduleEntry>& entries,
                                                         std::uint32_t blockSize, std::uint32_t pointLimit,
                                                         std::uint32_t eventLimit) const
{
    const std::int64_t width = std::max<std::int64_t>(1, blockSize);
    std::map<Steinberg::Vst::ParamID, Samples> addedPoints;
    Samples addedEvents;
    std::vector<std::int64_t> scratch;

    for (std::size_t i = 0; i < entries.size(); ++i) {
        const ScheduleEntry& entry = entries[i];
        if (entry.kind == ScheduleEntry::Kind::Slate)
            continue; // neither a point nor an event (PD3)
        if (isPoint(entry.kind)) {
            Samples& added = addedPoints[entry.id];
            added.insert(entry.sample);
            const auto committed = points_.find(entry.id);
            const Samples* committedPoints = committed != points_.end() ? &committed->second : nullptr;
            if (busiestWindowHolding(entry.sample, width, committedPoints, added, scratch) > pointLimit)
                return i;
        } else {
            addedEvents.insert(entry.sample);
            if (busiestWindowHolding(entry.sample, width, &events_, addedEvents, scratch) > eventLimit)
                return i;
        }
    }
    return std::nullopt;
}

std::optional<CapacityLedger::SlateConflict> CapacityLedger::firstSlateOverlap(const std::vector<ScheduleEntry>& entries,
                                                                               std::uint32_t sampleRate) const
{
    std::vector<SlateHold> earlier;
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const ScheduleEntry& entry = entries[i];
        if (entry.kind != ScheduleEntry::Kind::Slate)
            continue;
        const std::int64_t length = holdSamples(entry.holdMs, sampleRate);
        const auto overlapped = [&](const std::vector<SlateHold>& holds) -> const SlateHold* {
            for (const SlateHold& other : holds) {
                if (holdsOverlap(entry.sample, length, other.start, holdSamples(other.holdMs, sampleRate)))
                    return &other;
            }
            return nullptr;
        };
        const SlateHold* other = overlapped(slates_);
        if (other == nullptr)
            other = overlapped(earlier);
        if (other != nullptr)
            return SlateConflict{.index = i, .otherSlateId = other->slateId};
        earlier.push_back(SlateHold{.start = entry.sample, .holdMs = entry.holdMs, .slateId = entry.slateId});
    }
    return std::nullopt;
}

std::optional<std::size_t> CapacityLedger::firstDuplicateSlateId(const std::vector<ScheduleEntry>& entries) const
{
    std::set<std::uint32_t> seen;
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const ScheduleEntry& entry = entries[i];
        if (entry.kind != ScheduleEntry::Kind::Slate)
            continue;
        if (slateIds_.contains(entry.slateId) || !seen.insert(entry.slateId).second)
            return i;
    }
    return std::nullopt;
}

void CapacityLedger::commit(const std::vector<ScheduleEntry>& entries)
{
    for (const ScheduleEntry& entry : entries) {
        switch (entry.kind) {
        case ScheduleEntry::Kind::Param:
        case ScheduleEntry::Kind::ControlChange:
        case ScheduleEntry::Kind::PitchBend:
        case ScheduleEntry::Kind::ChannelPressure:
        case ScheduleEntry::Kind::ProgramChange:
            points_[entry.id].insert(entry.sample);
            break;
        case ScheduleEntry::Kind::NoteOn:
        case ScheduleEntry::Kind::NoteOff:
            events_.insert(entry.sample);
            break;
        case ScheduleEntry::Kind::Slate:
            slates_.push_back(SlateHold{.start = entry.sample, .holdMs = entry.holdMs, .slateId = entry.slateId});
            slateIds_.insert(entry.slateId);
            break;
        }
    }
}

void CapacityLedger::clear()
{
    points_.clear();
    events_.clear();
    slates_.clear();
    slateIds_.clear();
}

} // namespace Krate::DemoHost
