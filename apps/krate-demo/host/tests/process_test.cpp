// Krate Demo host tests: the process loop's ProcessContext, its silent input and the configuration sets
// (specs/krate-demo-phase5 tasks.md T027; plan §7.1 rows SC-035 and FR-020; spec FR-020, FR-023, FR-024, SC-035).
// Both cases are G6 (they need a host session): red by assertion until then.

#include "host_test_support.h"

#include "pluginterfaces/vst/ivstprocesscontext.h"

#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace {

using Krate::DemoHost::Test::HostReply;
using Krate::DemoHost::Test::HostSessionFixture;
using Krate::DemoHost::Test::TestDoubleBlockRecord;
using Krate::DemoHost::Test::TestDoubleHandle;
using Krate::DemoHost::Test::TestDoubleOptions;
using Steinberg::Vst::ProcessContext;

// FR-084's table (plan §3.3), the wire values the contract schema pins (common.schema.json error_*).
constexpr int kInvalidConfigurationCode = -32020;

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

// A host error reply with this code, data.name and data.path (plan §3.3: every host error carries both).
void checkHostError(const HostReply& reply, int code, std::string_view name, std::string_view path)
{
    REQUIRE(reply.error.has_value());
    const nlohmann::json& error = *reply.error;
    CHECK(error.value("code", 0) == code);
    REQUIRE(error.contains("data"));
    const nlohmann::json& data = error.at("data");
    CHECK(data.value("name", std::string{}) == name);
    CHECK(data.value("path", std::string{}) == path);
}

} // namespace

// SC-035 (FR-023, FR-024): the test double (DS15) with one stereo audio input, 48 kHz / 256, tempo 120, 4/4, unpaced,
// 100 blocks. Block k carries projectTimeSamples k·256, tempo 120, 48000, kPlaying and projectTimeMusic k·256/48000·2
// (plan §3.15's flag set and formula); the input is zero-filled with both channels' silence flags set.
TEST_CASE("KrateDemoHost_PassesProcessContextAndSilentInput", "[krate-demo][host][process]")
{
    constexpr std::size_t kBlocks = 100;
    constexpr double kSampleRate = 48000.0;
    constexpr std::int64_t kBlockSize = 256;

    HostSessionFixture fx("PassesProcessContextAndSilentInput");
    TestDoubleOptions options;
    options.audioInput = true; // one stereo audio input (SC-035)
    TestDoubleHandle& handle = fx.loadDouble(options);

    nlohmann::json configure = nlohmann::json::object();
    configure["sampleRate"] = 48000;
    configure["blockSize"] = 256;
    configure["tempo"] = 120;
    configure["timeSignature"] = {{"numerator", 4}, {"denominator", 4}};
    configure["pacing"] = "unpaced";
    const nlohmann::json effective = fx.call("process.configure", configure);
    CHECK(effective.value("sampleRate", 0) == 48000);
    CHECK(effective.value("blockSize", 0) == 256);
    CHECK(effective.value("pacing", std::string{}) == "unpaced");

    fx.call("process.start", {{"wavPath", fx.path("run-1.wav").string()}});
    REQUIRE(waitForAudioBlocks(fx, kBlocks, std::chrono::seconds{30}));
    fx.call("process.stop", nlohmann::json::object(), std::chrono::seconds{30});

    REQUIRE(handle.blocks() >= kBlocks);
    for (std::size_t k = 0; k < kBlocks; ++k) {
        INFO("block " << k);
        const TestDoubleBlockRecord record = handle.block(k);
        const ProcessContext& context = record.context;
        const std::int64_t expectedSamples = static_cast<std::int64_t>(k) * kBlockSize;
        CHECK(context.projectTimeSamples == expectedSamples);
        CHECK(context.sampleRate == kSampleRate);
        CHECK(context.tempo == 120.0);
        CHECK(context.timeSigNumerator == 4);
        CHECK(context.timeSigDenominator == 4);
        CHECK((context.state & ProcessContext::kPlaying) != 0);
        CHECK((context.state & ProcessContext::kTempoValid) != 0);
        CHECK((context.state & ProcessContext::kTimeSigValid) != 0);
        CHECK((context.state & ProcessContext::kProjectTimeMusicValid) != 0);
        const double expectedMusic = static_cast<double>(expectedSamples) / kSampleRate * 2.0;
        CHECK(std::abs(context.projectTimeMusic - expectedMusic) <= 1e-9);
        // FR-024: zero-filled input, both channels' silence bits set, largest absolute input sample 0.
        CHECK((record.inputSilenceFlags & 0x3u) == 0x3u);
        CHECK(record.inputMaxAbs == 0.0f);
    }
}

// FR-020: a value outside the sets is refused invalid_configuration with the field's path, and the effective
// configuration is unchanged after each refusal; each of the six rates and the block sizes 32 and 4096 are accepted.
// The fixture accepts only stereo in and out (fixture_processor.cpp:50-55), so "mono" is refused for its layout.
TEST_CASE("KrateDemoHost_RefusesConfigurationOutsideSets", "[krate-demo][host][process]")
{
    HostSessionFixture fx("RefusesConfigurationOutsideSets");
    fx.loadFixture();

    const nlohmann::json base = fx.call("process.configure", nlohmann::json::object());
    REQUIRE(base.is_object());

    const std::vector<std::pair<nlohmann::json, std::string>> refusals = {
        {nlohmann::json{{"sampleRate", 22050}}, "/params/sampleRate"},
        {nlohmann::json{{"blockSize", 16}}, "/params/blockSize"},
        {nlohmann::json{{"blockSize", 8192}}, "/params/blockSize"},
        {nlohmann::json{{"channels", "mono"}}, "/params/channels"},
        {nlohmann::json{{"maxPointsPerBlock", 5}}, "/params/maxPointsPerBlock"},
        {nlohmann::json{{"maxEventsPerBlock", 63}}, "/params/maxEventsPerBlock"},
    };
    for (const auto& [params, path] : refusals) {
        INFO("process.configure " << params.dump());
        const HostReply reply = fx.request("process.configure", params);
        checkHostError(reply, kInvalidConfigurationCode, "invalid_configuration", path);
        CHECK(fx.call("process.configure", nlohmann::json::object()) == base);
    }

    constexpr std::array<int, 6> kRates = {44100, 48000, 88200, 96000, 176400, 192000};
    for (const int rate : kRates) {
        INFO("sampleRate " << rate);
        const nlohmann::json effective = fx.call("process.configure", {{"sampleRate", rate}});
        CHECK(effective.value("sampleRate", 0) == rate);
    }
    for (const int blockSize : {32, 4096}) {
        INFO("blockSize " << blockSize);
        const nlohmann::json effective = fx.call("process.configure", {{"blockSize", blockSize}});
        CHECK(effective.value("blockSize", 0) == blockSize);
    }
}
