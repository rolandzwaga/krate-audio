// Krate Demo host: the processing loop and its audio thread (plan §3.15, §3.4 continuations, PD4 to PD8, PD18;
// FR-020 to FR-029, FR-141 to FR-144, DS6).
//
// Block loop (audio thread): scheduledNs = t0 + (n / sr) * 1e9 + (n % sr) * 1e9 / sr with n = k * blockSize, in
// std::int64_t (lateness never accumulates); wait with sync::PacingTimer in realtime, run at once in unpaced; fill
// ProcessContext (sampleRate, tempo, time signature, kPlaying | kTempoValid | kTimeSigValid | kProjectTimeMusicValid,
// projectTimeSamples = startSample + k * blockSize, projectTimeMusic = projectTimeSamples * tempo / (60 * sampleRate));
// clear inputs and set silenceFlags; fold live points (PD6: one point per parameter at offset 0, the last value wins,
// before the block's scheduled points); apply the ScheduleCursor (params into FixedParameterChanges, notes through
// NoteTracker into the EventList); process; push the output to the AudioRing, each applied param entry to the Mirror,
// the log records to HostLog; increment the block counter (release). The audio thread never allocates, posts, signals
// or writes stdout.
//
// Stop: the next block carries the note-offs (offset 0), then tailBlocks more (default ceil(min(tail, 10 s) /
// blockSize) when getTailSamples is finite and not kInfiniteTail, else 2), then audioDone (release) and the thread
// returns. The writer (serviceOnWriter) drains, finalises the WAV (step wav_closed, thread writer) and posts the last
// step to the UI thread, which joins the returned audio thread, calls setProcessing(false) and setActive(false), runs
// the final mirror drain and completes the pending reply (steps: audio, audio, writer, ui, ui; SC-036).
//
// The run state (stopped, starting, running, stopping) is written only on the UI thread. The ledger, the start queue
// and the three values the IPC thread validates against (blockSize, maxPointsPerBlock, maxEventsPerBlock) sit behind
// one sync::Mutex, scheduleMutex_ (never taken by the audio thread).
//
// Pending replies: the caller (HostMethods, the request's IPC step) records each PendingReply with
// RpcServer::addPending before handing it here; ProcessLoop answers it with RpcServer::completePending.
//
// Slates (specs/krate-demo-phase9 PD5, PD6): an applied slate entry pushes a SlateSignal into the run's 16-slot ring
// (audio -> UI) and into the run's bounded slate log (16 signals, never wrapped; later ones counted in
// slateLogOverflow); a full ring records the slateId among the run's dropped signals (tasks correction 6). The UI drain
// hands each popped signal to the bound SlateTarget with the run's RunClock, or logs it ("slate", "no target") and
// drops it when none is bound (correction 5); the stop's last UI step calls runEnded after the final drain. An upload
// posts prepareSlate per slate entry to the UI thread before it is published to the audio thread. The audio thread
// never waits, locks or allocates for a slate.
#pragma once

#include "errors.h"
#include "process_config.h"
#include "rpc_server.h"
#include "schedule.h"

#include "pluginterfaces/vst/vsttypes.h"

#include <nlohmann/json.hpp>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace Krate::DemoHost {

class HostLog;
struct AudioLogRecord;
class PluginSession;
class UiDispatcher;
struct DumpSnapshot;

// Who set a live point (PD6): param.set (Host) or the handler's performEdit (Plugin).
enum class Origin : std::uint8_t { Host, Plugin };

// The slate lifecycle (specs/krate-demo-phase9 plan PD5, PD6): the audio thread pushes a SlateSignal when a slate entry
// is applied; the UI thread hands it to the bound SlateTarget (the editor window), which shows the slate and stamps it
// with the run's RunClock. SlateTarget is UI thread only except acceptsSlates().
struct SlateSignal { std::uint32_t run; std::uint32_t slateId; std::int64_t scheduledSample;
                     std::int64_t appliedSample; std::int64_t block; };
struct SlateRequest { std::uint32_t slateId; std::uint32_t token; std::uint32_t holdMs; std::int64_t scheduledSample; };
struct RunClock { std::uint32_t run; std::int64_t startSample; std::int64_t t0Ns; std::uint32_t sampleRate; bool paced;
                  std::int64_t lastBlockEndSample; };
class SlateTarget {
public:
    virtual ~SlateTarget() = default;
    [[nodiscard]] virtual bool acceptsSlates() const noexcept = 0;            // any thread: an atomic, true while open
    virtual void prepareSlate(const SlateRequest& request) = 0;               // UI: render the surface ahead
    virtual void slateReached(const SlateSignal& signal, const RunClock& clock) = 0; // UI: show, stamp, arm the hold
    virtual void runEnded(std::uint32_t run) = 0;                             // UI: report every slate never reached
};

class ProcessLoop {
public:
    ProcessLoop(HostLog& log, UiDispatcher& dispatcher, PluginSession& session);
    ~ProcessLoop();
    ProcessLoop(const ProcessLoop&) = delete;
    ProcessLoop& operator=(const ProcessLoop&) = delete;

    void bindServer(RpcServer& server) noexcept; // once, by HostApp::start (the server needs HostMethods first)
    void bindSlateTarget(SlateTarget* target) noexcept; // UI thread, before any run (PD6); nullptr unbinds

