// ==============================================================================
// Profundum - test seams of the Presentation API (Krate Demo Phase 11, plan section 3.7)
// ==============================================================================

#include "controller/presentation_test_seams.h"

#if KRATE_PRESENTATION_API

#include <atomic>
#include <cassert>

namespace Profundum {

namespace {

// A default thread id matches no running thread: with no audio thread named every acquisition counts as another
// thread's, and with no UI thread recorded every view change is a violation.
std::atomic<std::thread::id>& probedAudioThread() noexcept {
    static std::atomic<std::thread::id> thread{};
    return thread;
}

std::atomic<std::thread::id>& recordedUiThread() noexcept {
    static std::atomic<std::thread::id> thread{};
    return thread;
}

std::atomic<std::uint64_t>& audioAcquisitionCounter() noexcept {
    static std::atomic<std::uint64_t> counter{0};
    return counter;
}

std::atomic<std::uint64_t>& otherAcquisitionCounter() noexcept {
    static std::atomic<std::uint64_t> counter{0};
    return counter;
}

std::atomic<std::uint64_t>& checkedCounter() noexcept {
    static std::atomic<std::uint64_t> counter{0};
    return counter;
}

std::atomic<std::uint64_t>& violationCounter() noexcept {
    static std::atomic<std::uint64_t> counter{0};
    return counter;
}

std::atomic<int>& expectedViolationDepth() noexcept {
    static std::atomic<int> depth{0};
    return depth;
}

}  // namespace

// ------------------------------------------------------------------------------
// PresentationLockProbe
// ------------------------------------------------------------------------------

void PresentationLockProbe::setAudioThread(std::thread::id audioThread) noexcept {
    probedAudioThread().store(audioThread, std::memory_order_release);
}

void PresentationLockProbe::clear() noexcept {
    probedAudioThread().store(std::thread::id{}, std::memory_order_release);
    audioAcquisitionCounter().store(0, std::memory_order_release);
    otherAcquisitionCounter().store(0, std::memory_order_release);
}

PresentationLockStats PresentationLockProbe::stats() noexcept {
    return {.audioAcquisitions = audioAcquisitionCounter().load(std::memory_order_acquire),
            .otherAcquisitions = otherAcquisitionCounter().load(std::memory_order_acquire)};
}

void PresentationLockProbe::noteAcquisition() noexcept {
    const bool audio = std::this_thread::get_id() == probedAudioThread().load(std::memory_order_acquire);
    (audio ? audioAcquisitionCounter() : otherAcquisitionCounter()).fetch_add(1, std::memory_order_acq_rel);
}

// ------------------------------------------------------------------------------
// PresentationTrackedMutex
// ------------------------------------------------------------------------------

void PresentationTrackedMutex::lock() {
    mutex_.lock();
    PresentationLockProbe::noteAcquisition();
}

bool PresentationTrackedMutex::try_lock() noexcept {
    if (!mutex_.try_lock()) {
        return false;
    }
    PresentationLockProbe::noteAcquisition();
    return true;
}

void PresentationTrackedMutex::unlock() noexcept { mutex_.unlock(); }

void PresentationTrackedMutex::lock_shared() {
    mutex_.lock_shared();
    PresentationLockProbe::noteAcquisition();
}

bool PresentationTrackedMutex::try_lock_shared() noexcept {
    if (!mutex_.try_lock_shared()) {
        return false;
    }
    PresentationLockProbe::noteAcquisition();
    return true;
}

void PresentationTrackedMutex::unlock_shared() noexcept { mutex_.unlock_shared(); }

// ------------------------------------------------------------------------------
// PresentationUiThreadCheck
// ------------------------------------------------------------------------------

void PresentationUiThreadCheck::setUiThread(std::thread::id uiThread) noexcept {
    recordedUiThread().store(uiThread, std::memory_order_release);
}

void PresentationUiThreadCheck::note() noexcept {
    checkedCounter().fetch_add(1, std::memory_order_acq_rel);
    if (std::this_thread::get_id() == recordedUiThread().load(std::memory_order_acquire)) {
        return;
    }
    violationCounter().fetch_add(1, std::memory_order_acq_rel);
    assert(ScopedExpectedUiThreadViolation::isActive() && "presentation view change off the UI thread (FR-038)");
}

std::uint64_t PresentationUiThreadCheck::checked() noexcept {
    return checkedCounter().load(std::memory_order_acquire);
}

std::uint64_t PresentationUiThreadCheck::violations() noexcept {
    return violationCounter().load(std::memory_order_acquire);
}

// ------------------------------------------------------------------------------
// ScopedExpectedUiThreadViolation
// ------------------------------------------------------------------------------

ScopedExpectedUiThreadViolation::ScopedExpectedUiThreadViolation() noexcept
    : violationsAtStart_(PresentationUiThreadCheck::violations()) {
    expectedViolationDepth().fetch_add(1, std::memory_order_acq_rel);
}

ScopedExpectedUiThreadViolation::~ScopedExpectedUiThreadViolation() {
    [[maybe_unused]] const std::uint64_t counted = PresentationUiThreadCheck::violations() - violationsAtStart_;
    expectedViolationDepth().fetch_sub(1, std::memory_order_acq_rel);
    assert(counted == 1U && "exactly one UI-thread violation is expected while this object lives");
}

bool ScopedExpectedUiThreadViolation::isActive() noexcept {
    return expectedViolationDepth().load(std::memory_order_acquire) > 0;
}

}  // namespace Profundum

#endif  // KRATE_PRESENTATION_API
