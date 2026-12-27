// Krate Demo host: the processing loop and its audio thread (plan §3.15, §3.4 continuations, PD4 to PD8, PD18;
// FR-020 to FR-029, FR-034, FR-035, FR-039, FR-054, FR-141 to FR-144, DS6).
//
// Threads and what each one owns:
//   ui     the run state, configure, the start continuation, the stop's last step, the panic replies, the mirror drains
//          and schedule.applied, the live-point producer side (PD6) and the resources of a run (allocated at start).
//   ipc    schedule.upload / schedule.clear (under scheduleMutex_), the stop and panic requests, the panic reports.
//   audio  the block loop: no lock, no allocation, no post, no signal, no stdout (FR-029, PD8).
//   writer the AudioRing into the WAV, the WAV's finalisation (step wav_closed) and the drain posts (PD8).
//
// The schedule of a run lives in kMaxBatchesPerRun run slots. The IPC thread appends a batch to the next slot and
// publishes the slot count; the audio thread adopts published slots into its ScheduleCursor at block starts. The
// boundary between the two is fence_: (sample << 1) | pending, where sample is the first transport sample the audio
// thread has not yet begun (the end of the block in progress) and pending marks a schedule.clear the audio thread has
// not yet carried out. schedule.clear counts, under scheduleMutex_, the entries at or after that sample in the slots
// below its limit and sets pending; the audio thread, at its next block start, drops everything it holds up to that
// limit, so the count is exactly what is dropped (FR-038). An upload is validated against the same sample (FR-033), so
// its entries always lie at or after the block that adopts it.
//
// One index table per run (specs/krate-demo-phase25 FR-020): the audio side's tables (the block's parameter queues, the
// live points' fold, the mirror's slots) are addressed by dump index and sized at the start, but the plugin may report
// another parameter list during the run. So the run keeps the dump it started with (RunResources::dump on ui, runDump_
// on ipc: one immutable object), and each door into the run (scheduleUpload, enqueueLive, enqueueHostLiveForReply)
// takes its index from that dump, by ParamID; -1 is a parameter the run does not know, addressed by its ID alone.
#include "process_loop.h"

#include "audio_ring.h"
#include "capacity_ledger.h"
#include "controller_tracker.h"
#include "fixed_param_changes.h"
#include "host_clock.h"
#include "host_log.h"
#include "host_sync.h"
#include "mirror.h"
#include "note_tracker.h"
#include "plugin_session.h"
#include "spsc_ring.h"
#include "test_seams.h"
#include "ui_dispatcher.h"
#include "wav_writer.h"

#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include "pluginterfaces/vst/vstspeaker.h"
#include "public.sdk/source/vst/hosting/eventlist.h"
#include "public.sdk/source/vst/hosting/processdata.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace Krate::DemoHost {

namespace {

using json = nlohmann::json;
namespace Vst = Steinberg::Vst;

constexpr std::int64_t kNsPerSecond = 1'000'000'000;
constexpr std::uint64_t kMaxTailSeconds = 10;        // FR-027: a finite tail is covered up to 10 s
constexpr std::uint32_t kUnknownTailBlocks = 2;      // FR-027: kInfiniteTail, or no plugin to ask
constexpr std::int64_t kBackoffStepNs = 200'000;     // unpaced, WAV ring full: one step of the audio thread's own timer
constexpr std::int64_t kBackoffLimitNs = 50'000'000; // unpaced: the longest one block waits for ring space
constexpr std::size_t kMaxReleasedNotes = std::size_t{16} * 128; // every channel x every note
constexpr std::size_t kReleaseRingCapacity = kMaxReleasedNotes + ControllerTracker::kMaxMembers + 1; // ... and the End
constexpr std::uint8_t kOriginHost = 0;              // host_log.h kAudioLogLivePoint origins
constexpr std::uint8_t kOriginPlugin = 1;
constexpr int kLastBlockReadTries = 1000;
constexpr std::size_t kLiveAckSlots = 64; // FR-031: a power of two; one param.set token waits at a time
constexpr auto kLiveAckPoll = std::chrono::microseconds{100}; // FR-031: the UI thread's wait step (never the audio's)
constexpr std::size_t kSlateRingCapacity = 16;  // specs/krate-demo-phase9 PD5: slate signals, audio -> ui
constexpr std::size_t kSlateRecordSlots = 16;   // PD5's slate log and tasks correction 6's dropped-signal record

// FR-027's default tail-block count.
std::uint32_t defaultTailBlocks(std::uint32_t tailSamples, const ProcessConfig& config) noexcept
{
    if (tailSamples == Vst::kInfiniteTail)
        return kUnknownTailBlocks;
    const std::uint64_t cap = kMaxTailSeconds * config.sampleRate;
    const std::uint64_t tail = std::min<std::uint64_t>(tailSamples, cap);
    const std::uint64_t blockSize = config.blockSize > 0 ? config.blockSize : 1;
    return static_cast<std::uint32_t>((tail + blockSize - 1) / blockSize);
}

// FR-022: the offset of sample n from t0, exact in integers (the remainder term stays below sampleRate * 1e9).
std::int64_t offsetNs(std::int64_t samples, std::int64_t sampleRate) noexcept
{
    return (samples / sampleRate) * kNsPerSecond + ((samples % sampleRate) * kNsPerSecond) / sampleRate;
}

std::uint64_t silentMask(std::int32_t channels) noexcept
{
    if (channels <= 0)
        return 0;
    if (channels >= 64)
        return ~std::uint64_t{0};
    return (std::uint64_t{1} << channels) - 1;
}

Vst::Event noteEvent(bool on, std::int16_t channel, std::int16_t pitch, float velocity, std::int32_t offset) noexcept
{
    Vst::Event event{};
    event.busIndex = 0;
    event.sampleOffset = offset;
    if (on) {
        event.type = Vst::Event::kNoteOnEvent;
        event.noteOn.channel = channel;
        event.noteOn.pitch = pitch;
        event.noteOn.tuning = 0.0f;
        event.noteOn.velocity = velocity;
        event.noteOn.length = 0;
        event.noteOn.noteId = -1;
    } else {
        event.type = Vst::Event::kNoteOffEvent;
        event.noteOff.channel = channel;
        event.noteOff.pitch = pitch;
        event.noteOff.velocity = velocity;
        event.noteOff.noteId = -1;
        event.noteOff.tuning = 0.0f;
    }
    return event;
}

// host_log.h's name of a controller or program entry; the other kinds never ask.
constexpr ControllerLogKind controllerLogKindOf(ScheduleEntry::Kind kind) noexcept
{
    switch (kind) {
    case ScheduleEntry::Kind::ControlChange: return ControllerLogKind::ControlChange;
    case ScheduleEntry::Kind::PitchBend: return ControllerLogKind::PitchBend;
    case ScheduleEntry::Kind::ChannelPressure: return ControllerLogKind::ChannelPressure;
    case ScheduleEntry::Kind::ProgramChange:
    case ScheduleEntry::Kind::Param:
    case ScheduleEntry::Kind::NoteOn:
    case ScheduleEntry::Kind::NoteOff:
    case ScheduleEntry::Kind::Slate: break;
    }
    return ControllerLogKind::ProgramChange;
}

// A transport sample as schedule.upload carries it: a non-negative integer or a decimal string of one.
bool parseSample(const json& value, std::int64_t& out)
{
    constexpr std::int64_t kMax = (std::numeric_limits<std::int64_t>::max)();
    if (value.is_number_unsigned()) {
        const auto v = value.get<std::uint64_t>();
        if (v > static_cast<std::uint64_t>(kMax))
            return false;
        out = static_cast<std::int64_t>(v);
        return true;
    }
    if (value.is_number_integer()) {
        out = value.get<std::int64_t>();
        return out >= 0;
    }
    if (!value.is_string())
        return false;
    const auto& text = value.get_ref<const std::string&>();
    if (text.empty() || text.size() > 19)
        return false;
    std::int64_t v = 0;
    for (const char c : text) {
        if (c < '0' || c > '9')
            return false;
        const std::int64_t digit = c - '0';
        if (v > (kMax - digit) / 10)
            return false;
        v = v * 10 + digit;
    }
    out = v;
    return true;
}

std::string utf8Of(const std::filesystem::path& path)
{
    const std::u8string text = path.u8string();
    return {reinterpret_cast<const char*>(text.data()), text.size()};
}

// FR-003: setProcessing's kNotImplemented (and any other result but kResultOk) is logged, never an error.
void logCall(HostLog& log, const char* call, Steinberg::tresult result)
{
    if (result != Steinberg::kResultOk)
        log.line("process_call", json{{"call", call}, {"result", static_cast<int>(result)}});
}

HostError hostError(HostErrorName name, std::string message, std::string path, json data = json::object())
{
    return HostError{.name = name, .message = std::move(message), .path = std::move(path), .data = std::move(data)};
}

} // namespace

// ------------------------------------------------------------------------------
// Impl
// ------------------------------------------------------------------------------

struct ProcessLoop::Impl {
    enum class RunState : std::uint8_t { Stopped, Starting, Running, Stopping };
    enum class WriterPhase : std::uint8_t { Idle, Active };
    enum class ReleaseTo : std::uint8_t { Panic, Stop };

    // One live point (PD6), UI -> audio.
    struct LivePoint {
        std::int32_t dumpIndex = -1;
        Vst::ParamID id = 0;
        double value = 0.0;
        std::uint8_t origin = kOriginHost;
        std::uint64_t ack = 0; // FR-031: param.set's token, answered with the block that takes the point (0: none)
        bool flushed = false;  // held while stopped: a state.capture has sent it (specs/krate-demo-phase25 FR-021)
    };

    // What schedule.applied reports beyond ScheduleBatch's own counters, per run slot. The audio thread writes the
    // atomics before the batch's appliedCount / droppedCount (release); the UI thread reads them after (acquire).
    struct SlotState {
        std::atomic<std::uint32_t> mismatches{0};
        std::atomic<std::int64_t> firstApplied{-1};
        std::atomic<std::int64_t> lastApplied{-1};
        bool finalSent = false; // UI thread

        void reset() noexcept
        {
            mismatches.store(0, std::memory_order_relaxed);
            firstApplied.store(-1, std::memory_order_relaxed);
            lastApplied.store(-1, std::memory_order_relaxed);
            finalSent = false;
        }
    };

    // FR-035: one applied point entry (isPoint) of the block, held until the block's process() has returned.
    struct AppliedParam {
        MirrorEntry entry{};
        ScheduleBatch* batch = nullptr;
        std::int32_t completes = -1; // param entries: the position of the transition whose last entry this is, or -1
    };

    // One item of a panic's report, audio -> ipc: the notes, then the controllers, then the End. The End is pushed after
    // the block's process() and mirror hand-off, so whoever sees it finds every returned value in the mirror.
    struct ReleaseReport {
        enum class Kind : std::uint8_t { Note, Controller, End };
        Kind kind = Kind::End;
        std::int16_t channel = 0; // Note
        std::int16_t pitch = 0;   // Note
        Vst::ParamID id = 0;      // Controller
        double value = 0.0;       // Controller: the default it went back to
    };

    // One entry of the stop's list of returned controllers.
    struct ReturnedParam {
        Vst::ParamID id = 0;
        double value = 0.0;
    };

