// Krate Demo host tests: the slate, audio side (specs/krate-demo-phase9 plan §7.1, PD3, PD5; tasks.md T020 and
// correction 3; spec FR-030, FR-031, SC-008). The upload refusals (PD3) through the protocol and through validateUpload,
// the ledger's slate rules, and the audio thread's slate log (PD5) for batches injected with
// HostTestAccess::enqueueBatch. No case opens an editor (window_headless_test.cpp:1-5 form); the plugin is the
// in-process test double (DS15). The slate.drawn halves are T042's (slate_drawn_test.cpp).

#include "host_test_support.h"

#include "fixture_test_optional.h"

#include "capacity_ledger.h"
#include "errors.h"
#include "plugin_session.h"
#include "process_loop.h"
#include "schedule.h"

#include "pluginterfaces/vst/ivsteditcontroller.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <nlohmann/json.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

using Krate::DemoFixture::Test::requireValue;

namespace {

using Krate::DemoHost::CapacityLedger;
using Krate::DemoHost::DumpSnapshot;
using Krate::DemoHost::HostError;
using Krate::DemoHost::HostErrorName;
using Krate::DemoHost::HostTestAccess;
using Krate::DemoHost::ScheduleBatch;
using Krate::DemoHost::ScheduleEntry;
using Krate::DemoHost::SlateSignal;
using Krate::DemoHost::UploadContext;
using Krate::DemoHost::Test::HostReply;
using Krate::DemoHost::Test::HostSessionFixture;
using Krate::DemoHost::Test::TestDoubleOptions;
using nlohmann::json;
using namespace std::chrono_literals;

constexpr std::uint32_t kSampleRate = 48000;
constexpr std::uint32_t kBlockSize = 256;
constexpr std::int64_t kFifthOfSecond = kSampleRate / 5; // 0.2 s
constexpr std::uint32_t kGain = 10;                        // defaultTestDoubleParams(): continuous, kCanAutomate

json slateEntry(std::int64_t sample, std::uint32_t slateId, std::uint32_t holdMs)
{
    return json{{"sample", sample}, {"kind", "slate"}, {"slateId", slateId}, {"token", 0x12345678u + slateId},
                {"holdMs", holdMs}};
}

json noteOn(std::int64_t sample, std::uint32_t order)
{
    return json{{"sample", sample}, {"kind", "noteOn"}, {"channel", order / 128}, {"note", order % 128},
                {"velocity", 100}};
}

json upload(json entries)
{
    return json{{"baseSample", 0}, {"entries", std::move(entries)}};
}

// A dump of one automatable parameter with an event bus: validateUpload's refusals of a slate never read it.
std::shared_ptr<const DumpSnapshot> oneParameterDump()
{
    auto dump = std::make_shared<DumpSnapshot>();
    dump->indexOf[kGain] = 0;
    dump->flags.push_back(Steinberg::Vst::ParameterInfo::kCanAutomate);
    dump->hasEventBus = true;
    return dump;
}

// An editor is open (UploadContext::editorOpen), 48 kHz, the default windows.
UploadContext editorContext()
{
    UploadContext context;
    context.dump = oneParameterDump();
    context.editorOpen = true;
    context.sampleRate = kSampleRate;
    context.blockSize = kBlockSize;
    context.maxPointsPerBlock = 32;
    context.maxEventsPerBlock = 512;
    return context;
}

// The refusal of an upload the case expects refused; the ledger stays as it was (validateUpload: all or nothing).
HostError refusal(const json& params, const UploadContext& context, CapacityLedger& ledger)
{
    auto outcome = Krate::DemoHost::validateUpload(params, context, ledger);
    return requireValue(outcome.error);
}

std::size_t accepted(const json& params, const UploadContext& context, CapacityLedger& ledger)
{
    auto outcome = Krate::DemoHost::validateUpload(params, context, ledger);
    if (outcome.error.has_value())
        FAIL("refused: " << outcome.error->message << " at " << outcome.error->path);
    REQUIRE(outcome.ok());
    const std::unique_ptr<ScheduleBatch> batch = outcome.take();
    REQUIRE(batch != nullptr);
    return batch->entries.size();
}

// A batch of slate entries as validateUpload would build it (sorted by sample, IDs 1..n), for
// HostTestAccess::enqueueBatch. A slate-only batch has no transitions.
std::unique_ptr<ScheduleBatch> slateBatch(const std::vector<std::int64_t>& samples, std::uint32_t holdMs)
{
    auto batch = std::make_unique<ScheduleBatch>();
    batch->entries.reserve(samples.size());
    for (std::size_t i = 0; i < samples.size(); ++i) {
        ScheduleEntry entry;
        entry.sample = samples[i];
        entry.kind = ScheduleEntry::Kind::Slate;
        entry.uploadOrder = static_cast<std::uint32_t>(i);
        entry.slateId = static_cast<std::uint32_t>(i + 1);
        entry.token = 0xA5A50000u + static_cast<std::uint32_t>(i);
        entry.holdMs = holdMs;
        batch->entries.push_back(entry);
    }
    return batch;
}

json configure(std::string_view pacing)
{
    return json{{"sampleRate", kSampleRate}, {"blockSize", kBlockSize}, {"pacing", std::string(pacing)}};
}

std::string utf8(const std::filesystem::path& path)
{
    const std::u8string text = path.u8string();
    return {text.begin(), text.end()};
}

json errorData(const HostReply& reply)
{
    if (!reply.error.has_value() || !reply.error->contains("data") || !reply.error->at("data").is_object())
        return json::object();
    return reply.error->at("data");
}

bool waitForBlock(HostSessionFixture& fixture, std::uint64_t block, std::chrono::seconds guard)
{
    const auto end = std::chrono::steady_clock::now() + guard;
    while (fixture.audioBlock() < block) {
        if (std::chrono::steady_clock::now() > end)
            return false;
        std::this_thread::sleep_for(2ms);
    }
    return true;
}

std::optional<json> waitForFinalApplied(const HostSessionFixture& fixture, std::uint32_t uploadId)
{
    const auto end = std::chrono::steady_clock::now() + 30s;
    for (;;) {
        for (const json& n : fixture.notifications("schedule.applied")) {
            const json& p = n.contains("method") && n.contains("params") ? n.at("params") : n;
            if (p.value("uploadId", std::int64_t{-1}) == static_cast<std::int64_t>(uploadId) && p.value("final", false))
                return p;
        }
        if (std::chrono::steady_clock::now() > end)
            return std::nullopt;
        std::this_thread::sleep_for(10ms);
    }
}

// One injected batch over one run of `pacing` that lasts until block `untilBlock`; returns the upload ID and the run.
struct InjectedRun {
    std::uint32_t uploadId = 0;
    std::uint32_t run = 0;
};

InjectedRun runInjected(HostSessionFixture& fx, std::unique_ptr<ScheduleBatch> batch, std::string_view pacing,
                        std::uint64_t untilBlock)
{
    (void)fx.loadDouble(TestDoubleOptions{});
    (void)fx.call("process.configure", configure(pacing));
    auto enqueued = HostTestAccess::enqueueBatch(fx.app(), std::move(batch));
    const std::uint32_t uploadId = requireValue(enqueued.value);
    const json started = fx.call("process.start", json{{"wavPath", utf8(fx.path("slate.wav"))}});
    REQUIRE(waitForBlock(fx, untilBlock, 60s));
    (void)fx.call("process.stop", json::object(), 60s);
    return InjectedRun{.uploadId = uploadId, .run = started.at("run").get<std::uint32_t>()};
}

} // namespace

