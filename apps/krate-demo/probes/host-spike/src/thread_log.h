// Krate Demo Phase 1 host spike: JSONL log with thread names, and the audio-thread record rings (FR-021). Never shipped.
#pragma once

#include "spsc_queue.h"

#include <nlohmann/json.hpp>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <string_view>

namespace KrateDemo::Probe {

// One applied schedule entry, written by the audio thread (plan §3.2.5 "Schedule", SC-032).
struct AudioRecord {
    uint32_t entryIndex;
    int64_t baseSample;
    int64_t scheduledSample;
    int64_t appliedSample;
    uint64_t block;
    int64_t startNs;
};

// One block's pacing figures, written by the audio thread (plan §3.2.5 "Pacing").
struct BlockTiming {
    uint64_t block;
    int64_t scheduledNs;
    int64_t startNs;
    int64_t endNs;
};

class ThreadLog {
public:
    explicit ThreadLog(const std::filesystem::path& jsonl);
    ThreadLog(const ThreadLog&) = delete;
    ThreadLog& operator=(const ThreadLog&) = delete;

    // Each thread calls this first (plan §3.2.1).
    static void nameThisThread(const char* name);
    [[nodiscard]] static const char* threadName() noexcept;
    // Raw steady_clock nanoseconds (FR-008).
    [[nodiscard]] static int64_t nowNs() noexcept;

    // One JSONL line. Never called on the audio thread.
    void line(std::string_view event, const nlohmann::json& fields);

    // Audio thread: never blocks, never allocates. false = the ring was full and the record was dropped (counted).
    bool pushAudioRecord(const AudioRecord& record) noexcept;
    bool pushBlockTiming(const BlockTiming& timing) noexcept;

    // Writer thread: drains both rings into log lines.
    void drainAudioRings();

    [[nodiscard]] uint64_t droppedRecords() const noexcept;

private:
    static constexpr std::size_t kRingSize = 65536;
    static constexpr std::size_t kNameMax = 32; // thread name bytes, terminator included

    // A ring record with the thread that pushed it (name and tid copied at push), so the line the writer thread writes
    // names the producing thread as well as its own.
    template <class R>
    struct Tagged {
        R record;
        uint32_t producerTid;
        std::array<char, kNameMax> producerName;
    };

    void writeLocked(std::string_view event, nlohmann::json& object);

    std::mutex mutex_; // guards out_
    std::ofstream out_;
    std::unique_ptr<SpscQueue<Tagged<AudioRecord>, kRingSize>> audioRecords_;
    std::unique_ptr<SpscQueue<Tagged<BlockTiming>, kRingSize>> blockTimings_;
    std::atomic<uint64_t> dropped_ {0};
    uint64_t droppedLogged_ = 0; // writer thread only (drainAudioRings)
};

} // namespace KrateDemo::Probe