    // Everything one run uses, allocated on the UI thread at start (FR-029), read-only for the audio and writer threads
    // except the fields each of them owns, freed at the next start.
    struct RunResources {
        ProcessConfig config;
        std::shared_ptr<const DumpSnapshot> dump; // the dump the run started with (the file comment); ui
        std::int64_t startSample = 0;
        std::uint32_t tailBlocks = 0;
        std::uint32_t run = 0;
        std::uint32_t ringBlocks = 1;
        std::uint32_t channels = 2;
        Vst::IComponent* component = nullptr;
        Vst::IAudioProcessor* processor = nullptr;
        Vst::HostProcessData data;
        Vst::ProcessContext context{};
        FixedParameterChanges params;
        Vst::EventList events;
        ScheduleCursor cursor;
        std::unique_ptr<AudioRing> ring;
        std::unique_ptr<SpscRing<LivePoint>> live;
        // FR-031: per token slot, the block that took a param.set point (audio writes the block, then the token with
        // release; the UI thread reads the token with acquire, then the block). One token waits at a time.
        std::unique_ptr<std::atomic<std::uint64_t>[]> liveAckToken;
        std::unique_ptr<std::atomic<std::int64_t>[]> liveAckBlock;
        std::size_t liveAckMask = 0;
        WavWriter wav;
        bool wavOpen = false;        // UI at start, writer after
        bool wavWriteFailed = false; // writer
        std::vector<float> silence;  // the output pushed when the plugin has no output bus
        std::array<const float*, 2> silenceChannels{};
        // PD6 fold scratch per dump index (audio).
        std::vector<double> foldValue;
        std::vector<std::uint64_t> foldSeen;
        std::vector<Vst::ParamID> foldId;
        std::vector<std::uint8_t> foldOrigin;
        std::vector<std::int32_t> foldOrder;
        std::uint64_t foldStamp = 0;
        // FR-035: the block's applied point entries, handed to the mirror after its process() (audio). Sized to every
        // point the block's parameter queues can take, so an applied entry always has a place.
        std::vector<AppliedParam> appliedParams;
        std::size_t appliedParamCount = 0;
        ControllerTracker controllers; // the parameters controller entries left away from their defaults (audio)
        // What the stop returned: written by index by the audio thread, read by ui after the join. Room for every member
        // of `controllers`.
        std::vector<ReturnedParam> stopReturned;
        std::size_t stopReturnedCount = 0;
        // PD5: slate signals to the UI thread; the bounded slate log (tests read it after the run) and the slateIds whose
        // signal the full ring did not take (tasks correction 6). The audio thread writes a slot, then its count
        // (release), and only while the count is below the array's size: never wrapped. Readers take the count first.
        std::unique_ptr<SpscRing<SlateSignal>> slates;
        std::array<SlateSignal, kSlateRecordSlots> slateLog{};
        std::atomic<std::uint32_t> slateLogCount{0};
        std::atomic<std::uint32_t> slateLogOverflow{0}; // slate signals of the run the full log did not take
        std::array<std::uint32_t, kSlateRecordSlots> droppedSlates{};
        std::atomic<std::uint32_t> droppedSlateCount{0};
        // Audio thread.
        std::uint32_t adopted = 0;  // run slots handed to the cursor
        std::uint32_t slotHint = 0; // the slot the last applied entry came from
        std::uint64_t pushedBlocks = 0;
    };

    explicit Impl(ProcessLoop& loop)
        : owner(loop),
          releaseRing(std::make_unique<SpscRing<ReleaseReport>>(kReleaseRingCapacity)),
          scratchReleased(std::make_unique<SpscRing<NoteTracker::Released>>(NoteTracker::kReleasedRingCapacity))
    {
    }

    ProcessLoop& owner;

    // ---- under scheduleMutex_ (ipc and ui; never the audio thread)
    mutable sync::Mutex scheduleMutex_;
    ProcessConfig config_;
    CapacityLedger ledger_;
    std::vector<std::unique_ptr<ScheduleBatch>> queue_; // the start queue (FR-143), upload order
    std::uint32_t nextUploadId_ = 1;
    bool acceptingRun_ = false;       // uploads go to the run slots (a run processes and no stop was requested)
    std::shared_ptr<const DumpSnapshot> runDump_; // ... and the dump that run started with; null while none accepts
    bool starting_ = false;           // a start continuation is between its queue check and its hand-over
    std::int64_t startingSample_ = 0; // ... and its startSample
    std::uint32_t clearedBelow_ = 0;  // run slots below this were cleared whole by schedule.clear

    // ---- the run slots: written by ipc (under scheduleMutex_) and ui (start, retire), read by audio and ui
    std::array<std::unique_ptr<ScheduleBatch>, kMaxBatchesPerRun> runSlots;
    std::array<SlotState, kMaxBatchesPerRun> slotState;
    std::atomic<std::uint32_t> runCount{0};
    std::atomic<std::uint64_t> fence{0};
    std::atomic<std::uint32_t> clearLimit{0};
    std::atomic<std::uint32_t> panicAdoptedUpTo{0}; // run slots below this were dropped whole by a panic

    // ---- pending replies
    sync::Mutex pendingMutex;
    std::vector<PendingReply> stopPendings; // under pendingMutex
    std::atomic<bool> processing{false};    // written under pendingMutex (start, the stop's last step)
    std::vector<PendingReply> panicPendings; // ipc only
    json panicNotes = json::array();         // ipc only: what arrived of the panic being reported
    json panicControllers = json::array();   // ipc only

    // ---- ui only
    std::atomic<RunState> runState{RunState::Stopped};
    std::vector<std::function<void()>> continuations;
    std::vector<LivePoint> stoppedLive; // FR-143: for the first block of the next start
    std::vector<LivePoint> livePending; // PD6: values the full live ring did not take
    std::uint64_t liveAckNext = 0;      // FR-031: the last param.set token handed out
    std::uint32_t watchedUpTo = 0;
    std::uint64_t unboundSlates = 0; // slate signals popped with no SlateTarget bound (tasks correction 5)
    std::thread audioThread;
    std::unique_ptr<RunResources> res;
    Mirror mirror;
    NoteTracker tracker; // the audio thread's while a run processes; cleared on ui at start

    // ---- audio <-> others
    std::atomic<bool> stopRequested{false};
    std::atomic<bool> panicRequested{false};
    std::atomic<bool> abortRun{false};
    std::atomic<bool> audioDone{true};
    std::unique_ptr<SpscRing<ReleaseReport>> releaseRing;             // audio -> ipc (panic replies)
    std::unique_ptr<SpscRing<NoteTracker::Released>> scratchReleased; // audio only
    std::array<NoteTracker::Released, kMaxReleasedNotes> stopReleased{}; // audio, read by ui after the join
    std::size_t stopReleasedCount = 0;
    std::atomic<sync::ThreadRole> noteOffRole{sync::ThreadRole::Other};
    std::atomic<sync::ThreadRole> tailRole{sync::ThreadRole::Other};
    std::atomic<sync::ThreadRole> wavClosedRole{sync::ThreadRole::Other};

    // ---- statistics (FR-028), reset at each start
    std::atomic<std::uint32_t> runNumber{0};
    std::atomic<std::int64_t> blocks{0};
    std::atomic<std::uint32_t> runBlockSize{0};
    std::atomic<std::uint64_t> lateBlocks{0};
    std::atomic<std::int64_t> lastLateness{0};
    std::atomic<std::int64_t> maxLateness{0};
    std::atomic<std::uint64_t> wavFrames{0};
    std::atomic<std::uint64_t> wavOverflows{0};
    std::atomic<std::uint64_t> logBaseline{0};
    std::atomic<std::uint32_t> latency{0};
    std::atomic<std::int64_t> runT0Ns_{0}; // PD3 / PD5: the run's paced origin t0, stored by the audio thread (release)
    // The last processed block (FR-144): a seqlock written by the audio thread.
    std::atomic<std::uint32_t> lastSeq{0};
    std::atomic<std::uint32_t> lastRun{0};
    std::atomic<std::int64_t> lastIndex{0};
    std::atomic<std::int64_t> lastPts{0};

    // ---- writer
    std::atomic<WriterPhase> writerPhase{WriterPhase::Idle};
    std::atomic<bool> drainPosted{false};
    std::atomic<std::uint64_t> poppedBlocks{0};
    std::atomic<std::uint64_t> progress{0};     // audio: blocks that applied or dropped schedule entries
    std::atomic<std::uint64_t> progressSeen{0}; // ui: progress at the start of its last drain
    std::atomic<std::size_t> livePendingCount{0};
    std::vector<float> writerScratch;

    // ==============================================================================================================
    // Shared helpers
    // ==============================================================================================================

    void complete(const PendingReply& pending, const Outcome<json>& outcome)
    {
        if (owner.server_ != nullptr)
            owner.server_->completePending(pending.id, outcome);
    }

    // A host.log lifecycle line (plan §3.5): the host log file and the notification.
    void lifecycle(std::string_view event, const json& fields)
    {
        owner.log_.line(event, fields);
        if (owner.server_ != nullptr)
            owner.server_->notify("host.log", json{{"event", std::string(event)},
                                                   {"thread", sync::roleName(sync::thisThreadRole())},
                                                   {"fields", fields}});
    }

    [[nodiscard]] std::int64_t loopSampleLocked() const noexcept
    {
        return static_cast<std::int64_t>(fence.load() >> 1);
    }

    // The committed windows of PD5: the start queue's entries and, while a run accepts uploads, the run slots still
    // live (not cleared or panicked whole).
    void rebuildLedgerLocked()
    {
        ledger_.clear();
        if (acceptingRun_) {
            const std::uint32_t count = runCount.load(std::memory_order_relaxed);
            const std::uint32_t from = std::max(clearedBelow_, panicAdoptedUpTo.load(std::memory_order_acquire));
            for (std::uint32_t slot = from; slot < count; ++slot)
                ledger_.commit(runSlots[slot]->entries);
        }
        for (const std::unique_ptr<ScheduleBatch>& batch : queue_)
            ledger_.commit(batch->entries);
    }

    [[nodiscard]] std::optional<HostError> batchLimitLocked() const
    {
        const std::size_t held = acceptingRun_ ? runCount.load(std::memory_order_relaxed) : queue_.size();
        if (held < kMaxBatchesPerRun)
            return std::nullopt;
        return hostError(HostErrorName::BlockCapacityExceeded,
                         "more than " + std::to_string(kMaxBatchesPerRun) + " uploads in one run or start queue",
                         "/params", json{{"index", 0}, {"limit", kMaxBatchesPerRun}});
    }

    // Assigns the upload ID and hands the batch to the run (published to the audio thread) or the start queue.
    std::uint32_t placeLocked(std::unique_ptr<ScheduleBatch> batch)
    {
        const std::uint32_t uploadId = nextUploadId_++;
        batch->uploadId = uploadId;
        if (acceptingRun_) {
            const std::uint32_t slot = runCount.load(std::memory_order_relaxed);
            slotState[slot].reset();
            runSlots[slot] = std::move(batch);
            runCount.store(slot + 1); // publishes the slot (seq_cst: ordered against fence, see the file comment)
        } else {
            queue_.push_back(std::move(batch));
        }
        return uploadId;
    }

    void markStopRequested()
    {
        {
            sync::Lock lock(scheduleMutex_);
            acceptingRun_ = false; // later uploads queue for the next start
            runDump_.reset();
        }
        stopRequested.store(true, std::memory_order_release);
    }

    // ==============================================================================================================
    // Plugin calls (UI thread)
    // ==============================================================================================================

    void deactivate(Vst::IComponent& component, Vst::IAudioProcessor& processor)
    {
        // A loaded or recreated component is active and processing (plugin_session.h); one this loop configured or
        // stopped is not. Both calls are made either way: the session exposes no activation state.
        logCall(owner.log_, "setProcessing(false)", processor.setProcessing(0u));
        logCall(owner.log_, "setActive(false)", component.setActive(0u));
    }

    // FR-020: the main output bus takes the configured layout; every other bus keeps its own.
    bool applyArrangement(Vst::IComponent& component, Vst::IAudioProcessor& processor, bool mono)
    {
        const Steinberg::int32 ins = component.getBusCount(Vst::kAudio, Vst::kInput);
        const Steinberg::int32 outs = component.getBusCount(Vst::kAudio, Vst::kOutput);
        std::vector<Vst::SpeakerArrangement> inputs(static_cast<std::size_t>(std::max<Steinberg::int32>(ins, 0)));
        std::vector<Vst::SpeakerArrangement> outputs(static_cast<std::size_t>(std::max<Steinberg::int32>(outs, 0)));
        for (Steinberg::int32 i = 0; i < ins; ++i)
            static_cast<void>(processor.getBusArrangement(Vst::kInput, i, inputs[static_cast<std::size_t>(i)]));
        for (Steinberg::int32 i = 0; i < outs; ++i)
            static_cast<void>(processor.getBusArrangement(Vst::kOutput, i, outputs[static_cast<std::size_t>(i)]));
        if (!outputs.empty())
            outputs[0] = mono ? Vst::SpeakerArr::kMono : Vst::SpeakerArr::kStereo;
        const Steinberg::tresult result = processor.setBusArrangements(
            inputs.empty() ? nullptr : inputs.data(), ins, outputs.empty() ? nullptr : outputs.data(), outs);
        logCall(owner.log_, "setBusArrangements", result);
        return result == Steinberg::kResultOk;
    }

    bool applySetup(Vst::IAudioProcessor& processor, const ProcessConfig& config)
    {
        Vst::ProcessSetup setup{};
        setup.processMode = Vst::kRealtime; // both pacings (FR-022)
        setup.symbolicSampleSize = Vst::kSample32;
        setup.maxSamplesPerBlock = static_cast<Steinberg::int32>(config.blockSize);
        setup.sampleRate = static_cast<Vst::SampleRate>(config.sampleRate);
        const Steinberg::tresult result = processor.setupProcessing(setup);
        logCall(owner.log_, "setupProcessing", result);
        return result == Steinberg::kResultOk;
    }

    // ==============================================================================================================
    // process.configure (UI thread)
    // ==============================================================================================================

