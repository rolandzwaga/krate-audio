#pragma once
// Krate Demo fixture: test seams (specs/krate-demo-phase3 plan §3.3 row fixture_test_seams, "Seams compiled for tests
// only"; DS6, DS7, FR-054). In the bundle every seam holds its default (system clock, timer drain, zero delay); only C++
// test code reaches them, through FixtureTestAccess, which is defined in apps/krate-demo/fixture-plugin/tests only. No
// parameter, environment variable, interface or wire field reaches them (DS6). Frozen.

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

namespace Krate::DemoFixture {

enum class DrainTrigger : std::uint8_t { Timer, Explicit };

struct FixtureTestSeams {
    std::function<std::chrono::steady_clock::time_point()> clock;   // empty = std::chrono::steady_clock::now
    DrainTrigger drain = DrainTrigger::Timer;
    std::chrono::milliseconds applyDelay{0};                         // per action (DS6)
    std::optional<std::string> failApplyOn;                          // element id whose apply fails
    std::function<void()> onApply;                                   // KrateDemoFixture_NestedDrainDuringApply only
};

struct FixtureLockStats {
    std::uint64_t audioAcquisitions = 0;
    std::uint64_t otherAcquisitions = 0;
};

// A std::mutex that counts its acquisitions by thread class (FR-054's lock-identity seam).
class FixtureTrackedMutex {
public:
    FixtureTrackedMutex() = default;
    FixtureTrackedMutex(const FixtureTrackedMutex&) = delete;
    FixtureTrackedMutex& operator=(const FixtureTrackedMutex&) = delete;

    void lock();
    void unlock() noexcept;
    bool try_lock() noexcept;   // Lockable's member name (std::scoped_lock, std::unique_lock)
    [[nodiscard]] FixtureLockStats stats() const noexcept;

private:
    void countAcquisition() noexcept;   // called with mutex_ held, once per acquisition

    std::mutex mutex_;
    std::atomic<std::uint64_t> audioAcquisitions_{0};
    std::atomic<std::uint64_t> otherAcquisitions_{0};
};

// Names the thread FixtureTrackedMutex counts as the audio thread.
class FixtureLockProbe {
public:
    static void setAudioThread(std::thread::id audioThread) noexcept;
    static void clear() noexcept;
};

class FixtureUiThreadCheck;

// Held by a test that provokes one UI-thread violation on purpose (DS7).
class ScopedExpectedUiThreadViolation {
public:
    ScopedExpectedUiThreadViolation() noexcept;
    ~ScopedExpectedUiThreadViolation();
    ScopedExpectedUiThreadViolation(const ScopedExpectedUiThreadViolation&) = delete;
    ScopedExpectedUiThreadViolation& operator=(const ScopedExpectedUiThreadViolation&) = delete;

private:
    friend class FixtureUiThreadCheck;
    [[nodiscard]] static bool isActive() noexcept;   // true while any instance is alive (a static atomic depth)

    std::uint64_t violationsAtStart_;
};

// Declared only; defined in apps/krate-demo/fixture-plugin/tests/fixture_test_access.cpp.
struct FixtureTestAccess;

} // namespace Krate::DemoFixture
