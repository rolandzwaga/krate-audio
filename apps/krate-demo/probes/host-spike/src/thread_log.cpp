#if defined(_WIN32)

#include "thread_log.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <chrono>
#include <stdexcept>
#include <string>

// JSONL log of plan §3.2.1 / tasks T011: one object per line, every line with `ns` (a decimal string, so a reader
// keeps every digit as a BigInt), `thread`, `tid` and `event`. Nanosecond fields of the ring records are decimal
// strings for the same reason; sample counts and block numbers are JSON integers.

namespace KrateDemo::Probe {

namespace {

constexpr const char* kUnnamed = "unnamed";

// The calling thread's name, set by nameThisThread (thread_local, fixed size: no allocation, readable on the audio
// thread).
thread_local std::array<char, 32> t_name {};
thread_local bool t_named = false;

std::string nsString(int64_t ns)
{
    return std::to_string(ns);
}

} // namespace

ThreadLog::ThreadLog(const std::filesystem::path& jsonl)
    : out_(jsonl, std::ios::binary | std::ios::trunc)
    , audioRecords_(std::make_unique<SpscQueue<Tagged<AudioRecord>, kRingSize>>())
    , blockTimings_(std::make_unique<SpscQueue<Tagged<BlockTiming>, kRingSize>>())
{
    static_assert(sizeof(t_name) == kNameMax, "Tagged::producerName copies t_name whole");
    if (!out_)
        throw std::runtime_error("cannot open log file: " + jsonl.string());
}

void ThreadLog::nameThisThread(const char* name)
{
    std::array<wchar_t, kNameMax> wide {};
    std::size_t i = 0;
    for (; name != nullptr && name[i] != '\0' && i + 1 < kNameMax; ++i) {
        t_name[i] = name[i];
        wide[i] = static_cast<wchar_t>(static_cast<unsigned char>(name[i])); // thread names are ASCII
    }
    t_name[i] = '\0';
    wide[i] = L'\0';
    t_named = true;
    // https://learn.microsoft.com/en-us/windows/win32/api/processthreadsapi/nf-processthreadsapi-setthreaddescription
    // (SDK 10.0.26100.0 um/processthreadsapi.h:1425). The name only helps a debugger; a failure changes no log line.
    static_cast<void>(SetThreadDescription(GetCurrentThread(), wide.data()));
}

const char* ThreadLog::threadName() noexcept
{
    return t_named ? t_name.data() : kUnnamed;
}

int64_t ThreadLog::nowNs() noexcept
{
    // MSVC steady_clock reads QueryPerformanceCounter (plan §1.2, FR-008).
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

void ThreadLog::writeLocked(std::string_view event, nlohmann::json& object)
{
    // The fixed keys are set last, so a field can never stand in for them.
    object["ns"] = nsString(nowNs());
    object["thread"] = threadName();
    object["tid"] = static_cast<uint32_t>(GetCurrentThreadId());
    object["event"] = std::string(event);
    // replace: a plugin-supplied string with invalid UTF-8 is written with U+FFFD rather than throwing.
    out_ << object.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace) << '\n';
    out_.flush();
}

void ThreadLog::line(std::string_view event, const nlohmann::json& fields)
{
    nlohmann::json object = fields.is_object() ? fields : nlohmann::json::object();
    if (!fields.is_null() && !fields.is_object())
        object["fields"] = fields;
    const std::lock_guard<std::mutex> lock(mutex_);
    writeLocked(event, object);
}

namespace {

// Audio thread: never blocks, never allocates. A full ring counts the record as dropped.
template <class Queue, class R>
bool pushTagged(Queue& ring, const R& tagged, std::atomic<uint64_t>& dropped) noexcept
{
    if (ring.push(tagged))
        return true;
    dropped.fetch_add(1, std::memory_order_relaxed);
    return false;
}

} // namespace

bool ThreadLog::pushAudioRecord(const AudioRecord& record) noexcept
{
    const Tagged<AudioRecord> tagged {record, static_cast<uint32_t>(GetCurrentThreadId()), t_name};
    return pushTagged(*audioRecords_, tagged, dropped_);
}

bool ThreadLog::pushBlockTiming(const BlockTiming& timing) noexcept
{
    const Tagged<BlockTiming> tagged {timing, static_cast<uint32_t>(GetCurrentThreadId()), t_name};
    return pushTagged(*blockTimings_, tagged, dropped_);
}

void ThreadLog::drainAudioRings()
{
    // Producer names are copied from the producer's t_name; an unnamed producer copies an empty name.
    const auto producer = [](const auto& tagged) {
        return tagged.producerName[0] != '\0' ? std::string(tagged.producerName.data()) : std::string(kUnnamed);
    };

    Tagged<AudioRecord> a {};
    while (audioRecords_->pop(a)) {
        nlohmann::json object = {
            {"entryIndex", a.record.entryIndex},
            {"baseSample", a.record.baseSample},
            {"scheduledSample", a.record.scheduledSample},
            {"appliedSample", a.record.appliedSample},
            {"block", a.record.block},
            {"startNs", nsString(a.record.startNs)},
            {"producerThread", producer(a)},
            {"producerTid", a.producerTid},
        };
        const std::lock_guard<std::mutex> lock(mutex_);
        writeLocked("applied", object);
    }

    Tagged<BlockTiming> b {};
    while (blockTimings_->pop(b)) {
        nlohmann::json object = {
            {"block", b.record.block},
            {"scheduledNs", nsString(b.record.scheduledNs)},
            {"startNs", nsString(b.record.startNs)},
            {"endNs", nsString(b.record.endNs)},
            {"latenessNs", nsString(b.record.startNs - b.record.scheduledNs)},
            {"provisional", true},
            {"producerThread", producer(b)},
            {"producerTid", b.producerTid},
        };
        const std::lock_guard<std::mutex> lock(mutex_);
        writeLocked("block", object);
    }

    // A dropped record is never silent: the first drain after a drop says how many records are gone in total.
    const uint64_t dropped = dropped_.load(std::memory_order_relaxed);
    if (dropped != droppedLogged_) {
        droppedLogged_ = dropped;
        nlohmann::json object = {{"total", dropped}};
        const std::lock_guard<std::mutex> lock(mutex_);
        writeLocked("records_dropped", object);
    }
}

uint64_t ThreadLog::droppedRecords() const noexcept
{
    return dropped_.load(std::memory_order_relaxed);
}

} // namespace KrateDemo::Probe

#endif // defined(_WIN32)
