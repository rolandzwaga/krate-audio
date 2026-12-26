#pragma once

// ==============================================================================
// Seraphis - test seams of the Presentation API (Krate Demo Phase 13)
// ==============================================================================
// Spec: specs/krate-demo-phase13/spec.md (FR-044, FR-047, FR-048, SC-008, SC-014, SC-026, SC-031)
// Plan: specs/krate-demo-phase13/plan.md (section 3.10)
//
// In the plugin every seam holds its default. Only test code changes one, through PresentationTestAccess; no parameter,
// environment variable or wire field reaches it.
//
// Compiled only when KRATE_PRESENTATION_API is ON (Windows presentation builds, never a product build).
// ==============================================================================

#if KRATE_PRESENTATION_API

#include "presentation/presentation_contract.h"

#include <chrono>
#include <cstdint>
#include <functional>
#include <shared_mutex>
#include <thread>

namespace Seraphis {

namespace Presentation = Krate::Plugins::Presentation;

/// Declared only; defined in plugins/seraphis/tests/unit/presentation/presentation_test_access.h.
struct PresentationTestAccess;

struct PresentationTestSeams {
    std::function<std::chrono::steady_clock::time_point()> clock;  // empty = steady_clock::now
    /// Empty = nothing. Called once per ended operation, by the thread that ended it, outside the provider's locks.
    std::function<void(const Presentation::OperationRecord&)> onOperationEnded;
    bool holdDrawer = false;  // UI::PresentationEditor::setDrawerOpen moves nothing (SC-008)
};

struct PresentationLockStats {
    std::uint64_t audioAcquisitions = 0;
    std::uint64_t otherAcquisitions = 0;
};

/// Counts the acquisitions of every PresentationTrackedMutex by thread class, process-wide (SC-031).
class PresentationLockProbe {
public:
    static void setAudioThread(std::thread::id audioThread) noexcept;
    static void clear() noexcept;  // no audio thread, both counts 0
    [[nodiscard]] static PresentationLockStats stats() noexcept;

private:
    friend class PresentationTrackedMutex;
    static void noteAcquisition() noexcept;
};

/// The mutex of all three presentation locks (plan section 2.3). Shared, because the lifetime lock needs it. The member
/// names are the standard's, for std::scoped_lock, std::unique_lock and std::shared_lock.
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

/// FR-047: note() stands at every view change. It counts, and off the UI thread it counts a violation and asserts in a
/// debug build. Process-wide: every instance of the plugin shares the host's UI thread. Until setUiThread is called,
/// every note() is a violation.
class PresentationUiThreadCheck {
public:
    static void setUiThread(std::thread::id uiThread) noexcept;
    static void note() noexcept;
    [[nodiscard]] static std::uint64_t checked() noexcept;
    [[nodiscard]] static std::uint64_t violations() noexcept;
};

/// Held by a test that provokes exactly one violation on purpose.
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

}  // namespace Seraphis

#endif  // KRATE_PRESENTATION_API
