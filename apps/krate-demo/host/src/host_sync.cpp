// Krate Demo host: thread roles, the synchronisation wrapper and the seam counters (plan §3.2).
#include "host_sync.h"

#include "host_clock.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <stdexcept>
#include <string>

namespace Krate::DemoHost::sync {

namespace {

ThreadRole& thisRole() noexcept
{
    thread_local ThreadRole role = ThreadRole::Other;
    return role;
}

// FR-124: process-wide, reset at each HostSessionFixture start.
struct Counters {
    std::atomic<std::uint64_t> offUiCalls{0};
    std::atomic<std::uint64_t> audioWaits{0};
    std::atomic<std::uint64_t> ipcWaits{0};
    std::atomic<std::uint64_t> handlerCallsOnAudio{0};
    std::atomic<std::uint64_t> handlerCallsOffUi{0};
};

Counters& counters() noexcept
{
    static Counters process;
    return process;
}

void bump(std::atomic<std::uint64_t>& counter) noexcept
{
    counter.fetch_add(1, std::memory_order_relaxed);
}

// A blocking wait: counted on the audio thread and on the ipc thread (plan §3.2, PD8).
void countWait() noexcept
{
    if (thisRole() == ThreadRole::Audio)
        bump(counters().audioWaits);
    else if (thisRole() == ThreadRole::Ipc)
        bump(counters().ipcWaits);
}

HANDLE asHandle(void* h) noexcept
{
    return static_cast<HANDLE>(h);
}

// A high-resolution waitable timer (the spike's createHighResolutionTimer, process_loop.cpp:103-110), falling back to a
// standard one where the high-resolution flag is refused. nullptr only when neither can be created.
void* createWaitableTimer() noexcept
{
    HANDLE h = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (h == nullptr)
        h = CreateWaitableTimerExW(nullptr, nullptr, 0, TIMER_ALL_ACCESS);
    return h;
}

// One relative wait on a waitable timer, in nanoseconds (the spike's waitRelativeNs, process_loop.cpp:80-88).
// false: the timer could not be armed or the wait failed.
bool waitRelativeNs(void* timer, std::int64_t ns) noexcept
{
    LARGE_INTEGER due{};
    due.QuadPart = -std::max<std::int64_t>(1, ns / 100);
    if (SetWaitableTimer(asHandle(timer), &due, 0, nullptr, nullptr, FALSE) == 0)
        return false;
    return WaitForSingleObject(asHandle(timer), INFINITE) == WAIT_OBJECT_0;
}

// Waits until the host's steady clock reaches targetNs (the spike's waitUntilNs, process_loop.cpp:90-101). A timer that
// wakes early is re-armed; one that cannot be armed ends the wait.
void waitUntilNs(void* timer, std::int64_t targetNs) noexcept
{
    for (;;) {
        const std::int64_t remaining = targetNs - steadyNowNs();
        if (remaining <= 0)
            return;
        if (!waitRelativeNs(timer, remaining))
            return;
    }
}

// One timer per sleeping thread (the writer's 1 ms tick, the IPC idle poll), created on its first sleep and closed at
// the thread's exit. Sleep / sleep_for would round a 1 ms tick up to the 15.6 ms system tick.
struct ThreadSleepTimer {
    void* handle = createWaitableTimer();
    ThreadSleepTimer() = default;
    ThreadSleepTimer(const ThreadSleepTimer&) = delete;
    ThreadSleepTimer& operator=(const ThreadSleepTimer&) = delete;
    ~ThreadSleepTimer()
    {
        if (handle != nullptr)
            CloseHandle(asHandle(handle));
    }
};

void sleepNs(std::int64_t ns)
{
    if (ns <= 0)
        return;
    thread_local ThreadSleepTimer timer;
    if (timer.handle != nullptr)
        waitUntilNs(timer.handle, steadyNowNs() + ns);
    else
        Sleep(static_cast<DWORD>(std::max<std::int64_t>(1, ns / 1'000'000)));
}

} // namespace

void setThisThreadRole(ThreadRole role, const wchar_t* name) noexcept
{
    thisRole() = role;
    if (name != nullptr)
        (void)SetThreadDescription(GetCurrentThread(), name); // a debugger label only: a failure changes nothing
}

ThreadRole thisThreadRole() noexcept
{
    return thisRole();
}

const char* roleName(ThreadRole role) noexcept
{
    switch (role) {
    case ThreadRole::Ui:
        return "ui";
    case ThreadRole::Audio:
        return "audio";
    case ThreadRole::Ipc:
        return "ipc";
    case ThreadRole::Writer:
        return "writer";
    case ThreadRole::Other:
        break;
    }
    return "other";
}

void Mutex::lock()
{
    // Counted before locking: an uncontended lock is still a violation on the audio thread. Not counted on ipc (§3.2).
    if (thisRole() == ThreadRole::Audio)
        bump(counters().audioWaits);
    mutex_.lock();
}

void Mutex::unlock() noexcept
{
    mutex_.unlock();
}

bool Mutex::try_lock() noexcept
{
    return mutex_.try_lock(); // never blocks, so never counted
}

// set and reset take the event's lock through Mutex::lock (one audio wait each on the audio thread); wait and waitFor
// count one wait per call and lock the underlying mutex directly, so a wait never counts its own re-locks.
void Event::set()
{
    {
        const Lock lock(mutex_);
        signalled_ = true;
    }
    cv_.notify_all();
}

void Event::reset()
{
    const Lock lock(mutex_);
    signalled_ = false;
}

void Event::wait()
{
    countWait();
    std::unique_lock<std::mutex> lock(mutex_.mutex_);
    cv_.wait(lock, [this] { return signalled_; });
}

bool Event::waitFor(std::chrono::milliseconds timeout)
{
    countWait();
    std::unique_lock<std::mutex> lock(mutex_.mutex_);
    return cv_.wait_for(lock, timeout, [this] { return signalled_; });
}

void sleepFor(std::chrono::microseconds d)
{
    countWait();
    sleepNs(std::chrono::duration_cast<std::chrono::nanoseconds>(d).count());
}

PacingTimer::PacingTimer() : handle_(createWaitableTimer())
{
    if (handle_ == nullptr)
        throw std::runtime_error("CreateWaitableTimerExW failed for the pacing timer, error " +
                                 std::to_string(GetLastError()));
}

PacingTimer::~PacingTimer()
{
    if (handle_ != nullptr)
        CloseHandle(asHandle(handle_));
}

void PacingTimer::waitUntil(std::int64_t steadyNs) noexcept
{
    waitUntilNs(handle_, steadyNs); // a wait on a timer, never on another thread (FR-029): not counted
}

void ipcIdlePoll(std::chrono::milliseconds d)
{
    sleepNs(std::chrono::duration_cast<std::chrono::nanoseconds>(d).count()); // PD8: the one uncounted ipc wait
}

SeamCounts seamCounts() noexcept
{
    SeamCounts counts;
    counts.offUiCalls = counters().offUiCalls.load(std::memory_order_relaxed);
    counts.audioWaits = counters().audioWaits.load(std::memory_order_relaxed);
    counts.ipcWaits = counters().ipcWaits.load(std::memory_order_relaxed);
    counts.handlerCallsOnAudio = counters().handlerCallsOnAudio.load(std::memory_order_relaxed);
    counts.handlerCallsOffUi = counters().handlerCallsOffUi.load(std::memory_order_relaxed);
    return counts;
}

void resetSeamCounts() noexcept
{
    counters().offUiCalls.store(0, std::memory_order_relaxed);
    counters().audioWaits.store(0, std::memory_order_relaxed);
    counters().ipcWaits.store(0, std::memory_order_relaxed);
    counters().handlerCallsOnAudio.store(0, std::memory_order_relaxed);
    counters().handlerCallsOffUi.store(0, std::memory_order_relaxed);
}

void noteOffUiCall([[maybe_unused]] const char* what) noexcept
{
    bump(counters().offUiCalls);
}

void noteHandlerCallOnAudio() noexcept
{
    bump(counters().handlerCallsOnAudio);
}

void noteHandlerCallOffUi() noexcept
{
    bump(counters().handlerCallsOffUi);
}

void joinThread(std::thread& thread)
{
    if (!thread.joinable())
        return; // nothing to wait for
    countWait();
    thread.join();
}

} // namespace Krate::DemoHost::sync
