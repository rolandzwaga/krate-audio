#if defined(_WIN32)

#include "process_loop.h"

#include "rpc_server.h"
#include "thread_log.h"
#include "ui_dispatcher.h"
#include "wav_writer.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <exception>
#include <iterator>
#include <stdexcept>
#include <string>
#include <utility>

// The device-free, paced process loop of plan §3.2.5 (tasks T014). Threads (plan §3.2.1):
// - audio: paces itself to the block's audio time on a high-resolution waitable timer, takes the pending schedule,
//   applies schedule entries and live points, calls process() once per block and hands everything it produced to the
//   writer through fixed SPSC rings. It allocates nothing, locks nothing, throws nothing and does no I/O; every
//   container it touches is sized in the constructor or in start(). It blocks only on the waitable timer, and in
//   thread_check on the hold event.
// - writer: a 1 ms high-resolution tick. Drains the WAV ring into WavWriter and the ThreadLog rings into the log,
//   forwards controller-bound schedule entries to the UI thread (PD7), deletes retired schedules, and reports every
//   ring overflow or dropped entry as a failed run in the log (never silent).
// Waitable timers: https://learn.microsoft.com/en-us/windows/win32/api/synchapi/nf-synchapi-createwaitabletimerexw
// (CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, Windows 10 1803+; SDK 10.0.26100.0 um/synchapi.h:641) and
// https://learn.microsoft.com/en-us/windows/win32/api/synchapi/nf-synchapi-setwaitabletimer (a negative due time is
// relative, in 100 ns units).

