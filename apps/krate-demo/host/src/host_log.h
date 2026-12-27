// Krate Demo host: the host log (plan §3.10; FR-004, FR-037, FR-083). JSONL at the `--log` path. Non-audio threads
// write lines directly; the audio thread pushes POD records into a 65 536-record ring (sized at construction) that the
// writer thread drains into the same file.
//
// Line format (every line): {"tNs": "<decimal steady ns>", "thread": "ui"|"audio"|"ipc"|"writer"|"other",
// "event": "<event>", "fields": {...}}. Drained audio records keep the audio thread's tNs and thread "audio"; their
// event is the kind's name below and their fields carry the record's members by name.
#pragma once

#include "host_sync.h"
#include "spsc_ring.h"

#include <nlohmann/json.hpp>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string_view>
#include <type_traits>
#include <vector>

namespace Krate::DemoHost {

// AudioLogRecord::kind. Upload IDs start at 1; uploadId 0 = not from an upload. run is 1-based; block is the block
// index within the run, 0-based. Field use per kind:
//   kAudioLogBlock ("block")              tNs = the block's start (after pacing), a = its scheduled start (steady ns;
//                                         lateness = tNs - a), b = projectTimeSamples of the block, offset = frames
//   kAudioLogApplyParam ("apply_param")   a = scheduled absolute sample, b = applied absolute sample (block start +
//                                         offset), offset = sample offset in the block, id = ParamID, v = value,
//                                         uploadId, transition
//   kAudioLogApplyNoteOn / kAudioLogApplyNoteOff ("apply_event")
//                                         a, b, offset as apply_param; id = pitch, transition = channel,
//                                         v = velocity (0..1); uploadId 0 = a note-off the host inserted (FR-053)
//   kAudioLogLivePoint ("live_point")     a = b = block start sample, offset = 0, id = ParamID, v = value,
//                                         transition = origin (0 host, 1 plugin, 2 plugin from the audio thread)
//   kAudioLogNoteUnmatched ("note_unmatched")  as kAudioLogApplyNoteOff, for a note-off of a silent note (FR-053)
//   kAudioLogPanic ("panic")              a = b = block start sample, offset, id = pitch, transition = channel: a
//                                         note-off emitted by transport.panic, process.stop or the shutdown chain
//   kAudioLogApplySlate ("apply_slate")   a = scheduled absolute sample, b = applied absolute sample, offset, id =
//                                         slateId, uploadId (specs/krate-demo-phase9 PD5)
//   kAudioLogApplyController ("apply_controller")
//                                         a, b, offset, id, v, uploadId as apply_param, for a controller or a program;
//                                         transition = packControllerLog (specs/krate-demo-phase25 plan §3.5)
//   kAudioLogReturnController ("return_controller")  a = b = block start sample, offset = 0, id = ParamID, v = its
//                                         default: a parameter that panic or stop returned (FR-009)
enum AudioLogKind : std::uint32_t {
    kAudioLogBlock = 1,
    kAudioLogApplyParam = 2,
    kAudioLogApplyNoteOn = 3,
    kAudioLogApplyNoteOff = 4,
    kAudioLogLivePoint = 5,
    kAudioLogNoteUnmatched = 6,
    kAudioLogPanic = 7,
    kAudioLogApplySlate = 8,
    kAudioLogApplyController = 9,
    kAudioLogReturnController = 10,
};

// kAudioLogLivePoint transition of a performEdit the plugin made from inside process() (plan §3.17).
inline constexpr std::uint32_t kLivePointOriginPluginFromAudio = 2;

struct AudioLogRecord {   // POD, 64 bytes (plan §3.10)
    std::int64_t tNs;
    std::uint32_t kind;   // AudioLogKind
    std::uint32_t run;
    std::int64_t block;
    std::int64_t a;
    std::int64_t b;
    double v;
    std::uint32_t id;
    std::int32_t offset;
    std::uint32_t uploadId;
    std::uint32_t transition;
};
static_assert(std::is_trivially_copyable_v<AudioLogRecord>);
static_assert(sizeof(AudioLogRecord) == 64);

// What a kAudioLogApplyController entry was in MIDI terms, packed into AudioLogRecord::transition: kind 2 bits,
// controller 8, channel 4, number 14, from the lowest bit up. A number above 14 bits (a program beyond 16383) keeps its
// low 14 bits; the record's `v` stays exact.
enum class ControllerLogKind : std::uint8_t { ControlChange, PitchBend, ChannelPressure, ProgramChange };

struct ControllerLogFields {
    ControllerLogKind kind = ControllerLogKind::ControlChange;
    std::int16_t controller = -1; // ControlChange only: 0..127; -1 for the other kinds
    std::int16_t channel = 0;     // 0..15
    std::int32_t number = 0;      // 0..16383
    friend constexpr bool operator==(const ControllerLogFields&, const ControllerLogFields&) = default;
};

[[nodiscard]] constexpr std::uint32_t packControllerLog(const ControllerLogFields& fields) noexcept
{
    return static_cast<std::uint32_t>(fields.kind) | ((static_cast<std::uint32_t>(fields.controller) & 0xFFu) << 2u) |
           ((static_cast<std::uint32_t>(fields.channel) & 0xFu) << 10u) |
           ((static_cast<std::uint32_t>(fields.number) & 0x3FFFu) << 14u);
}

[[nodiscard]] constexpr ControllerLogFields unpackControllerLog(std::uint32_t packed) noexcept
{
    const std::uint32_t controller = (packed >> 2u) & 0xFFu;
    return ControllerLogFields{
        .kind = static_cast<ControllerLogKind>(packed & 0x3u),
        .controller = controller == 0xFFu ? std::int16_t{-1} : static_cast<std::int16_t>(controller),
        .channel = static_cast<std::int16_t>((packed >> 10u) & 0xFu),
        .number = static_cast<std::int32_t>((packed >> 14u) & 0x3FFFu),
    };
}

[[nodiscard]] constexpr bool controllerLogRoundTrips(const ControllerLogFields& fields) noexcept
{
    return unpackControllerLog(packControllerLog(fields)) == fields;
}
static_assert(controllerLogRoundTrips({}));
static_assert(controllerLogRoundTrips({.kind = ControllerLogKind::ControlChange, .controller = 0, .channel = 0, .number = 127}));
static_assert(controllerLogRoundTrips({.kind = ControllerLogKind::ControlChange, .controller = 127, .channel = 15, .number = 0}));
static_assert(controllerLogRoundTrips({.kind = ControllerLogKind::PitchBend, .controller = -1, .channel = 9, .number = 16383}));
static_assert(controllerLogRoundTrips({.kind = ControllerLogKind::ChannelPressure, .controller = -1, .channel = 15, .number = 64}));
static_assert(controllerLogRoundTrips({.kind = ControllerLogKind::ProgramChange, .controller = -1, .channel = 1, .number = 8192}));

class HostLog {
public:
    static constexpr std::size_t kAudioRingRecords = 65536;

