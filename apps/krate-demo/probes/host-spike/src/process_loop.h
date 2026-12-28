// Krate Demo Phase 1 host spike: the device-free, paced process loop (audio and writer threads; plan §3.2.5;
// FR-022 to FR-024, FR-030, FR-036). Never shipped.
#pragma once

#include "spsc_queue.h"

#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include "pluginterfaces/vst/vsttypes.h"
#include "public.sdk/source/vst/hosting/eventlist.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "public.sdk/source/vst/hosting/processdata.h"

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <thread>
#include <vector>

namespace KrateDemo::Probe {

class ThreadLog;
class UiDispatcher;
class WavWriter;

struct ProbeParamPoint { Steinberg::Vst::ParamID id; double value; int64_t targetSample; uint32_t entryIndex; bool toController; };
struct ProbeNoteEvent  { bool on; int16_t channel; int16_t pitch; float velocity; int64_t targetSample; uint32_t entryIndex; };
struct TimedEntry      { int64_t sample; enum class Op : uint8_t { Param, NoteOn, NoteOff } op; ProbeParamPoint param; ProbeNoteEvent note; };
struct TimedSchedule   { int64_t baseSample; std::vector<TimedEntry> entries; };   // sorted by sample; built on the ipc thread

// Conventions of the implementation (T014):
// - Live points (queueParam, queueNote): `targetSample` is the in-block sample offset of the next block, clamped to
//   [0, blockSize). `toController` is ignored on a live point (set_parameter makes its own controller call).
// - uploadSchedule: on entry, `TimedEntry::sample` is the entry's offset from the schedule base (the upload's
//   `offset`), and without an anchor `TimedSchedule::baseSample` holds `startDelaySamples`. uploadSchedule resolves
//   the base (plan §3.2.5 "Schedule"), rewrites every `sample` (and the param / note `targetSample`) to the absolute
//   sample, sets `baseSample` to the resolved base and returns it. Errors are thrown as RpcError (rpc_server.h).
class ProcessLoop {
public:
    struct Stats { uint64_t blocks; uint64_t samples; uint64_t wavFrames; bool ringOverflow; uint64_t lateBlocks; int64_t currentSample; int64_t lastLatenessNs; };
    struct AppliedPoint { uint64_t block; int64_t sample; };

    ProcessLoop(Steinberg::Vst::IAudioProcessor& proc, Steinberg::Vst::IComponent& comp, ThreadLog& log,
                UiDispatcher& ui, double sampleRate, int32_t blockSize, int32_t maxParams);
    ~ProcessLoop();
    ProcessLoop(const ProcessLoop&) = delete;
    ProcessLoop& operator=(const ProcessLoop&) = delete;

    // UI thread, before start(): the controller that receives the UI-thread half of a toController schedule entry
    // (PD7). nullptr = none.
    void setController(Steinberg::Vst::IEditController* controller) noexcept;

    void start(const std::filesystem::path& wavPath);          // UI thread: starts audio + writer
    bool queueParam(const ProbeParamPoint& p) noexcept;        // UI thread only (single producer); false = queue full
    bool queueParam(const ProbeParamPoint& p, uint64_t& ticket) noexcept; // as above; ticket for waitApplied
    bool queueNote(const ProbeNoteEvent& n) noexcept;          // ipc thread only (single producer); false = queue full
    // The block that carried a queueParam ticket; nullopt on timeout.
    std::optional<AppliedPoint> waitApplied(uint64_t ticket, std::chrono::milliseconds timeout);
    int64_t uploadSchedule(std::unique_ptr<TimedSchedule> s,   // ipc thread only; returns baseSample;
                           std::optional<int64_t> anchorSample);// throws -32010 (previous schedule not finished) / -32015
    struct HoldResult { uint64_t carryingBlock; };
    void holdAtNextBoundary();                                 // UI thread (thread_check)
    HoldResult releaseOneBlockAndHold();                       // UI thread (thread_check)
    void releaseHold();
    void requestNoteOffsAndStop(int32_t extraBlocks);          // UI thread (FR-015 steps 1-3)
    [[nodiscard]] Stats stats() const noexcept;                // atomics: blocks, samples, lastLatenessNs (provisional)

private:
    static constexpr std::size_t kLiveQueueSize = 1024;        // plan §3.2.5 "Live points"
    static constexpr std::size_t kWavRingFrames = 1u << 20;    // plan §3.2.5 "WAV"
    static constexpr std::size_t kRetiredSize = 8;             // plan §3.2.5 "Schedule ownership"
    static constexpr std::size_t kReportedSize = 1u << 14;     // output parameter points (FR-030 "values reported")
    static constexpr std::size_t kTicketSlots = 1024;          // >= kLiveQueueSize: a ticket in flight keeps its slot
    static constexpr std::size_t kNoteWords = 16 * 128 / 64;   // the 16 x 128 sounding-note bit set