    // UI thread: refuse processing_active unless stopped (run state checked HERE, on UI); re-run the ledger over the
    // start queue with the new values (PD5; block_capacity_exceeded with data.uploadId, data.index, nothing changed);
    // then setProcessing(false) / setActive(false) if active, setBusArrangements, setupProcessing, allocate
    // everything. The result is the full effective configuration.
    Outcome<nlohmann::json> configure(PluginSession& session, const ProcessConfig& requested);
    [[nodiscard]] ProcessConfig config() const; // any thread except audio: the effective configuration

    // UI continuation of process.start (plan §3.4): re-checks the run state and every queued entry against
    // startSample and the current dump, setActive(true), setProcessing(true), hands the batches over, opens the WAV,
    // starts the audio thread, completes `pending` ({run, startSample, queuedEntries}) or answers its refusal.
    void beginStart(const PendingReply& pending, const std::filesystem::path& wav, std::int64_t startSample);
    // IPC thread: sets the stop request (release) and records `pending`; the writer and the UI thread finish it.
    void requestStop(PendingReply pending);
    // UI thread, the shutdown chain: stops a processing run as requestStop does and runs `onUi` on the UI thread after
    // the stop's last step (at once, posted, when nothing is processing).
    void stopThen(std::function<void()> onUi);

    // IPC thread: validateUpload against a snapshot of the dump and the current values under scheduleMutex_, then
    // upload. The result is schedule.upload's ({uploadId, accepted, firstSample, lastSample, transitions}).
    Outcome<nlohmann::json> scheduleUpload(const nlohmann::json& params, std::shared_ptr<const DumpSnapshot> dump);
    // IPC thread (tests: any thread but audio); the upload ID. No validation: the batch is committed to the ledger,
    // prepareSlate is posted for each slate entry (tasks correction 4) and the batch is placed.
    Outcome<std::uint32_t> upload(std::unique_ptr<ScheduleBatch> batch);
    std::uint32_t clear();                                                // IPC thread; entries dropped
    void requestPanic(PendingReply pending); // IPC thread; the reply comes from pollOnIpc's ring poll
    void pollOnIpc();                        // IPC loop iteration: pops the released-notes ring of a pending panic

    void enqueueLivePoint(std::int32_t dumpIndex, Steinberg::Vst::ParamID id, double value, Origin origin); // UI
    // UI thread, param.set (FR-031): queues a host live point and, while a run processes, waits until the audio thread
    // has taken it and returns the run's block index that carries it (at most one block period; the audio thread
    // never waits). Empty when the point is held for the next start (stopped, a stop requested, or the run ended
    // before a block took it; FR-143).
    [[nodiscard]] std::optional<std::int64_t> enqueueHostLivePointForReply(std::int32_t dumpIndex,
                                                                           Steinberg::Vst::ParamID id, double value);
    // UI thread, stopped only (spec B-4): the live points held for the next start reach the processor through the
    // SDK's parameter flush (process with numSamples 0 and no audio buses), so a state.capture holds them. The points
    // stay held for the next start's first block (FR-143). A point is sent by the first flush after it was set and by no
    // later one (specs/krate-demo-phase25 FR-021). No-op while a run processes or when nothing is left to send.
    void flushStoppedLivePoints();
    // UI thread, stopped only (spec B-4): a state that replaces the plugin's (state.apply, state.reset, preset.load)
    // supersedes the held live points, so neither a later flush nor the next start re-applies them.
    void dropStoppedLivePoints(const char* reason);
    void serviceOnWriter();                              // writer thread, every 1 ms (plan §3.10)
    // Writer thread: one host.error per handler call the plugin made from inside process() (plan §3.17).
    void reportHandlerCallsOnAudio(const std::vector<AudioLogRecord>& calls);
    void setLatencySamples(std::uint32_t samples) noexcept; // UI thread (kLatencyChanged re-read)

    [[nodiscard]] bool stopped() const noexcept;    // UI thread: run state == stopped
    [[nodiscard]] bool processing() const noexcept; // any thread: an audio thread runs (starting..stopping)
    [[nodiscard]] nlohmann::json stats() const;     // process.stats' result
    [[nodiscard]] nlohmann::json lastBlock() const; // {run, index, projectTimeSamples} or null (state.capture)
    [[nodiscard]] std::int64_t blockCounter() const noexcept; // atomic; heartbeat `audioBlock`
    // UI thread: the slateIds of the last run's applied slate entries whose signal the full ring did not take, at
    // most 16 (tasks correction 6). Complete once the run's final drain has run, i.e. from runEnded on, until the
    // next start; empty before the first run.
    [[nodiscard]] std::vector<std::uint32_t> droppedSlateIds() const;

private:
    friend struct HostTestAccess;

    void audioMain(); // the audio thread
    // HostTestAccess only, after the run stopped (PD5): the last run's slate log and its overflow count.
    [[nodiscard]] std::vector<SlateSignal> slateLog() const;
    [[nodiscard]] std::uint32_t slateLogOverflow() const noexcept;
    // HostTestAccess only, while a run processes: the next start replaces the run's resources. The live points that the
    // audio thread has not taken yet, and whether a stop has been requested of the run.
    [[nodiscard]] std::size_t livePointsWaiting() const noexcept;
    [[nodiscard]] bool stopRequested() const noexcept;

    HostLog& log_;
    UiDispatcher& dispatcher_;
    PluginSession& session_;
    RpcServer* server_ = nullptr;
    SlateTarget* slateTarget_ = nullptr; // the editor window (PD6); bound before any run, read on ui and ipc

    // The run state, scheduleMutex_, the run resources and the atomics the threads share (process_loop.cpp).
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace Krate::DemoHost
