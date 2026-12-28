// Krate Demo host: block capacity validated without the block grid (plan §3.12, PD5; FR-033). Per parameter, no
// window of blockSize consecutive samples may hold more than pointLimit scheduled points (maxPointsPerBlock - 1: one
// slot is kept for a live set, PD6); for events, no such window may hold more than eventLimit scheduled events
// (maxEventsPerBlock / 2: the other half is kept for panic and inserted note-offs). Windows are checked over every entry
// of the current run or start queue, so any block alignment then fits. A slate entry is neither a point nor an event
// (specs/krate-demo-phase9 PD3): it counts in no window; the ledger keeps the committed slates' holds and slateIds for
// the overlap and uniqueness checks of FR-030 instead. Thread: IPC (validateUpload) and UI (process.configure
// revalidation), both under ProcessLoop's scheduleMutex_.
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
    // A slate whose hold overlaps another's (PD3): `index` into the entries checked, `otherSlateId` the slate it overlaps.
    struct SlateConflict {
        std::size_t index = 0;
        std::uint32_t otherSlateId = 0;
    };

    // The index (into `entries`) of the first entry that would overflow a window together with what is committed;
    // nullopt = it fits. The entries are taken in the given order (validateUpload passes upload order), each added
    // to the ones before it, so the index is the first entry at which some window exceeds its limit.
    [[nodiscard]] std::optional<std::size_t> firstOverflow(const std::vector<ScheduleEntry>& entries,
                                                           std::uint32_t blockSize, std::uint32_t pointLimit,
                                                           std::uint32_t eventLimit) const;
    // The first slate entry (in the given order) whose hold, [sample, sample + holdMs * sampleRate / 1000), overlaps the
    // hold of an earlier slate entry or of a committed slate; nullopt = no hold overlaps. Holds are measured at
    // `sampleRate` (the configured rate at the check), committed ones too.
    [[nodiscard]] std::optional<SlateConflict> firstSlateOverlap(const std::vector<ScheduleEntry>& entries,
                                                                 std::uint32_t sampleRate) const;
    // The first slate entry whose slateId an earlier slate entry or a committed slate carries; nullopt = all unique.
    [[nodiscard]] std::optional<std::size_t> firstDuplicateSlateId(const std::vector<ScheduleEntry>& entries) const;
    void commit(const std::vector<ScheduleEntry>& entries);
    void clear();

private:
    // A committed slate. The hold is kept in ms: commit() has no sample rate, firstSlateOverlap converts it.
    struct SlateHold {
        std::int64_t start = 0;
        std::uint32_t holdMs = 0;
        std::uint32_t slateId = 0;
    };

    std::map<Steinberg::Vst::ParamID, std::multiset<std::int64_t>> points_; // committed param samples per parameter
    std::multiset<std::int64_t> events_;                                     // committed note samples
    std::vector<SlateHold> slates_;                                          // committed slates, commit order
    std::set<std::uint32_t> slateIds_;                                       // their slateIds
};

} // namespace Krate::DemoHost