    // PD5: the start queue against new window and limits, in upload order, as validateUpload took it.
    [[nodiscard]] std::optional<HostError> revalidateLocked(const ProcessConfig& next) const
    {
        CapacityLedger trial;
        const std::uint32_t pointLimit = next.maxPointsPerBlock > 0 ? next.maxPointsPerBlock - 1 : 0;
        const std::uint32_t eventLimit = next.maxEventsPerBlock / 2;
        for (const std::unique_ptr<ScheduleBatch>& batch : queue_) {
            std::vector<ScheduleEntry> inUploadOrder = batch->entries;
            std::stable_sort(inUploadOrder.begin(), inUploadOrder.end(),
                             [](const ScheduleEntry& a, const ScheduleEntry& b) { return a.uploadOrder < b.uploadOrder; });
            if (const std::optional<std::size_t> over =
                    trial.firstOverflow(inUploadOrder, next.blockSize, pointLimit, eventLimit)) {
                const ScheduleEntry& entry = inUploadOrder[*over];
                const bool point = isPoint(entry.kind);
                const std::uint32_t limit = point ? pointLimit : eventLimit;
                return hostError(HostErrorName::BlockCapacityExceeded,
                                 "upload " + std::to_string(batch->uploadId) + " no longer fits: more than " +
                                     std::to_string(limit) + (point ? " points of one parameter" : " events") +
                                     " inside " + std::to_string(next.blockSize) + " consecutive samples",
                                 "/params",
                                 json{{"uploadId", batch->uploadId}, {"index", entry.uploadOrder}, {"limit", limit}});
            }
            trial.commit(inUploadOrder);
        }
        return std::nullopt;
    }

    Outcome<json> configure(PluginSession& session, const ProcessConfig& next)
    {
        using Result = Outcome<json>;
        if (runState.load() != RunState::Stopped) // the run state is the UI thread's (plan §3.15)
            return Result::failure(hostError(HostErrorName::ProcessingActive,
                                             "process.configure: a run is processing; stop it first", "/method"));

        std::optional<std::uint32_t> tailSamples;
        if (session.loaded() && session.component() != nullptr && session.processor() != nullptr) {
            Vst::IComponent& component = *session.component();
            Vst::IAudioProcessor& processor = *session.processor();
            deactivate(component, processor);
            if (!applyArrangement(component, processor, next.mono))
                return Result::failure(hostError(HostErrorName::InvalidConfiguration,
                                                 std::string("the plugin refuses the ") +
                                                     (next.mono ? "mono" : "stereo") + " output layout",
                                                 "/params/channels"));
            if (!applySetup(processor, next))
                return Result::failure(hostError(HostErrorName::InvalidConfiguration,
                                                 "the plugin refuses setupProcessing at " +
                                                     std::to_string(next.sampleRate) + " Hz, block " +
                                                     std::to_string(next.blockSize),
                                                 "/params/sampleRate"));
            tailSamples = processor.getTailSamples();
        }

        {
            sync::Lock lock(scheduleMutex_);
            const bool windowsChanged = next.blockSize != config_.blockSize ||
                                        next.maxPointsPerBlock != config_.maxPointsPerBlock ||
                                        next.maxEventsPerBlock != config_.maxEventsPerBlock;
            if (windowsChanged) {
                if (std::optional<HostError> refusal = revalidateLocked(next))
                    return Result::failure(std::move(*refusal));
            }
            config_ = next;
        }

        json result = configToJson(next);
        if (!next.tailBlocks.has_value())
            result["tailBlocks"] = tailSamples.has_value() ? defaultTailBlocks(*tailSamples, next) : kUnknownTailBlocks;
        return Result::success(std::move(result));
    }

    // ==============================================================================================================
    // process.start (UI continuation)
    // ==============================================================================================================

    // Every queued entry against startSample and the current dump (FR-143); on success the dump indices are remapped. A
    // controller or a program counts by the parameter its upload resolved it to, which must still be there and writable;
    // the plugin's mapping is not read again (specs/krate-demo-phase25 FR-004).
    [[nodiscard]] std::optional<HostError> checkQueueLocked(const DumpSnapshot& dump, std::int64_t startSample)
    {
        for (const std::unique_ptr<ScheduleBatch>& batch : queue_) {
            if (!batch->entries.empty() && batch->entries.front().sample < startSample) {
                const ScheduleEntry& entry = batch->entries.front(); // sorted by sample: the earliest
                return hostError(HostErrorName::ScheduleInPast,
                                 "upload " + std::to_string(batch->uploadId) + " holds an entry at sample " +
                                     std::to_string(entry.sample) + ", before startSample " +
                                     std::to_string(startSample),
                                 "/params/startSample",
                                 json{{"index", entry.uploadOrder},
                                      {"sample", std::to_string(entry.sample)},
                                      {"loopSample", std::to_string(startSample)}});
            }
            for (const ScheduleEntry& entry : batch->entries) {
                if (!isPoint(entry.kind))
                    continue;
                const auto found = dump.indexOf.find(entry.id);
                if (found == dump.indexOf.end())
                    return hostError(HostErrorName::UnknownParameter,
                                     "upload " + std::to_string(batch->uploadId) + " names parameter " +
                                         std::to_string(entry.id) + ", which the current dump does not list",
                                     "/params/startSample", json{{"id", entry.id}});
                if (entry.kind != ScheduleEntry::Kind::Param &&
                    (dump.flags[static_cast<std::size_t>(found->second)] & Vst::ParameterInfo::kIsReadOnly) != 0)
                    return hostError(HostErrorName::ParameterReadOnly,
                                     "upload " + std::to_string(batch->uploadId) + " moves parameter " +
                                         std::to_string(entry.id) + " by MIDI, which is read-only now",
                                     "/params/startSample");
            }
        }
        for (const std::unique_ptr<ScheduleBatch>& batch : queue_) {
            for (ScheduleEntry& entry : batch->entries) {
                if (isPoint(entry.kind))
                    entry.dumpIndex = dump.indexOf.at(entry.id);
            }
        }
        return std::nullopt;
    }

    static std::unique_ptr<RunResources> allocate(Vst::IComponent& component, Vst::IAudioProcessor& processor,
                                                  const ProcessConfig& config, std::int32_t dumpCount)
    {
        auto r = std::make_unique<RunResources>();
        const auto blockSize = static_cast<Steinberg::int32>(config.blockSize);
        r->config = config;
        r->component = &component;
        r->processor = &processor;
        r->data.prepare(component, blockSize, Vst::kSample32); // buffers for every audio bus
        r->data.processMode = Vst::kRealtime;
        r->data.symbolicSampleSize = Vst::kSample32;
        r->data.numSamples = blockSize;
        r->data.processContext = &r->context;
        r->data.inputParameterChanges = &r->params;
        r->data.outputParameterChanges = nullptr;
        r->data.inputEvents = &r->events;
        r->data.outputEvents = nullptr;
        r->params.configure(std::max<std::int32_t>(dumpCount, 1), static_cast<std::int32_t>(config.maxPointsPerBlock));
        r->appliedParams.resize(static_cast<std::size_t>(std::max<std::int32_t>(dumpCount, 1)) * config.maxPointsPerBlock);
        r->events.setMaxSize(static_cast<Steinberg::int32>(config.maxEventsPerBlock));
        r->cursor.configure(kMaxBatchesPerRun);
        const bool hasOutput = r->data.numOutputs > 0 && r->data.outputs[0].numChannels > 0;
        r->channels = hasOutput ? static_cast<std::uint32_t>(r->data.outputs[0].numChannels) : 2u;
        r->silence.assign(config.blockSize, 0.0f);
        r->silenceChannels = {r->silence.data(), r->silence.data()};
        r->ringBlocks = resolvedWavRingBlocks(config);
        r->ring = std::make_unique<AudioRing>(r->ringBlocks, config.blockSize, r->channels);
        r->live = std::make_unique<SpscRing<LivePoint>>(kLiveRingCapacity);
        r->slates = std::make_unique<SpscRing<SlateSignal>>(kSlateRingCapacity);
        r->liveAckMask = kLiveAckSlots - 1;
        r->liveAckToken = std::make_unique<std::atomic<std::uint64_t>[]>(kLiveAckSlots);
        r->liveAckBlock = std::make_unique<std::atomic<std::int64_t>[]>(kLiveAckSlots);
        const auto params = static_cast<std::size_t>(std::max<std::int32_t>(dumpCount, 0));
        r->foldValue.assign(params, 0.0);
        r->foldSeen.assign(params, 0);
        r->foldId.assign(params, 0);
        r->foldOrigin.assign(params, kOriginHost);
        r->foldOrder.assign(params, 0);
        return r;
    }

    void beginStart(const PendingReply& pending, const std::filesystem::path& wavPath, std::int64_t startSample)
    {
        using Result = Outcome<json>;
        if (runState.load() != RunState::Stopped) {
            complete(pending, Result::failure(hostError(HostErrorName::ProcessingActive,
                                                        "process.start: a run is processing", "/method")));
            return;
        }
        PluginSession& session = owner.session_;
        Vst::IComponent* component = session.loaded() ? session.component() : nullptr;
        Vst::IAudioProcessor* processor = session.loaded() ? session.processor() : nullptr;
        const std::shared_ptr<const DumpSnapshot> dump = session.loaded() ? session.dump().snapshot() : nullptr;
        if (component == nullptr || processor == nullptr || dump == nullptr) {
            complete(pending, Result::failure(hostError(HostErrorName::NoPluginLoaded,
                                                        "process.start: no plugin is loaded", "/method")));
            return;
        }
        if (startSample < 0) {
            complete(pending, Result::failure(hostError(HostErrorName::InvalidConfiguration,
                                                        "startSample must be a non-negative integer",
                                                        "/params/startSample")));
            return;
        }

        ProcessConfig config;
        {
            sync::Lock lock(scheduleMutex_);
            if (std::optional<HostError> refusal = checkQueueLocked(*dump, startSample)) {
                lock.unlock();
                complete(pending, Result::failure(std::move(*refusal)));
                return;
            }
            // Uploads from here to the hand-over are refused below startSample (scheduleUpload).
            starting_ = true;
            startingSample_ = startSample;
            config = config_;
        }
        runState.store(RunState::Starting);
        const auto failStart = [&](HostError error) {
            {
                sync::Lock lock(scheduleMutex_);
                starting_ = false;
            }
            runState.store(RunState::Stopped);
            complete(pending, Result::failure(std::move(error)));
        };

        deactivate(*component, *processor);
        if (!applyArrangement(*component, *processor, config.mono)) {
            failStart(hostError(HostErrorName::InvalidConfiguration,
                                "the plugin refuses the configured output layout", "/params"));
            return;
        }
        if (!applySetup(*processor, config)) {
            failStart(hostError(HostErrorName::InvalidConfiguration,
                                "the plugin refuses the configured setupProcessing", "/params"));
            return;
        }

        const auto dumpCount = static_cast<std::int32_t>(dump->flags.size());
        std::unique_ptr<RunResources> next;
        try {
            next = allocate(*component, *processor, config, dumpCount);
            next->controllers.prepare(dump->ids);
            next->stopReturned.resize(std::min(dump->ids.size(), ControllerTracker::kMaxMembers));
        } catch (const std::exception& error) {
            failStart(hostError(HostErrorName::InvalidConfiguration,
                                std::string("the run's buffers cannot be allocated: ") + error.what(), "/params"));
            return;
        }
        // FR-025: a new file at every start; nothing is created on any refusal above.
        if (!next->wav.open(wavPath, config.sampleRate, static_cast<std::uint16_t>(next->channels))) {
            failStart(hostError(HostErrorName::InvalidConfiguration,
                                "the WAV file cannot be created: " + utf8Of(wavPath), "/params/wavPath"));
            return;
        }
        next->wavOpen = true;
        next->dump = dump;

        logCall(owner.log_, "setActive(true)", component->setActive(1u));
        logCall(owner.log_, "setProcessing(true)", processor->setProcessing(1u));
        next->tailBlocks = config.tailBlocks.value_or(defaultTailBlocks(processor->getTailSamples(), config));
        latency.store(processor->getLatencySamples(), std::memory_order_relaxed);
        next->startSample = startSample;
        const std::uint32_t run = runNumber.load(std::memory_order_relaxed) + 1;
        next->run = run;

        // Fresh state for the run; nothing else touches any of it now (the writer is idle, no audio thread runs).
        mirror.configure(config.mirrorCapacity, dumpCount);
        tracker.clear();
        stopRequested.store(false, std::memory_order_relaxed);
        panicRequested.store(false, std::memory_order_relaxed);
        abortRun.store(false, std::memory_order_relaxed);
        audioDone.store(false, std::memory_order_relaxed);
        stopReleasedCount = 0;
        noteOffRole.store(sync::ThreadRole::Other, std::memory_order_relaxed);
        tailRole.store(sync::ThreadRole::Other, std::memory_order_relaxed);
        wavClosedRole.store(sync::ThreadRole::Other, std::memory_order_relaxed);
        blocks.store(0, std::memory_order_relaxed);
        runBlockSize.store(config.blockSize, std::memory_order_relaxed);
        lateBlocks.store(0, std::memory_order_relaxed);
        lastLateness.store(0, std::memory_order_relaxed);
        maxLateness.store(0, std::memory_order_relaxed);
        wavFrames.store(0, std::memory_order_relaxed);
        wavOverflows.store(0, std::memory_order_relaxed);
        logBaseline.store(owner.log_.droppedRecords(), std::memory_order_relaxed);
        poppedBlocks.store(0, std::memory_order_relaxed);
        progress.store(0, std::memory_order_relaxed);
        progressSeen.store(0, std::memory_order_relaxed);
        drainPosted.store(false, std::memory_order_relaxed);
        runT0Ns_.store(0, std::memory_order_relaxed);
        res = std::move(next);

        // The start queue becomes the run's schedule.
        std::uint64_t queuedEntries = 0;
        std::uint32_t handed = 0;
        {
            sync::Lock lock(scheduleMutex_);
            handed = static_cast<std::uint32_t>(queue_.size());
            for (std::uint32_t slot = 0; slot < handed; ++slot) {
                slotState[slot].reset();
                queuedEntries += queue_[slot]->entries.size();
                runSlots[slot] = std::move(queue_[slot]);
            }
            queue_.clear();
            fence.store(static_cast<std::uint64_t>(startSample) << 1);
            clearLimit.store(0);
            panicAdoptedUpTo.store(0);
            clearedBelow_ = 0;
            runCount.store(handed);
            acceptingRun_ = true;
            runDump_ = dump;
            starting_ = false;
        }
        for (watchedUpTo = 0; watchedUpTo < handed; ++watchedUpTo)
            mirror.watchBatch(runSlots[watchedUpTo].get());

        // FR-143: the live points set while stopped, for the run's first block.
        std::vector<LivePoint> queued = std::move(stoppedLive);
        stoppedLive.clear();
        for (LivePoint& point : queued) {
            const auto found = dump->indexOf.find(point.id);
            if (found == dump->indexOf.end()) {
                owner.log_.line("live_point_dropped", json{{"id", point.id}, {"reason", "not_in_dump"}});
                continue;
            }
            point.dumpIndex = found->second;
            point.ack = 0; // a token of the last run: nobody waits for it now
            pushLive(point);
        }

        runNumber.store(run, std::memory_order_release);
        runState.store(RunState::Running);
        {
            sync::Lock lock(pendingMutex);
            processing.store(true, std::memory_order_release);
        }
        writerPhase.store(WriterPhase::Active, std::memory_order_release);
        audioThread = std::thread([this] { owner.audioMain(); });

        lifecycle("start", json{{"run", run}, {"startSample", startSample}, {"wavPath", utf8Of(wavPath)}});
        complete(pending, Result::success(json{{"run", run}, {"startSample", startSample},
                                               {"queuedEntries", queuedEntries}}));
    }

