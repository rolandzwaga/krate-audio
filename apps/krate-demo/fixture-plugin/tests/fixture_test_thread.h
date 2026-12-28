#pragma once
// Krate Demo fixture tests: ending a test thread's body from its catch (...) handler (SC-010, clang-tidy).
// An exception that leaves a std::thread's function calls std::terminate (bugprone-exception-escape). A thread body
// catches everything and passes the exception in flight to the test thread through the promise the test waits on; the
// test thread's future::get() then rethrows it, so the case fails with the exception's message instead of the process.

#include <cstdio>
#include <exception>
#include <future>

namespace Krate::DemoFixture::Test {

inline void passExceptionTo(std::promise<void>& done) noexcept {
    try {
        done.set_exception(std::current_exception());
    } catch (const std::future_error&) {
        // `done` was already satisfied: the throw came after the thread signalled, and nothing waits for it any more.
        std::fputs("fixture test thread: an exception after its promise was satisfied\n", stderr);
    }
}

} // namespace Krate::DemoFixture::Test
