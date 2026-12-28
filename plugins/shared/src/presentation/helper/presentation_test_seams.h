#pragma once

// ==============================================================================
// Presentation helper - test seams (Krate Demo Phase 17)
// ==============================================================================
// Spec: specs/krate-demo-phase17/spec.md (FR-003, FR-007, FR-011)
// Plan: specs/krate-demo-phase17/plan.md (section 3.10)
//
// In a plugin every seam holds its default. Only test code changes one, through PresentationTestAccess; no parameter,
// environment variable or wire field reaches it.
//
// Thread: any thread for the lock probe, the mutex and the counters; UI thread for everything else.
// ==============================================================================

#include "presentation/presentation_contract.h"

#include <chrono>
#include <cstdint>
#include <functional>
#include <shared_mutex>
#include <thread>

namespace Krate::Plugins::Presentation {

/// Declared only. Each test executable defines its own; no two of them are linked together.
struct PresentationTestAccess;

/// Set on the UI thread: the first two before the service starts, holdPanels at any time.
struct PresentationTestSeams {
    std::function<std::chrono::steady_clock::time_point()> clock;  // empty = steady_clock::now
    /// Empty = nothing. Called once per ended operation, by the thread that ended it, outside the provider's locks.
    std::function<void(const OperationRecord&)> onOperationEnded;
    /// PresentationEditor::movePanelTo asks the adapter for the position the panel is at; everything after it runs.
    bool holdPanels = false;
};

/// Plain data; any thread.
struct PresentationLockStats {
    std::uint64_t audioAcquisitions = 0;
    std::uint64_t otherAcquisitions = 0;
};

/// Counts the acquisitions of every PresentationTrackedMutex by thread class, process-wide. Any thread.
class PresentationLockProbe {
public:
    static void setAudioThread(std::thread::id audioThread) noexcept;
    static void clearProbe() noexcept;  // no audio thread, both counts 0
    [[nodiscard]] static PresentationLockStats stats() noexcept;

private:
    friend class PresentationTrackedMutex;
    static void noteAcquisition() noexcept;
};

/// The mutex of all three presentation locks (plan section 2.3). Any thread but audio. Shared, because the lifetime
/// lock needs it. The member names are the standard's, for std::scoped_lock, std::unique_lock and std::shared_lock.
class PresentationTrackedMutex {
public:
    PresentationTrackedMutex() = default;
    ~PresentationTrackedMutex() = default;
    PresentationTrackedMutex(const PresentationTrackedMutex&) = delete;
    PresentationTrackedMutex& operator=(const PresentationTrackedMutex&) = delete;
    PresentationTrackedMutex(PresentationTrackedMutex&&) = delete;
    PresentationTrackedMutex& operator=(PresentationTrackedMutex&&) = delete;

    void lock();
    [[nodiscard]] bool try_lock() noexcept;
    void unlock() noexcept;
    void lock_shared();
    [[nodiscard]] bool try_lock_shared() noexcept;
    void unlock_shared() noexcept;

private:
    std::shared_mutex mutex_;
};

/// note() stands at every view change. It counts, and off the UI thread it counts a violation and asserts in a debug
/// build. Process-wide: every instance of the plugin shares the host's UI thread. Until setUiThread is called, every
/// note() is a violation. Callable on any thread.
class PresentationUiThreadCheck {
public:
    static void setUiThread(std::thread::id uiThread) noexcept;
    static void note() noexcept;
    [[nodiscard]] static std::uint64_t checked() noexcept;
    [[nodiscard]] static std::uint64_t violations() noexcept;
};

/// Held by a test that provokes exactly one violation on purpose. Any thread.
class ScopedExpectedUiThreadViolation {
public:
    ScopedExpectedUiThreadViolation() noexcept;
    ~ScopedExpectedUiThreadViolation();
    ScopedExpectedUiThreadViolation(const ScopedExpectedUiThreadViolation&) = delete;
    ScopedExpectedUiThreadViolation& operator=(const ScopedExpectedUiThreadViolation&) = delete;
    ScopedExpectedUiThreadViolation(ScopedExpectedUiThreadViolation&&) = delete;
    ScopedExpectedUiThreadViolation& operator=(ScopedExpectedUiThreadViolation&&) = delete;

private:
    friend class PresentationUiThreadCheck;
    [[nodiscard]] static bool isActive() noexcept;  // true while any instance lives

    std::uint64_t violationsAtStart_;
};

}  // namespace Krate::Plugins::Presentation
