// Krate Demo host: schedule uploads, their validation and the audio-side cursor (plan §3.12, PD5; FR-033, FR-034,
// FR-036, FR-038, FR-051, FR-052, FR-143).
//
// Validation order and names (validateUpload, IPC thread, the whole upload or nothing): a `param` entry without
// `transition` -> InvalidParams (-32602) at /params/entries/<i>/transition; kind controlChange / pitchBend ->
// unsupported_event_type; an unknown kind -> InvalidParams; an ID absent from the dump -> unknown_parameter; a value
// outside [0, 1] or NaN -> value_out_of_range; isReadOnly -> parameter_read_only; more than one entry of one
// non-automatable parameter inside one transition -> ramp_not_automatable; a note with no event bus -> no_event_bus;
// channel / note / velocity outside DS10's ranges (velocity 0 refused for noteOn) -> value_out_of_range; while
// processing, baseSample < loopSample + blockSize -> schedule_in_past; capacity -> block_capacity_exceeded.
// lastOfTransition is set on the last `param` entry of each transition index.
#pragma once

#include "errors.h"

#include "pluginterfaces/vst/vsttypes.h"

#include <nlohmann/json.hpp>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace Krate::DemoHost {

class CapacityLedger; // capacity_ledger.h
struct DumpSnapshot;  // plugin_session.h

struct ScheduleEntry {
    std::int64_t sample = 0; // absolute transport sample (FR-142): baseSample + the entry's sample
    enum class Kind : std::uint8_t { Param, NoteOn, NoteOff };
    Kind kind = Kind::Param;
    std::uint32_t uploadOrder = 0; // index in the upload (ties keep it)
    std::int32_t dumpIndex = -1;   // Param only
    Steinberg::Vst::ParamID id = 0;
    double value = 0.0;
    std::uint32_t transition = 0;
    bool lastOfTransition = false;
    std::int16_t channel = 0; // notes: 0..15
    std::int16_t pitch = 0;   // notes: 0..127
    float velocity = 0.0f;    // notes: 0..1
};

struct ScheduleBatch {                                  // built on ipc, read on audio, retired on ipc after stop
    std::uint32_t uploadId = 0;                         // 1-based
    std::vector<ScheduleEntry> entries;                 // sorted by (sample, uploadOrder)
    std::unique_ptr<std::atomic<std::uint8_t>[]> transitionApplied; // per transition; audio sets it (release) on the last entry
    std::vector<std::uint32_t> transitionIndices;       // the upload's transition indices, ascending
    std::atomic<std::uint32_t> appliedCount{0};
    std::atomic<std::uint32_t> droppedCount{0};
    std::unique_ptr<std::int64_t[]> firstAppliedSample; // per transition, written by audio (FR-037)
    std::unique_ptr<std::int64_t[]> lastAppliedSample;  // per transition, written by audio (FR-037)
};

struct UploadContext {
    std::shared_ptr<const DumpSnapshot> dump;  // null = no plugin loaded (no_plugin_loaded)
    std::optional<std::int64_t> loopSample;    // set while processing: the loop's current transport sample
    std::uint32_t blockSize = 256;
    std::uint32_t maxPointsPerBlock = 32;
    std::uint32_t maxEventsPerBlock = 512;
};

// IPC thread; the whole upload or nothing. On success the entries are committed to `ledger`.
[[nodiscard]] Outcome<std::unique_ptr<ScheduleBatch>> validateUpload(const nlohmann::json& params,
                                                                     const UploadContext& context,
                                                                     CapacityLedger& ledger);

// Audio thread: a k-way merge over at most kMaxBatchesPerRun adopted batches. Allocates in configure only.
class ScheduleCursor {
public:
    void configure(std::size_t maxBatches) // UI thread, at process.configure
    {
        slots_.assign(maxBatches, Slot{});
        count_ = 0;
    }
    // A batch beyond maxBatches (impossible: ProcessLoop caps the uploads of a run) is dropped whole, counted in its
    // droppedCount.
    void adopt(ScheduleBatch* batch) noexcept // from an SpscRing<ScheduleBatch*>, or before the audio thread starts
    {
        if (batch == nullptr)
            return;
        if (count_ >= slots_.size()) {
            batch->droppedCount.fetch_add(static_cast<std::uint32_t>(batch->entries.size()),
                                          std::memory_order_release);
            return;
        }
        slots_[count_++] = Slot{batch, 0};
    }
    // Calls fn(ScheduleBatch& batch, const ScheduleEntry& entry, std::int32_t offset) for every adopted entry with
    // blockStart <= sample < blockStart + frames, in (sample, adoption order, uploadOrder) order; offset =
    // sample - blockStart. An entry below blockStart (impossible after validation and the start check) is dropped,
    // counted in its batch's droppedCount, never delivered at a wrong offset.
    template <class Fn>
    void forEachInBlock(std::int64_t blockStart, std::uint32_t frames, Fn&& fn) noexcept
    {
        for (std::size_t i = 0; i < count_; ++i) {
            Slot& slot = slots_[i];
            const std::size_t size = slot.batch->entries.size();
            std::uint32_t late = 0;
            while (slot.next < size && slot.batch->entries[slot.next].sample < blockStart) {
                ++slot.next;
                ++late;
            }
            if (late > 0)
                slot.batch->droppedCount.fetch_add(late, std::memory_order_release);
        }
        const std::int64_t blockEnd = blockStart + static_cast<std::int64_t>(frames);
        for (;;) {
            Slot* earliest = nullptr;
            for (std::size_t i = 0; i < count_; ++i) {
                Slot& slot = slots_[i];
                if (slot.next >= slot.batch->entries.size())
                    continue;
                const std::int64_t sample = slot.batch->entries[slot.next].sample;
                // Strictly earlier: of two batches on one sample the earlier adopted goes first.
                if (sample < blockEnd &&
                    (earliest == nullptr || sample < earliest->batch->entries[earliest->next].sample))
                    earliest = &slot;
            }
            if (earliest == nullptr)
                return;
            const ScheduleEntry& entry = earliest->batch->entries[earliest->next];
            ++earliest->next;
            fn(*earliest->batch, entry, static_cast<std::int32_t>(entry.sample - blockStart));
        }
    }
    std::uint32_t dropAll() noexcept // schedule.clear / panic / run end; returns the entries dropped
    {
        std::uint32_t dropped = 0;
        for (std::size_t i = 0; i < count_; ++i) {
            Slot& slot = slots_[i];
            const std::size_t size = slot.batch->entries.size();
            if (slot.next < size) {
                const auto left = static_cast<std::uint32_t>(size - slot.next);
                slot.batch->droppedCount.fetch_add(left, std::memory_order_release);
                dropped += left;
            }
            slots_[i] = Slot{};
        }
        count_ = 0;
        return dropped;
    }

private:
    struct Slot {
        ScheduleBatch* batch = nullptr; // owned by ProcessLoop; retired on ipc after the run
        std::size_t next = 0;           // the batch's first entry not yet delivered or dropped
    };
    std::vector<Slot> slots_; // adoption order
    std::size_t count_ = 0;
};

} // namespace Krate::DemoHost