// SC-008, FR-030, PD3: with no editor open, a slate entry is refused editor_unavailable at its kind.
TEST_CASE("KrateDemoHost_SlateUploadNeedsEditor", "[krate-demo][host][schedule]")
{
    HostSessionFixture fx("KrateDemoHost_SlateUploadNeedsEditor");
    (void)fx.loadDouble(TestDoubleOptions{});

    const HostReply reply = fx.request("schedule.upload", upload(json::array({slateEntry(4800, 1, 500)})));
    const json& error = requireValue(reply.error);
    CHECK_FALSE(reply.result.has_value());
    CHECK(error.value("code", 0) == -32018);
    const json data = errorData(reply);
    CHECK(data.value("name", std::string{}) == "editor_unavailable");
    CHECK(data.value("path", std::string{}) == "/params/entries/0/kind");

    // The refusal names the slate's own index when it follows a valid entry; the upload without the slate is accepted.
    const json mixed = json::array({noteOn(4800, 60), slateEntry(9600, 1, 500)});
    const HostReply second = fx.request("schedule.upload", upload(mixed));
    REQUIRE(second.error.has_value());
    CHECK(errorData(second).value("path", std::string{}) == "/params/entries/1/kind");
    const json plain = fx.call("schedule.upload", upload(json::array({noteOn(4800, 60)})));
    CHECK(plain.value("accepted", std::size_t{0}) == 1u);
}