namespace KrateDemo::Probe {

namespace {

using Steinberg::int32;
using Steinberg::kResultOk;
using Steinberg::kResultTrue;
using Steinberg::tresult;
using Steinberg::Vst::Event;
using Steinberg::Vst::IParamValueQueue;
using Steinberg::Vst::ParamID;
using Steinberg::Vst::ProcessContext;

constexpr double kTempo = 120.0;                 // FR-023
constexpr int32 kTimeSigNumerator = 4;
constexpr int32 kTimeSigDenominator = 4;
constexpr int32 kEventCapacity = 512;            // EventList::setMaxSize (plan §3.2.5 "Buffers")
constexpr int32 kPointsPerQueue = 5;             // ParameterValueQueue reserve, parameterchanges.cpp:26, :32
constexpr int16_t kChannels = 16;
constexpr int16_t kPitches = 128;
constexpr std::size_t kWavBatchFrames = 4096;
constexpr int64_t kNsPerSecond = 1'000'000'000;
constexpr int64_t kWriterTickNs = 1'000'000;      // 1 ms (plan §3.2.5 "Writer thread")
constexpr int64_t kUiPollNs = 250'000;            // waitApplied poll
constexpr DWORD kHoldPollMs = 100;                // audio thread: re-check stop / abort while held
constexpr int64_t kHoldTimeoutNs = 5 * kNsPerSecond;
constexpr uint32_t kProcessContextState = ProcessContext::kPlaying | ProcessContext::kTempoValid |
                                          ProcessContext::kTimeSigValid | ProcessContext::kProjectTimeMusicValid;

std::string nsString(int64_t ns)
{
    return std::to_string(ns);
}

HANDLE asHandle(void* h) noexcept
{
    return static_cast<HANDLE>(h);
}

// One relative wait on a waitable timer, in nanoseconds. false: the timer could not be armed (the caller goes on).
bool waitRelativeNs(void* timer, int64_t ns) noexcept
{
    LARGE_INTEGER due {};
    due.QuadPart = -std::max<int64_t>(1, ns / 100);
    if (SetWaitableTimer(asHandle(timer), &due, 0, nullptr, nullptr, FALSE) == 0)
        return false;
    return WaitForSingleObject(asHandle(timer), INFINITE) == WAIT_OBJECT_0;
}

// Waits until steady_clock reaches targetNs. A timer that wakes early is re-armed; one that cannot be armed ends the
// wait (the block runs late, never skipped).
void waitUntilNs(void* timer, int64_t targetNs) noexcept
{
    for (;;) {
        const int64_t remaining = targetNs - ThreadLog::nowNs();
        if (remaining <= 0)
            return;
        if (!waitRelativeNs(timer, remaining))
            return;
    }
}

void* createHighResolutionTimer(const char* what)
{
    HANDLE h = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (h == nullptr)
        throw std::runtime_error(std::string("CreateWaitableTimerExW failed for the ") + what + " timer, error " +
                                 std::to_string(GetLastError()));
    return h;
}

void* createAutoResetEvent(const char* what)
{
    HANDLE h = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (h == nullptr)
        throw std::runtime_error(std::string("CreateEventW failed for ") + what + ", error " +
                                 std::to_string(GetLastError()));
    return h;
}

void closeHandle(void*& h) noexcept
{
    if (h != nullptr) {
        CloseHandle(asHandle(h));
        h = nullptr;
    }
}

bool validNote(int16_t channel, int16_t pitch) noexcept
{
    return channel >= 0 && channel < kChannels && pitch >= 0 && pitch < kPitches;
}

std::size_t noteWord(int16_t channel, int16_t pitch) noexcept
{
    return static_cast<std::size_t>(channel) * 2u + static_cast<std::size_t>(pitch) / 64u;
}

uint64_t noteBit(int16_t pitch) noexcept
{
    return uint64_t {1} << (static_cast<unsigned>(pitch) % 64u);
}

const char* opName(TimedEntry::Op op) noexcept
{
    switch (op) {
    case TimedEntry::Op::Param: return "param";
    case TimedEntry::Op::NoteOn: return "note_on";
    case TimedEntry::Op::NoteOff: return "note_off";
    }
    return "unknown";
}

int64_t ceilToBlock(int64_t sample, int64_t blockSize) noexcept
{
    return ((sample + blockSize - 1) / blockSize) * blockSize;
}

[[noreturn]] void refuse(int code, std::string message, nlohmann::json data = nlohmann::json::object())
{
    throw RpcError {code, std::move(message), std::move(data)};
}

} // namespace

ProcessLoop::ProcessLoop(Steinberg::Vst::IAudioProcessor& proc, Steinberg::Vst::IComponent& comp, ThreadLog& log,
                         UiDispatcher& ui, double sampleRate, int32_t blockSize, int32_t maxParams)
    : proc_(proc)
    , comp_(comp)
    , log_(log)
    , ui_(ui)
    , sampleRate_(sampleRate)
    , sampleRateInt_(std::llround(sampleRate))
    , blockSize_(blockSize)
    , maxParams_(std::max<int32_t>(0, maxParams))
    , paramQueue_(std::make_unique<SpscQueue<ProbeParamPoint, kLiveQueueSize>>())
    , noteQueue_(std::make_unique<SpscQueue<ProbeNoteEvent, kLiveQueueSize>>())
    , wavRing_(std::make_unique<SpscQueue<std::array<float, 2>, kWavRingFrames>>())
    , retired_(std::make_unique<SpscQueue<TimedSchedule*, kRetiredSize>>())
    , toUi_(std::make_unique<SpscQueue<ProbeParamPoint, kLiveQueueSize>>())
    , liveApplied_(std::make_unique<SpscQueue<TimedEntry, kLiveQueueSize>>())
    , reported_(std::make_unique<SpscQueue<ProbeParamPoint, kReportedSize>>())
{
    if (blockSize_ <= 0 || sampleRateInt_ <= 0)
        throw std::invalid_argument("ProcessLoop: block size and sample rate must be positive");
}

ProcessLoop::~ProcessLoop()
{
    // A loop that was never stopped (an error path): end both threads without the FR-015 steps. The stop sequence
    // is requestNoteOffsAndStop's; this only guarantees no thread outlives the object.
    abort_.store(true, std::memory_order_release);
    holdRequested_.store(false, std::memory_order_release);
    holdCmd_.store(2, std::memory_order_release);
    if (holdRelease_ != nullptr)
        SetEvent(asHandle(holdRelease_));
    try {
        if (audio_.joinable())
            audio_.join();
        if (writer_.joinable())
            writer_.join();
    } catch (...) {
        // join only throws on a programming error; the destructor must not throw.
    }
    if (uiAlive_)
        uiAlive_->store(false, std::memory_order_release);

    // Normally writerFinish has deleted these already (and nulled them).
    delete retireCarry_;
    delete active_;
    delete pending_.exchange(nullptr, std::memory_order_acq_rel);
    TimedSchedule* retired = nullptr;
    while (retired_->pop(retired))
        delete retired;

    closeHandle(audioTimer_);
    closeHandle(writerTimer_);
    closeHandle(uiWaitTimer_);
    closeHandle(holdReached_);
    closeHandle(holdRelease_);
}

void ProcessLoop::setController(Steinberg::Vst::IEditController* controller) noexcept
{
    controller_ = controller;
}

void ProcessLoop::start(const std::filesystem::path& wavPath)
{
    if (started_)
        refuse(-32010, "process loop already started");

    // Buffers (plan §3.2.5 "Buffers"): HostProcessData owns 256-sample buffers for every bus (processdata.h:44).
    if (!data_.prepare(comp_, blockSize_, Steinberg::Vst::kSample32))
        refuse(-32012, "HostProcessData::prepare failed", {{"call", "HostProcessData::prepare"}, {"tresult", nullptr}});
    data_.processMode = Steinberg::Vst::kRealtime;
    data_.numSamples = blockSize_;
    data_.inputParameterChanges = &inParams_;
    data_.outputParameterChanges = &outParams_;
    data_.inputEvents = &events_;
    data_.outputEvents = nullptr;
    data_.processContext = &context_;
    inParams_.setMaxParameters(maxParams_);
    outParams_.setMaxParameters(maxParams_);
    events_.setMaxSize(kEventCapacity);
    wavLeft_.assign(kWavBatchFrames, 0.0f);
    wavRight_.assign(kWavBatchFrames, 0.0f);

    audioTimer_ = createHighResolutionTimer("audio");
    writerTimer_ = createHighResolutionTimer("writer");
    uiWaitTimer_ = createHighResolutionTimer("ui wait");
    holdReached_ = createAutoResetEvent("holdReached");
    holdRelease_ = createAutoResetEvent("holdRelease");

    wav_ = std::make_unique<WavWriter>(wavPath, static_cast<uint32_t>(sampleRateInt_), uint16_t {2});
    uiAlive_ = std::make_shared<std::atomic<bool>>(true);

    const std::u8string pathU8 = wavPath.u8string();
    const std::string pathUtf8(reinterpret_cast<const char*>(pathU8.data()), pathU8.size());
    const int32 outBuses = data_.numOutputs;
    const int32 outChannels = outBuses > 0 ? data_.outputs[0].numChannels : 0;
    log_.line("process_start",
              {{"wavPath", pathUtf8}, {"sampleRate", sampleRate_}, {"blockSize", blockSize_},
               {"maxParams", maxParams_}, {"eventCapacity", kEventCapacity}, {"pointsPerQueue", kPointsPerQueue},
               {"inputBuses", data_.numInputs}, {"outputBuses", outBuses}, {"outputBus0Channels", outChannels},
               {"wavRingFrames", kWavRingFrames}});

    started_ = true;
    running_.store(true, std::memory_order_release);
    audio_ = std::thread(&ProcessLoop::audioMain, this);
    try {
        writer_ = std::thread(&ProcessLoop::writerMain, this);
    } catch (...) {
        abort_.store(true, std::memory_order_release);
        audio_.join();
        running_.store(false, std::memory_order_release);
        throw;
    }
}

bool ProcessLoop::queueParam(const ProbeParamPoint& p) noexcept
{
    uint64_t ticket = 0;
    return queueParam(p, ticket);
}

bool ProcessLoop::queueParam(const ProbeParamPoint& p, uint64_t& ticket) noexcept
{
    if (!paramQueue_->push(p))
        return false;
    ticket = ++pushedParams_; // the audio thread numbers its pops the same way (FIFO, one producer)
    return true;
}

bool ProcessLoop::queueNote(const ProbeNoteEvent& n) noexcept
{
    return noteQueue_->push(n);
}

std::optional<ProcessLoop::AppliedPoint> ProcessLoop::waitApplied(uint64_t ticket, std::chrono::milliseconds timeout)
{
    if (ticket == 0 || uiWaitTimer_ == nullptr)
        return std::nullopt;
    const int64_t deadline =
        ThreadLog::nowNs() + std::chrono::duration_cast<std::chrono::nanoseconds>(timeout).count();
    const std::size_t slot = static_cast<std::size_t>(ticket % kTicketSlots);
    for (;;) {
        if (appliedTicket_.load(std::memory_order_acquire) >= ticket) {
            // A slot is reused only kTicketSlots tickets later; the ticket is read on both sides of the fields.
            if (slotTicket_[slot].load(std::memory_order_acquire) != ticket)
                return std::nullopt;
            const AppliedPoint applied {slotBlock_[slot].load(std::memory_order_relaxed),
                                        slotSample_[slot].load(std::memory_order_relaxed)};
            if (slotTicket_[slot].load(std::memory_order_acquire) != ticket)
                return std::nullopt;
            return applied;
        }
        if (ThreadLog::nowNs() >= deadline)
            return std::nullopt;
        static_cast<void>(waitRelativeNs(uiWaitTimer_, kUiPollNs));
    }
}

int64_t ProcessLoop::uploadSchedule(std::unique_ptr<TimedSchedule> s, std::optional<int64_t> anchorSample)
{
    if (!s)
        refuse(-32602, "no schedule");
    if (!running_.load(std::memory_order_acquire) || stopRequested_.load(std::memory_order_acquire))
        refuse(-32010, "process loop not running");
    // Step 1 of the hand-off: only when the audio thread has finished the active schedule and the slot is empty.
    if (pending_.load(std::memory_order_acquire) != nullptr || !activeDone_.load(std::memory_order_acquire))
        refuse(-32010, "schedule still running");

    const int64_t bs = blockSize_;
    // currentSample_ is the first sample of the next block to run; the audio thread may be inside that block's
    // boundary already, so the first block sure to see the upload starts one block later.
    const int64_t current = currentSample_.load(std::memory_order_acquire);
    const int64_t earliest = current + bs;

    int64_t base = 0;
    if (anchorSample) {
        const int64_t anchor = *anchorSample;
        if (anchor < 0 || anchor % bs != 0)
            refuse(-32015, "anchorSample is not a non-negative multiple of " + std::to_string(bs),
                   {{"anchorSample", anchor}});
        if (current > anchor - bs)
            refuse(-32015, "anchor in the past", {{"anchorSample", anchor}, {"currentSample", current}});
        base = anchor;
    } else {
        const int64_t startDelay = s->baseSample; // the relative form (header comment)
        if (startDelay < 0 || startDelay % bs != 0)
            refuse(-32015, "startDelaySamples is not a non-negative multiple of " + std::to_string(bs),
                   {{"startDelaySamples", startDelay}});
        base = ceilToBlock(current, bs) + startDelay;
    }

    for (TimedEntry& e : s->entries) {
        const uint32_t index = e.op == TimedEntry::Op::Param ? e.param.entryIndex : e.note.entryIndex;
        if (e.sample < 0)
            refuse(-32015, "negative entry offset", {{"entryIndex", index}, {"offset", e.sample}});
        if (e.op != TimedEntry::Op::Param && !validNote(e.note.channel, e.note.pitch))
            refuse(-32602, "note channel or pitch out of range",
                   {{"entryIndex", index}, {"channel", e.note.channel}, {"pitch", e.note.pitch}});
        e.sample += base;
        if (e.sample < earliest)
            refuse(-32015, "schedule entry before the next block",
                   {{"entryIndex", index}, {"sample", e.sample}, {"earliestSample", earliest}, {"baseSample", base}});
        e.param.targetSample = e.sample;
        e.note.targetSample = e.sample;
    }
    std::stable_sort(s->entries.begin(), s->entries.end(),
                     [](const TimedEntry& a, const TimedEntry& b) { return a.sample < b.sample; });

    // Capacity per block, so the audio thread never grows a vector (plan §3.2.5 "Buffers"): at most 5 points per
    // parameter, maxParams distinct parameters and kEventCapacity events.
    std::vector<std::pair<ParamID, int32>> perParam;
    std::size_t i = 0;
    while (i < s->entries.size()) {
        const int64_t block = s->entries[i].sample / bs;
        perParam.clear();
        int32 notes = 0;
        for (; i < s->entries.size() && s->entries[i].sample / bs == block; ++i) {
            const TimedEntry& e = s->entries[i];
            if (e.op != TimedEntry::Op::Param) {
                if (++notes > kEventCapacity)
                    refuse(-32015, "more than " + std::to_string(kEventCapacity) + " note events in one block",
                           {{"block", block}});
                continue;
            }
            auto it = std::find_if(perParam.begin(), perParam.end(),
                                   [&](const std::pair<ParamID, int32>& q) { return q.first == e.param.id; });
            if (it == perParam.end()) {
                perParam.emplace_back(e.param.id, 0);
                it = std::prev(perParam.end());
                if (static_cast<int32>(perParam.size()) > maxParams_)
                    refuse(-32015, "more distinct parameters in one block than the plugin has",
                           {{"block", block}, {"maxParams", maxParams_}});
            }
            if (++it->second > kPointsPerQueue)
                refuse(-32015, "more than 5 points per parameter per block", {{"block", block}, {"id", e.param.id}});
        }
    }

    // The ipc thread's own copy of the last upload's sample range (plan §3.2.5 hand-off step 1).
    if (!s->entries.empty()) {
        const int64_t first = s->entries.front().sample;
        const int64_t last = s->entries.back().sample;
        if (hasLastUpload_ && first <= lastUploadLast_)
            refuse(-32010, "schedule overlaps the previous upload",
                   {{"firstSample", first}, {"previousFirst", lastUploadFirst_}, {"previousLast", lastUploadLast_}});
        hasLastUpload_ = true;
        lastUploadFirst_ = first;
        lastUploadLast_ = last;
    }

    s->baseSample = base;
    const std::size_t count = s->entries.size();
    // Step 2 of the hand-off.
    activeDone_.store(false, std::memory_order_release);
    pending_.store(s.release(), std::memory_order_release);
    log_.line("schedule_uploaded", {{"baseSample", base},
                                    {"anchored", anchorSample.has_value()},
                                    {"count", count},
                                    {"currentSample", current}});
    return base;
}

void ProcessLoop::holdAtNextBoundary()
{
    if (!running_.load(std::memory_order_acquire) || stopRequested_.load(std::memory_order_acquire))
        refuse(-32010, "process loop not running");
    if (holdActive_)
        refuse(-32010, "already holding");
    const uint64_t gen = heldGen_.load(std::memory_order_acquire);
    const int64_t requestNs = ThreadLog::nowNs();
    holdCmd_.store(0, std::memory_order_release);
    holdRequested_.store(true, std::memory_order_release);
    while (heldGen_.load(std::memory_order_acquire) == gen) {
        if (ThreadLog::nowNs() - requestNs > kHoldTimeoutNs) {
            holdRequested_.store(false, std::memory_order_release);
            holdCmd_.store(2, std::memory_order_release);
            SetEvent(asHandle(holdRelease_));
            log_.line("hold_timeout", {{"requestNs", nsString(requestNs)}});
            throw std::runtime_error("thread_check: the audio thread did not reach a block boundary within 5 s");
        }
        WaitForSingleObject(asHandle(holdReached_), 50);
    }
    holdActive_ = true;
    holdStartNs_ = ThreadLog::nowNs();
    log_.line("hold_reached", {{"block", heldAtBlock_.load(std::memory_order_acquire)},
                               {"requestNs", nsString(requestNs)},
                               {"waitNs", nsString(holdStartNs_ - requestNs)}});
}

ProcessLoop::HoldResult ProcessLoop::releaseOneBlockAndHold()
{
    if (!holdActive_)
        refuse(-32010, "not holding");
    const uint64_t gen = heldGen_.load(std::memory_order_acquire);
    const uint64_t carrying = heldAtBlock_.load(std::memory_order_acquire); // the block that runs on release
    const int64_t releaseNs = ThreadLog::nowNs();
    holdCmd_.store(1, std::memory_order_release);
    SetEvent(asHandle(holdRelease_));
    while (heldGen_.load(std::memory_order_acquire) == gen) {
        if (ThreadLog::nowNs() - releaseNs > kHoldTimeoutNs) {
            log_.line("hold_timeout", {{"releaseOneNs", nsString(releaseNs)}, {"carryingBlock", carrying}});
            throw std::runtime_error("thread_check: the released block did not complete within 5 s");
        }
        WaitForSingleObject(asHandle(holdReached_), 50);
    }
    log_.line("hold_one_block", {{"carryingBlock", carrying},
                                 {"heldAgainAtBlock", heldAtBlock_.load(std::memory_order_acquire)},
                                 {"releaseNs", nsString(releaseNs)}});
    return HoldResult {carrying};
}

void ProcessLoop::releaseHold()
{
    if (!holdActive_)
        return;
    holdRequested_.store(false, std::memory_order_release);
    holdCmd_.store(2, std::memory_order_release);
    SetEvent(asHandle(holdRelease_));
    holdActive_ = false;
    const int64_t endNs = ThreadLog::nowNs();
    log_.line("hold_released", {{"block", heldAtBlock_.load(std::memory_order_acquire)},
                                {"heldNs", nsString(endNs - holdStartNs_)}});
}

void ProcessLoop::requestNoteOffsAndStop(int32_t extraBlocks)
{
    if (!started_)
        refuse(-32010, "process loop not started");
    if (!audio_.joinable() && !writer_.joinable()) {
        log_.line("stop_step", {{"step", 0}, {"name", "already_stopped"}});
        return;
    }
    extraBlocks_.store(std::max<int32_t>(0, extraBlocks), std::memory_order_release);
    stopRequested_.store(true, std::memory_order_release);
    log_.line("stop_requested", {{"extraBlocks", std::max<int32_t>(0, extraBlocks)}});
    // A held audio thread is let go; it sees stopRequested_ at once.
    holdRequested_.store(false, std::memory_order_release);
    holdCmd_.store(2, std::memory_order_release);
    SetEvent(asHandle(holdRelease_));
    holdActive_ = false;

    // FR-015 steps 1 and 2 run on the audio thread; it exits after the last extra block.
    if (audio_.joinable())
        audio_.join();
    running_.store(false, std::memory_order_release);
    const uint64_t blocks = blocks_.load(std::memory_order_acquire);
    log_.line("stop_step", {{"step", 1},
                            {"name", "note_offs"},
                            {"by", "audio"},
                            {"ns", nsString(noteOffsNs_.load(std::memory_order_acquire))},
                            {"block", noteOffsBlock_.load(std::memory_order_acquire)},
                            {"noteOffs", noteOffsCount_.load(std::memory_order_acquire)}});
    log_.line("stop_step", {{"step", 2},
                            {"name", "extra_blocks"},
                            {"by", "audio"},
                            {"extraBlocks", extraBlocks_.load(std::memory_order_acquire)},
                            {"lastBlock", lastBlock_},
                            {"ns", nsString(lastBlockEndNs_.load(std::memory_order_acquire))},
                            {"blocks", blocks}});
    if (blocks > 0)
        logContext("last", lastBlock_, lastContext_);

    // Step 3 runs on the writer thread: it drains what is left, finalises the WAV and logs the step itself.
    if (writer_.joinable())
        writer_.join();
    // Closures the writer posted and the UI has not run yet must not reach the controller after this point.
    if (uiAlive_)
        uiAlive_->store(false, std::memory_order_release);

    // Step 4 on the UI thread, after the audio thread has joined.
    const int64_t step4Ns = ThreadLog::nowNs();
    const tresult processing = proc_.setProcessing(false);
    const tresult active = comp_.setActive(false);
    log_.line("stop_step", {{"step", 4},
                            {"name", "deactivate"},
                            {"by", ThreadLog::threadName()},
                            {"ns", nsString(step4Ns)},
                            {"setProcessing", processing},
                            {"setActive", active}});
}

ProcessLoop::Stats ProcessLoop::stats() const noexcept
{
    const uint64_t blocks = blocks_.load(std::memory_order_acquire);
    return Stats {blocks,
                  blocks * static_cast<uint64_t>(blockSize_),
                  wavFrames_.load(std::memory_order_acquire),
                  ringOverflow_.load(std::memory_order_acquire),
                  lateBlocks_.load(std::memory_order_acquire),
                  currentSample_.load(std::memory_order_acquire),
                  lastLatenessNs_.load(std::memory_order_acquire)};
}

// ---------------------------------------------------------------------------------------------------------------
// Audio thread
// ---------------------------------------------------------------------------------------------------------------

void ProcessLoop::audioMain() noexcept
{
    try {
        ThreadLog::nameThisThread("audio"); // before the loop: the only call here that may allocate
        const int64_t t0 = ThreadLog::nowNs();
        for (uint64_t block = 0;; ++block) {
            if (abort_.load(std::memory_order_acquire))
                break;
            if (stopPhase_ == 0 && stopRequested_.load(std::memory_order_acquire))
                stopPhase_ = 1;

            // thread_check (FR-031 check 6): hold before this block's process().
            if (stopPhase_ == 0 && holdRequested_.load(std::memory_order_acquire)) {
                heldAtBlock_.store(block, std::memory_order_release);
                heldGen_.fetch_add(1, std::memory_order_acq_rel);
                SetEvent(asHandle(holdReached_));
                for (;;) {
                    const int32_t cmd = holdCmd_.exchange(0, std::memory_order_acq_rel);
                    if (cmd != 0 || abort_.load(std::memory_order_acquire) ||
                        stopRequested_.load(std::memory_order_acquire))
                        break;
                    WaitForSingleObject(asHandle(holdRelease_), kHoldPollMs);
                }
                if (abort_.load(std::memory_order_acquire))
                    break;
                if (stopRequested_.load(std::memory_order_acquire))
                    stopPhase_ = 1;
            }

            // Pacing (FR-022): block k is due at t0 + k * blockSize * 1e9 / sampleRate ns, exact in int64_t.
            const int64_t scheduledNs =
                t0 + static_cast<int64_t>(block) * blockSize_ * kNsPerSecond / sampleRateInt_;
            if (ThreadLog::nowNs() > scheduledNs) {
                if (block > 0)
                    lateBlocks_.fetch_add(1, std::memory_order_relaxed); // runs at once; nothing is skipped
            } else {
                waitUntilNs(audioTimer_, scheduledNs);
            }
            const int64_t startNs = ThreadLog::nowNs();
            const int64_t blockStart = static_cast<int64_t>(block) * blockSize_;
            runBlock(block, startNs);
            const int64_t endNs = ThreadLog::nowNs();

            static_cast<void>(log_.pushBlockTiming(BlockTiming {block, scheduledNs, startNs, endNs}));
            lastLatenessNs_.store(startNs - scheduledNs, std::memory_order_relaxed);
            publishOutputs(blockStart);
            if (blockMaxTicket_ != 0)
                appliedTicket_.store(blockMaxTicket_, std::memory_order_release);
            if (block == 0)
                context0_ = context_;
            lastContext_ = context_;
            lastBlock_ = block;
            lastBlockEndNs_.store(endNs, std::memory_order_relaxed);
            currentSample_.store(blockStart + blockSize_, std::memory_order_release);
            blocks_.store(block + 1, std::memory_order_release); // publishes context0_ to the writer

            // FR-015 steps 1 and 2: note offs until none sounds, then extraBlocks more blocks.
            if (stopPhase_ == 1) {
                const bool silent = std::all_of(sounding_.begin(), sounding_.end(), [](uint64_t w) { return w == 0; });
                if (silent) {
                    stopPhase_ = 2;
                    extraLeft_ = extraBlocks_.load(std::memory_order_acquire);
                    if (extraLeft_ <= 0)
                        break;
                }
            } else if (stopPhase_ == 2) {
                if (--extraLeft_ <= 0)
                    break;
            }
        }
    } catch (...) {
        // process() threw: nothing may leave a thread entry (plan §3.2.9). The writer reports it.
        processErrors_.fetch_add(1, std::memory_order_relaxed);
    }
    running_.store(false, std::memory_order_release);
    audioExited_.store(true, std::memory_order_release);
}

void ProcessLoop::runBlock(uint64_t block, int64_t startNs)
{
    const int64_t blockStart = static_cast<int64_t>(block) * blockSize_;
    inParams_.clearQueue();
    outParams_.clearQueue();
    events_.clear();
    blockMaxTicket_ = 0;

    if (stopPhase_ == 0) {
        takePendingSchedule();
        applySchedule(block, blockStart, startNs); // the schedule first: it always has its reserved room
        drainLiveParams(block, blockStart);
        drainLiveNotes(blockStart);
    } else if (stopPhase_ == 1) {
        if (noteOffsNs_.load(std::memory_order_relaxed) == 0) {
            noteOffsNs_.store(startNs, std::memory_order_relaxed);
            noteOffsBlock_.store(block, std::memory_order_relaxed);
        }
        addStopNoteOffs(blockStart);
    }
    sortEventsAndTrackNotes();

    // ProcessContext (FR-023): musical time from the integer sample count; no musical time is converted to samples.
    context_ = ProcessContext {};
    context_.state = kProcessContextState;
    context_.sampleRate = sampleRate_;
    context_.projectTimeSamples = blockStart;
    context_.tempo = kTempo;
    context_.timeSigNumerator = kTimeSigNumerator;
    context_.timeSigDenominator = kTimeSigDenominator;
    context_.projectTimeMusic = static_cast<double>(blockStart) * kTempo / (60.0 * sampleRate_);

    // HostProcessData's buffers are uninitialised: silence in, and a zeroed output a plugin may leave untouched.
    for (int32 b = 0; b < data_.numInputs; ++b) {
        Steinberg::Vst::AudioBusBuffers& bus = data_.inputs[b];
        for (int32 c = 0; c < bus.numChannels; ++c)
            if (bus.channelBuffers32 != nullptr && bus.channelBuffers32[c] != nullptr)
                std::fill_n(bus.channelBuffers32[c], blockSize_, 0.0f);
        bus.silenceFlags = bus.numChannels >= 64 ? ~uint64_t {0} : ((uint64_t {1} << bus.numChannels) - 1u);
    }
    for (int32 b = 0; b < data_.numOutputs; ++b) {
        Steinberg::Vst::AudioBusBuffers& bus = data_.outputs[b];
        for (int32 c = 0; c < bus.numChannels; ++c)
            if (bus.channelBuffers32 != nullptr && bus.channelBuffers32[c] != nullptr)
                std::fill_n(bus.channelBuffers32[c], blockSize_, 0.0f);
        bus.silenceFlags = 0;
    }
    data_.numSamples = blockSize_;
    if (proc_.process(data_) != kResultOk)
        processErrors_.fetch_add(1, std::memory_order_relaxed);
}

void ProcessLoop::takePendingSchedule() noexcept
{
    // Step 3 of the hand-off: the retired pointer goes to the writer after its last use; never deleted here.
    if (retireCarry_ != nullptr && retired_->push(retireCarry_))
        retireCarry_ = nullptr;
    if (retireCarry_ != nullptr)
        return; // retired_ full: take the pending schedule at the next boundary
    if (pending_.load(std::memory_order_acquire) == nullptr)
        return;
    TimedSchedule* next = pending_.exchange(nullptr, std::memory_order_acq_rel);
    if (next == nullptr)
        return;
    if (active_ != nullptr && !retired_->push(active_))
        retireCarry_ = active_;
    active_ = next;
    cursor_ = 0;
    activeFinished_ = false;
}

void ProcessLoop::applySchedule(uint64_t block, int64_t blockStart, int64_t startNs) noexcept
{
    if (active_ == nullptr)
        return;
    const std::vector<TimedEntry>& entries = active_->entries;
    const int64_t blockEnd = blockStart + blockSize_;
    while (cursor_ < entries.size() && entries[cursor_].sample < blockEnd) {
        const TimedEntry& e = entries[cursor_];
        int64_t offset = e.sample - blockStart;
        if (offset < 0) {
            // Taken too late (the upload raced the loop): applied at once and recorded with its real sample, so the
            // run fails loudly (scheduled != applied); never shifted silently.
            offset = 0;
            lateEntries_.fetch_add(1, std::memory_order_relaxed);
        }
        const int64_t applied = blockStart + offset;
        const auto sampleOffset = static_cast<int32>(offset);
        bool ok = false;
        uint32_t entryIndex = 0;
        if (e.op == TimedEntry::Op::Param) {
            entryIndex = e.param.entryIndex;
            ok = addParamPoint(e.param.id, sampleOffset, e.param.value);
            if (ok && e.param.toController) {
                ProbeParamPoint p = e.param;
                p.targetSample = applied;
                if (!toUi_->push(p))
                    droppedToUi_.fetch_add(1, std::memory_order_relaxed);
            }
        } else {
            entryIndex = e.note.entryIndex;
            ok = addNoteEvent(e.op == TimedEntry::Op::NoteOn, e.note.channel, e.note.pitch, e.note.velocity,
                              sampleOffset, blockStart, false);
        }
        if (ok)
            static_cast<void>(
                log_.pushAudioRecord(AudioRecord {entryIndex, active_->baseSample, e.sample, applied, block, startNs}));
        else
            droppedPoints_.fetch_add(1, std::memory_order_relaxed);
        ++cursor_;
    }
    if (!activeFinished_ && cursor_ >= entries.size()) {
        activeFinished_ = true;
        activeDone_.store(true, std::memory_order_release);
    }
}

void ProcessLoop::drainLiveParams(uint64_t block, int64_t blockStart) noexcept
{
    for (std::size_t n = 0; n < kLiveQueueSize; ++n) {
        if (!haveCarryParam_) {
            if (!paramQueue_->pop(carryParam_))
                return;
            haveCarryParam_ = true;
            carryParamTicket_ = ++poppedParams_;
        }
        const auto offset = static_cast<int32>(std::clamp<int64_t>(carryParam_.targetSample, 0, blockSize_ - 1));
        if (!addParamPoint(carryParam_.id, offset, carryParam_.value))
            return; // no room in this block: carried, in order, to the next one
        const int64_t applied = blockStart + offset;
        const std::size_t slot = static_cast<std::size_t>(carryParamTicket_ % kTicketSlots);
        slotBlock_[slot].store(block, std::memory_order_relaxed);
        slotSample_[slot].store(applied, std::memory_order_relaxed);
        slotTicket_[slot].store(carryParamTicket_, std::memory_order_release);
        blockMaxTicket_ = carryParamTicket_;
        TimedEntry record {};
        record.sample = applied;
        record.op = TimedEntry::Op::Param;
        record.param = carryParam_;
        if (!liveApplied_->push(record))
            droppedLogOnly_.fetch_add(1, std::memory_order_relaxed);
        haveCarryParam_ = false;
    }
}

void ProcessLoop::drainLiveNotes(int64_t blockStart) noexcept
{
    for (std::size_t n = 0; n < kLiveQueueSize; ++n) {
        if (!haveCarryNote_) {
            if (!noteQueue_->pop(carryNote_))
                return;
            haveCarryNote_ = true;
        }
        const auto offset = static_cast<int32>(std::clamp<int64_t>(carryNote_.targetSample, 0, blockSize_ - 1));
        if (events_.getEventCount() >= kEventCapacity)
            return; // carried to the next block
        static_cast<void>(addNoteEvent(carryNote_.on, carryNote_.channel, carryNote_.pitch, carryNote_.velocity, offset,
                                       blockStart, true));
        TimedEntry record {};
        record.sample = blockStart + offset;
        record.op = carryNote_.on ? TimedEntry::Op::NoteOn : TimedEntry::Op::NoteOff;
        record.note = carryNote_;
        if (!liveApplied_->push(record))
            droppedLogOnly_.fetch_add(1, std::memory_order_relaxed);
        haveCarryNote_ = false;
    }
}

void ProcessLoop::addStopNoteOffs(int64_t blockStart) noexcept
{
    // FR-015 step 1: a note off for every (channel, pitch) still sounding. sortEventsAndTrackNotes clears the bits of
    // the offs that fit; the rest follow in the next block.
    uint32_t added = 0;
    for (std::size_t w = 0; w < sounding_.size(); ++w) {
        uint64_t bits = sounding_[w];
        while (bits != 0) {
            const auto bit = static_cast<unsigned>(std::countr_zero(bits));
            bits &= bits - 1u;
            const auto channel = static_cast<int16_t>(w / 2u);
            const auto pitch = static_cast<int16_t>((w % 2u) * 64u + bit);
            if (!addNoteEvent(false, channel, pitch, 0.0f, 0, blockStart, false)) {
                noteOffsCount_.fetch_add(added, std::memory_order_relaxed);
                return;
            }
            ++added;
        }
    }
    noteOffsCount_.fetch_add(added, std::memory_order_relaxed);
}

bool ProcessLoop::addParamPoint(ParamID id, int32_t sampleOffset, double value) noexcept
{
    // Never past the reserved capacity: a new queue only below maxParams (setMaxParameters), a point only below the
    // 5 reserved per queue (parameterchanges.cpp:26, :32), so ParameterChanges never grows a vector here.
    const int32 used = inParams_.getParameterCount();
    IParamValueQueue* queue = nullptr;
    for (int32 i = 0; i < used; ++i) {
        IParamValueQueue* q = inParams_.getParameterData(i);
        if (q != nullptr && q->getParameterId() == id) {
            queue = q;
            break;
        }
    }
    if (queue == nullptr) {
        if (used >= maxParams_)
            return false;
        int32 index = 0;
        queue = inParams_.addParameterData(id, index);
    }
    if (queue == nullptr || queue->getPointCount() >= kPointsPerQueue)
        return false;
    int32 pointIndex = 0;
    return queue->addPoint(sampleOffset, value, pointIndex) == kResultTrue;
}

bool ProcessLoop::addNoteEvent(bool on, int16_t channel, int16_t pitch, float velocity, int32_t sampleOffset,
                               int64_t blockStart, bool live) noexcept
{
    Event e {};
    e.busIndex = 0;
    e.sampleOffset = sampleOffset;
    e.ppqPosition = static_cast<double>(blockStart + sampleOffset) * kTempo / (60.0 * sampleRate_);
    e.flags = live ? static_cast<Steinberg::uint16>(Event::kIsLive) : Steinberg::uint16 {0};
    if (on) {
        e.type = Event::kNoteOnEvent;
        e.noteOn.channel = channel;
        e.noteOn.pitch = pitch;
        e.noteOn.tuning = 0.0f;
        e.noteOn.velocity = velocity;
        e.noteOn.length = 0;
        e.noteOn.noteId = -1;
    } else {
        e.type = Event::kNoteOffEvent;
        e.noteOff.channel = channel;
        e.noteOff.pitch = pitch;
        e.noteOff.velocity = velocity;
        e.noteOff.noteId = -1;
        e.noteOff.tuning = 0.0f;
    }
    return events_.addEvent(e) == kResultTrue; // false only when full; EventList::addEvent never allocates
}

void ProcessLoop::sortEventsAndTrackNotes() noexcept
{
    // Stable insertion sort by sampleOffset in place (at most kEventCapacity events), then the sounding set is
    // updated in the order the plugin will see the events.
    const int32 count = events_.getEventCount();
    for (int32 i = 1; i < count; ++i) {
        const Event key = *events_.getEventByIndex(i);
        int32 j = i - 1;
        while (j >= 0 && events_.getEventByIndex(j)->sampleOffset > key.sampleOffset) {
            *events_.getEventByIndex(j + 1) = *events_.getEventByIndex(j);
            --j;
        }
        *events_.getEventByIndex(j + 1) = key;
    }
    for (int32 i = 0; i < count; ++i) {
        const Event& e = *events_.getEventByIndex(i);
        if (e.type == Event::kNoteOnEvent && validNote(e.noteOn.channel, e.noteOn.pitch))
            sounding_[noteWord(e.noteOn.channel, e.noteOn.pitch)] |= noteBit(e.noteOn.pitch);
        else if (e.type == Event::kNoteOffEvent && validNote(e.noteOff.channel, e.noteOff.pitch))
            sounding_[noteWord(e.noteOff.channel, e.noteOff.pitch)] &= ~noteBit(e.noteOff.pitch);
    }
}

void ProcessLoop::publishOutputs(int64_t blockStart) noexcept
{
    // WAV (FR-024): output bus 0, channels 0 and 1 (a mono bus is written to both; no bus writes silence).
    const float* left = nullptr;
    const float* right = nullptr;
    if (data_.numOutputs > 0 && data_.outputs[0].numChannels > 0 && data_.outputs[0].channelBuffers32 != nullptr) {
        left = data_.outputs[0].channelBuffers32[0];
        right = data_.outputs[0].numChannels > 1 ? data_.outputs[0].channelBuffers32[1] : left;
    }
    for (int32 i = 0; i < blockSize_; ++i) {
        const std::array<float, 2> frame {left != nullptr ? left[i] : 0.0f, right != nullptr ? right[i] : 0.0f};
        if (!wavRing_->push(frame)) {
            ringOverflow_.store(true, std::memory_order_relaxed);
            droppedWavFrames_.fetch_add(1, std::memory_order_relaxed);
        }
    }

    // FR-030: every value the plugin reported in the output parameter changes.
    const int32 queues = outParams_.getParameterCount();
    for (int32 q = 0; q < queues; ++q) {
        IParamValueQueue* queue = outParams_.getParameterData(q);
        if (queue == nullptr)
            continue;
        const int32 points = queue->getPointCount();
        for (int32 p = 0; p < points; ++p) {
            int32 offset = 0;
            double value = 0.0;
            if (queue->getPoint(p, offset, value) != kResultTrue)
                continue;
            const ProbeParamPoint point {queue->getParameterId(), value, blockStart + offset, 0u, false};
            if (!reported_->push(point))
                droppedLogOnly_.fetch_add(1, std::memory_order_relaxed);
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------
// Writer thread
// ---------------------------------------------------------------------------------------------------------------

void ProcessLoop::writerMain() noexcept
{
    try {
        ThreadLog::nameThisThread("writer");
        for (;;) {
            // The exit flag is read before the drain, so the last drain sees everything the audio thread produced.
            const bool exited = audioExited_.load(std::memory_order_acquire);
            writerDrain();
            if (exited)
                break;
            static_cast<void>(waitRelativeNs(writerTimer_, kWriterTickNs));
        }
        writerFinish();
    } catch (const std::exception& ex) {
        try {
            log_.line("writer_error", {{"what", ex.what()}});
        } catch (...) {
        }
    } catch (...) {
        try {
            log_.line("writer_error", {{"what", "unknown exception"}});
        } catch (...) {
        }
    }
}

void ProcessLoop::writerDrain()
{
    // WAV frames, in order.
    std::size_t n = 0;
    std::array<float, 2> frame {};
    while (wavRing_->pop(frame)) {
        wavLeft_[n] = frame[0];
        wavRight_[n] = frame[1];
        if (++n == wavLeft_.size()) {
            wav_->append(wavLeft_.data(), wavRight_.data(), n);
            wavFrames_.fetch_add(n, std::memory_order_release);
            n = 0;
        }
    }
    if (n > 0) {
        wav_->append(wavLeft_.data(), wavRight_.data(), n);
        wavFrames_.fetch_add(n, std::memory_order_release);
    }

    log_.drainAudioRings(); // `applied` and `block` lines

    if (!context0Logged_ && blocks_.load(std::memory_order_acquire) >= 1) {
        logContext("first", 0, context0_);
        context0Logged_ = true;
    }

    // PD7: the controller half of a scheduled parameter, applied on the audio thread, posted here, set on the UI.
    ProbeParamPoint p {};
    while (toUi_->pop(p)) {
        const int64_t postedNs = ThreadLog::nowNs();
        log_.line("ui_post", {{"id", p.id},
                              {"value", p.value},
                              {"entryIndex", p.entryIndex},
                              {"appliedSample", p.targetSample},
                              {"postedNs", nsString(postedNs)}});
        ui_.post([alive = uiAlive_, controller = controller_, log = &log_, p, postedNs]() {
            if (!alive->load(std::memory_order_acquire) || controller == nullptr) {
                log->line("ui_set_skipped", {{"id", p.id},
                                             {"entryIndex", p.entryIndex},
                                             {"reason", controller == nullptr ? "no controller" : "loop stopped"}});
                return;
            }
            const int64_t uiSetNs = ThreadLog::nowNs();
            const tresult result = controller->setParamNormalized(p.id, p.value);
            log->line("ui_set", {{"id", p.id},
                                 {"value", p.value},
                                 {"entryIndex", p.entryIndex},
                                 {"appliedSample", p.targetSample},
                                 {"postedNs", nsString(postedNs)},
                                 {"uiSetNs", nsString(uiSetNs)},
                                 {"tresult", result}});
        });
    }

    TimedEntry live {};
    while (liveApplied_->pop(live)) {
        nlohmann::json fields {{"op", opName(live.op)},
                               {"appliedSample", live.sample},
                               {"block", live.sample / blockSize_}};
        if (live.op == TimedEntry::Op::Param) {
            fields["id"] = live.param.id;
            fields["value"] = live.param.value;
            fields["entryIndex"] = live.param.entryIndex;
        } else {
            fields["channel"] = live.note.channel;
            fields["pitch"] = live.note.pitch;
            fields["velocity"] = live.note.velocity;
            fields["entryIndex"] = live.note.entryIndex;
        }
        log_.line("live_applied", fields);
    }

    ProbeParamPoint reported {};
    while (reported_->pop(reported))
        log_.line("reported", {{"id", reported.id},
                               {"value", reported.value},
                               {"sample", reported.targetSample},
                               {"block", reported.targetSample / blockSize_}});

    // Step 4 of the hand-off: retired schedules are deleted here, never on the audio thread.
    TimedSchedule* retired = nullptr;
    while (retired_->pop(retired)) {
        log_.line("schedule_retired", {{"baseSample", retired->baseSample}, {"count", retired->entries.size()}});
        delete retired;
    }

    // Losses are never silent: each is logged once per new count; the first four mark the run failed.
    if (!overflowLogged_ && ringOverflow_.load(std::memory_order_acquire)) {
        overflowLogged_ = true;
        log_.line("run_failed", {{"reason", "audio ring overflow"},
                                 {"droppedFrames", droppedWavFrames_.load(std::memory_order_acquire)}});
    }
    const auto reportCount = [this](const std::atomic<uint64_t>& counter, uint64_t& logged, const char* event,
                                    const char* reason) {
        const uint64_t now = counter.load(std::memory_order_acquire);
        if (now != logged) {
            logged = now;
            log_.line(event, {{"reason", reason}, {"count", now}});
        }
    };
    reportCount(lateEntries_, lateEntriesLogged_, "run_failed", "schedule entries applied after their sample");
    reportCount(droppedPoints_, droppedPointsLogged_, "run_failed", "schedule entries with no room in their block");
    reportCount(droppedToUi_, droppedToUiLogged_, "run_failed", "controller halves lost (ui ring full)");
    reportCount(processErrors_, processErrorsLogged_, "run_failed", "process() did not return kResultOk");
    reportCount(droppedLogOnly_, droppedLogOnlyLogged_, "ring_drop", "live_applied / reported lines lost");
}

void ProcessLoop::writerFinish()
{
    // The audio thread has exited (audioExited_ was read with acquire), so its schedule pointers are ours now.
    delete retireCarry_;
    retireCarry_ = nullptr;
    delete active_;
    active_ = nullptr;
    delete pending_.exchange(nullptr, std::memory_order_acq_rel);

    // FR-015 step 3.
    wav_->finalize();
    log_.line("stop_step", {{"step", 3},
                            {"name", "wav_closed"},
                            {"by", ThreadLog::threadName()},
                            {"ns", nsString(ThreadLog::nowNs())},
                            {"frames", wavFrames_.load(std::memory_order_acquire)},
                            {"blocks", blocks_.load(std::memory_order_acquire)},
                            {"graceful", stopRequested_.load(std::memory_order_acquire)}});
}

void ProcessLoop::logContext(const char* which, uint64_t block, const ProcessContext& ctx)
{
    nlohmann::json flags = nlohmann::json::array();
    const auto add = [&](uint32_t bit, const char* name) {
        if ((ctx.state & bit) != 0)
            flags.push_back(name);
    };
    add(ProcessContext::kPlaying, "kPlaying");
    add(ProcessContext::kCycleActive, "kCycleActive");
    add(ProcessContext::kRecording, "kRecording");
    add(ProcessContext::kSystemTimeValid, "kSystemTimeValid");
    add(ProcessContext::kContTimeValid, "kContTimeValid");
    add(ProcessContext::kProjectTimeMusicValid, "kProjectTimeMusicValid");
    add(ProcessContext::kBarPositionValid, "kBarPositionValid");
    add(ProcessContext::kCycleValid, "kCycleValid");
    add(ProcessContext::kTempoValid, "kTempoValid");
    add(ProcessContext::kTimeSigValid, "kTimeSigValid");
    add(ProcessContext::kChordValid, "kChordValid");
    add(ProcessContext::kSmpteValid, "kSmpteValid");
    add(ProcessContext::kClockValid, "kClockValid");
    log_.line("context", {{"which", which},
                          {"block", block},
                          {"state", ctx.state},
                          {"stateFlags", flags},
                          {"sampleRate", ctx.sampleRate},
                          {"projectTimeSamples", ctx.projectTimeSamples},
                          {"systemTime", ctx.systemTime},
                          {"continousTimeSamples", ctx.continousTimeSamples},
                          {"projectTimeMusic", ctx.projectTimeMusic},
                          {"barPositionMusic", ctx.barPositionMusic},
                          {"cycleStartMusic", ctx.cycleStartMusic},
                          {"cycleEndMusic", ctx.cycleEndMusic},
                          {"tempo", ctx.tempo},
                          {"timeSigNumerator", ctx.timeSigNumerator},
                          {"timeSigDenominator", ctx.timeSigDenominator},
                          {"chord", {{"keyNote", ctx.chord.keyNote},
                                     {"rootNote", ctx.chord.rootNote},
                                     {"chordMask", ctx.chord.chordMask}}},
                          {"smpteOffsetSubframes", ctx.smpteOffsetSubframes},
                          {"frameRate", {{"framesPerSecond", ctx.frameRate.framesPerSecond},
                                         {"flags", ctx.frameRate.flags}}},
                          {"samplesToNextClock", ctx.samplesToNextClock}});
}

} // namespace KrateDemo::Probe

#endif // defined(_WIN32)
