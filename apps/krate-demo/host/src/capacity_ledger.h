// Krate Demo host: block capacity validated without the block grid (plan §3.12, PD5; FR-033). Per parameter, no
// window of blockSize consecutive samples may hold more than pointLimit scheduled points (maxPointsPerBlock - 1: one
// slot is kept for a live set, PD6); for events, no such window may hold more than eventLimit scheduled events
// (maxEventsPerBlock / 2: the other half is kept for panic and inserted note-offs). Windows are checked over every entry
// of the current run or start queue, so any block alignment then fits. Thread: IPC (validateUpload) and UI
// (process.configure revalidation), both under ProcessLoop's scheduleMutex_.
#pragma once

#include "schedule.h"

#include "pluginterfaces/vst/vsttypes.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <vector>

namespace Krate::DemoHost {

class CapacityLedger {
public:
    // The index (into `entries`) of the first entry that would overflow a window together with what is committed;
    // nullopt = it fits. The entries are taken in the given order (validateUpload passes upload order), each added
    // to the ones before it, so the index is the first entry at which some window exceeds its limit.
    [[nodiscard]] std::optional<std::size_t> firstOverflow(const std::vector<ScheduleEntry>& entries,
                                                           std::uint32_t blockSize, std::uint32_t pointLimit,
                                                           std::uint32_t eventLimit) const;
    void commit(const std::vector<ScheduleEntry>& entries);
    void clear();

private:
    std::map<Steinberg::Vst::ParamID, std::multiset<std::int64_t>> points_; // committed param samples per parameter
    std::multiset<std::int64_t> events_;                                     // committed note samples
};

} // namespace Krate::DemoHost
