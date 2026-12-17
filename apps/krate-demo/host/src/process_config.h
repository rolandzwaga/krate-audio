// Krate Demo host: the processing configuration (plan §3.15, §3.5 process.configure, PD18; FR-020, FR-025, FR-039,
// FR-112). parseConfigure validates by hand and names the refused field: invalid_configuration with the field's JSON
// pointer path (/params/sampleRate, /params/blockSize, ...) for a value outside FR-020's sets.
#pragma once

#include "errors.h"

#include <nlohmann/json.hpp>

#include <cstdint>
#include <optional>

namespace Krate::DemoHost {

// PD18 defaults that are not configuration fields.
inline constexpr std::uint32_t kLiveRingCapacity = 1024; // live points, UI -> audio (PD6)
inline constexpr std::uint32_t kMaxBatchesPerRun = 256;  // uploads per run or start queue

struct ProcessConfig {
    std::uint32_t sampleRate = 48000; // 44100, 48000, 88200, 96000, 176400, 192000
    std::uint32_t blockSize = 256;    // 32..4096
    bool mono = false;                // channels: "stereo" | "mono"
    double tempo = 120.0;             // 20..999
    std::int32_t tsNum = 4;           // 1..32
    std::int32_t tsDen = 4;           // 1, 2, 4, 8, 16, 32
    enum class Pacing : std::uint8_t { Realtime, Unpaced };
    Pacing pacing = Pacing::Realtime;
    std::uint32_t wavRingBlocks = 0;  // 0 = PD18: ceil(2 * sampleRate / blockSize), minimum 1
    std::uint32_t mirrorCapacity = 4096;
    std::uint32_t maxPointsPerBlock = 32;  // 6..256
    std::uint32_t maxEventsPerBlock = 512; // 64..8192
    std::optional<std::uint32_t> tailBlocks; // unset = from getTailSamples (plan §3.15)
};

// `params` is process.configure's; fields absent keep `current`'s values.
[[nodiscard]] Outcome<ProcessConfig> parseConfigure(const nlohmann::json& params, const ProcessConfig& current);
// The full effective configuration, as process.configure answers it.
[[nodiscard]] nlohmann::json configToJson(const ProcessConfig& config);
// wavRingBlocks with PD18's default resolved.
[[nodiscard]] std::uint32_t resolvedWavRingBlocks(const ProcessConfig& config) noexcept;

} // namespace Krate::DemoHost