    // ==============================================================================================================
    // Live points (UI thread, PD6)
    // ==============================================================================================================

    // The index of `id` in the dump the run started with; -1 when the run does not know it (the file comment).
    static std::int32_t runIndexOf(const RunResources& r, Vst::ParamID id)
    {
        const auto found = r.dump->indexOf.find(id);
        return found != r.dump->indexOf.end() ? found->second : -1;
    }

    static void upsert(std::vector<LivePoint>& points, const LivePoint& point)
    {
        for (LivePoint& held : points) {
            if (held.id == point.id) {
                held = point; // the last value wins, as the audio thread's fold
                return;
            }
        }
        points.push_back(point);
    }

    void flushLivePending()
    {
        if (res == nullptr || res->live == nullptr)
            return;
        std::size_t pushed = 0;
        while (pushed < livePending.size() && res->live->tryPush(livePending[pushed]))
            ++pushed;
        livePending.erase(livePending.begin(), livePending.begin() + static_cast<std::ptrdiff_t>(pushed));
        livePendingCount.store(livePending.size(), std::memory_order_release);
    }

    void pushLive(const LivePoint& point)
    {
        if (!livePending.empty()) { // keep the order: the held values go first
            upsert(livePending, point);
            flushLivePending();
            return;
        }
        if (!res->live->tryPush(point)) {
            upsert(livePending, point);
            livePendingCount.store(livePending.size(), std::memory_order_release);
        }
    }

    // Spec B-4: the SDK's parameter flush of the held live points (ivstaudioprocessor.h AudioBusBuffers: "numChannels
    // ... could be set to value '0' when the host wants to flush the parameters (when the plug-in is not processed)").
    // The plugin is set up already (load or the last start); it is left inactive, as a stop leaves it.
    // Each held point is sent once, by the first flush after it was set (specs/krate-demo-phase25 FR-021), so a capture
    // between two sets gives them an order in the plugin, which one process() call cannot. All stay held for the start.
    void flushStoppedLive()
    {
        if (runState.load() != RunState::Stopped)
            return;
        const auto unsent = std::count_if(stoppedLive.begin(), stoppedLive.end(),
                                          [](const LivePoint& point) { return !point.flushed; });
        if (unsent == 0)
            return;
        PluginSession& session = owner.session_;
        Vst::IComponent* component = session.loaded() ? session.component() : nullptr;
        Vst::IAudioProcessor* processor = session.loaded() ? session.processor() : nullptr;
        if (component == nullptr || processor == nullptr)
            return;
        FixedParameterChanges changes;
        changes.configure(static_cast<std::int32_t>(unsent), 1);
        for (LivePoint& point : stoppedLive) {
            if (std::exchange(point.flushed, true))
                continue;
            Steinberg::int32 queueIndex = 0;
            Steinberg::int32 pointIndex = 0;
            if (Vst::IParamValueQueue* queue = changes.addParameterData(point.id, queueIndex); queue != nullptr)
                static_cast<void>(queue->addPoint(0, point.value, pointIndex));
        }
        Vst::ProcessData data{};
        data.processMode = Vst::kRealtime;
        data.symbolicSampleSize = Vst::kSample32;
        data.numSamples = 0;
        data.numInputs = 0;
        data.numOutputs = 0;
        data.inputParameterChanges = &changes;
        deactivate(*component, *processor);
        logCall(owner.log_, "setActive(true)", component->setActive(1u));
        logCall(owner.log_, "setProcessing(true)", processor->setProcessing(1u));
        logCall(owner.log_, "process(parameter flush)", processor->process(data));
        deactivate(*component, *processor);
        owner.log_.line("parameter_flush", json{{"points", unsent}});
    }

    void dropStoppedLive(const char* reason)
    {
        if (runState.load() != RunState::Stopped || stoppedLive.empty())
            return;
        owner.log_.line("live_points_dropped", json{{"points", stoppedLive.size()}, {"reason", reason}});
        stoppedLive.clear();
    }

    void enqueueLive(std::int32_t dumpIndex, Vst::ParamID id, double value, Origin origin)
    {
        LivePoint point{.dumpIndex = dumpIndex, .id = id, .value = value,
                        .origin = origin == Origin::Plugin ? kOriginPlugin : kOriginHost};
        // Stopped, or a stop requested (its blocks are the run's last): the first block of the next start (FR-143).
        if (runState.load() != RunState::Running || stopRequested.load(std::memory_order_acquire) || res == nullptr) {
            upsert(stoppedLive, point);
            return;
        }
        point.dumpIndex = runIndexOf(*res, id);
        pushLive(point);
    }

    // FR-031: param.set while a run processes. The point goes into the ring itself, never into livePending (the reply
    // could not follow a held value): the UI thread hands over the held values first, keeping their order, and waits
    // for ring space, then for the audio thread's token. The audio thread drains the ring at the start of every
    // block, so each wait lasts at most a block period; the audio thread waits on nothing.
    std::optional<std::int64_t> enqueueHostLiveForReply(std::int32_t dumpIndex, Vst::ParamID id, double value)
    {
        LivePoint point{.dumpIndex = dumpIndex, .id = id, .value = value, .origin = kOriginHost};
        if (runState.load() != RunState::Running || stopRequested.load(std::memory_order_acquire) || res == nullptr) {
            upsert(stoppedLive, point); // the first block of the next start (FR-143)
            return std::nullopt;
        }
        RunResources& r = *res;
        point.dumpIndex = runIndexOf(r, id);
        point.ack = ++liveAckNext;
        const auto slot = static_cast<std::size_t>(point.ack) & r.liveAckMask;
        for (;;) {
            flushLivePending();
            if (livePending.empty() && r.live->tryPush(point))
                break;
            if (audioDone.load(std::memory_order_acquire)) { // the run ended: finishStopOnUi hands it to the next start
                point.ack = 0;
                upsert(livePending, point);
                livePendingCount.store(livePending.size(), std::memory_order_release);
                return std::nullopt;
            }
            sync::sleepFor(kLiveAckPoll);
        }
        for (;;) {
            const bool ended = audioDone.load(std::memory_order_acquire); // first: every fold before it is visible
            if (r.liveAckToken[slot].load(std::memory_order_acquire) == point.ack)
                return r.liveAckBlock[slot].load(std::memory_order_relaxed);
            if (ended)
                return std::nullopt; // no block took it: finishStopOnUi hands it to the next start (FR-143)
            sync::sleepFor(kLiveAckPoll);
        }
    }

    // ==============================================================================================================
    // Mirror drains and schedule.applied (UI thread)
    // ==============================================================================================================

    void drainOnUi(bool final)
    {
        drainPosted.store(false, std::memory_order_release); // work arriving from here on posts another drain
        const RunState state = runState.load();
        if (!final && state != RunState::Running && state != RunState::Stopping)
            return;
        drainSlates(); // first: a slate is shown as soon as the UI thread learns of it (PD6)
        flushLivePending();
        progressSeen.store(progress.load(std::memory_order_acquire), std::memory_order_release);

        const std::uint32_t count = runCount.load(std::memory_order_acquire);
        for (; watchedUpTo < count; ++watchedUpTo)
            mirror.watchBatch(runSlots[watchedUpTo].get());
        // The counts first: every param entry they cover was pushed to the mirror before it was counted, so this
        // drain mirrors it.
        std::vector<std::pair<std::uint32_t, std::uint32_t>> counts(count);
        for (std::uint32_t slot = 0; slot < count; ++slot) {
            const ScheduleBatch& batch = *runSlots[slot];
            counts[slot] = {batch.appliedCount.load(std::memory_order_acquire),
                            batch.droppedCount.load(std::memory_order_acquire)};
        }
        static_cast<void>(mirror.drainOnUi(owner.session_.ui(), owner.log_));
        const std::vector<std::pair<std::uint32_t, std::uint32_t>> completed = mirror.takeCompletedTransitions();

        for (std::uint32_t slot = 0; slot < count; ++slot) {
            const ScheduleBatch& batch = *runSlots[slot];
            SlotState& extra = slotState[slot];
            if (extra.finalSent)
                continue;
            json transitions = json::array();
            for (const auto& [uploadId, transition] : completed) {
                if (uploadId == batch.uploadId &&
                    std::find(transitions.begin(), transitions.end(), json(transition)) == transitions.end())
                    transitions.push_back(transition);
            }
            const bool done =
                final || static_cast<std::size_t>(counts[slot].first) + counts[slot].second >= batch.entries.size();
            if (transitions.empty() && !done)
                continue;
            const std::int64_t first = extra.firstApplied.load(std::memory_order_relaxed);
            const std::int64_t last = extra.lastApplied.load(std::memory_order_relaxed);
            if (owner.server_ != nullptr)
                owner.server_->notify("schedule.applied",
                                      json{{"uploadId", batch.uploadId},
                                           {"applied", counts[slot].first},
                                           {"dropped", counts[slot].second},
                                           {"firstAppliedSample", first < 0 ? json(nullptr) : json(first)},
                                           {"lastAppliedSample", last < 0 ? json(nullptr) : json(last)},
                                           {"mismatches", extra.mismatches.load(std::memory_order_relaxed)},
                                           {"completedTransitions", std::move(transitions)},
                                           {"final", done}});
            extra.finalSent = done;
        }
    }

    // ==============================================================================================================
    // Slates (UI thread, PD5 / PD6)
    // ==============================================================================================================