    // Audio thread.
    void audioMain() noexcept;
    void runBlock(uint64_t block, int64_t startNs); // not noexcept: a throwing process() reaches audioMain's catch
    void takePendingSchedule() noexcept;
    void applySchedule(uint64_t block, int64_t blockStart, int64_t startNs) noexcept;
    void drainLiveParams(uint64_t block, int64_t blockStart) noexcept;
    void drainLiveNotes(int64_t blockStart) noexcept;
    void addStopNoteOffs(int64_t blockStart) noexcept;
    bool addParamPoint(Steinberg::Vst::ParamID id, int32_t sampleOffset, double value) noexcept;
    bool addNoteEvent(bool on, int16_t channel, int16_t pitch, float velocity, int32_t sampleOffset, int64_t blockStart,
                      bool live) noexcept;
    void sortEventsAndTrackNotes() noexcept;
    void publishOutputs(int64_t blockStart) noexcept;
    // Writer thread.
    void writerMain() noexcept;
    void writerDrain();
    void writerFinish();
    void logContext(const char* which, uint64_t block, const Steinberg::Vst::ProcessContext& ctx);

    Steinberg::Vst::IAudioProcessor& proc_;
    Steinberg::Vst::IComponent& comp_;
    ThreadLog& log_;
    UiDispatcher& ui_;
    const double sampleRate_;
    const int64_t sampleRateInt_;
    const int32_t blockSize_;
    const int32_t maxParams_;
    Steinberg::Vst::IEditController* controller_ = nullptr;

    // Process buffers: sized in start(), touched by the audio thread only while it runs (audioclient.h:91-94 model).
    Steinberg::Vst::HostProcessData data_;
    Steinberg::Vst::ParameterChanges inParams_;
    Steinberg::Vst::ParameterChanges outParams_;
    Steinberg::Vst::EventList events_;
    Steinberg::Vst::ProcessContext context_ {};
    Steinberg::Vst::ProcessContext context0_ {};      // block 0, published by blocks_ (release)
    Steinberg::Vst::ProcessContext lastContext_ {};   // read after the audio thread has joined
    uint64_t lastBlock_ = 0;                          // ditto

    // Queues (each allocated once in the constructor).
    std::unique_ptr<SpscQueue<ProbeParamPoint, kLiveQueueSize>> paramQueue_;  // UI -> audio
    std::unique_ptr<SpscQueue<ProbeNoteEvent, kLiveQueueSize>> noteQueue_;    // ipc -> audio
    std::unique_ptr<SpscQueue<std::array<float, 2>, kWavRingFrames>> wavRing_; // audio -> writer
    std::unique_ptr<SpscQueue<TimedSchedule*, kRetiredSize>> retired_;        // audio -> writer
    std::unique_ptr<SpscQueue<ProbeParamPoint, kLiveQueueSize>> toUi_;        // audio -> writer (toController entries)
    std::unique_ptr<SpscQueue<TimedEntry, kLiveQueueSize>> liveApplied_;      // audio -> writer (log only)
    std::unique_ptr<SpscQueue<ProbeParamPoint, kReportedSize>> reported_;     // audio -> writer (log only)

    // Schedule hand-off (plan §3.2.5 "Schedule ownership").
    std::atomic<TimedSchedule*> pending_ {nullptr};
    std::atomic<bool> activeDone_ {true};
    TimedSchedule* active_ = nullptr;        // audio thread
    TimedSchedule* retireCarry_ = nullptr;   // audio thread: retired_ was full
    std::size_t cursor_ = 0;                 // audio thread
    bool activeFinished_ = true;             // audio thread
    bool hasLastUpload_ = false;             // ipc thread
    int64_t lastUploadFirst_ = 0;            // ipc thread
    int64_t lastUploadLast_ = 0;             // ipc thread

