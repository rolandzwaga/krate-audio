// Krate Demo host tests: slate.drawn and the slate capability (specs/krate-demo-phase9 plan §7.1, PD3, PD6; tasks.md
// T042 and correction 3; spec FR-032, FR-033, SC-008's slate.drawn halves). No case opens an editor
// (window_headless_test.cpp:1-5 form): the editor window is bound as the loop's SlateTarget but never open, so every
// reached slate takes PD6's headless path. The plugin is the in-process test double (DS15). Batches are injected with
// HostTestAccess::enqueueBatch (tasks correction 4), as slate_test.cpp's KrateDemoHost_SlatePublishedOnItsSample does.

#include "host_test_support.h"

#include "fixture_test_optional.h"

#include "process_loop.h"
#include "schedule.h"

#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

using Krate::DemoFixture::Test::requireValue;

namespace {

using Krate::DemoHost::HostTestAccess;
using Krate::DemoHost::ScheduleBatch;
using Krate::DemoHost::ScheduleEntry;
using Krate::DemoHost::Test::HostSessionFixture;
using Krate::DemoHost::Test::TestDoubleOptions;
using nlohmann::json;
using namespace std::chrono_literals;

constexpr std::uint32_t kSampleRate = 48000;
constexpr std::uint32_t kBlockSize = 256;
constexpr std::uint64_t kTwoSecondsOfBlocks = (2 * kSampleRate) / kBlockSize;
constexpr std::uint32_t kHoldMs = 500;

// One slate entry as validateUpload builds it, for HostTestAccess::enqueueBatch.
std::unique_ptr<ScheduleBatch> oneSlateBatch(std::int64_t sample, std::uint32_t slateId)
{
    auto batch = std::make_unique<ScheduleBatch>();
    ScheduleEntry entry;
    entry.sample = sample;
    entry.kind = ScheduleEntry::Kind::Slate;
    entry.uploadOrder = 0;
    entry.slateId = slateId;
    entry.token = 0x5A5A0000u + slateId;
    entry.holdMs = kHoldMs;
    batch->entries.push_back(entry);
    return batch;
}

std::string drawnUtf8(const std::filesystem::path& path)
{
    const std::u8string text = path.u8string();
    return {text.begin(), text.end()};
}

bool drawnWaitForBlock(HostSessionFixture& fixture, std::uint64_t block, std::chrono::seconds guard)
{
    const auto end = std::chrono::steady_clock::now() + guard;
    while (fixture.audioBlock() < block) {
        if (std::chrono::steady_clock::now() > end)
            return false;
        std::this_thread::sleep_for(2ms);
    }
    return true;
}

// The run of one injected batch: unpaced, until block `untilBlock`, then process.stop. Returns the run number.
std::uint32_t drawnRunInjected(HostSessionFixture& fx, std::unique_ptr<ScheduleBatch> batch, std::uint64_t untilBlock)
{
    (void)fx.loadDouble(TestDoubleOptions{});
    (void)fx.call("process.configure",
                  json{{"sampleRate", kSampleRate}, {"blockSize", kBlockSize}, {"pacing", "unpaced"}});
    auto enqueued = HostTestAccess::enqueueBatch(fx.app(), std::move(batch));
    (void)requireValue(enqueued.value);
    const json started = fx.call("process.start", json{{"wavPath", drawnUtf8(fx.path("slate-drawn.wav"))}});
    REQUIRE(drawnWaitForBlock(fx, untilBlock, 60s));
    (void)fx.call("process.stop", json::object(), 60s);
    return started.at("run").get<std::uint32_t>();
}

// Every slate.drawn received, after waiting until at least `count` arrived (10 s guard) and then 200 ms more, so a
// second notification of the same slate would be seen.
std::vector<json> drawnNotifications(const HostSessionFixture& fx, std::size_t count)
{
    const auto end = std::chrono::steady_clock::now() + 10s;
    while (fx.notifications("slate.drawn").size() < count && std::chrono::steady_clock::now() < end)
        std::this_thread::sleep_for(10ms);
    std::this_thread::sleep_for(200ms);
    return fx.notifications("slate.drawn");
}

// PD3's ok: false form: drawnSample and removedSample null, the reason given.
void checkNotDrawn(const json& params, std::uint32_t slateId, std::uint32_t run, std::int64_t scheduledSample,
                   std::string_view reason)
{
    INFO(params.dump());
    CHECK(params.value("slateId", std::uint32_t{0}) == slateId);
    CHECK(params.value("run", std::uint32_t{0}) == run);
    CHECK(params.value("scheduledSample", std::int64_t{-1}) == scheduledSample);
    REQUIRE(params.contains("drawnSample"));
    CHECK(params.at("drawnSample").is_null());
    REQUIRE(params.contains("removedSample"));
    CHECK(params.at("removedSample").is_null());
    REQUIRE(params.contains("paced"));
    CHECK(params.at("paced") == json(false));
    REQUIRE(params.contains("ok"));
    CHECK(params.at("ok") == json(false));
    CHECK(params.value("reason", std::string{}) == reason);
    // PD3's closed member list: nothing else, and no screen position (plan §4.2, DS9).
    CHECK(params.size() == 8u);
}

} // namespace