    HostLog();   // sizes the audio ring
    ~HostLog();
    HostLog(const HostLog&) = delete;
    HostLog& operator=(const HostLog&) = delete;

    bool open(const std::filesystem::path& file);              // path from --log; JSONL
    void close();                                              // UI thread, at terminate
    void line(std::string_view event, nlohmann::json fields);  // non-audio threads; adds tNs and thread
    bool pushAudio(const AudioLogRecord& record) noexcept;     // audio thread; false = dropped (counted)
    // Writer thread. Returns the drained live_point records of origin 2 (a handler call from the audio thread), each
    // also logged as one handler_call_on_audio_thread line; the caller reports them as host.error (plan §3.17).
    std::vector<AudioLogRecord> drainAudio();
    [[nodiscard]] std::uint64_t droppedRecords() const noexcept;

private:
    friend struct HostTestAccess;

    // The audio thread's records (producer: audio thread, consumer: writer thread). Held by pointer so HostLog itself is
    // not over-aligned by the ring's 64-byte padded indices.
    std::unique_ptr<SpscRing<AudioLogRecord>> audioRing_;
    std::atomic<std::uint64_t> droppedRecords_{0};

    // The JSONL file; every write and the open / close run under fileMutex_ (ui, ipc and writer threads write lines).
    sync::Mutex fileMutex_;
    std::ofstream file_;

    // Tests only (PD12): when keepInMemory_ is set (by HostTestAccess, before the log is used) drainAudio also appends
    // every record to memoryAudio_ and line("transition", ...) appends its fields to memoryTransitions_, both under
    // memoryMutex_ (HostTestAccess::deliveryRecords / transitionRecords).
    bool keepInMemory_ = false;
    mutable sync::Mutex memoryMutex_;
    std::vector<AudioLogRecord> memoryAudio_;
    std::vector<nlohmann::json> memoryTransitions_;
};

} // namespace Krate::DemoHost