    // Live points: the n-th point pushed has ticket n (one producer, FIFO), so the audio thread counts pops.
    uint64_t pushedParams_ = 0;              // UI thread
    uint64_t poppedParams_ = 0;              // audio thread
    bool haveCarryParam_ = false;            // audio thread: popped but did not fit this block
    ProbeParamPoint carryParam_ {};
    uint64_t carryParamTicket_ = 0;
    bool haveCarryNote_ = false;
    ProbeNoteEvent carryNote_ {};
    uint64_t blockMaxTicket_ = 0;            // audio thread
    std::atomic<uint64_t> appliedTicket_ {0};
    std::array<std::atomic<uint64_t>, kTicketSlots> slotTicket_ {};
    std::array<std::atomic<uint64_t>, kTicketSlots> slotBlock_ {};
    std::array<std::atomic<int64_t>, kTicketSlots> slotSample_ {};

    std::array<uint64_t, kNoteWords> sounding_ {};   // audio thread

    // Threads, timers and the thread_check events (HANDLEs as void*, so this header needs no windows.h).
    std::thread audio_;
    std::thread writer_;
    void* audioTimer_ = nullptr;
    void* writerTimer_ = nullptr;
    void* uiWaitTimer_ = nullptr;
    void* holdReached_ = nullptr;
    void* holdRelease_ = nullptr;
    std::unique_ptr<WavWriter> wav_;
    std::vector<float> wavLeft_;             // writer thread scratch, sized in start()
    std::vector<float> wavRight_;
    std::shared_ptr<std::atomic<bool>> uiAlive_; // false once stopped: a late UI closure skips the controller

    bool started_ = false;                   // UI thread
    std::atomic<bool> running_ {false};
    std::atomic<bool> stopRequested_ {false};
    std::atomic<bool> abort_ {false};
    std::atomic<bool> audioExited_ {false};
    std::atomic<int32_t> extraBlocks_ {2};
    int stopPhase_ = 0;                      // audio thread: 0 running, 1 note offs, 2 extra blocks
    int32_t extraLeft_ = 0;                  // audio thread

    // thread_check.
    std::atomic<bool> holdRequested_ {false};
    std::atomic<int32_t> holdCmd_ {0};      // UI -> audio while held: 0 stay, 1 run one block, 2 release
    std::atomic<uint64_t> heldGen_ {0};     // audio: +1 each time it enters a hold
    std::atomic<uint64_t> heldAtBlock_ {0}; // audio: the block it holds before
    bool holdActive_ = false;                // UI thread
    int64_t holdStartNs_ = 0;                // UI thread

    // Published by the audio thread.
    std::atomic<uint64_t> blocks_ {0};
    std::atomic<int64_t> currentSample_ {0}; // the first sample of the next block to run
    std::atomic<uint64_t> lateBlocks_ {0};
    std::atomic<int64_t> lastLatenessNs_ {0};
    std::atomic<bool> ringOverflow_ {false};
    std::atomic<uint64_t> droppedWavFrames_ {0};
    std::atomic<uint64_t> lateEntries_ {0};      // schedule entries applied after their sample: a failed run
    std::atomic<uint64_t> droppedPoints_ {0};    // schedule points with no room: a failed run
    std::atomic<uint64_t> droppedToUi_ {0};      // controller halves lost: a failed run
    std::atomic<uint64_t> droppedLogOnly_ {0};   // live_applied / reported lines lost (log only)
    std::atomic<uint64_t> processErrors_ {0};    // process() returned other than kResultOk
    std::atomic<int64_t> noteOffsNs_ {0};
    std::atomic<uint64_t> noteOffsBlock_ {0};
    std::atomic<uint32_t> noteOffsCount_ {0};
    std::atomic<int64_t> lastBlockEndNs_ {0};
    std::atomic<uint64_t> wavFrames_ {0};        // writer thread

    // Writer thread: what it has already reported.
    bool context0Logged_ = false;
    bool overflowLogged_ = false;
    uint64_t lateEntriesLogged_ = 0;
    uint64_t droppedPointsLogged_ = 0;
    uint64_t droppedToUiLogged_ = 0;
    uint64_t droppedLogOnlyLogged_ = 0;
    uint64_t processErrorsLogged_ = 0;
};

} // namespace KrateDemo::Probe
