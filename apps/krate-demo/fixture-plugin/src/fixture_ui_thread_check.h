#pragma once
// Krate Demo fixture: the UI-thread check (specs/krate-demo-phase3 plan §3.3 row fixture_ui_thread_check, DS7). Every
// view mutation calls checkMutation first; it counts checked mutations and violations (process-wide atomics) and, in
// Debug, asserts on a violation unless a ScopedExpectedUiThreadViolation is held. Frozen.

#include <cstdint>
#include <thread>

namespace Krate::DemoFixture {

class FixtureUiThreadCheck {
public:
    explicit FixtureUiThreadCheck(std::thread::id ui = {}) noexcept;
    void setUiThread(std::thread::id ui) noexcept;
    void checkMutation(const char* site) const noexcept;
    [[nodiscard]] static std::uint64_t violations() noexcept;
    [[nodiscard]] static std::uint64_t checkedMutations() noexcept;

private:
    std::thread::id ui_;
};

} // namespace Krate::DemoFixture