// SC-008, PD6 "No editor bound or open": the injected one-slate batch of KrateDemoHost_SlatePublishedOnItsSample, run
// unpaced, reaches the UI thread with no open editor and is reported once, editor_unavailable.
TEST_CASE("KrateDemoHost_SlateDrawnHeadless", "[krate-demo][host][schedule]")
{
    constexpr std::int64_t kSlateSample = kSampleRate + 37; // 1 s and 37 samples: inside block 187

    HostSessionFixture fx("KrateDemoHost_SlateDrawnHeadless");
    const std::uint32_t run = drawnRunInjected(fx, oneSlateBatch(kSlateSample, 1), kTwoSecondsOfBlocks);

    // The control: the audio thread did apply the slate, so the notification below is the UI side's.
    REQUIRE(HostTestAccess::slateLog(fx.app()).size() == 1u);

    const std::vector<json> drawn = drawnNotifications(fx, 1);
    REQUIRE(drawn.size() == 1u);
    checkNotDrawn(drawn.front(), 1, run, kSlateSample, "editor_unavailable");
}

// Plan §7.1, PD6 "Run ends": a slate scheduled after the run's last block is never reached; the stop's last UI step
// reports it not_reached, exactly once.
TEST_CASE("KrateDemoHost_SlateNotReachedReported", "[krate-demo][host][schedule]")
{
    constexpr std::int64_t kLateSample = std::int64_t{60} * kSampleRate; // 60 s: far past the 2 s run

    HostSessionFixture fx("KrateDemoHost_SlateNotReachedReported");
    const std::uint32_t run = drawnRunInjected(fx, oneSlateBatch(kLateSample, 3), kTwoSecondsOfBlocks);

    // The control: the audio thread never applied it.
    REQUIRE(HostTestAccess::slateLog(fx.app()).empty());

    const std::vector<json> drawn = drawnNotifications(fx, 1);
    REQUIRE(drawn.size() == 1u);
    checkNotDrawn(drawn.front(), 3, run, kLateSample, "not_reached");
}

// FR-033, PD3: host.ready and host.capabilities advertise slate {version: 1}; the host version is 0.3.0
// (raised by specs/krate-demo-phase12 FR-012).
TEST_CASE("KrateDemoHost_CapabilitiesAdvertiseSlate", "[krate-demo][host][protocol]")
{
    HostSessionFixture fx("KrateDemoHost_CapabilitiesAdvertiseSlate");

    // host.capabilities first: its reply follows host.ready on the same stream (FR-081), so host.ready is in by then.
    const json capabilities = fx.call("host.capabilities");
    INFO(capabilities.dump());
    CHECK(capabilities.value("hostVersion", std::string{}) == "0.3.0");
    REQUIRE(capabilities.contains("slate"));
    CHECK(capabilities.at("slate") == json{{"version", 1}});

    const std::vector<json> ready = fx.notifications("host.ready");
    REQUIRE(ready.size() == 1u);
    const json& readyParams = ready.front();
    INFO(readyParams.dump());
    CHECK(readyParams.value("hostVersion", std::string{}) == "0.3.0");
    REQUIRE(readyParams.contains("capabilities"));
    const json& readyCapabilities = readyParams.at("capabilities");
    REQUIRE(readyCapabilities.contains("slate"));
    CHECK(readyCapabilities.at("slate") == json{{"version", 1}});
}