// SC-008, FR-030, PD3: overlapping holds, holdMs out of range and a reused slateId are refused, each at its path.
TEST_CASE("KrateDemoHost_SlateHoldsMayNotOverlap", "[krate-demo][host][schedule]")
{
    const UploadContext context = editorContext();

    SECTION("two slates 0.2 s apart with 0.5 s holds: the second is refused at its sample")
    {
        CapacityLedger ledger;
        const HostError error =
            refusal(upload(json::array({slateEntry(0, 1, 500), slateEntry(kFifthOfSecond, 2, 500)})), context, ledger);
        CHECK(error.name == HostErrorName::InvalidParams);
        CHECK(error.path == "/params/entries/1/sample");
        CHECK_THAT(error.message, Catch::Matchers::ContainsSubstring("slate hold overlaps slate 1"));

        // The control: 0.6 s apart the same two holds fit, so the refusal above is the overlap.
        CHECK(accepted(upload(json::array({slateEntry(0, 1, 500), slateEntry(3 * kFifthOfSecond, 2, 500)})), context,
                       ledger) == 2u);
    }

    SECTION("a slate overlapping a committed slate is refused; one starting at its hold's end is accepted")
    {
        CapacityLedger ledger;
        REQUIRE(accepted(upload(json::array({slateEntry(0, 1, 500)})), context, ledger) == 1u); // hold [0, 24000)
        const HostError error = refusal(upload(json::array({slateEntry(12000, 2, 500)})), context, ledger);
        CHECK(error.name == HostErrorName::InvalidParams);
        CHECK(error.path == "/params/entries/0/sample");
        CHECK_THAT(error.message, Catch::Matchers::ContainsSubstring("slate hold overlaps slate 1"));
        // A hold that ends where the committed one starts overlaps nothing either.
        CHECK(accepted(upload(json::array({slateEntry(24000, 2, 500)})), context, ledger) == 1u);
    }

    SECTION("holdMs 99 and 5001 are refused value_out_of_range; 100 and 5000 are accepted")
    {
        CapacityLedger ledger;
        const HostError low = refusal(upload(json::array({slateEntry(0, 1, 99)})), context, ledger);
        CHECK(low.name == HostErrorName::ValueOutOfRange);
        CHECK(low.path == "/params/entries/0/holdMs");
        const HostError high = refusal(upload(json::array({slateEntry(0, 1, 5001)})), context, ledger);
        CHECK(high.name == HostErrorName::ValueOutOfRange);
        CHECK(high.path == "/params/entries/0/holdMs");

        CHECK(accepted(upload(json::array({slateEntry(0, 1, 100)})), context, ledger) == 1u);
        CHECK(accepted(upload(json::array({slateEntry(480000, 2, 5000)})), context, ledger) == 1u);
    }

    SECTION("a slateId used twice in one upload is refused at the second entry's slateId")
    {
        CapacityLedger ledger;
        const HostError error =
            refusal(upload(json::array({slateEntry(0, 7, 100), slateEntry(480000, 7, 100)})), context, ledger);
        CHECK(error.name == HostErrorName::InvalidParams);
        CHECK(error.path == "/params/entries/1/slateId");
        CHECK_THAT(error.message, Catch::Matchers::ContainsSubstring("slateId 7 already used in this run"));
    }

    SECTION("a slateId committed earlier in the run is refused at the reusing entry's slateId")
    {
        CapacityLedger ledger;
        REQUIRE(accepted(upload(json::array({slateEntry(0, 9, 100)})), context, ledger) == 1u);
        const HostError error =
            refusal(upload(json::array({slateEntry(480000, 10, 100), slateEntry(960000, 9, 100)})), context, ledger);
        CHECK(error.name == HostErrorName::InvalidParams);
        CHECK(error.path == "/params/entries/1/slateId");
        CHECK_THAT(error.message, Catch::Matchers::ContainsSubstring("slateId 9 already used in this run"));
        // clear() forgets the run's slates with the rest.
        ledger.clear();
        CHECK(accepted(upload(json::array({slateEntry(960000, 9, 100)})), context, ledger) == 1u);
    }
}

