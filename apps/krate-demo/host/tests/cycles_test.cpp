// Krate Demo host tests: several start / stop cycles in one session and the start sample (specs/krate-demo-phase5
// tasks.md T027; plan §7.1 rows SC-044, SC-045; spec FR-141 to FR-144, FR-023, FR-033, SC-044, SC-045). Both cases are
// G6 (they need a host session): red by assertion until then.

#include "host_test_support.h"

#include "fixture_ids.h"

#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"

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
#include <utility>
#include <vector>

namespace {

using Krate::DemoHost::AudioLogRecord;
using Krate::DemoHost::HostTestAccess;
using Krate::DemoHost::kAudioLogApplyNoteOff;
using Krate::DemoHost::kAudioLogApplyNoteOn;
using Krate::DemoHost::kAudioLogApplyParam;
using Krate::DemoHost::kAudioLogBlock;
using Krate::DemoHost::kAudioLogLivePoint;
using Krate::DemoHost::kAudioLogNoteUnmatched;
using Krate::DemoHost::Test::HostReply;
using Krate::DemoHost::Test::HostSessionFixture;
using Krate::DemoHost::Test::readWav;
using Krate::DemoHost::Test::TestDoubleBlockRecord;
using Krate::DemoHost::Test::TestDoubleHandle;
using Krate::DemoHost::Test::TestDoubleOptions;
using Krate::DemoHost::Test::WavInfo;

constexpr std::int64_t kBlockSize = 256;
constexpr double kSampleRate = 48000.0;

// FR-084's table (plan §3.3), the wire values the contract schema pins (common.schema.json error_*).
constexpr int kScheduleInPastCode = -32013;
constexpr int kProcessingActiveCode = -32016;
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

// An integer the protocol carries as a JSON integer or a decimal string (common.schema.json sampleCount,
// decimalString).
std::int64_t asI64(const nlohmann::json& value)
{
    if (value.is_string())
        return std::stoll(value.get<std::string>());
    REQUIRE(value.is_number_integer());
    return value.get<std::int64_t>();
}

// A host error reply with this code and data.name, and data.path when `path` is not empty.
void checkHostError(const HostReply& reply, int code, std::string_view name, std::string_view path = {})
{
    REQUIRE(reply.error.has_value());
    const nlohmann::json& error = *reply.error;
    CHECK(error.value("code", 0) == code);
    REQUIRE(error.contains("data"));
    CHECK(error.at("data").value("name", std::string{}) == name);
    if (!path.empty())
        CHECK(error.at("data").value("path", std::string{}) == path);
}

// The run's delivery records of one kind, in log order.
std::vector<AudioLogRecord> recordsOf(const std::vector<AudioLogRecord>& records, std::uint32_t run, std::uint32_t kind)
{
    std::vector<AudioLogRecord> out;
    for (const AudioLogRecord& record : records)
        if (record.run == run && record.kind == kind)
            out.push_back(record);
    return out;
}

// The lateness of one block record (host_log.h: lateness = tNs - a), as a non-negative count (the stats report it as
// a decimal string of digits, common.schema.json decimalString).
std::int64_t latenessOf(const AudioLogRecord& block)
{
    return std::max<std::int64_t>(0, block.tNs - block.a);
}

// What a scheduled entry looks like when delivered, without the run-relative fields (block, upload ID).
struct DeliveredEntry {
    std::uint32_t kind;
    std::int64_t applied;
    std::int32_t offset;
    std::uint32_t id;
    double value;
    std::uint32_t transition;
    bool operator==(const DeliveredEntry&) const = default;
};

std::vector<DeliveredEntry> deliveredFrom(const std::vector<AudioLogRecord>& records, std::uint32_t run,
                                          std::int64_t fromSample)
{
    std::vector<DeliveredEntry> out;
    for (const AudioLogRecord& record : records) {
        const bool scheduled = record.kind == kAudioLogApplyParam || record.kind == kAudioLogApplyNoteOn ||
                               record.kind == kAudioLogApplyNoteOff || record.kind == kAudioLogNoteUnmatched;
        if (record.run != run || !scheduled || record.b < fromSample)
            continue;
        out.push_back({.kind = record.kind, .applied = record.b, .offset = record.offset, .id = record.id,
                       .value = record.v, .transition = record.transition});
    }
    return out;
}

nlohmann::json paramEntry(std::int64_t sample, std::uint32_t id, double value, std::uint32_t transition)
{
    return {{"sample", sample}, {"kind", "param"}, {"id", id}, {"value", value}, {"transition", transition}};
}

nlohmann::json noteEntry(std::int64_t sample, std::string_view kind, int note, int velocity)
{
    return {{"sample", sample}, {"kind", std::string(kind)}, {"channel", 0}, {"note", note}, {"velocity", velocity}};
}

} // namespace