    // PD6: the clock the target stamps a slate with. lastBlockEndSample is the end of the last block the audio thread
    // published for this run (publishLastBlock), the run's start before its first block.
    [[nodiscard]] RunClock runClock(const RunResources& r) const noexcept
    {
        std::int64_t lastBlockEnd = r.startSample;
        if (const std::optional<LastBlock> block = readLastBlock(); block.has_value() && block->run == r.run)
            lastBlockEnd = block->projectTimeSamples + static_cast<std::int64_t>(r.config.blockSize);
        return RunClock{.run = r.run,
                        .startSample = r.startSample,
                        .t0Ns = runT0Ns_.load(std::memory_order_acquire),
                        .sampleRate = r.config.sampleRate,
                        .paced = r.config.pacing == ProcessConfig::Pacing::Realtime,
                        .lastBlockEndSample = lastBlockEnd};
    }

    // PD5 / PD6: every signal the audio thread published, in order, to the bound SlateTarget; with none bound (tasks
    // correction 5) each is logged and dropped, and no slate.drawn is sent.
    void drainSlates()
    {
        if (res == nullptr || res->slates == nullptr)
            return;
        RunResources& r = *res;
        SlateSignal signal{};
        while (r.slates->tryPop(signal)) {
            if (owner.slateTarget_ == nullptr) {
                ++unboundSlates;
                owner.log_.line("slate", json{{"run", signal.run},
                                              {"slateId", signal.slateId},
                                              {"scheduledSample", signal.scheduledSample},
                                              {"reason", "no target"},
                                              {"unbound", unboundSlates}});
                continue;
            }
            owner.slateTarget_->slateReached(signal, runClock(r));
        }
    }

    // The run's slateIds whose signal the full ring did not take (tasks correction 6); complete after the final drain.
    [[nodiscard]] static std::vector<std::uint32_t> droppedSlatesOf(const RunResources& r)
    {
        const std::uint32_t count = r.droppedSlateCount.load(std::memory_order_acquire);
        return {r.droppedSlates.begin(), r.droppedSlates.begin() + static_cast<std::ptrdiff_t>(count)};
    }

    // PD6 "Upload" (tasks correction 4): prepareSlate for each slate entry, posted to the UI thread before the batch is
    // published to the audio thread, so it runs before any drain that carries the slate's signal.
    void postPrepareSlates(const ScheduleBatch& batch)
    {
        std::vector<SlateRequest> requests;
        for (const ScheduleEntry& entry : batch.entries) {
            if (entry.kind == ScheduleEntry::Kind::Slate)
                requests.push_back(SlateRequest{.slateId = entry.slateId, .token = entry.token,
                                                .holdMs = entry.holdMs, .scheduledSample = entry.sample});
        }
        if (requests.empty())
            return;
        owner.dispatcher_.post([this, requests = std::move(requests)] {
            if (owner.slateTarget_ == nullptr)
                return; // tasks correction 5: nothing to prepare on
            for (const SlateRequest& request : requests)
                owner.slateTarget_->prepareSlate(request);
        });
    }

    // ==============================================================================================================
    // Stop (ipc / ui request, audio, writer, then this last step on the UI thread)
    // ==============================================================================================================

    void finishStopOnUi()
    {
        sync::joinThread(audioThread); // already returned (audioDone)
        RunResources& r = *res;
        logCall(owner.log_, "setProcessing(false)", r.processor->setProcessing(0u));
        const sync::ThreadRole processingRole = sync::thisThreadRole();
        logCall(owner.log_, "setActive(false)", r.component->setActive(0u));
        const sync::ThreadRole activeRole = sync::thisThreadRole();

        drainOnUi(true); // the final mirror drain; every upload of the run is final now

        // PD6: the run's slates end here, after the final drain. A slate whose signal the full ring did not take is
        // logged; the target reports it signal_overflow and every other prepared, unreached slate not_reached.
        if (const std::vector<std::uint32_t> dropped = droppedSlatesOf(r); !dropped.empty())
            owner.log_.line("slate", json{{"run", r.run}, {"reason", "signal_overflow"}, {"slateIds", dropped}});
        if (owner.slateTarget_ != nullptr)
            owner.slateTarget_->runEnded(r.run);

        // Live points the run did not reach go to the next start (FR-143).
        LivePoint point;
        while (r.live->tryPop(point))
            upsert(stoppedLive, point);
        for (const LivePoint& held : livePending)
            upsert(stoppedLive, held);
        livePending.clear();
        livePendingCount.store(0, std::memory_order_release);

        const std::int64_t blockCount = blocks.load(std::memory_order_acquire);
        const std::int64_t frames = blockCount * static_cast<std::int64_t>(r.config.blockSize);
        wavOverflows.store(r.ring->overflows(), std::memory_order_relaxed);
        json released = json::array();
        for (std::size_t i = 0; i < stopReleasedCount; ++i)
            released.push_back(json{{"channel", stopReleased[i].channel}, {"note", stopReleased[i].pitch}});
        json returned = json::array();
        for (std::size_t i = 0; i < r.stopReturnedCount; ++i)
            returned.push_back(json{{"id", r.stopReturned[i].id}, {"value", r.stopReturned[i].value}});
        const json result{
            {"steps", json::array({json{{"step", "note_offs"}, {"thread", sync::roleName(noteOffRole.load())}},
                                   json{{"step", "tail_blocks"}, {"thread", sync::roleName(tailRole.load())}},
                                   json{{"step", "wav_closed"}, {"thread", sync::roleName(wavClosedRole.load())}},
                                   json{{"step", "setProcessing(false)"}, {"thread", sync::roleName(processingRole)}},
                                   json{{"step", "setActive(false)"}, {"thread", sync::roleName(activeRole)}}})},
            {"tailBlocks", r.tailBlocks},
            {"blocks", blockCount},
            {"frames", frames},
            {"wavFrames", wavFrames.load(std::memory_order_acquire)},
            {"wavRingOverflows", r.ring->overflows()},
            {"mirrorOverflows", mirror.overflows()},
            {"releasedNotes", std::move(released)},
            {"returnedControllers", std::move(returned)}};

        // The run's batches retire: every entry was applied or dropped (FR-143).
        mirror.unwatchAll();
        watchedUpTo = 0;
        {
            sync::Lock lock(scheduleMutex_);
            const std::uint32_t count = runCount.load(std::memory_order_relaxed);
            runCount.store(0);
            for (std::uint32_t slot = 0; slot < count; ++slot)
                runSlots[slot].reset();
            clearedBelow_ = 0;
            acceptingRun_ = false;
            runDump_.reset();
            rebuildLedgerLocked(); // the start queue's uploads made while stopping
        }

        lifecycle("stop", json{{"run", r.run}, {"blocks", blockCount}, {"frames", frames}});
        std::vector<PendingReply> replies;
        {
            sync::Lock lock(pendingMutex);
            processing.store(false, std::memory_order_release);
            replies.swap(stopPendings);
        }
        runState.store(RunState::Stopped);
        for (const PendingReply& pending : replies)
            complete(pending, Outcome<json>::success(result));
        std::vector<std::function<void()>> after = std::move(continuations);
        continuations.clear();
        for (std::function<void()>& onUi : after)
            onUi();
    }

    // ==============================================================================================================
    // Writer thread
    // ==============================================================================================================

    void drainRing(RunResources& r)
    {
        // At most one ring's worth per pass, so the writer also gets back to the log ring while the audio thread runs.
        std::uint32_t frames = 0;
        for (std::uint32_t left = r.ringBlocks; left > 0 && r.ring->tryPopBlock(writerScratch, frames); --left) {
            poppedBlocks.fetch_add(1, std::memory_order_release);
            if (r.wavOpen && !r.wav.write(writerScratch.data(), frames) && !r.wavWriteFailed) {
                r.wavWriteFailed = true;
                owner.log_.line("wav_write_failed", json{{"run", r.run}});
            }
        }
        wavFrames.store(r.wav.frames(), std::memory_order_release);
    }

    void serviceOnWriter()
    {
        if (writerPhase.load(std::memory_order_acquire) != WriterPhase::Active)
            return;
        RunResources& r = *res;
        drainRing(r);
        if (audioDone.load(std::memory_order_acquire)) {
            drainRing(r); // every block pushed before audioDone
            // The run's delivery records too, so the stop reply (posted below) follows every record of the run.
            owner.reportHandlerCallsOnAudio(owner.log_.drainAudio());
            if (r.wavOpen) {
                if (!r.wav.finalize())
                    owner.log_.line("wav_finalize_failed", json{{"run", r.run}});
                r.wavOpen = false;
            }
            wavFrames.store(r.wav.frames(), std::memory_order_release);
            wavClosedRole.store(sync::thisThreadRole(), std::memory_order_relaxed);
            writerPhase.store(WriterPhase::Idle, std::memory_order_release); // the writer touches the run no more
            owner.dispatcher_.post([this] { finishStopOnUi(); });
            return;
        }
        // PD8: one drainMirror post at a time, when the mirror, a held live value or the schedule has news.
        const bool work = mirror.hasWork() || livePendingCount.load(std::memory_order_acquire) > 0 ||
                          progress.load(std::memory_order_acquire) != progressSeen.load(std::memory_order_acquire);
        if (work && !drainPosted.exchange(true, std::memory_order_acq_rel))
            owner.dispatcher_.post([this] { drainOnUi(false); });
    }

    // ==============================================================================================================
    // IPC thread
    // ==============================================================================================================

    Outcome<json> scheduleUpload(const json& params, std::shared_ptr<const DumpSnapshot> dump)
    {
        using Result = Outcome<json>;
        sync::Lock lock(scheduleMutex_);
        UploadContext context;
        context.dump = std::move(dump);
        context.blockSize = config_.blockSize;
        context.maxPointsPerBlock = config_.maxPointsPerBlock;
        context.maxEventsPerBlock = config_.maxEventsPerBlock;
        context.editorOpen = owner.slateTarget_ != nullptr && owner.slateTarget_->acceptsSlates(); // PD6
        context.sampleRate = config_.sampleRate;
        if (acceptingRun_) {
            context.loopSample = loopSampleLocked();
            context.runDump = runDump_;
        } else if (starting_ && params.is_object()) {
            // A start is between its queue check and its hand-over: what it would refuse is refused here.
            const auto base = params.find("baseSample");
            std::int64_t baseSample = 0;
            if (base != params.end() && parseSample(*base, baseSample) && baseSample < startingSample_)
                return Result::failure(hostError(HostErrorName::ScheduleInPast,
                                                 "baseSample " + std::to_string(baseSample) +
                                                     " is before the starting run's startSample " +
                                                     std::to_string(startingSample_),
                                                 "/params/baseSample",
                                                 json{{"index", 0},
                                                      {"sample", std::to_string(baseSample)},
                                                      {"loopSample", std::to_string(startingSample_)}}));
        }
        if (std::optional<HostError> full = batchLimitLocked())
            return Result::failure(std::move(*full));

        Outcome<std::unique_ptr<ScheduleBatch>> validated = validateUpload(params, context, ledger_);
        if (!validated.ok())
            return Result::failure(std::move(*validated.error));
        std::unique_ptr<ScheduleBatch> batch = validated.take();

        std::int64_t firstSample = 0;
        std::int64_t lastSample = 0;
        if (batch->entries.empty()) {
            static_cast<void>(parseSample(params.at("baseSample"), firstSample)); // validated by validateUpload
            lastSample = firstSample;
        } else {
            firstSample = batch->entries.front().sample;
            lastSample = batch->entries.back().sample;
        }
        json transitions = json::array();
        for (const std::uint32_t transition : batch->transitionIndices)
            transitions.push_back(transition);
        const std::size_t accepted = batch->entries.size();
        postPrepareSlates(*batch);
        const std::uint32_t uploadId = placeLocked(std::move(batch));
        return Result::success(json{{"uploadId", uploadId},
                                    {"accepted", accepted},
                                    {"firstSample", firstSample},
                                    {"lastSample", lastSample},
                                    {"transitions", std::move(transitions)}});
    }

    Outcome<std::uint32_t> upload(std::unique_ptr<ScheduleBatch> batch)
    {
        using Result = Outcome<std::uint32_t>;
        if (batch == nullptr)
            return Result::failure(hostError(HostErrorName::InvalidParams, "no batch", "/params"));
        sync::Lock lock(scheduleMutex_);
        if (std::optional<HostError> full = batchLimitLocked())
            return Result::failure(std::move(*full));
        ledger_.commit(batch->entries);
        postPrepareSlates(*batch);
        return Result::success(placeLocked(std::move(batch)));
    }