// PD5: the slate log holds the run's first 16 signals, in applied order, never wrapped; the 17th is counted in
// slateLogOverflow, and every slate entry is counted applied.
TEST_CASE("KrateDemoHost_SlateLogBounded", "[krate-demo][host][schedule]")
{
    constexpr std::size_t kSlates = 17;
    std::vector<std::int64_t> samples;
    samples.reserve(kSlates);
    for (std::size_t i = 0; i < kSlates; ++i)
        samples.push_back(4800 + static_cast<std::int64_t>(i) * kFifthOfSecond);

    HostSessionFixture fx("KrateDemoHost_SlateLogBounded");
    const InjectedRun run = runInjected(fx, slateBatch(samples, 100), "unpaced",
                                        static_cast<std::uint64_t>(samples.back() / kBlockSize) + 4);

    const std::vector<SlateSignal> log = HostTestAccess::slateLog(fx.app());
    REQUIRE(log.size() == 16u);
    for (std::size_t i = 0; i < log.size(); ++i) {
        INFO("log entry " << i);
        CHECK(log[i].run == run.run);
        CHECK(log[i].slateId == static_cast<std::uint32_t>(i + 1));
        CHECK(log[i].scheduledSample == samples[i]);
        CHECK(log[i].appliedSample == samples[i]);
        CHECK(log[i].block == samples[i] / kBlockSize);
    }
    CHECK(HostTestAccess::slateLogOverflow(fx.app()) == 1u);

    const std::optional<json> applied = waitForFinalApplied(fx, run.uploadId);
    const json& last = requireValue(applied);
    CHECK(last.value("applied", std::int64_t{-1}) == static_cast<std::int64_t>(kSlates));
    CHECK(last.value("dropped", std::int64_t{-1}) == 0);
}

// The ledger: a slate is neither a point nor an event, so a full event window still takes one.
TEST_CASE("KrateDemoHost_SlateNotCountedAsEvent", "[krate-demo][host][schedule]")
{
    const UploadContext context = editorContext();
    const std::uint32_t eventLimit = context.maxEventsPerBlock / 2; // 256

    json full = json::array();
    for (std::uint32_t i = 0; i < eventLimit; ++i)
        full.push_back(noteOn(1000, i));

    // The control: one more note on that sample overflows the event window.
    {
        CapacityLedger ledger;
        json over = full;
        over.push_back(noteOn(1000, eventLimit));
        const HostError error = refusal(upload(std::move(over)), context, ledger);
        CHECK(error.name == HostErrorName::BlockCapacityExceeded);
    }

    CapacityLedger ledger;
    json withSlate = full;
    withSlate.push_back(slateEntry(1000, 1, 500));
    CHECK(accepted(upload(std::move(withSlate)), context, ledger) == static_cast<std::size_t>(eventLimit) + 1);
}

// SC-008, PD5: an injected slate reaches the audio thread on its own sample, unpaced and realtime (2 s runs).
TEST_CASE("KrateDemoHost_SlatePublishedOnItsSample", "[krate-demo][host][schedule]")
{
    constexpr std::int64_t kSlateSample = kSampleRate + 37; // 1 s and 37 samples: inside block 187
    constexpr std::uint64_t kTwoSecondsOfBlocks = (2 * kSampleRate) / kBlockSize;

    for (const std::string_view pacing : {std::string_view{"unpaced"}, std::string_view{"realtime"}}) {
        INFO("pacing " << pacing);
        HostSessionFixture fx("KrateDemoHost_SlatePublishedOnItsSample_" + std::string(pacing));
        const InjectedRun run = runInjected(fx, slateBatch({kSlateSample}, 500), pacing, kTwoSecondsOfBlocks);

        const std::vector<SlateSignal> log = HostTestAccess::slateLog(fx.app());
        REQUIRE(log.size() == 1u);
        CHECK(log[0].run == run.run);
        CHECK(log[0].slateId == 1u);
        CHECK(log[0].scheduledSample == kSlateSample);
        CHECK(log[0].appliedSample == log[0].scheduledSample);
        CHECK(log[0].block == kSlateSample / kBlockSize);
        CHECK(HostTestAccess::slateLogOverflow(fx.app()) == 0u);

        const std::optional<json> applied = waitForFinalApplied(fx, run.uploadId);
        const json& last = requireValue(applied);
        CHECK(last.value("applied", std::int64_t{-1}) == 1);
        CHECK(last.value("firstAppliedSample", json(nullptr)) == json(kSlateSample));
    }
}
