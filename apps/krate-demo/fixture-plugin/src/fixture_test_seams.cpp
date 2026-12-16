// Krate Demo fixture: test seams (plan §3.3 row fixture_test_seams; DS6, DS7, FR-054).
// FixtureTrackedMutex counts each acquisition as the audio thread's (the thread FixtureLockProbe names) or another
// thread's; ScopedExpectedUiThreadViolation holds a static atomic depth that FixtureUiThreadCheck reads, and its
// destructor asserts (Debug) that exactly one violation was counted while it lived.

#include "fixture_test_seams.h"

#include "fixture_ui_thread_check.h"

#include <cassert>

namespace Krate::DemoFixture {

namespace {

// The thread FixtureLockProbe names as the audio thread. The default id matches no running thread, so with no audio
// thread named every acquisition counts as another thread's.
std::atomic<std::thread::id>& probedAudioThread() noexcept {
    static std::atomic<std::thread::id> audioThread{};
    return audioThread;
}

std::atomic<int>& expectedViolationDepth() noexcept {
    static std::atomic<int> depth{0};
    return depth;
}

} // namespace

// ------------------------------------------------------------------------------
// FixtureTrackedMutex
// ------------------------------------------------------------------------------

void FixtureTrackedMutex::lock() {
    mutex_.lock();
    countAcquisition();
}

void FixtureTrackedMutex::unlock() noexcept {
    mutex_.unlock();
}

bool FixtureTrackedMutex::try_lock() noexcept {
    if (!mutex_.try_lock())
        return false;
    countAcquisition();
    return true;
}

FixtureLockStats FixtureTrackedMutex::stats() const noexcept {
    FixtureLockStats result;
    result.audioAcquisitions = audioAcquisitions_.load(std::memory_order_acquire);
    result.otherAcquisitions = otherAcquisitions_.load(std::memory_order_acquire);
    return result;
}

void FixtureTrackedMutex::countAcquisition() noexcept {
    if (std::this_thread::get_id() == probedAudioThread().load(std::memory_order_acquire))
        audioAcquisitions_.fetch_add(1, std::memory_order_acq_rel);
    else
        otherAcquisitions_.fetch_add(1, std::memory_order_acq_rel);
}

// ------------------------------------------------------------------------------
// FixtureLockProbe
// ------------------------------------------------------------------------------

void FixtureLockProbe::setAudioThread(std::thread::id audioThread) noexcept {
    probedAudioThread().store(audioThread, std::memory_order_release);
}

void FixtureLockProbe::clear() noexcept {
    probedAudioThread().store(std::thread::id{}, std::memory_order_release);
}

// ------------------------------------------------------------------------------
// ScopedExpectedUiThreadViolation
// ------------------------------------------------------------------------------

ScopedExpectedUiThreadViolation::ScopedExpectedUiThreadViolation() noexcept
    : violationsAtStart_(FixtureUiThreadCheck::violations()) {
    expectedViolationDepth().fetch_add(1, std::memory_order_acq_rel);
}

ScopedExpectedUiThreadViolation::~ScopedExpectedUiThreadViolation() {
    [[maybe_unused]] const std::uint64_t counted = FixtureUiThreadCheck::violations() - violationsAtStart_;
    expectedViolationDepth().fetch_sub(1, std::memory_order_acq_rel);
    assert(counted == 1u && "ScopedExpectedUiThreadViolation: exactly one UI-thread violation while it lived (DS7)");
}

bool ScopedExpectedUiThreadViolation::isActive() noexcept {
    return expectedViolationDepth().load(std::memory_order_acquire) > 0;
}

} // namespace Krate::DemoFixture