    std::uint32_t clear()
    {
        sync::Lock lock(scheduleMutex_);
        if (!acceptingRun_) { // stopped, or stopping: the start queue (FR-143)
            std::uint32_t dropped = 0;
            for (const std::unique_ptr<ScheduleBatch>& batch : queue_) {
                const auto entries = static_cast<std::uint32_t>(batch->entries.size());
                batch->droppedCount.fetch_add(entries, std::memory_order_release);
                dropped += entries;
            }
            queue_.clear();
            rebuildLedgerLocked();
            return dropped;
        }

        // FR-038: the entries at or after the fence sample in the live slots, dropped by the audio thread at its next
        // block start; the count and the pending mark are set against one fence value.
        const std::uint32_t limit = runCount.load(std::memory_order_relaxed);
        const std::uint32_t from = std::max(clearedBelow_, panicAdoptedUpTo.load(std::memory_order_acquire));
        std::uint64_t seen = fence.load();
        std::uint32_t dropped = 0;
        for (;;) {
            const auto cut = static_cast<std::int64_t>(seen >> 1);
            dropped = 0;
            for (std::uint32_t slot = from; slot < limit; ++slot) {
                const std::vector<ScheduleEntry>& entries = runSlots[slot]->entries;
                const auto at = std::lower_bound(entries.begin(), entries.end(), cut,
                                                 [](const ScheduleEntry& e, std::int64_t s) { return e.sample < s; });
                dropped += static_cast<std::uint32_t>(entries.end() - at);
            }
            clearLimit.store(limit);
            if (fence.compare_exchange_strong(seen, seen | 1u)) // already pending: the same value, a new limit
                break;
        }
        clearedBelow_ = limit;
        rebuildLedgerLocked();
        return dropped;
    }

    void requestStop(PendingReply pending)
    {
        {
            sync::Lock lock(pendingMutex);
            if (!processing.load(std::memory_order_acquire)) {
                lock.unlock();
                // The run ended between the request's check and here.
                complete(pending, Outcome<json>::failure(hostError(
                                      HostErrorName::Unsupported, "process.stop: no run is processing", "/method")));
                return;
            }
            stopPendings.push_back(std::move(pending)); // a second stop is answered with the first one's result
        }
        markStopRequested();
    }

    // Answers every waiting panic from the UI thread, after a mirror drain: the edit controller then has the returned
    // values (specs/krate-demo-phase25 FR-010). When the run has ended meanwhile, its final drain has done that.
    void completePanics(json released, json returned)
    {
        {
            sync::Lock lock(scheduleMutex_);
            rebuildLedgerLocked(); // the panic dropped every slot below panicAdoptedUpTo
        }
        if (panicPendings.empty())
            return; // a repeated panic's own lists, nobody waits for them
        const json result{{"released", std::move(released)}, {"returnedControllers", std::move(returned)}};
        owner.dispatcher_.post([this, result, pendings = std::exchange(panicPendings, {})] {
            drainOnUi(false);
            for (const PendingReply& pending : pendings)
                complete(pending, Outcome<json>::success(result));
        });
    }

    void pollOnIpc()
    {
        ReleaseReport report{};
        while (releaseRing->tryPop(report)) {
            switch (report.kind) {
            case ReleaseReport::Kind::Note:
                panicNotes.push_back(json{{"channel", report.channel}, {"note", report.pitch}});
                break;
            case ReleaseReport::Kind::Controller:
                panicControllers.push_back(json{{"id", report.id}, {"value", report.value}});
                break;
            case ReleaseReport::Kind::End:
                completePanics(std::exchange(panicNotes, json::array()), std::exchange(panicControllers, json::array()));
                break;
            }
        }
        // The audio thread returned without taking the request (the stop's last block had passed): nothing sounds, and
        // the stop has returned the controllers.
        if (!panicPendings.empty() && audioDone.load(std::memory_order_acquire) &&
            panicRequested.exchange(false, std::memory_order_acq_rel))
            completePanics(json::array(), json::array());
    }

    // ==============================================================================================================
    // Any thread: statistics
    // ==============================================================================================================

    struct LastBlock {
        std::uint32_t run = 0;
        std::int64_t index = 0;
        std::int64_t projectTimeSamples = 0;
    };

    [[nodiscard]] std::optional<LastBlock> readLastBlock() const noexcept
    {
        LastBlock out;
        for (int attempt = 0; attempt < kLastBlockReadTries; ++attempt) {
            const std::uint32_t before = lastSeq.load(std::memory_order_acquire);
            if (before == 0)
                return std::nullopt; // no block yet in this session
            if ((before & 1u) != 0u)
                continue;
            out.run = lastRun.load(std::memory_order_relaxed);
            out.index = lastIndex.load(std::memory_order_relaxed);
            out.projectTimeSamples = lastPts.load(std::memory_order_relaxed);
            std::atomic_thread_fence(std::memory_order_acquire);
            if (lastSeq.load(std::memory_order_relaxed) == before)
                return out;
        }
        return out; // the audio thread kept writing: the last read stands
    }

    [[nodiscard]] json stats() const
    {
        const std::uint32_t run = runNumber.load(std::memory_order_acquire);
        json last = nullptr;
        if (const std::optional<LastBlock> block = readLastBlock(); block.has_value() && block->run == run && run != 0)
            last = json{{"index", block->index}, {"projectTimeSamples", block->projectTimeSamples}};
        const std::int64_t blockCount = blocks.load(std::memory_order_acquire);
        const std::uint64_t dropped = owner.log_.droppedRecords();
        const std::uint64_t baseline = logBaseline.load(std::memory_order_relaxed);
        return json{{"run", run},
                    {"processing", processing.load(std::memory_order_acquire)},
                    {"blocks", blockCount},
                    {"samples", blockCount * static_cast<std::int64_t>(runBlockSize.load(std::memory_order_relaxed))},
                    {"wavFrames", wavFrames.load(std::memory_order_acquire)},
                    {"lateBlocks", lateBlocks.load(std::memory_order_relaxed)},
                    {"lastLatenessNs", std::to_string(lastLateness.load(std::memory_order_relaxed))},
                    {"maxLatenessNs", std::to_string(maxLateness.load(std::memory_order_relaxed))},
                    {"wavRingOverflows", wavOverflows.load(std::memory_order_relaxed)},
                    {"mirrorOverflows", mirror.overflows()},
                    {"droppedLogRecords", dropped >= baseline ? dropped - baseline : 0},
                    {"latencySamples", latency.load(std::memory_order_relaxed)},
                    {"lastBlock", std::move(last)}};
    }

    [[nodiscard]] json lastBlockJson() const
    {
        const std::optional<LastBlock> block = readLastBlock();
        if (!block.has_value())
            return nullptr;
        return json{{"run", block->run}, {"index", block->index}, {"projectTimeSamples", block->projectTimeSamples}};
    }

    // ==============================================================================================================
    // Audio thread: no lock, no allocation, no post, no signal, no stdout
    // ==============================================================================================================

    void adoptUpTo(RunResources& r, std::uint32_t bound) noexcept
    {
        while (r.adopted < bound) {
            r.cursor.adopt(runSlots[r.adopted].get());
            ++r.adopted;
        }
    }

    // The fence handshake at a block start (the file comment): carries out a pending clear, commits this block, then
    // adopts the published uploads a pending clear does not cover.
    void syncSchedule(RunResources& r, std::int64_t blockStart) noexcept
    {
        const std::uint64_t next =
            static_cast<std::uint64_t>(blockStart + static_cast<std::int64_t>(r.config.blockSize)) << 1;
        std::uint64_t seen = fence.load();
        for (;;) {
            if ((seen & 1u) != 0u) {
                adoptUpTo(r, clearLimit.load());
                if (r.cursor.dropAll() > 0)
                    progress.fetch_add(1, std::memory_order_release);
            }
            if (fence.compare_exchange_weak(seen, next))
                break;
        }
        if ((seen & 1u) != 0u) {
            // A second clear may have raised the limit while this one was carried out (its CAS kept the value).
            const std::uint32_t limit = clearLimit.load();
            if (limit > r.adopted) {
                adoptUpTo(r, limit);
                static_cast<void>(r.cursor.dropAll());
            }
        }
        const std::uint32_t count = runCount.load();
        const std::uint64_t now = fence.load();
        adoptUpTo(r, (now & 1u) != 0u ? std::min(count, clearLimit.load()) : count);
    }

    SlotState* slotStateOf(RunResources& r, const ScheduleBatch& batch) noexcept
    {
        if (r.slotHint < r.adopted && runSlots[r.slotHint].get() == &batch)
            return &slotState[r.slotHint];
        for (std::uint32_t slot = 0; slot < r.adopted; ++slot) {
            if (runSlots[slot].get() == &batch) {
                r.slotHint = slot;
                return &slotState[slot];
            }
        }
        return nullptr;
    }

    void pushRecord(AudioLogRecord& record) noexcept
    {
        static_cast<void>(owner.log_.pushAudio(record)); // a full ring counts the drop (droppedLogRecords)
    }

    // FR-035: the mirror push, then the transition's completion flag (release, after the push), then the applied count
    // (release: drainOnUi reads the counts before it drains, so every counted entry is in the mirror). A returned
    // controller belongs to no batch.
    void handToMirror(const AppliedParam& held) noexcept
    {
        mirror.pushFromAudio(held.entry);
        if (held.batch == nullptr)
            return;
        if (held.completes >= 0)
            held.batch->transitionApplied[static_cast<std::size_t>(held.completes)].store(1, std::memory_order_release);
        held.batch->appliedCount.fetch_add(1, std::memory_order_release);
    }

    // FR-035: keeps an applied point until the block's process() has returned.
    void holdForProcess(RunResources& r, const AppliedParam& held) noexcept
    {
        if (r.appliedParamCount < r.appliedParams.size())
            r.appliedParams[r.appliedParamCount++] = held;
        else
            handToMirror(held); // unreachable: sized to every point the block's queues can take
    }

    // FR-035: after the block's process() has returned, its applied point entries in the order they were applied.
    void handHeldParamsToMirror(RunResources& r) noexcept
    {
        for (std::size_t i = 0; i < r.appliedParamCount; ++i)
            handToMirror(r.appliedParams[i]);
        r.appliedParamCount = 0;
    }