// SC-044 on the fixture, one session, three cycles: each run writes its own WAV of blocks · blockSize frames; stats
// restart at each start (blocks, lateness, last block); a param.set and an upload made while stopped land in cycle 2's
// first blocks and in no other cycle, and the entry cycle 2 left unapplied appears in no later cycle; a start during a
// run is refused processing_active; a panic while stopped releases nothing; state.capture names the last processed
// block (null before the first); one component creation for the session.
TEST_CASE("KrateDemoHost_RunsSeveralCycles", "[krate-demo][host][process]")
{
    // Far beyond any run of this case (3.9e9 blocks); cycle 3 starts 4 blocks before it, so a leaked entry would land
    // in cycle 3's block 4.
    constexpr std::int64_t kFarSample = 1'000'000'000'000;
    constexpr std::int64_t kCycle3Start = kFarSample - (4 * kBlockSize);

    HostSessionFixture fx("RunsSeveralCycles");
    fx.loadFixture();
    fx.call("process.configure", {{"sampleRate", 48000}, {"blockSize", kBlockSize}, {"pacing", "unpaced"}});

    // Before the session's first block: no last block.
    const nlohmann::json captureBefore = fx.call("state.capture");
    REQUIRE(captureBefore.contains("lastBlock"));
    CHECK(captureBefore.at("lastBlock").is_null());

    std::array<nlohmann::json, 3> stops;
    const std::array<std::filesystem::path, 3> wavs = {fx.path("cycle-1.wav"), fx.path("cycle-2.wav"),
                                                      fx.path("cycle-3.wav")};

    // ---- Cycle 1
    const nlohmann::json start1 = fx.call("process.start", {{"wavPath", wavs[0].string()}});
    CHECK(start1.value("run", 0) == 1);
    REQUIRE(waitForAudioBlocks(fx, 32, std::chrono::seconds{30}));

    checkHostError(fx.request("process.start", {{"wavPath", fx.path("refused.wav").string()}}), kProcessingActiveCode,
                   "processing_active");

    const nlohmann::json captureRunning = fx.call("state.capture");
    REQUIRE(captureRunning.contains("lastBlock"));
    REQUIRE(captureRunning.at("lastBlock").is_object());
    CHECK(captureRunning.at("lastBlock").value("run", 0) == 1);
    const std::int64_t runningIndex = asI64(captureRunning.at("lastBlock").at("index"));
    CHECK(runningIndex >= 0);
    CHECK(asI64(captureRunning.at("lastBlock").at("projectTimeSamples")) == runningIndex * kBlockSize);

    stops[0] = fx.call("process.stop", nlohmann::json::object(), std::chrono::seconds{30});
    const std::int64_t blocks1 = asI64(stops[0].at("blocks"));

    const nlohmann::json captureStopped = fx.call("state.capture");
    REQUIRE(captureStopped.contains("lastBlock"));
    REQUIRE(captureStopped.at("lastBlock").is_object());
    CHECK(captureStopped.at("lastBlock").value("run", 0) == 1);
    CHECK(asI64(captureStopped.at("lastBlock").at("index")) == blocks1 - 1);
    CHECK(asI64(captureStopped.at("lastBlock").at("projectTimeSamples")) == (blocks1 - 1) * kBlockSize);

    // A panic while stopped releases nothing (FR-143).
    const nlohmann::json panic = fx.call("transport.panic");
    REQUIRE(panic.contains("released"));
    CHECK(panic.at("released").is_array());
    CHECK(panic.at("released").empty());

    // Queued while stopped, for cycle 2 (FR-143): one live point, one upload of two transitions.
    fx.call("param.set", {{"id", Krate::DemoFixture::kGainId}, {"value", 0.25}});
    nlohmann::json entries = nlohmann::json::array();
    entries.push_back(paramEntry(1000, Krate::DemoFixture::kGainId, 0.75, 0));
    entries.push_back(paramEntry(kFarSample, Krate::DemoFixture::kGainId, 0.5, 1));
    const nlohmann::json upload = fx.call("schedule.upload", {{"baseSample", 0}, {"entries", entries}});
    CHECK(upload.value("accepted", 0) == 2);
    const auto uploadId = upload.value("uploadId", 0u);
    CHECK(uploadId >= 1u);

    // ---- Cycle 2
    const nlohmann::json start2 = fx.call("process.start", {{"wavPath", wavs[1].string()}});
    CHECK(start2.value("run", 0) == 2);
    CHECK(asI64(start2.at("startSample")) == 0);
    REQUIRE(waitForAudioBlocks(fx, 32, std::chrono::seconds{30}));
    stops[1] = fx.call("process.stop", nlohmann::json::object(), std::chrono::seconds{30});
    const std::int64_t blocks2 = asI64(stops[1].at("blocks"));

    // The stats of the last run, restarted at its start (FR-028, FR-141).
    const nlohmann::json stats2 = fx.call("process.stats");
    CHECK(stats2.value("run", 0) == 2);
    CHECK_FALSE(stats2.value("processing", true));
    CHECK(asI64(stats2.at("blocks")) == blocks2);
    CHECK(asI64(stats2.at("samples")) == blocks2 * kBlockSize);
    CHECK(asI64(stats2.at("wavFrames")) == asI64(stops[1].at("wavFrames")));
    REQUIRE(stats2.contains("lastBlock"));
    REQUIRE(stats2.at("lastBlock").is_object());
    CHECK(asI64(stats2.at("lastBlock").at("index")) == blocks2 - 1);
    CHECK(asI64(stats2.at("lastBlock").at("projectTimeSamples")) == (blocks2 - 1) * kBlockSize);

    // ---- Cycle 3, just before the entry cycle 2 left unapplied
    const nlohmann::json start3 =
        fx.call("process.start", {{"wavPath", wavs[2].string()}, {"startSample", kCycle3Start}});
    CHECK(start3.value("run", 0) == 3);
    CHECK(asI64(start3.at("startSample")) == kCycle3Start);
    REQUIRE(waitForAudioBlocks(fx, 32, std::chrono::seconds{30}));
    stops[2] = fx.call("process.stop", nlohmann::json::object(), std::chrono::seconds{30});

    const std::vector<AudioLogRecord> records = HostTestAccess::deliveryRecords(fx.app());

    // Each run: its own WAV of exactly its blocks · blockSize frames; its block indices restart at 0.
    for (std::uint32_t run = 1; run <= 3; ++run) {
        INFO("run " << run);
        const nlohmann::json& stop = stops[run - 1];
        const std::int64_t blocks = asI64(stop.at("blocks"));
        CHECK(asI64(stop.at("frames")) == blocks * kBlockSize);
        CHECK(asI64(stop.at("wavFrames")) == blocks * kBlockSize);
        const WavInfo info = readWav(wavs[run - 1]);
        CHECK(info.formatTag == 3);
        CHECK(std::cmp_equal(info.frames, blocks * kBlockSize));

        const std::vector<AudioLogRecord> blockRecords = recordsOf(records, run, kAudioLogBlock);
        CHECK(std::cmp_equal(blockRecords.size(), blocks));
        REQUIRE_FALSE(blockRecords.empty());
        CHECK(blockRecords.front().block == 0);
        CHECK(blockRecords.back().block == blocks - 1);
    }

    // Lateness restarts at each start: run 2's statistics are its own blocks' (host_log.h: lateness = tNs - a).
    {
        const std::vector<AudioLogRecord> blockRecords = recordsOf(records, 2, kAudioLogBlock);
        REQUIRE_FALSE(blockRecords.empty());
        std::int64_t maxLateness = 0;
        for (const AudioLogRecord& block : blockRecords)
            maxLateness = std::max(maxLateness, latenessOf(block));
        CHECK(asI64(stats2.at("maxLatenessNs")) == maxLateness);
        CHECK(asI64(stats2.at("lastLatenessNs")) == latenessOf(blockRecords.back()));
    }

    // The queued live point: once, in cycle 2's first block at offset 0.
    std::size_t livePoints = 0;
    for (const AudioLogRecord& record : records) {
        if (record.kind != kAudioLogLivePoint || record.id != Krate::DemoFixture::kGainId || record.v != 0.25)
            continue;
        ++livePoints;
        CHECK(record.run == 2u);
        CHECK(record.block == 0);
        CHECK(record.offset == 0);
        CHECK(record.transition == 0u); // origin: host
    }
    CHECK(livePoints == 1);

    // The upload: its sample-1000 entry in cycle 2's block 3 at offset 232 (1000 = 3 · 256 + 232), nothing of it in any
    // other cycle, and its far entry never delivered (dropped at cycle 2's end, FR-143).
    std::size_t uploadRecords = 0;
    for (const AudioLogRecord& record : records) {
        if (record.kind != kAudioLogApplyParam || record.uploadId != uploadId)
            continue;
        ++uploadRecords;
        CHECK(record.run == 2u);
        CHECK(record.a == 1000);
        CHECK(record.b == 1000);
        CHECK(record.block == 3);
        CHECK(record.offset == 232);
        CHECK(record.v == 0.75);
    }
    CHECK(uploadRecords == 1);

    // One component creation for the session (start and stop leave the instance alone, FR-141).
    CHECK(fx.hostLogEvents("load").size() == 1);
    CHECK(fx.hostLogEvents("unload").empty());
}

