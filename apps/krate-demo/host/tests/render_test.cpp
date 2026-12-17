// Krate Demo host tests: the WAV format per configuration, both pacing modes, and repeatable renders on the fixture
// (specs/krate-demo-phase5 tasks.md T027; plan §7.1 rows SC-018, SC-010; spec FR-020 to FR-026, DS6, SC-010, SC-018).
// All G6 (they need a host session): red by assertion until then. The sound-level checks run end to end through
// Module::create on the fixture bundle with its DS5 voice (FR-128); null depth through null_depth.h, never a digest.

#include "host_test_support.h"
#include "null_depth.h"

#include "fixture_ids.h"
#include "fixture_test_optional.h"

#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

using Krate::DemoFixture::Test::requireValue;

namespace {

using Krate::DemoHost::AudioLogRecord;
using Krate::DemoHost::HostTestAccess;
using Krate::DemoHost::kAudioLogApplyNoteOff;
using Krate::DemoHost::kAudioLogApplyNoteOn;
using Krate::DemoHost::kAudioLogApplyParam;
using Krate::DemoHost::kAudioLogNoteUnmatched;
using Krate::DemoHost::Test::HostReply;
using Krate::DemoHost::Test::HostSessionFixture;
using Krate::DemoHost::Test::nullDepthDb;
using Krate::DemoHost::Test::readWav;
using Krate::DemoHost::Test::WavInfo;

constexpr std::uint64_t kRenderBlockSize = 256;
constexpr std::uint64_t kTwoSecondsOfBlocks = (std::uint64_t{2} * 48000) / kRenderBlockSize; // 375
constexpr double kNullBarDb = -80.0;
constexpr std::size_t kScheduleEntries = 10;
constexpr std::uint32_t kRenderGainId = Krate::DemoFixture::kGainId;

// Waits until the current run's audio block counter reaches `blocks`; false when `guard` expires first.
bool waitForAudioBlocks(HostSessionFixture& fx, std::uint64_t blocks, std::chrono::seconds guard)
{
    const auto deadline = std::chrono::steady_clock::now() + guard;
    while (fx.audioBlock() < blocks) {
        if (std::chrono::steady_clock::now() >= deadline)
            return false;
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
    return true;
}

// An unsigned count the protocol carries as a JSON integer or a decimal string.
std::uint64_t asU64(const nlohmann::json& value)
{
    if (value.is_string())
        return std::stoull(value.get<std::string>());
    REQUIRE(value.is_number_unsigned());
    return value.get<std::uint64_t>();
}

// The fixture's schedule for the render cases, absolute samples at 48 kHz, inside 2 s: two notes on two channels, a
// five-point gain ramp, an immediate gain change and both note-offs.
nlohmann::json renderSchedule()
{
    const auto param = [](std::int64_t sample, double value, std::uint32_t transition) {
        return nlohmann::json{{"sample", sample}, {"kind", "param"}, {"id", kRenderGainId}, {"value", value},
                              {"transition", transition}};
    };
    const auto note = [](std::int64_t sample, const char* kind, int channel, int pitch, int velocity) {
        return nlohmann::json{{"sample", sample}, {"kind", kind},        {"channel", channel},
                              {"note", pitch},    {"velocity", velocity}};
    };
    nlohmann::json entries = nlohmann::json::array();
    entries.push_back(note(2400, "noteOn", 0, 69, 100));
    entries.push_back(param(4800, 0.3, 0));
    entries.push_back(param(7200, 0.45, 0));
    entries.push_back(param(9600, 0.6, 0));
    entries.push_back(param(12000, 0.75, 0));
    entries.push_back(param(14400, 0.9, 0));
    entries.push_back(note(24000, "noteOn", 1, 76, 80));
    entries.push_back(param(48000, 0.5, 1));
    entries.push_back(note(60000, "noteOff", 0, 69, 0));
    entries.push_back(note(84000, "noteOff", 1, 76, 0));
    return {{"baseSample", 0}, {"entries", entries}}; // entries land at baseSample + sample (FR-033)
}

// A delivered schedule entry without its wall-clock time (identical delivery = these fields, in log order).
struct RenderDelivery {
    std::uint32_t kind;
    std::uint32_t run;
    std::int64_t block;
    std::int64_t scheduled;
    std::int64_t applied;
    std::int32_t offset;
    std::uint32_t id;
    double value;
    std::uint32_t uploadId;
    std::uint32_t transition;
    bool operator==(const RenderDelivery&) const = default;
};

std::vector<RenderDelivery> scheduledDeliveries(const std::vector<AudioLogRecord>& records)
{
    std::vector<RenderDelivery> out;
    for (const AudioLogRecord& r : records) {
        if (r.kind == kAudioLogApplyParam || r.kind == kAudioLogApplyNoteOn || r.kind == kAudioLogApplyNoteOff ||
            r.kind == kAudioLogNoteUnmatched)
            out.push_back({.kind = r.kind, .run = r.run, .block = r.block, .scheduled = r.a, .applied = r.b,
                           .offset = r.offset, .id = r.id, .value = r.v, .uploadId = r.uploadId,
                           .transition = r.transition});
    }
    return out;
}

struct FixtureRender {
    WavInfo wav;
    std::vector<RenderDelivery> delivered;
};

// One fresh host session on the fixture: 48 kHz / 256 in `pacing`, the render schedule queued before the start, at
// least 2 s rendered, then stopped. The WAV and the delivery log are read before the session's temp dir is removed.
FixtureRender renderFixtureSchedule(const std::string& caseName, std::string_view pacing)
{
    INFO("render " << caseName << " (" << pacing << ")");
    HostSessionFixture fx(caseName);
    fx.loadFixture();
    fx.call("process.configure",
            {{"sampleRate", 48000}, {"blockSize", kRenderBlockSize}, {"pacing", std::string(pacing)}});
    const nlohmann::json upload = fx.call("schedule.upload", renderSchedule());
    CHECK(upload.value("accepted", 0u) == kScheduleEntries);

    const std::filesystem::path wav = fx.path("render.wav");
    fx.call("process.start", {{"wavPath", wav.string()}});
    REQUIRE(waitForAudioBlocks(fx, kTwoSecondsOfBlocks, std::chrono::seconds{30}));
    const nlohmann::json stop = fx.call("process.stop", nlohmann::json::object(), std::chrono::seconds{30});
    CHECK(asU64(stop.at("wavRingOverflows")) == 0);
    CHECK(asU64(stop.at("wavFrames")) == asU64(stop.at("blocks")) * kRenderBlockSize);

    FixtureRender out;
    out.wav = readWav(wav);
    out.delivered = scheduledDeliveries(HostTestAccess::deliveryRecords(fx.app()));
    return out;
}

// The render carries sound (so a null of two silent renders can never pass the bar vacuously) and every schedule
// entry was delivered.
void checkRenderIsReal(const FixtureRender& render)
{
    CHECK(render.wav.channels == 2);
    CHECK(render.wav.frames >= kTwoSecondsOfBlocks * kRenderBlockSize);
    float peak = 0.0f;
    for (const float sample : render.wav.interleaved)
        peak = std::max(peak, std::abs(sample));
    CHECK(peak > 1e-3f);
    CHECK(render.delivered.size() == kScheduleEntries);
}

} // namespace

// SC-018 (FR-020 to FR-026): for (44100, 32), (48000, 256) and (96000, 4096) stereo, the WAV is tag 3, 32 bit, the
// configured rate and channel count, and frames = blocks · blockSize exactly; mono is refused by name, because the
// fixture accepts only stereo in and out (fixture_processor.cpp:50-55).
TEST_CASE("KrateDemoHost_WavFormatPerConfiguration", "[krate-demo][host][render]")
{
    HostSessionFixture fx("WavFormatPerConfiguration");
    fx.loadFixture();

    const HostReply mono = fx.request("process.configure", {{"channels", "mono"}});
    const auto& monoError = requireValue(mono.error);
    CHECK(monoError.value("code", 0) == -32020);
    REQUIRE(monoError.contains("data"));
    CHECK(monoError.at("data").value("name", std::string{}) == "invalid_configuration");
    CHECK(monoError.at("data").value("path", std::string{}) == "/params/channels");

    struct Configuration {
        std::uint32_t sampleRate;
        std::uint32_t blockSize;
    };
    constexpr std::array<Configuration, 3> kConfigurations = {{
        {.sampleRate = 44100, .blockSize = 32},
        {.sampleRate = 48000, .blockSize = 256},
        {.sampleRate = 96000, .blockSize = 4096},
    }};
    for (const Configuration& c : kConfigurations) {
        INFO("sampleRate " << c.sampleRate << ", blockSize " << c.blockSize);
        fx.call("process.configure",
                {{"sampleRate", c.sampleRate}, {"blockSize", c.blockSize}, {"channels", "stereo"}, {"pacing", "unpaced"}});
        const std::filesystem::path wav =
            fx.path("format-" + std::to_string(c.sampleRate) + "-" + std::to_string(c.blockSize) + ".wav");
        fx.call("process.start", {{"wavPath", wav.string()}});
        REQUIRE(waitForAudioBlocks(fx, 16, std::chrono::seconds{30}));
        const nlohmann::json stop = fx.call("process.stop", nlohmann::json::object(), std::chrono::seconds{30});

        const std::uint64_t blocks = asU64(stop.at("blocks"));
        const std::uint64_t frames = blocks * c.blockSize;
        CHECK(asU64(stop.at("wavRingOverflows")) == 0);
        CHECK(asU64(stop.at("frames")) == frames);
        CHECK(asU64(stop.at("wavFrames")) == frames);

        const WavInfo info = readWav(wav);
        CHECK(info.formatTag == 3);
        CHECK(info.bits == 32);
        CHECK(info.sampleRate == c.sampleRate);
        CHECK(info.channels == 2);
        CHECK(info.frames == frames);
        CHECK(info.interleaved.size() == frames * 2);
    }
}

// SC-018 (DS6): the same schedule rendered realtime (2 s) and unpaced nulls at ≤ -80 dB and gives identical delivery
// logs. No wall-clock assertion, so no [wallclock] tag; the realtime render holds a shard about 2 s.
TEST_CASE("KrateDemoHost_PacingModesRenderAlike", "[krate-demo][host][render]")
{
    const FixtureRender unpaced = renderFixtureSchedule("PacingModesRenderAlike-unpaced", "unpaced");
    const FixtureRender realtime = renderFixtureSchedule("PacingModesRenderAlike-realtime", "realtime");
    checkRenderIsReal(unpaced);
    checkRenderIsReal(realtime);
    CHECK(nullDepthDb(unpaced.wav, realtime.wav) <= kNullBarDb);
    CHECK(unpaced.delivered == realtime.delivered);
}

// SC-010 gate half: two fresh sessions on the fixture, end to end through Module::create, unpaced: null ≤ -80 dB and
// identical delivery.
TEST_CASE("KrateDemoHost_FixtureRendersRepeatably", "[krate-demo][host][render]")
{
    const FixtureRender first = renderFixtureSchedule("FixtureRendersRepeatably-1", "unpaced");
    const FixtureRender second = renderFixtureSchedule("FixtureRendersRepeatably-2", "unpaced");
    checkRenderIsReal(first);
    checkRenderIsReal(second);
    CHECK(nullDepthDb(first.wav, second.wav) <= kNullBarDb);
    CHECK(first.delivered == second.delivered);
}