    void applyEntry(RunResources& r, ScheduleBatch& batch, const ScheduleEntry& entry, std::int32_t offset,
                    std::int64_t blockStart, std::int64_t block, std::int64_t startNs) noexcept
    {
        const std::int64_t applied = blockStart + offset;
        AudioLogRecord record{};
        record.tNs = startNs;
        record.run = r.run;
        record.block = block;
        record.a = entry.sample;
        record.b = applied;
        record.offset = offset;
        record.uploadId = batch.uploadId;
        bool ok = false;
        // FR-035: an applied point entry's mirror push, completion flag and applied count wait for the block's process().
        AppliedParam held{};
        bool heldForProcess = false;

        switch (entry.kind) {
        case ScheduleEntry::Kind::Param: {
            FixedParamValueQueue* queue = r.params.queueFor(entry.id, entry.dumpIndex);
            Steinberg::int32 index = 0;
            ok = queue != nullptr && queue->addPoint(offset, entry.value, index) == Steinberg::kResultTrue;
            if (!ok)
                break;
            record.kind = kAudioLogApplyParam;
            record.id = entry.id;
            record.v = entry.value;
            record.transition = entry.transition;
            pushRecord(record);
            held.entry = MirrorEntry{.sample = applied, .block = block, .dumpIndex = entry.dumpIndex, .id = entry.id,
                                     .value = entry.value, .uploadId = batch.uploadId, .transition = entry.transition};
            held.batch = &batch;
            // FR-037: the transition's applied samples.
            const std::vector<std::uint32_t>& indices = batch.transitionIndices;
            const auto at = std::lower_bound(indices.begin(), indices.end(), entry.transition);
            if (at != indices.end() && *at == entry.transition) {
                const auto position = static_cast<std::size_t>(at - indices.begin());
                if (batch.firstAppliedSample[position] < 0)
                    batch.firstAppliedSample[position] = applied;
                batch.lastAppliedSample[position] = applied;
                if (entry.lastOfTransition)
                    held.completes = static_cast<std::int32_t>(position);
            }
            heldForProcess = true;
            break;
        }
        case ScheduleEntry::Kind::NoteOn: {
            // FR-053: a note already sounding gets its note-off (velocity 0) at the same offset first.
            const bool wasSounding = tracker.noteOn(entry.channel, entry.pitch);
            if (wasSounding) {
                Vst::Event off = noteEvent(false, entry.channel, entry.pitch, 0.0f, offset);
                if (r.events.addEvent(off) == Steinberg::kResultTrue) {
                    AudioLogRecord inserted = record;
                    inserted.kind = kAudioLogApplyNoteOff;
                    inserted.id = static_cast<std::uint32_t>(entry.pitch);
                    inserted.transition = static_cast<std::uint32_t>(entry.channel);
                    inserted.v = 0.0;
                    inserted.uploadId = 0; // inserted by the host
                    pushRecord(inserted);
                }
            }
            Vst::Event on = noteEvent(true, entry.channel, entry.pitch, entry.velocity, offset);
            ok = r.events.addEvent(on) == Steinberg::kResultTrue;
            if (!ok) {
                if (!wasSounding)
                    static_cast<void>(tracker.noteOff(entry.channel, entry.pitch)); // never delivered
                break;
            }
            record.kind = kAudioLogApplyNoteOn;
            record.id = static_cast<std::uint32_t>(entry.pitch);
            record.transition = static_cast<std::uint32_t>(entry.channel);
            record.v = entry.velocity;
            pushRecord(record);
            break;
        }
        case ScheduleEntry::Kind::NoteOff: {
            Vst::Event off = noteEvent(false, entry.channel, entry.pitch, entry.velocity, offset);
            ok = r.events.addEvent(off) == Steinberg::kResultTrue;
            if (!ok)
                break;
            const bool matched = tracker.noteOff(entry.channel, entry.pitch); // unmatched: delivered and logged
            record.kind = matched ? kAudioLogApplyNoteOff : kAudioLogNoteUnmatched;
            record.id = static_cast<std::uint32_t>(entry.pitch);
            record.transition = static_cast<std::uint32_t>(entry.channel);
            record.v = entry.velocity;
            pushRecord(record);
            break;
        }
        case ScheduleEntry::Kind::Slate: {
            // PD5: the signal to the UI thread, the bounded slate log, one log record; counted applied like a note.
            // A full ring drops the signal, never the entry: its slateId is recorded for the UI's signal_overflow
            // report at run end (tasks correction 6).
            const SlateSignal signal{.run = r.run, .slateId = entry.slateId, .scheduledSample = entry.sample,
                                     .appliedSample = applied, .block = block};
            const std::uint32_t logged = r.slateLogCount.load(std::memory_order_relaxed);
            if (logged < r.slateLog.size()) {
                r.slateLog[logged] = signal;
                r.slateLogCount.store(logged + 1, std::memory_order_release);
            } else {
                r.slateLogOverflow.fetch_add(1, std::memory_order_relaxed);
            }
            if (!r.slates->tryPush(signal)) {
                const std::uint32_t dropped = r.droppedSlateCount.load(std::memory_order_relaxed);
                if (dropped < r.droppedSlates.size()) {
                    r.droppedSlates[dropped] = entry.slateId;
                    r.droppedSlateCount.store(dropped + 1, std::memory_order_release);
                }
            }
            record.kind = kAudioLogApplySlate;
            record.id = entry.slateId;
            pushRecord(record);
            ok = true;
            break;
        }
        case ScheduleEntry::Kind::ControlChange:
        case ScheduleEntry::Kind::PitchBend:
        case ScheduleEntry::Kind::ChannelPressure:
        case ScheduleEntry::Kind::ProgramChange: {
            // A parameter point like Param's (specs/krate-demo-phase25 FR-005, FR-007); it belongs to no transition.
            // A controller is delivered only when a panic or a stop can return it (FR-009); a program is never returned.
            const bool controller = isController(entry.kind);
            if (controller && !r.controllers.canTrack(entry.dumpIndex, entry.id))
                break;
            FixedParamValueQueue* queue = r.params.queueFor(entry.id, entry.dumpIndex);
            Steinberg::int32 index = 0;
            ok = queue != nullptr && queue->addPoint(offset, entry.value, index) == Steinberg::kResultTrue;
            if (!ok)
                break;
            if (controller)
                r.controllers.applied(entry.dumpIndex, entry.value, entry.restValue);
            record.kind = kAudioLogApplyController;
            record.id = entry.id;
            record.v = entry.value;
            record.transition = packControllerLog({.kind = controllerLogKindOf(entry.kind),
                                                   .controller = entry.controller,
                                                   .channel = entry.channel,
                                                   .number = entry.number});
            pushRecord(record);
            held.entry = MirrorEntry{.sample = applied, .block = block, .dumpIndex = entry.dumpIndex, .id = entry.id,
                                     .value = entry.value, .uploadId = batch.uploadId, .transition = entry.transition};
            held.batch = &batch;
            heldForProcess = true;
            break;
        }
        }

        SlotState* extra = slotStateOf(r, batch);
        if (ok) {
            if (extra != nullptr) {
                if (extra->firstApplied.load(std::memory_order_relaxed) < 0)
                    extra->firstApplied.store(applied, std::memory_order_relaxed);
                extra->lastApplied.store(applied, std::memory_order_relaxed);
            }
            if (heldForProcess)
                holdForProcess(r, held);
            else
                batch.appliedCount.fetch_add(1, std::memory_order_release);
        } else {
            // The queue or the event list refused it (capacity), or the tracker a controller it could not return:
            // reported as a mismatch, counted as dropped.
            if (extra != nullptr)
                extra->mismatches.fetch_add(1, std::memory_order_relaxed);
            batch.droppedCount.fetch_add(1, std::memory_order_release);
        }
    }

    void applyLivePoint(RunResources& r, std::int32_t dumpIndex, Vst::ParamID id, double value, std::uint8_t origin,
                        std::int64_t blockStart, std::int64_t block, std::int64_t startNs) noexcept
    {
        FixedParamValueQueue* queue = r.params.queueFor(id, dumpIndex);
        Steinberg::int32 index = 0;
        if (queue == nullptr || queue->addPoint(0, value, index) != Steinberg::kResultTrue)
            return; // PD5 keeps one point of every queue for it; only a parameter the run does not know can find none
        AudioLogRecord record{};
        record.tNs = startNs;
        record.kind = kAudioLogLivePoint;
        record.run = r.run;
        record.block = block;
        record.a = blockStart;
        record.b = blockStart;
        record.offset = 0;
        record.id = id;
        record.v = value;
        record.transition = origin;
        pushRecord(record);
    }

    // PD6: every live point of one parameter received for this block folds into one point at offset 0, the last
    // value winning, before the block's scheduled points.
    void foldLivePoints(RunResources& r, std::int64_t blockStart, std::int64_t block, std::int64_t startNs) noexcept
    {
        const std::uint64_t stamp = ++r.foldStamp;
        std::size_t order = 0;
        LivePoint point;
        while (r.live->tryPop(point)) {
            if (point.ack != 0) { // FR-031: this block carries the point; the waiting param.set reply names it
                const auto slot = static_cast<std::size_t>(point.ack) & r.liveAckMask;
                r.liveAckBlock[slot].store(block, std::memory_order_relaxed);
                r.liveAckToken[slot].store(point.ack, std::memory_order_release);
            }
            const bool indexed = point.dumpIndex >= 0 && static_cast<std::size_t>(point.dumpIndex) < r.foldValue.size();
            if (!indexed) {
                applyLivePoint(r, -1, point.id, point.value, point.origin, blockStart, block, startNs);
                continue;
            }
            const auto at = static_cast<std::size_t>(point.dumpIndex);
            if (r.foldSeen[at] != stamp) {
                r.foldSeen[at] = stamp;
                r.foldOrder[order++] = point.dumpIndex;
                r.foldId[at] = point.id;
            }
            r.foldValue[at] = point.value;
            r.foldOrigin[at] = point.origin;
        }
        for (std::size_t i = 0; i < order; ++i) {
            const std::int32_t dumpIndex = r.foldOrder[i];
            const auto at = static_cast<std::size_t>(dumpIndex);
            applyLivePoint(r, dumpIndex, r.foldId[at], r.foldValue[at], r.foldOrigin[at], blockStart, block, startNs);
        }
    }

    // A panic or the stop's note-offs: a noteOff per sounding note at offset 0 (FR-054), one panic record each; the
    // released notes go to the panic reply (the ring) or to the stop reply.
    void releaseNotes(RunResources& r, ReleaseTo to, std::int64_t blockStart, std::int64_t block,
                      std::int64_t startNs) noexcept
    {
        static_cast<void>(tracker.panicEvents(r.events, 0, scratchReleased.get()));
        NoteTracker::Released note{};
        while (scratchReleased->tryPop(note)) {
            if (note.endMarker)
                break; // the last entry pushed
            AudioLogRecord record{};
            record.tNs = startNs;
            record.kind = kAudioLogPanic;
            record.run = r.run;
            record.block = block;
            record.a = blockStart;
            record.b = blockStart;
            record.offset = 0;
            record.id = static_cast<std::uint32_t>(note.pitch);
            record.transition = static_cast<std::uint32_t>(note.channel);
            pushRecord(record);
            if (to == ReleaseTo::Panic)
                static_cast<void>(releaseRing->tryPush(ReleaseReport{
                    .kind = ReleaseReport::Kind::Note, .channel = note.channel, .pitch = note.pitch}));
            else if (stopReleasedCount < stopReleased.size())
                stopReleased[stopReleasedCount++] = note;
        }
    }

    // Beside releaseNotes, in the same block (specs/krate-demo-phase25 FR-010): every parameter a controller entry left
    // away from its default gets the exact default at offset 0, after a live point of this block when there is one. It
    // goes to the mirror like an applied entry, and to the panic reply (the ring) or the stop reply. The schedule was
    // dropped first, so at most one point is in the queue and a queue holds at least 6 (process_config.cpp kMinPoints).
    void returnControllers(RunResources& r, ReleaseTo to, std::int64_t blockStart, std::int64_t block,
                           std::int64_t startNs) noexcept
    {
        r.controllers.releaseAll([&](std::int32_t runIndex, Vst::ParamID id, double rest) noexcept {
            FixedParamValueQueue* queue = r.params.queueFor(id, runIndex);
            Steinberg::int32 index = 0;
            if (queue == nullptr || queue->addPoint(0, rest, index) != Steinberg::kResultTrue)
                return; // not delivered, so not reported as returned
            AudioLogRecord record{};
            record.tNs = startNs;
            record.kind = kAudioLogReturnController;
            record.run = r.run;
            record.block = block;
            record.a = blockStart;
            record.b = blockStart;
            record.offset = 0;
            record.id = id;
            record.v = rest;
            pushRecord(record);
            AppliedParam held{};
            held.entry = MirrorEntry{.sample = blockStart, .block = block, .dumpIndex = runIndex, .id = id,
                                     .value = rest, .uploadId = 0, .transition = 0};
            holdForProcess(r, held);
            if (to == ReleaseTo::Panic)
                static_cast<void>(releaseRing->tryPush(
                    ReleaseReport{.kind = ReleaseReport::Kind::Controller, .id = id, .value = rest}));
            else if (r.stopReturnedCount < r.stopReturned.size())
                r.stopReturned[r.stopReturnedCount++] = ReturnedParam{.id = id, .value = rest};
        });
    }

    static void runProcess(RunResources& r, std::int64_t blockStart) noexcept
    {
        const ProcessConfig& c = r.config;
        Vst::ProcessContext& context = r.context;
        context.state = static_cast<Steinberg::uint32>(Vst::ProcessContext::kPlaying | Vst::ProcessContext::kTempoValid |
                                                       Vst::ProcessContext::kTimeSigValid |
                                                       Vst::ProcessContext::kProjectTimeMusicValid);
        context.sampleRate = static_cast<double>(c.sampleRate);
        context.projectTimeSamples = blockStart;
        context.projectTimeMusic = static_cast<double>(blockStart) * c.tempo / (60.0 * static_cast<double>(c.sampleRate));
        context.tempo = c.tempo;
        context.timeSigNumerator = c.tsNum;
        context.timeSigDenominator = c.tsDen;

        // FR-024: zero-filled inputs with their silence flags; outputs cleared before the plugin writes them.
        for (Steinberg::int32 bus = 0; bus < r.data.numInputs; ++bus) {
            Vst::AudioBusBuffers& buffers = r.data.inputs[bus];
            for (Steinberg::int32 ch = 0; ch < buffers.numChannels; ++ch) {
                if (buffers.channelBuffers32[ch] != nullptr)
                    std::fill_n(buffers.channelBuffers32[ch], c.blockSize, 0.0f);
            }
            buffers.silenceFlags = silentMask(buffers.numChannels);
        }
        for (Steinberg::int32 bus = 0; bus < r.data.numOutputs; ++bus) {
            Vst::AudioBusBuffers& buffers = r.data.outputs[bus];
            for (Steinberg::int32 ch = 0; ch < buffers.numChannels; ++ch) {
                if (buffers.channelBuffers32[ch] != nullptr)
                    std::fill_n(buffers.channelBuffers32[ch], c.blockSize, 0.0f);
            }
            buffers.silenceFlags = 0;
        }
        static_cast<void>(r.processor->process(r.data));
    }

