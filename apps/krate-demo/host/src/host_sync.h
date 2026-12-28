// Krate Demo host: thread roles, the synchronisation wrapper and the seam counters (plan §3.2, PD8, PD10; FR-004,
// FR-029, FR-124). The ONLY host/src file, with host_sync.cpp, that names a standard or Win32 synchronisation primitive
// or a blocking wait (FR-124's list); every other file uses the types and functions below.
#pragma once

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <thread>

namespace Krate::DemoHost::sync {

enum class ThreadRole : std::uint8_t { Other, Ui, Audio, Ipc, Writer };

void setThisThreadRole(ThreadRole role, const wchar_t* name) noexcept; // + SetThreadDescription
[[nodiscard]] ThreadRole thisThreadRole() noexcept;                     // thread_local
[[nodiscard]] const char* roleName(ThreadRole role) noexcept;           // "ui" "audio" "ipc" "writer" "other"

// lock() on the audio thread increments audioWaits before locking; not counted on the ipc thread (plan §3.2).
class Mutex {
public:
    void lock();
    void unlock() noexcept;
    bool try_lock() noexcept;

private:
    friend class Event; // Event::wait / waitFor count once per call, so their own locking goes uncounted
    std::mutex mutex_;
};
using Lock = std::unique_lock<Mutex>;

// set / wait; wait and waitFor are counted on the audio thread (audioWaits) and on the ipc thread (ipcWaits).
class Event {
public:
    void set();
    void reset();
    void wait();
    bool waitFor(std::chrono::milliseconds timeout);

private:
    Mutex mutex_;
    std::condition_variable_any cv_;
    bool signalled_ = false;
};

void sleepFor(std::chrono::microseconds d); // counted on the audio and ipc threads

// Audio-thread pacing only (FR-022): waits on a timer, never on another thread (FR-029), so NOT counted.
class PacingTimer {
public:
    PacingTimer();  // CreateWaitableTimerExW(CREATE_WAITABLE_TIMER_HIGH_RESOLUTION)
    ~PacingTimer();
    PacingTimer(const PacingTimer&) = delete;
    PacingTimer& operator=(const PacingTimer&) = delete;
    void waitUntil(std::int64_t steadyNs) noexcept; // SetWaitableTimer + WaitForSingleObject

private:
    void* handle_ = nullptr;
};

// The IPC loop's idle poll (PD8): the one wait on the ipc thread that is not counted.
void ipcIdlePoll(std::chrono::milliseconds d);

// Process-wide counters (FR-124: per process, reset at each HostSessionFixture start). handlerCallsOnAudio and
// handlerCallsOffUi are plan §3.17's handler counters ("an atomic counter in the seam counts").
struct SeamCounts {
    std::uint64_t offUiCalls = 0;
    std::uint64_t audioWaits = 0;
    std::uint64_t ipcWaits = 0;
    std::uint64_t handlerCallsOnAudio = 0;
    std::uint64_t handlerCallsOffUi = 0;
};
[[nodiscard]] SeamCounts seamCounts() noexcept;
void resetSeamCounts() noexcept;
void noteOffUiCall(const char* what) noexcept; // called by plugin_ui_calls.cpp
void noteHandlerCallOnAudio() noexcept;        // called by component_handler.cpp (plan §3.17, thread rule "Audio")
void noteHandlerCallOffUi() noexcept;          // called by component_handler.cpp (plan §3.17, thread rule "any other")
void joinThread(std::thread& thread);          // counted as a wait on the audio and ipc threads

} // namespace Krate::DemoHost::sync
