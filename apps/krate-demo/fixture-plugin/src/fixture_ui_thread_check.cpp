// Krate Demo fixture: the UI-thread check (plan §3.3 row fixture_ui_thread_check, DS7). Every call is counted, and
// every call off the recorded UI thread is counted as a violation, in every configuration (process-wide atomics). In
// Debug a violation asserts unless a ScopedExpectedUiThreadViolation is alive. A check with no UI thread recorded
// (default id) matches no running thread, so every call it sees is a violation.

#include "fixture_ui_thread_check.h"

#include "fixture_test_seams.h"

#include <atomic>
#include <cassert>
#include <cstdio>

namespace Krate::DemoFixture {

namespace {

std::atomic<std::uint64_t>& checkedCounter() noexcept {
    static std::atomic<std::uint64_t> counter{0};
    return counter;
}

std::atomic<std::uint64_t>& violationCounter() noexcept {
    static std::atomic<std::uint64_t> counter{0};
    return counter;
}

} // namespace

FixtureUiThreadCheck::FixtureUiThreadCheck(std::thread::id ui) noexcept : ui_(ui) {}

void FixtureUiThreadCheck::setUiThread(std::thread::id ui) noexcept {
    ui_ = ui;
}

void FixtureUiThreadCheck::checkMutation([[maybe_unused]] const char* site) const noexcept {
    checkedCounter().fetch_add(1, std::memory_order_acq_rel);
    if (std::this_thread::get_id() == ui_)
        return;
    violationCounter().fetch_add(1, std::memory_order_acq_rel);
#ifndef NDEBUG
    const bool expected = ScopedExpectedUiThreadViolation::isActive();
    if (!expected)
        std::fprintf(stderr, "FixtureUiThreadCheck: view mutation off the UI thread at %s\n",
                     site != nullptr ? site : "(unnamed site)");
    assert(expected && "FixtureUiThreadCheck: view mutation off the UI thread (DS7)");
#endif
}

std::uint64_t FixtureUiThreadCheck::violations() noexcept {
    return violationCounter().load(std::memory_order_acquire);
}

std::uint64_t FixtureUiThreadCheck::checkedMutations() noexcept {
    return checkedCounter().load(std::memory_order_acquire);
}

} // namespace Krate::DemoFixture