// SC-045: on the test double, a start without startSample gives projectTimeSamples k · 256; a start at 96000 gives
// 96000 + k · 256 and the matching projectTimeMusic; a param entry and a noteOn at 97000 land in run block 3 at offset
// 232 (97000 − 96000 = 1000 = 3 · 256 + 232); an entry queued below the next startSample fails the start
// schedule_in_past with nothing started; a negative or non-integer startSample is refused invalid_configuration. On
// the fixture, one schedule run from 0 and its tail re-run from the block boundary N list every entry at or after N at
// identical absolute samples.
TEST_CASE("KrateDemoHost_StartSampleSetsTransport", "[krate-demo][host][process]")
{
    constexpr std::size_t kCheckedBlocks = 8;

    SECTION("test double: transport origin, absolute entries, refusals")
    {
        constexpr std::int64_t kStart = 96000;
        constexpr std::int64_t kEntrySample = 97000;
        constexpr Steinberg::Vst::ParamID kParam = 10; // DS15 default: continuous, kCanAutomate

        HostSessionFixture fx("StartSampleSetsTransport-double");
        TestDoubleHandle& handle = fx.loadDouble(TestDoubleOptions{});
        fx.call("process.configure", {{"sampleRate", 48000}, {"blockSize", kBlockSize}, {"pacing", "unpaced"}});

        // Run 1: no startSample.
        const nlohmann::json start1 = fx.call("process.start", {{"wavPath", fx.path("run-1.wav").string()}});
        CHECK(asI64(start1.at("startSample")) == 0);
        REQUIRE(waitForAudioBlocks(fx, kCheckedBlocks, std::chrono::seconds{30}));
        fx.call("process.stop", nlohmann::json::object(), std::chrono::seconds{30});
        const std::size_t run1Calls = handle.blocks();
        REQUIRE(run1Calls >= kCheckedBlocks);
        for (std::size_t k = 0; k < kCheckedBlocks; ++k) {
            INFO("run 1 block " << k);
            CHECK(handle.block(k).context.projectTimeSamples == static_cast<std::int64_t>(k) * kBlockSize);
        }

        // Run 2 at 96000, with a param entry and a noteOn queued at 97000.
        nlohmann::json entries = nlohmann::json::array();
        entries.push_back(paramEntry(kEntrySample, kParam, 0.5, 0));
        entries.push_back(noteEntry(kEntrySample, "noteOn", 60, 100));
        const nlohmann::json upload = fx.call("schedule.upload", {{"baseSample", 0}, {"entries", entries}});
        const auto uploadId = upload.value("uploadId", 0u);

        const nlohmann::json start2 =
            fx.call("process.start", {{"wavPath", fx.path("run-2.wav").string()}, {"startSample", kStart}});
        CHECK(asI64(start2.at("startSample")) == kStart);
        REQUIRE(waitForAudioBlocks(fx, kCheckedBlocks, std::chrono::seconds{30}));
        fx.call("process.stop", nlohmann::json::object(), std::chrono::seconds{30});
        REQUIRE(handle.blocks() >= run1Calls + kCheckedBlocks);
        for (std::size_t k = 0; k < kCheckedBlocks; ++k) {
            INFO("run 2 block " << k);
            const TestDoubleBlockRecord record = handle.block(run1Calls + k);
            const std::int64_t expectedSamples = kStart + (static_cast<std::int64_t>(k) * kBlockSize);
            CHECK(record.context.projectTimeSamples == expectedSamples);
            // projectTimeMusic = projectTimeSamples · tempo / (60 · sampleRate), tempo 120 (plan §3.15)
            const double expectedMusic = static_cast<double>(expectedSamples) * 120.0 / (60.0 * kSampleRate);
            CHECK(std::abs(record.context.projectTimeMusic - expectedMusic) <= 1e-9);
        }

        // The delivery log: both entries in run 2's block 3 at offset 232, applied on their absolute sample.
        const std::vector<AudioLogRecord> records = HostTestAccess::deliveryRecords(fx.app());
        std::size_t paramHits = 0;
        std::size_t noteHits = 0;
        for (const AudioLogRecord& record : records) {
            if (record.uploadId != uploadId || uploadId == 0u)
                continue;
            if (record.kind == kAudioLogApplyParam)
                ++paramHits;
            else if (record.kind == kAudioLogApplyNoteOn)
                ++noteHits;
            else
                continue;
            CHECK(record.run == 2u);
            CHECK(record.block == 3);
            CHECK(record.offset == 232);
            CHECK(record.a == kEntrySample);
            CHECK(record.b == kEntrySample);
        }
        CHECK(paramHits == 1);
        CHECK(noteHits == 1);

        // The double received them in run 2's block 3 at offset 232.
        const std::uint64_t block3 = run1Calls + 3;
        std::size_t pointsAt = 0;
        for (const TestDoubleHandle::ReceivedPoint& point : handle.points()) {
            if (point.id != kParam || point.block != block3)
                continue;
            ++pointsAt;
            CHECK(point.sampleOffset == 232);
            CHECK(std::abs(point.value - 0.5) <= 1e-9);
        }
        CHECK(pointsAt == 1);
        std::size_t eventsAt = 0;
        for (const TestDoubleHandle::ReceivedEvent& event : handle.events()) {
            if (event.block != block3 || event.event.type != Steinberg::Vst::Event::kNoteOnEvent)
                continue;
            ++eventsAt;
            CHECK(event.event.sampleOffset == 232);
            CHECK(event.event.noteOn.pitch == 60);
        }
        CHECK(eventsAt == 1);

        // An entry queued below the next startSample: the start fails schedule_in_past, nothing starts.
        nlohmann::json past = nlohmann::json::array();
        past.push_back(paramEntry(1000, kParam, 0.25, 0));
        fx.call("schedule.upload", {{"baseSample", 0}, {"entries", past}});
        const std::filesystem::path refusedWav = fx.path("run-refused.wav");
        checkHostError(fx.request("process.start", {{"wavPath", refusedWav.string()}, {"startSample", kStart}}),
                       kScheduleInPastCode, "schedule_in_past");
        const nlohmann::json statsAfterRefusal = fx.call("process.stats");
        CHECK_FALSE(statsAfterRefusal.value("processing", true));
        CHECK(statsAfterRefusal.value("run", 0) == 2);
        CHECK_FALSE(std::filesystem::exists(refusedWav));
        CHECK(fx.call("schedule.clear").value("dropped", 0) == 1);

        // A negative or non-integer startSample: invalid_configuration (FR-142).
        checkHostError(fx.request("process.start", {{"wavPath", refusedWav.string()}, {"startSample", -256}}),
                       kInvalidConfigurationCode, "invalid_configuration", "/params/startSample");
        checkHostError(fx.request("process.start", {{"wavPath", refusedWav.string()}, {"startSample", 1.5}}),
                       kInvalidConfigurationCode, "invalid_configuration", "/params/startSample");
        CHECK(fx.call("process.stats").value("run", 0) == 2);
        CHECK_FALSE(std::filesystem::exists(refusedWav));
    }

    SECTION("fixture: the tail re-run from a block boundary delivers identically")
    {
        constexpr std::int64_t kBoundary = 40 * kBlockSize; // N = 10240
        constexpr std::uint32_t kGain = Krate::DemoFixture::kGainId;

        // Entries before N and from N on; the notes from N on are matched pairs, so the tail stands alone.
        nlohmann::json all = nlohmann::json::array();
        all.push_back(paramEntry(2000, kGain, 0.2, 0));
        all.push_back(noteEntry(3000, "noteOn", 69, 100));
        all.push_back(paramEntry(4000, kGain, 0.4, 0));
        all.push_back(paramEntry(6000, kGain, 0.6, 0));
        all.push_back(paramEntry(8000, kGain, 0.8, 0));
        all.push_back(noteEntry(9000, "noteOff", 69, 0));
        all.push_back(paramEntry(12000, kGain, 0.3, 1));
        all.push_back(noteEntry(12500, "noteOn", 72, 90));
        all.push_back(paramEntry(14000, kGain, 0.5, 1));
        all.push_back(noteEntry(15000, "noteOn", 76, 60));
        all.push_back(paramEntry(16000, kGain, 0.7, 1));
        all.push_back(noteEntry(18000, "noteOff", 72, 0));
        all.push_back(noteEntry(19000, "noteOff", 76, 0));
        constexpr auto kPastLastEntry = static_cast<std::uint64_t>((19000 / kBlockSize) + 8); // blocks from 0
        constexpr auto kBoundaryBlocks = static_cast<std::uint64_t>(kBoundary / kBlockSize);

        nlohmann::json tail = nlohmann::json::array();
        for (const nlohmann::json& entry : all)
            if (asI64(entry.at("sample")) >= kBoundary)
                tail.push_back(entry);
        REQUIRE(tail.size() == 7);

        HostSessionFixture fx("StartSampleSetsTransport-fixture");
        fx.loadFixture();
        fx.call("process.configure", {{"sampleRate", 48000}, {"blockSize", kBlockSize}, {"pacing", "unpaced"}});

        fx.call("schedule.upload", {{"baseSample", 0}, {"entries", all}});
        fx.call("process.start", {{"wavPath", fx.path("full.wav").string()}});
        REQUIRE(waitForAudioBlocks(fx, kPastLastEntry, std::chrono::seconds{30}));
        fx.call("process.stop", nlohmann::json::object(), std::chrono::seconds{30});

        fx.call("schedule.upload", {{"baseSample", 0}, {"entries", tail}});
        fx.call("process.start", {{"wavPath", fx.path("tail.wav").string()}, {"startSample", kBoundary}});
        REQUIRE(waitForAudioBlocks(fx, kPastLastEntry - kBoundaryBlocks, std::chrono::seconds{30}));
        fx.call("process.stop", nlohmann::json::object(), std::chrono::seconds{30});

        const std::vector<AudioLogRecord> records = HostTestAccess::deliveryRecords(fx.app());
        const std::vector<DeliveredEntry> fromFull = deliveredFrom(records, 1, kBoundary);
        const std::vector<DeliveredEntry> fromTail = deliveredFrom(records, 2, kBoundary);
        CHECK(fromFull.size() == tail.size());
        CHECK(fromTail.size() == tail.size());
        CHECK(fromFull == fromTail);
        // Nothing before N in the re-run.
        CHECK(deliveredFrom(records, 2, 0).size() == fromTail.size());
    }
}
