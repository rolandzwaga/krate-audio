#pragma once
// Krate Demo fixture: what the processor received from the host, per process() call (specs/krate-demo-phase5 plan
// §3.23, DS5, FR-128). Written on the audio thread without allocation (relaxed element stores, counts published with
// release); read only through FixtureTestAccess. Includes no presentation header and no mutex header (FR-003).

#include <array>
#include <atomic>
#include <cstdint>

namespace Krate::DemoFixture {

struct FixtureReceivedPoint { std::uint64_t processCall; std::int32_t offset; std::uint32_t id; double value; };
struct FixtureReceivedEvent { std::uint64_t processCall; std::int32_t offset; std::uint16_t type; std::int16_t channel, pitch; float velocity; };
struct FixtureReceivedRecord {
  static constexpr std::uint32_t kMagic = 0x4B44'5235u;  static constexpr std::uint32_t kLayout = 1;
  std::uint32_t magic = kMagic, layout = kLayout;
  std::array<FixtureReceivedPoint, 32768> points{}; std::array<FixtureReceivedEvent, 8192> events{};
  std::atomic<std::uint32_t> pointCount{0}, eventCount{0}, overflow{0};
};

} // namespace Krate::DemoFixture
