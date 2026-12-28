// Krate Demo host: the processing configuration (plan §3.15, §3.5 process.configure, PD18; FR-020, FR-025, FR-039,
// FR-112). Each field is validated by hand: a value outside its set is invalid_configuration at the field's JSON
// pointer; a key process.configure does not know, or params that are not an object, is the JSON-RPC parameter error.
#include "process_config.h"

#include <array>
#include <cstdint>
#include <limits>
#include <string>
#include <utility>

namespace Krate::DemoHost {

namespace {

// True when v lies in [lo, hi]. NaN fails both comparisons, so it is never in range.
[[nodiscard]] constexpr bool inClosedRange(double v, double lo, double hi) { return v >= lo && v <= hi; }

using json = nlohmann::json;

constexpr std::array<std::uint32_t, 6> kSampleRates = {44100, 48000, 88200, 96000, 176400, 192000};
constexpr std::array<std::int32_t, 6> kDenominators = {1, 2, 4, 8, 16, 32};
constexpr std::uint32_t kMinBlockSize = 32;
constexpr std::uint32_t kMaxBlockSize = 4096;
constexpr double kMinTempo = 20.0;
constexpr double kMaxTempo = 999.0;
constexpr std::int64_t kMaxNumerator = 32;
constexpr std::uint32_t kMinPoints = 6;
constexpr std::uint32_t kMaxPoints = 256;
constexpr std::uint32_t kMinEvents = 64;
constexpr std::uint32_t kMaxEvents = 8192;
constexpr std::uint32_t kWavRingSeconds = 2; // PD18: the ring covers 2 s at the configured rate and block size
constexpr std::uint32_t kUnsetTailBlocks = 2; // FR-027's "else 2", when no plugin tail is known

HostError refused(std::string path, std::string message)
{
    return HostError{.name = HostErrorName::InvalidConfiguration, .message = std::move(message),
                     .path = std::move(path)};
}

// A JSON integer within [min, max] (signed or unsigned storage); a float, even an integral one, is not an integer.
bool integerIn(const json& value, std::int64_t min, std::int64_t max, std::int64_t& out)
{
    if (value.is_number_unsigned()) {
        const auto v = value.get<std::uint64_t>();
        if (std::cmp_greater(v, max))
            return false;
        out = static_cast<std::int64_t>(v);
        return out >= min;
    }
    if (value.is_number_integer()) {
        out = value.get<std::int64_t>();
        return out >= min && out <= max;
    }
    return false;
}

constexpr std::int64_t kMaxU32 = static_cast<std::int64_t>((std::numeric_limits<std::uint32_t>::max)());

} // namespace

Outcome<ProcessConfig> parseConfigure(const nlohmann::json& params, const ProcessConfig& current)
{
    using Result = Outcome<ProcessConfig>;
    if (params.is_null()) // no params member: nothing changes
        return Result::success(current);
    if (!params.is_object())
        return Result::failure(HostError{.name = HostErrorName::InvalidParams, .message = "params must be an object",
                                         .path = "/params"});

    ProcessConfig next = current;
    for (const auto& item : params.items()) {
        const std::string& key = item.key();
        const json& value = item.value();
        const std::string path = "/params/" + key;
        std::int64_t n = 0;
        if (key == "sampleRate") {
            bool known = false;
            if (integerIn(value, 0, kMaxU32, n)) {
                for (const std::uint32_t rate : kSampleRates)
                    known = known || std::cmp_equal(rate, n);
            }
            if (!known)
                return Result::failure(
                    refused(path, "sampleRate must be one of 44100, 48000, 88200, 96000, 176400, 192000"));
            next.sampleRate = static_cast<std::uint32_t>(n);
        } else if (key == "blockSize") {
            if (!integerIn(value, kMinBlockSize, kMaxBlockSize, n))
                return Result::failure(refused(path, "blockSize must be an integer 32 .. 4096"));
            next.blockSize = static_cast<std::uint32_t>(n);
        } else if (key == "channels") {
            if (value == "stereo")
                next.mono = false;
            else if (value == "mono")
                next.mono = true;
            else
                return Result::failure(refused(path, R"(channels must be "stereo" or "mono")"));
        } else if (key == "tempo") {
            const double tempo = value.is_number() ? value.get<double>() : 0.0;
            if (!value.is_number() || !inClosedRange(tempo, kMinTempo, kMaxTempo))
                return Result::failure(refused(path, "tempo must be a number 20 .. 999"));
            next.tempo = tempo;
        } else if (key == "timeSignature") {
            if (!value.is_object())
                return Result::failure(refused(path, "timeSignature must be {numerator, denominator}"));
            for (const auto& part : value.items()) {
                if (part.key() != "numerator" && part.key() != "denominator")
                    return Result::failure(HostError{.name = HostErrorName::InvalidParams,
                                                     .message = "timeSignature has no field " + part.key(),
                                                     .path = path + "/" + part.key()});
            }
            const auto numerator = value.find("numerator");
            if (numerator == value.end() || !integerIn(*numerator, 1, kMaxNumerator, n))
                return Result::failure(refused(path + "/numerator", "numerator must be an integer 1 .. 32"));
            const auto numeratorValue = static_cast<std::int32_t>(n);
            const auto denominator = value.find("denominator");
            bool known = false;
            if (denominator != value.end() && integerIn(*denominator, 1, kMaxNumerator, n)) {
                for (const std::int32_t d : kDenominators)
                    known = known || d == n;
            }
            if (!known)
                return Result::failure(refused(path + "/denominator", "denominator must be one of 1, 2, 4, 8, 16, 32"));
            next.tsNum = numeratorValue;
            next.tsDen = static_cast<std::int32_t>(n);
        } else if (key == "pacing") {
            if (value == "realtime")
                next.pacing = ProcessConfig::Pacing::Realtime;
            else if (value == "unpaced")
                next.pacing = ProcessConfig::Pacing::Unpaced;
            else
                return Result::failure(refused(path, R"(pacing must be "realtime" or "unpaced")"));
        } else if (key == "wavRingBlocks") {
            if (!integerIn(value, 1, kMaxU32, n))
                return Result::failure(refused(path, "wavRingBlocks must be an integer >= 1"));
            next.wavRingBlocks = static_cast<std::uint32_t>(n);
        } else if (key == "mirrorCapacity") {
            if (!integerIn(value, 1, kMaxU32, n))
                return Result::failure(refused(path, "mirrorCapacity must be an integer >= 1"));
            next.mirrorCapacity = static_cast<std::uint32_t>(n);
        } else if (key == "tailBlocks") {
            if (!integerIn(value, 0, kMaxU32, n))
                return Result::failure(refused(path, "tailBlocks must be an integer >= 0"));
            next.tailBlocks = static_cast<std::uint32_t>(n);
        } else if (key == "maxPointsPerBlock") {
            if (!integerIn(value, kMinPoints, kMaxPoints, n))
                return Result::failure(refused(path, "maxPointsPerBlock must be an integer 6 .. 256"));
            next.maxPointsPerBlock = static_cast<std::uint32_t>(n);
        } else if (key == "maxEventsPerBlock") {
            if (!integerIn(value, kMinEvents, kMaxEvents, n))
                return Result::failure(refused(path, "maxEventsPerBlock must be an integer 64 .. 8192"));
            next.maxEventsPerBlock = static_cast<std::uint32_t>(n);
        } else {
            return Result::failure(
                HostError{.name = HostErrorName::InvalidParams, .message = "process.configure has no field " + key,
                          .path = path});
        }
    }
    return Result::success(next);
}

nlohmann::json configToJson(const ProcessConfig& config)
{
    return json{{"sampleRate", config.sampleRate},
                {"blockSize", config.blockSize},
                {"channels", config.mono ? "mono" : "stereo"},
                {"tempo", config.tempo},
                {"timeSignature", {{"numerator", config.tsNum}, {"denominator", config.tsDen}}},
                {"pacing", config.pacing == ProcessConfig::Pacing::Unpaced ? "unpaced" : "realtime"},
                {"wavRingBlocks", resolvedWavRingBlocks(config)},
                {"mirrorCapacity", config.mirrorCapacity},
                // Unset: ProcessLoop::configure replaces it with the count from the loaded plugin's tail.
                {"tailBlocks", config.tailBlocks.value_or(kUnsetTailBlocks)},
                {"maxPointsPerBlock", config.maxPointsPerBlock},
                {"maxEventsPerBlock", config.maxEventsPerBlock}};
}

std::uint32_t resolvedWavRingBlocks(const ProcessConfig& config) noexcept
{
    if (config.wavRingBlocks != 0)
        return config.wavRingBlocks;
    const std::uint64_t blockSize = config.blockSize > 0 ? config.blockSize : 1;
    const std::uint64_t samples = std::uint64_t{kWavRingSeconds} * config.sampleRate;
    const std::uint64_t blocks = (samples + blockSize - 1) / blockSize;
    return blocks > 0 ? static_cast<std::uint32_t>(blocks) : 1u;
}

} // namespace Krate::DemoHost
