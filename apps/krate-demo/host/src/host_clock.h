// Krate Demo host: the one steady clock every host time is read from (plan §3.5 `nowNs`, §3.10 `tNs`, §3.15 pacing;
// tasks T002 item 3). Nanoseconds since the steady clock's epoch, as std::int64_t.
#pragma once

#include <chrono>
#include <cstdint>

namespace Krate::DemoHost {

[[nodiscard]] inline std::int64_t steadyNowNs() noexcept
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

} // namespace Krate::DemoHost
