// Krate Demo host: the UI mirror of applied parameter points (plan §3.14; FR-035, FR-039, FR-085, FR-147). The audio
// thread pushes every applied param entry; when the queue is full the entry goes to its parameter's latest-value slot
// (a seqlock: seq odd, fields, seq even with release; the reader retries while seq is odd or changed) and overflows is
// incremented. The UI thread drains the queue in order, then the dirty slots, calling PluginUiCalls::setParamNormalized,
// one mirror log line per entry ({block, uiNs, tresult}).
// Transition completion: the UI thread first reads (acquire) every watched batch's transitionApplied flags, then
// drains, then reports the transitions whose flags it read as set (their entries were pushed before the flag, so they
// were mirrored in this drain), writing one FR-037 transition record each (HostLog::line("transition", ...)).
// A batch's per-transition arrays (transitionApplied, firstAppliedSample, lastAppliedSample) are indexed by the
// transition's position in ScheduleBatch::transitionIndices.
// Order across the queue and the slots: a slot remembers how many entries had entered the queue before it was written,
// so a queue entry popped after a newer slot value of its parameter was applied is skipped (the controller always ends
// on the last pushed value, FR-039).
#pragma once

#include "spsc_ring.h"

#include "pluginterfaces/vst/vsttypes.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

namespace Krate::DemoHost {

class HostLog;
class PluginUiCalls;
struct ScheduleBatch;

struct MirrorEntry {
    std::int64_t sample;      // applied absolute sample
    std::int64_t block;       // run block index
    std::int32_t dumpIndex;   // its latest-value slot
    Steinberg::Vst::ParamID id;
    double value;
    std::uint32_t uploadId;   // 0 = a live point
    std::uint32_t transition;
};

class Mirror {
public:
    Mirror();
    ~Mirror();
    Mirror(const Mirror&) = delete;
    Mirror& operator=(const Mirror&) = delete;

    void configure(std::uint32_t capacity, std::int32_t params);    // UI thread, allocates; never while audio runs
    void pushFromAudio(const MirrorEntry& entry) noexcept;          // queue, else latest-value slot + overflow++
    std::uint32_t drainOnUi(PluginUiCalls& ui, HostLog& log);       // queue in order, then dirty slots; returns applied
    [[nodiscard]] bool hasWork() const noexcept;
    [[nodiscard]] std::uint64_t overflows() const noexcept;

    // UI thread: the batches whose transitions the drains report (the run's, or the start queue's at start). A watched
    // batch must stay alive until unwatchAll.
    void watchBatch(const ScheduleBatch* batch);
    void unwatchAll();
    // UI thread: (uploadId, transition) of every transition completed by the drains since the last call, in
    // completion order (ProcessLoop builds schedule.applied from them).
    [[nodiscard]] std::vector<std::pair<std::uint32_t, std::uint32_t>> takeCompletedTransitions();

private:
    friend struct HostTestAccess;

    // One parameter's latest-value slot. The audio thread is its only writer (seq and the fields); consumed is written
    // by the UI thread only (the seq value it last read), so the slot is dirty while seq != consumed.
    struct Slot {
        std::atomic<std::uint32_t> seq{0};
        std::atomic<std::int64_t> sample{0};
        std::atomic<std::int64_t> block{0};
        std::atomic<std::uint32_t> id{0};
        std::atomic<double> value{0.0};
        std::atomic<std::uint32_t> uploadId{0};
        std::atomic<std::uint32_t> transition{0};
        std::atomic<std::uint64_t> queuedBefore{0}; // entries that had entered the queue before this value
        std::atomic<std::uint32_t> consumed{0};
    };

    struct WatchedTransition {
        std::uint32_t transition = 0;
        std::uint32_t entries = 0;
        std::int64_t firstScheduled = 0;
        std::int64_t lastScheduled = 0;
        bool reported = false;
    };
    struct WatchedBatch {
        const ScheduleBatch* batch = nullptr;
        std::vector<WatchedTransition> transitions; // in transitionIndices order
    };

    // UI thread: a value not yet applied, read whole (consumed advanced), else false (clean, or still being written
    // after a bounded number of attempts: the slot stays dirty for the next drain).
    static bool readSlot(Slot& slot, std::int32_t dumpIndex, MirrorEntry& out, std::uint64_t& queuedBefore) noexcept;
    static void applyEntry(const MirrorEntry& entry, PluginUiCalls& ui, HostLog& log);

    std::unique_ptr<SpscRing<MirrorEntry>> queue_;
    std::unique_ptr<Slot[]> slots_;
    std::int32_t params_ = 0;
    std::atomic<std::uint64_t> overflows_{0};

    std::uint64_t queuedCount_ = 0;             // audio thread: entries pushed into the queue
    std::uint64_t poppedCount_ = 0;             // UI thread: entries popped from the queue
    std::vector<std::uint64_t> staleBelow_;     // UI thread, per slot: queue entries popped below this are superseded

    std::vector<WatchedBatch> watched_;                                // UI thread
    std::vector<std::pair<std::size_t, std::size_t>> completedNow_;    // UI thread: (watched, transition) scratch
    std::vector<std::pair<std::uint32_t, std::uint32_t>> completed_;   // UI thread
};

} // namespace Krate::DemoHost
