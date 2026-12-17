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
#pragma once

#include "errors.h"
#include "process_config.h"
#include "rpc_server.h"
#include "schedule.h"

#include "pluginterfaces/vst/vsttypes.h"

#include <nlohmann/json.hpp>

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

class ProcessLoop {
public:
    ProcessLoop(HostLog& log, UiDispatcher& dispatcher, PluginSession& session);
    ~ProcessLoop();
    ProcessLoop(const ProcessLoop&) = delete;
    ProcessLoop& operator=(const ProcessLoop&) = delete;

    void bindServer(RpcServer& server) noexcept; // once, by HostApp::start (the server needs HostMethods first)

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
    Outcome<std::uint32_t> upload(std::unique_ptr<ScheduleBatch> batch); // IPC thread; the upload ID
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
    // stay held for the next start's first block (FR-143). No-op while a run processes or when nothing is held.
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

private:
    friend struct HostTestAccess;

    void audioMain(); // the audio thread

    HostLog& log_;
    UiDispatcher& dispatcher_;
    PluginSession& session_;
    RpcServer* server_ = nullptr;

    // The run state, scheduleMutex_, the run resources and the atomics the threads share (process_loop.cpp).
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace Krate::DemoHost