    void pushOutput(RunResources& r, sync::PacingTimer& timer, bool paced) noexcept
    {
        const float* const* channels = r.silenceChannels.data();
        if (r.data.numOutputs > 0 && r.data.outputs[0].numChannels > 0)
            channels = r.data.outputs[0].channelBuffers32;
        if (!paced) {
            // Unpaced blocks run back to back, faster than the writer's 1 ms drain: while the ring is full the
            // audio thread steps its own timer (no lock, no signal), for at most kBackoffLimitNs; then the push is
            // tried and a full ring counted (FR-025).
            const std::int64_t until = steadyNowNs() + kBackoffLimitNs;
            while (r.pushedBlocks - poppedBlocks.load(std::memory_order_acquire) >= r.ringBlocks) {
                const std::int64_t now = steadyNowNs();
                if (now >= until || abortRun.load(std::memory_order_acquire))
                    break;
                timer.waitUntil(now + kBackoffStepNs);
            }
        }
        if (r.ring->tryPushBlock(channels, r.config.blockSize))
            ++r.pushedBlocks;
        else
            wavOverflows.store(r.ring->overflows(), std::memory_order_relaxed);
    }

    void publishLastBlock(std::uint32_t run, std::int64_t index, std::int64_t projectTimeSamples) noexcept
    {
        const std::uint32_t seq = lastSeq.load(std::memory_order_relaxed);
        lastSeq.store(seq + 1u, std::memory_order_relaxed); // odd: being written
        std::atomic_thread_fence(std::memory_order_release);
        lastRun.store(run, std::memory_order_relaxed);
        lastIndex.store(index, std::memory_order_relaxed);
        lastPts.store(projectTimeSamples, std::memory_order_relaxed);
        lastSeq.store(seq + 2u, std::memory_order_release);
    }

    void runAudio()
    {
        sync::setThisThreadRole(sync::ThreadRole::Audio, L"krate-demo-host audio");
        sync::PacingTimer timer; // created before the seam, so outside the allocation probe's window
        if (void (*onStart)() = testSeams().onAudioThreadStart.load(std::memory_order_acquire); onStart != nullptr)
            onStart();

        RunResources& r = *res;
        const ProcessConfig& c = r.config;
        const auto frames = static_cast<std::int64_t>(c.blockSize);
        const auto rate = static_cast<std::int64_t>(c.sampleRate);
        const bool paced = c.pacing == ProcessConfig::Pacing::Realtime;
        const sync::ThreadRole role = sync::thisThreadRole();
        const std::int64_t t0 = steadyNowNs();
        runT0Ns_.store(t0, std::memory_order_release); // PD5: before the first block, so before any slate signal
        bool stopping = false;
        std::uint32_t tailLeft = 0;

        for (std::int64_t k = 0;; ++k) {
            if (abortRun.load(std::memory_order_acquire))
                break;

            // FR-022: block k is due at t0 + offsetNs(k * blockSize); a late block runs at once, none is skipped.
            std::int64_t scheduledNs = 0;
            if (paced) {
                scheduledNs = t0 + offsetNs(k * frames, rate);
                if (steadyNowNs() > scheduledNs) {
                    if (k > 0)
                        lateBlocks.fetch_add(1, std::memory_order_relaxed);
                } else {
                    timer.waitUntil(scheduledNs);
                }
            }
            const std::int64_t startNs = steadyNowNs();
            if (!paced)
                scheduledNs = startNs;
            const std::int64_t lateness = std::max<std::int64_t>(0, startNs - scheduledNs);
            lastLateness.store(lateness, std::memory_order_relaxed);
            if (lateness > maxLateness.load(std::memory_order_relaxed))
                maxLateness.store(lateness, std::memory_order_relaxed);

            const std::int64_t blockStart = r.startSample + k * frames;
            syncSchedule(r, blockStart);
            bool noteOffBlock = false;
            if (!stopping && stopRequested.load(std::memory_order_acquire)) {
                stopping = true;
                noteOffBlock = true;
                tailLeft = r.tailBlocks;
            }

            r.params.clear();
            r.events.clear();
            foldLivePoints(r, blockStart, k, startNs);
            if (void (*afterFold)() = testSeams().onAfterLiveFold.load(std::memory_order_acquire); afterFold != nullptr)
                afterFold();
            bool progressed = false;
            const bool panicking = panicRequested.exchange(false, std::memory_order_acq_rel);
            if (panicking) {
                progressed = r.cursor.dropAll() > 0 || progressed; // FR-054: every unapplied entry
                panicAdoptedUpTo.store(r.adopted, std::memory_order_release);
                releaseNotes(r, ReleaseTo::Panic, blockStart, k, startNs);
                returnControllers(r, ReleaseTo::Panic, blockStart, k, startNs);
            }
            if (stopping) {
                progressed = r.cursor.dropAll() > 0 || progressed; // the run ends: nothing more is applied
                if (noteOffBlock) {
                    releaseNotes(r, ReleaseTo::Stop, blockStart, k, startNs);
                    returnControllers(r, ReleaseTo::Stop, blockStart, k, startNs);
                    noteOffRole.store(role, std::memory_order_relaxed);
                }
            } else {
                r.cursor.forEachInBlock(blockStart, c.blockSize,
                                        [&](ScheduleBatch& batch, const ScheduleEntry& entry, std::int32_t offset) {
                                            applyEntry(r, batch, entry, offset, blockStart, k, startNs);
                                            progressed = true;
                                        });
            }

            runProcess(r, blockStart);
            handHeldParamsToMirror(r); // FR-035: after the block that carried them has been processed
            if (panicking)
                static_cast<void>(releaseRing->tryPush(ReleaseReport{.kind = ReleaseReport::Kind::End}));
            // After the hand-off, so a drain that read the counts before it posts another one (PD8).
            if (progressed)
                progress.fetch_add(1, std::memory_order_release);
            pushOutput(r, timer, paced);

            AudioLogRecord record{};
            record.tNs = startNs;
            record.kind = kAudioLogBlock;
            record.run = r.run;
            record.block = k;
            record.a = scheduledNs;
            record.b = blockStart;
            record.offset = static_cast<std::int32_t>(c.blockSize);
            pushRecord(record);
            publishLastBlock(r.run, k, blockStart);
            blocks.store(k + 1, std::memory_order_release);
            if (void (*onBlock)() = testSeams().onAudioBlock.load(std::memory_order_acquire); onBlock != nullptr)
                onBlock();

            if (stopping) {
                if (!noteOffBlock)
                    --tailLeft;
                if (tailLeft == 0) {
                    tailRole.store(role, std::memory_order_relaxed);
                    break;
                }
            }
        }

        // Every upload published to the run is applied or dropped (FR-143).
        adoptUpTo(r, runCount.load());
        if (r.cursor.dropAll() > 0)
            progress.fetch_add(1, std::memory_order_release);
        audioDone.store(true, std::memory_order_release); // the writer finishes the stop (plan §3.15)
    }
};

// ------------------------------------------------------------------------------
// ProcessLoop
// ------------------------------------------------------------------------------

ProcessLoop::ProcessLoop(HostLog& log, UiDispatcher& dispatcher, PluginSession& session)
    : log_(log), dispatcher_(dispatcher), session_(session), impl_(std::make_unique<Impl>(*this))
{
}

ProcessLoop::~ProcessLoop()
{
    if (impl_->audioThread.joinable()) { // a run still processing at teardown (the chain normally stopped it)
        impl_->abortRun.store(true, std::memory_order_release);
        sync::joinThread(impl_->audioThread);
    }
    if (impl_->res != nullptr && impl_->res->wavOpen) { // the writer thread has joined (HostApp member order)
        static_cast<void>(impl_->res->wav.finalize());
        impl_->res->wavOpen = false;
    }
}

void ProcessLoop::bindServer(RpcServer& server) noexcept
{
    server_ = &server;
}

void ProcessLoop::bindSlateTarget(SlateTarget* target) noexcept
{
    slateTarget_ = target;
}

Outcome<nlohmann::json> ProcessLoop::configure(PluginSession& session, const ProcessConfig& requested)
{
    return impl_->configure(session, requested);
}

ProcessConfig ProcessLoop::config() const
{
    sync::Lock lock(impl_->scheduleMutex_);
    return impl_->config_;
}

void ProcessLoop::beginStart(const PendingReply& pending, const std::filesystem::path& wav, std::int64_t startSample)
{
    impl_->beginStart(pending, wav, startSample);
}

void ProcessLoop::requestStop(PendingReply pending)
{
    impl_->requestStop(std::move(pending));
}

void ProcessLoop::stopThen(std::function<void()> onUi)
{
    if (impl_->runState.load() == Impl::RunState::Stopped) {
        dispatcher_.post(std::move(onUi)); // nothing processes: at once, posted
        return;
    }
    impl_->continuations.push_back(std::move(onUi));
    impl_->runState.store(Impl::RunState::Stopping);
    impl_->markStopRequested();
}

Outcome<nlohmann::json> ProcessLoop::scheduleUpload(const nlohmann::json& params,
                                                    std::shared_ptr<const DumpSnapshot> dump)
{
    return impl_->scheduleUpload(params, std::move(dump));
}

Outcome<std::uint32_t> ProcessLoop::upload(std::unique_ptr<ScheduleBatch> batch)
{
    return impl_->upload(std::move(batch));
}

std::uint32_t ProcessLoop::clear()
{
    return impl_->clear();
}

void ProcessLoop::requestPanic(PendingReply pending)
{
    // The audio thread takes the request at its next block; pollOnIpc answers (or answers {released: []} when the
    // run has already returned).
    impl_->panicPendings.push_back(std::move(pending));
    impl_->panicRequested.store(true, std::memory_order_release);
}

void ProcessLoop::pollOnIpc()
{
    impl_->pollOnIpc();
}

void ProcessLoop::enqueueLivePoint(std::int32_t dumpIndex, Steinberg::Vst::ParamID id, double value, Origin origin)
{
    impl_->enqueueLive(dumpIndex, id, value, origin);
}

std::optional<std::int64_t> ProcessLoop::enqueueHostLivePointForReply(std::int32_t dumpIndex,
                                                                      Steinberg::Vst::ParamID id, double value)
{
    return impl_->enqueueHostLiveForReply(dumpIndex, id, value);
}

void ProcessLoop::flushStoppedLivePoints()
{
    impl_->flushStoppedLive();
}

void ProcessLoop::dropStoppedLivePoints(const char* reason)
{
    impl_->dropStoppedLive(reason);
}

void ProcessLoop::serviceOnWriter()
{
    impl_->serviceOnWriter();
}

void ProcessLoop::reportHandlerCallsOnAudio(const std::vector<AudioLogRecord>& calls)
{
    if (server_ == nullptr)
        return;
    for (const AudioLogRecord& call : calls) {
        server_->notify("host.error", json{{"name", "handler_call_on_audio_thread"},
                                           {"message", "performEdit(" + std::to_string(call.id) +
                                                            ") called from process(); not forwarded"}});
    }
}

void ProcessLoop::setLatencySamples(std::uint32_t samples) noexcept
{
    impl_->latency.store(samples, std::memory_order_relaxed);
}

bool ProcessLoop::stopped() const noexcept
{
    return impl_->runState.load() == Impl::RunState::Stopped;
}

bool ProcessLoop::processing() const noexcept
{
    return impl_->processing.load(std::memory_order_acquire);
}

nlohmann::json ProcessLoop::stats() const
{
    return impl_->stats();
}

nlohmann::json ProcessLoop::lastBlock() const
{
    return impl_->lastBlockJson();
}

std::int64_t ProcessLoop::blockCounter() const noexcept
{
    return impl_->blocks.load(std::memory_order_acquire);
}

std::vector<std::uint32_t> ProcessLoop::droppedSlateIds() const
{
    if (impl_->res == nullptr)
        return {};
    return Impl::droppedSlatesOf(*impl_->res);
}

std::vector<SlateSignal> ProcessLoop::slateLog() const
{
    if (impl_->res == nullptr)
        return {};
    const Impl::RunResources& r = *impl_->res;
    const std::uint32_t count = r.slateLogCount.load(std::memory_order_acquire);
    return {r.slateLog.begin(), r.slateLog.begin() + static_cast<std::ptrdiff_t>(count)};
}

std::uint32_t ProcessLoop::slateLogOverflow() const noexcept
{
    return impl_->res != nullptr ? impl_->res->slateLogOverflow.load(std::memory_order_relaxed) : 0;
}

std::size_t ProcessLoop::livePointsWaiting() const noexcept
{
    return impl_->res != nullptr && impl_->res->live != nullptr ? impl_->res->live->sizeApprox() : 0;
}

bool ProcessLoop::stopRequested() const noexcept
{
    return impl_->stopRequested.load(std::memory_order_acquire);
}

void ProcessLoop::audioMain()
{
    impl_->runAudio();
}

} // namespace Krate::DemoHost
