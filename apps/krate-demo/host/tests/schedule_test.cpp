// Krate Demo host tests: schedule uploads, capacity and delivery (specs/krate-demo-phase5 tasks.md T028; plan §3.12
// "Capacity tests", §3.10 "The transition record", §7.1 rows SC-006, PD5 / FR-033, FR-038, SC-007, SC-009; spec FR-033
// to FR-038, FR-142, FR-143). Deliveries are read from the host's delivery log (HostTestAccess::deliveryRecords) and
// from what the fixture's process() received (FixtureTestAccess::received, DS5). The fixture is loaded from the build
// tree by explicit path. KrateDemoHost_CapacityLedgerWindows is green from T056 (tasks.md correction 6); the session
// cases are red until G6 (the scaffold fixture answers no request).

#include "host_test_support.h"

#include "fixture_test_support.h"

#include "capacity_ledger.h"
#include "errors.h"
#include "host_log.h"
#include "host_sync.h"
#include "plugin_session.h"
#include "schedule.h"

#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "fixture_test_optional.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

using Krate::DemoFixture::Test::requireValue;

namespace {

using Krate::DemoFixture::FixtureProcessor;
using Krate::DemoFixture::FixtureReceivedEvent;
using Krate::DemoFixture::FixtureReceivedPoint;
using Krate::DemoFixture::FixtureTestAccess;
using Krate::DemoHost::AudioLogRecord;
using Krate::DemoHost::CapacityLedger;
using Krate::DemoHost::DumpSnapshot;
using Krate::DemoHost::HostErrorName;
using Krate::DemoHost::HostTestAccess;
using Krate::DemoHost::ScheduleEntry;
using Krate::DemoHost::UploadContext;
using Krate::DemoHost::Test::HostReply;
using Krate::DemoHost::Test::HostSessionFixture;
using nlohmann::json;
using namespace std::chrono_literals;

constexpr std::uint32_t kGain = 0;   // fixture_ids.h kGainId
constexpr std::uint32_t kBypass = 1; // fixture_ids.h kBypassId

std::string utf8(const std::filesystem::path& path)
{
    const std::u8string text = path.u8string();
    return {text.begin(), text.end()};
}

// A notification as HostSessionFixture::notifications returns it: the whole message or its params.
json paramsOf(const json& notification)
{
    if (notification.contains("method") && notification.contains("params"))
        return notification.at("params");
    return notification;
}

// A transport sample: an integer, or a decimal string of one (common.schema.json sampleCount).
std::int64_t asSample(const json& value)
{
    if (value.is_string())
        return std::stoll(value.get<std::string>());
    return value.get<std::int64_t>();
}

json errorData(const HostReply& reply)
{
    if (!reply.error.has_value() || !reply.error->contains("data") || !reply.error->at("data").is_object())
        return json::object();
    return reply.error->at("data");
}

std::string errorName(const HostReply& reply)
{
    return errorData(reply).value("name", std::string{});
}

std::int64_t errorCode(const HostReply& reply)
{
    if (!reply.error.has_value())
        return 0;
    return reply.error->value("code", std::int64_t{0});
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

std::optional<json> waitForFinalApplied(const HostSessionFixture& fixture, std::int64_t uploadId)
{
    const auto end = std::chrono::steady_clock::now() + 30s;
    for (;;) {
        for (const json& n : fixture.notifications("schedule.applied")) {
            const json& p = paramsOf(n);
            if (p.value("uploadId", std::int64_t{-1}) == uploadId && p.value("final", false))
                return p;
        }
        if (std::chrono::steady_clock::now() > end)
            return std::nullopt;
        std::this_thread::sleep_for(10ms);
    }
}

json configure(std::uint32_t blockSize, std::string_view pacing)
{
    return json{{"sampleRate", 48000}, {"blockSize", blockSize}, {"pacing", std::string(pacing)}};
}

json paramEntry(std::int64_t sample, std::uint32_t id, double value, std::uint32_t transition)
{
    return json{{"sample", sample}, {"kind", "param"}, {"id", id}, {"value", value}, {"transition", transition}};
}

json noteOn(std::int64_t sample, int channel, int note)
{
    return json{{"sample", sample}, {"kind", "noteOn"}, {"channel", channel}, {"note", note}, {"velocity", 100}};
}

json noteOff(std::int64_t sample, int channel, int note)
{
    return json{{"sample", sample}, {"kind", "noteOff"}, {"channel", channel}, {"note", note}};
}

json upload(std::int64_t baseSample, json entries)
{
    return json{{"baseSample", baseSample}, {"entries", std::move(entries)}};
}

json startRun(HostSessionFixture& fixture, std::string_view wavName)
{
    return fixture.call("process.start", json{{"wavPath", utf8(fixture.path(wavName))}});
}

// PD7 (plan §2): step s = min(blockSize, max(64, ceil(blockSize / 16))); points at start, start + s, ... and always one
// at exactly start + L with exactly the target.
std::int64_t rampPointStep(std::uint32_t blockSize)
{
    return std::min<std::int64_t>(blockSize, std::max<std::int64_t>(64, (blockSize + 15) / 16));
}

struct RampPoint {
    std::int64_t sample;
    double value;
};

std::vector<RampPoint> rampPoints(std::int64_t start, double from, double to, std::int64_t length,
                                  std::uint32_t blockSize)
{
    std::vector<RampPoint> points;
    const std::int64_t step = rampPointStep(blockSize);
    for (std::int64_t at = 0; at < length; at += step)
        points.push_back({.sample = start + at,
                          .value = from + (to - from) * static_cast<double>(at) / static_cast<double>(length)});
    points.push_back({.sample = start + length, .value = to});
    return points;
}

json rampEntries(const std::vector<RampPoint>& points, std::uint32_t id, std::uint32_t transition)
{
    json out = json::array();
    for (const RampPoint& p : points)
        out.push_back(paramEntry(p.sample, id, p.value, transition));
    return out;
}

std::vector<AudioLogRecord> paramRecords(HostSessionFixture& fixture, std::int64_t uploadId)
{
    std::vector<AudioLogRecord> out;
    for (const AudioLogRecord& r : HostTestAccess::deliveryRecords(fixture.app())) {
        if (r.kind == Krate::DemoHost::kAudioLogApplyParam && std::cmp_equal(r.uploadId, uploadId))
            out.push_back(r);
    }
    return out;
}

bool isScheduledRecord(const AudioLogRecord& r)
{
    return (r.kind == Krate::DemoHost::kAudioLogApplyParam || r.kind == Krate::DemoHost::kAudioLogApplyNoteOn ||
            r.kind == Krate::DemoHost::kAudioLogApplyNoteOff) &&
           r.uploadId != 0;
}

// One delivery as text, so two runs compare as printable vectors (never a digest over samples).
std::string describe(const AudioLogRecord& r)
{
    std::ostringstream out;
    out << "kind " << r.kind << " upload " << r.uploadId << " scheduled " << r.a << " applied " << r.b << " block "
        << r.block << " offset " << r.offset << " id " << r.id << " transition " << r.transition << " v " << r.v;
    return out.str();
}

std::vector<FixtureReceivedPoint> receivedPoints(FixtureProcessor& processor)
{
    const auto& record = FixtureTestAccess::received(processor);
    const std::size_t count =
        std::min<std::size_t>(record.pointCount.load(std::memory_order_acquire), record.points.size());
    return {record.points.begin(), record.points.begin() + static_cast<std::ptrdiff_t>(count)};
}

std::vector<FixtureReceivedEvent> receivedEvents(FixtureProcessor& processor)
{
    const auto& record = FixtureTestAccess::received(processor);
    const std::size_t count =
        std::min<std::size_t>(record.eventCount.load(std::memory_order_acquire), record.events.size());
    return {record.events.begin(), record.events.begin() + static_cast<std::ptrdiff_t>(count)};
}

ScheduleEntry ledgerParam(std::int64_t sample, std::uint32_t order)
{
    ScheduleEntry e;
    e.sample = sample;
    e.kind = ScheduleEntry::Kind::Param;
    e.uploadOrder = order;
    e.dumpIndex = 0;
    e.id = 10;
    e.value = 0.5;
    e.transition = 0;
    return e;
}

ScheduleEntry ledgerNote(std::int64_t sample, std::uint32_t order)
{
    ScheduleEntry e;
    e.sample = sample;
    e.kind = ScheduleEntry::Kind::NoteOn;
    e.uploadOrder = order;
    e.channel = static_cast<std::int16_t>(order / 128);
    e.pitch = static_cast<std::int16_t>(order % 128);
    e.velocity = 0.5f;
    return e;
}

std::shared_ptr<const DumpSnapshot> oneParameterDump()
{
    auto dump = std::make_shared<DumpSnapshot>();
    dump->indexOf[kGain] = 0;
    dump->flags.push_back(Steinberg::Vst::ParameterInfo::kCanAutomate);
    dump->hasEventBus = true;
    return dump;
}

// One delivery scenario (SC-009): a gain ramp and two notes uploaded before the start, then an immediate bypass set
// and a third note, uploaded ahead of the run (realtime: during it, at least 1 s ahead of the loop). Returns every
// scheduled delivery of the run, described.
std::vector<std::string> deliveryOfOneSession(std::string caseName, std::string_view pacing)
{
    HostSessionFixture fx(std::move(caseName));
    fx.loadFixture();
    fx.call("process.configure", configure(256, pacing));

    json firstEntries = rampEntries(rampPoints(4800, 0.1, 0.9, 4800, 256), kGain, 0);
    firstEntries.push_back(noteOn(7000, 0, 60));
    firstEntries.push_back(noteOn(7000, 0, 64));
    firstEntries.push_back(noteOff(20000, 0, 60));
    firstEntries.push_back(noteOff(20000, 0, 64));
    const json first = fx.call("schedule.upload", upload(0, firstEntries));
    CHECK(first.value("accepted", std::size_t{0}) == firstEntries.size());

    constexpr std::int64_t kSecondBase = 76800; // 1.6 s; every entry below 96000 (2 s)
    const json secondEntries =
        json::array({paramEntry(0, kBypass, 1.0, 0), noteOn(1000, 0, 67), noteOff(9000, 0, 67)});
    if (pacing == "realtime") {
        startRun(fx, "delivery.wav");
        const std::int64_t loopSample = asSample(fx.call("process.stats").at("samples"));
        CHECK(kSecondBase - loopSample >= 48000); // at least 1 s ahead (plan §7.1 SC-009)
        const HostReply second = fx.request("schedule.upload", upload(kSecondBase, secondEntries));
        CHECK(errorName(second) != "schedule_in_past");
        REQUIRE(second.result.has_value());
    } else {
        fx.call("schedule.upload", upload(kSecondBase, secondEntries));
        startRun(fx, "delivery.wav");
    }
    REQUIRE(waitForBlock(fx, 96000 / 256 + 4, 60s));
    fx.call("process.stop", json::object(), 60s);

    std::vector<std::string> out;
    for (const AudioLogRecord& r : HostTestAccess::deliveryRecords(fx.app())) {
        if (isScheduledRecord(r))
            out.push_back(describe(r));
    }
    CHECK(out.size() == firstEntries.size() + secondEntries.size());
    return out;
}

} // namespace

// tasks.md correction 6 (PD5, FR-033): the ledger checks windows of blockSize consecutive samples, not the block grid.
TEST_CASE("KrateDemoHost_CapacityLedgerWindows", "[krate-demo][host][schedule]")
{
    // 31 / 32 points of one parameter inside one 256-sample window (samples 0, 8, ..., 248), limit 31.
    std::vector<ScheduleEntry> points32;
    points32.reserve(32);
    for (std::uint32_t i = 0; i < 32; ++i)
        points32.push_back(ledgerParam(static_cast<std::int64_t>(i) * 8, i));
    const std::vector<ScheduleEntry> points31(points32.begin(), points32.begin() + 31);

    CapacityLedger ledger;
    CHECK_FALSE(ledger.firstOverflow(points31, 256, 31, 256).has_value());
    const std::optional<std::size_t> over = ledger.firstOverflow(points32, 256, 31, 256);
    REQUIRE(over.has_value());
    CHECK(*over == 31u);

    // The same 32 split over two windows (16 at 0..120, 16 at 512..632): no window holds more than 16.
    std::vector<ScheduleEntry> split;
    split.reserve(32);
    for (std::uint32_t i = 0; i < 32; ++i)
        split.push_back(ledgerParam((i < 16 ? 0 : 512) + static_cast<std::int64_t>(i % 16) * 8, i));
    CHECK_FALSE(ledger.firstOverflow(split, 256, 31, 256).has_value());

    // 257 note entries in one window with event limit 256: the 257th (index 256) overflows.
    std::vector<ScheduleEntry> notes257;
    notes257.reserve(257);
    for (std::uint32_t i = 0; i < 257; ++i)
        notes257.push_back(ledgerNote(100, i));
    const std::vector<ScheduleEntry> notes256(notes257.begin(), notes257.begin() + 256);
    CHECK_FALSE(ledger.firstOverflow(notes256, 256, 31, 256).has_value());
    const std::optional<std::size_t> noteOver = ledger.firstOverflow(notes257, 256, 31, 256);
    REQUIRE(noteOver.has_value());
    CHECK(*noteOver == 256u);

    // Together with what is committed (capacity_ledger.h): 16 committed plus 16 more in the same window overflow;
    // clear() empties the ledger.
    const std::vector<ScheduleEntry> firstHalf(points32.begin(), points32.begin() + 16);
    const std::vector<ScheduleEntry> secondHalf(points32.begin() + 16, points32.end());
    ledger.commit(firstHalf);
    CHECK(ledger.firstOverflow(secondHalf, 256, 31, 256).has_value());
    ledger.clear();
    CHECK_FALSE(ledger.firstOverflow(secondHalf, 256, 31, 256).has_value());
}

// SC-006, FR-034, FR-035, FR-037.
TEST_CASE("KrateDemoHost_RampDeliveredAtOffsets", "[krate-demo][host][schedule]")
{
    HostSessionFixture fx("KrateDemoHost_RampDeliveredAtOffsets");
    fx.loadFixture();
    fx.call("process.configure", configure(256, "unpaced"));

    // Transition 0: a PD7 gain ramp 0.2 -> 0.8 from sample 2000 over L = 1000 (step 64: 16 points, then 3000 with the
    // target; blocks 7 to 11). Transition 1: an immediate bypass set at 5000.
    constexpr std::int64_t kStart = 2000;
    constexpr std::int64_t kLength = 1000;
    const std::vector<RampPoint> ramp = rampPoints(kStart, 0.2, 0.8, kLength, 256);
    REQUIRE(ramp.size() == 17u);
    json entries = rampEntries(ramp, kGain, 0);
    entries.push_back(paramEntry(5000, kBypass, 1.0, 1));
    const json up = fx.call("schedule.upload", upload(0, entries));
    CHECK(up.value("accepted", std::int64_t{-1}) == 18);
    const std::int64_t uploadId = up.value("uploadId", std::int64_t{-1});

    startRun(fx, "ramp.wav");
    REQUIRE(waitForBlock(fx, 5000 / 256 + 4, 60s));
    fx.call("process.stop", json::object(), 60s);
    const std::optional<json> applied = waitForFinalApplied(fx, uploadId);
    const auto& appliedValue = requireValue(applied);
    CHECK(appliedValue.value("applied", std::int64_t{-1}) == 18);
    CHECK(appliedValue.value("mismatches", std::int64_t{-1}) == 0);

    // The delivery log: every point in its block at sample - blockStart, scheduled == applied.
    const std::vector<AudioLogRecord> delivered = paramRecords(fx, uploadId);
    REQUIRE(delivered.size() == 18u);
    for (std::size_t i = 0; i < ramp.size(); ++i) {
        INFO("ramp point " << i);
        const AudioLogRecord& r = delivered[i];
        CHECK(r.id == kGain);
        CHECK(r.transition == 0);
        CHECK(r.a == ramp[i].sample);
        CHECK(r.b == ramp[i].sample);
        CHECK(r.block == ramp[i].sample / 256);
        CHECK(r.offset == ramp[i].sample % 256);
        CHECK(r.v == Catch::Approx(ramp[i].value).margin(1e-12));
    }
    CHECK(delivered[17].id == kBypass);
    CHECK(delivered[17].transition == 1);
    CHECK(delivered[17].b == 5000);
    CHECK(delivered[17].block == 19);
    CHECK(delivered[17].offset == 136);

    // The fixture received the same points, same offsets, in the same blocks.
    FixtureProcessor* processor = fx.fixtureProcessor();
    REQUIRE(processor != nullptr);
    std::vector<FixtureReceivedPoint> gainPoints;
    for (const FixtureReceivedPoint& p : receivedPoints(*processor)) {
        if (p.id == kGain)
            gainPoints.push_back(p);
    }
    REQUIRE(gainPoints.size() == ramp.size());
    const std::int64_t callBase = static_cast<std::int64_t>(gainPoints[0].processCall) - ramp[0].sample / 256;
    for (std::size_t i = 0; i < ramp.size(); ++i) {
        INFO("received point " << i);
        CHECK(gainPoints[i].offset == ramp[i].sample % 256);
        CHECK(static_cast<std::int64_t>(gainPoints[i].processCall) - callBase == ramp[i].sample / 256);
        CHECK(gainPoints[i].value == Catch::Approx(ramp[i].value).margin(1e-12));
    }

    // The mirror (FR-035): the controller ends on each transition's target.
    CHECK(fx.call("param.get", json{{"id", kGain}}).at("value").get<double>() == Catch::Approx(0.8).margin(1e-6));
    CHECK(fx.call("param.get", json{{"id", kBypass}}).at("value").get<double>() == Catch::Approx(1.0).margin(1e-6));

    // FR-037: one transition record per transition, with exactly the record's keys (plan §3.10).
    std::vector<json> records;
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    do {
        records.clear();
        for (const json& r : HostTestAccess::transitionRecords(fx.app())) {
            if (r.value("uploadId", std::int64_t{-1}) == uploadId)
                records.push_back(r);
        }
        if (records.size() >= 2)
            break;
        std::this_thread::sleep_for(10ms);
    } while (std::chrono::steady_clock::now() < deadline);
    REQUIRE(records.size() == 2u);
    // The plan's key list; "event" tolerated in case the record is returned with its line's event name.
    const std::set<std::string> allowed{"event",         "uploadId",      "transition",   "entries",
                                        "requestedSamples", "firstScheduled", "lastScheduled", "firstApplied",
                                        "lastApplied",   "mirroredUiNs"};
    for (const json& r : records) {
        for (const auto& item : r.items()) {
            INFO("transition record key " << item.key());
            CHECK(allowed.count(item.key()) == 1u);
        }
    }
    const auto byTransition = [&records](std::int64_t t) -> const json& {
        const auto it = std::find_if(records.begin(), records.end(),
                                     [t](const json& r) { return r.value("transition", std::int64_t{-1}) == t; });
        REQUIRE(it != records.end());
        return *it;
    };
    const json& rampRecord = byTransition(0);
    CHECK(rampRecord.value("entries", std::int64_t{-1}) == 17);
    CHECK(asSample(rampRecord.at("requestedSamples")) == kLength);
    CHECK(asSample(rampRecord.at("firstScheduled")) == kStart);
    CHECK(asSample(rampRecord.at("lastScheduled")) == kStart + kLength);
    const std::int64_t firstApplied = asSample(rampRecord.at("firstApplied"));
    const std::int64_t lastApplied = asSample(rampRecord.at("lastApplied"));
    CHECK(firstApplied == delivered.front().b);
    CHECK(lastApplied == delivered[16].b);
    // The delivered span is the requested one, within one block.
    CHECK(std::llabs((lastApplied - firstApplied) - kLength) < 256);
    const json& setRecord = byTransition(1);
    CHECK(setRecord.value("entries", std::int64_t{-1}) == 1);
    CHECK(asSample(setRecord.at("requestedSamples")) == 0);
    CHECK(asSample(setRecord.at("firstScheduled")) == 5000);
    CHECK(asSample(setRecord.at("lastScheduled")) == 5000);
    CHECK(asSample(setRecord.at("firstApplied")) == 5000);
    CHECK(asSample(setRecord.at("lastApplied")) == 5000);
}

// PD5, FR-033, plan §3.12 "Capacity tests" (first bullet).
TEST_CASE("KrateDemoHost_RefusesUploadOverCapacity", "[krate-demo][host][schedule]")
{
    HostSessionFixture fx("KrateDemoHost_RefusesUploadOverCapacity");
    fx.loadFixture();
    json config = configure(256, "unpaced");
    config["maxPointsPerBlock"] = 32;
    config["maxEventsPerBlock"] = 512;
    fx.call("process.configure", config);

    // 31 gain points inside one 256-sample window (512, 520, ..., 752): accepted.
    json gain31 = json::array();
    for (std::int64_t i = 0; i < 31; ++i)
        gain31.push_back(paramEntry(512 + i * 8, kGain, 0.5, 0));
    const json accepted = fx.call("schedule.upload", upload(0, gain31));
    CHECK(accepted.value("accepted", std::int64_t{-1}) == 31);
    const std::int64_t acceptedId = accepted.value("uploadId", std::int64_t{-1});

    // 32 bypass points in the same window: refused whole at the 32nd entry, limit 31 (maxPointsPerBlock - 1, PD5).
    json bypass32 = json::array();
    for (std::int64_t i = 0; i < 32; ++i)
        bypass32.push_back(paramEntry(512 + i * 8, kBypass, i % 2 == 0 ? 0.0 : 1.0, 0));
    const HostReply refused = fx.request("schedule.upload", upload(0, bypass32));
    REQUIRE(refused.error.has_value());
    CHECK(errorCode(refused) == -32014);
    CHECK(errorName(refused) == "block_capacity_exceeded");
    CHECK(errorData(refused).value("index", std::int64_t{-1}) == 31);
    CHECK(errorData(refused).value("limit", std::int64_t{-1}) == 31);

    // A 10-block run: the accepted upload is delivered, the refused one not at all (delivery log and fixture record).
    startRun(fx, "capacity.wav");
    REQUIRE(waitForBlock(fx, 10, 60s));
    fx.call("process.stop", json::object(), 60s);
    std::size_t gainRecords = 0;
    std::size_t bypassRecords = 0;
    for (const AudioLogRecord& r : HostTestAccess::deliveryRecords(fx.app())) {
        if (r.kind != Krate::DemoHost::kAudioLogApplyParam)
            continue;
        gainRecords += r.id == kGain ? 1u : 0u;
        bypassRecords += r.id == kBypass ? 1u : 0u;
    }
    CHECK(gainRecords == 31u);
    CHECK(bypassRecords == 0u);
    CHECK(paramRecords(fx, acceptedId).size() == 31u);
    FixtureProcessor* processor = fx.fixtureProcessor();
    REQUIRE(processor != nullptr);
    std::size_t gainPoints = 0;
    std::size_t bypassPoints = 0;
    for (const FixtureReceivedPoint& p : receivedPoints(*processor)) {
        gainPoints += p.id == kGain ? 1u : 0u;
        bypassPoints += p.id == kBypass ? 1u : 0u;
    }
    CHECK(gainPoints == 31u);
    CHECK(bypassPoints == 0u);

    // The same 32 spread across two windows (16 at 512.., 16 at 1536..): accepted.
    json spread = json::array();
    for (std::int64_t i = 0; i < 32; ++i)
        spread.push_back(paramEntry((i < 16 ? 512 : 1536) + (i % 16) * 8, kBypass, 0.0, 0));
    CHECK(fx.call("schedule.upload", upload(0, spread)).value("accepted", std::int64_t{-1}) == 32);
    CHECK(fx.call("schedule.clear").value("dropped", std::int64_t{-1}) == 32);

    // 256 note entries inside one window accepted (limit maxEventsPerBlock / 2 = 256), 257 refused at index 256.
    json notes257 = json::array();
    for (int i = 0; i < 257; ++i)
        notes257.push_back(noteOn(1000, i / 128, i % 128));
    json notes256 = notes257;
    notes256.erase(notes256.size() - 1);
    CHECK(fx.call("schedule.upload", upload(0, notes256)).value("accepted", std::int64_t{-1}) == 256);
    CHECK(fx.call("schedule.clear").value("dropped", std::int64_t{-1}) == 256);
    const HostReply tooMany = fx.request("schedule.upload", upload(0, notes257));
    REQUIRE(tooMany.error.has_value());
    CHECK(errorName(tooMany) == "block_capacity_exceeded");
    CHECK(errorData(tooMany).value("index", std::int64_t{-1}) == 256);
    CHECK(errorData(tooMany).value("limit", std::int64_t{-1}) == 256);

    // PD7 ramps of L in {255, 256, 257, 48000} at block sizes 32, 256 and 4096 are accepted: alone, as a `together` of
    // two ramps on two parameters (one grid), and as a two-half-cycle sweep (the shared endpoint written once).
    for (const std::uint32_t blockSize : {32u, 256u, 4096u}) {
        fx.call("process.configure", json{{"blockSize", blockSize}});
        for (const std::int64_t length : {255, 256, 257, 48000}) {
            INFO("blockSize " << blockSize << " L " << length);
            const std::vector<RampPoint> up = rampPoints(0, 0.0, 1.0, length, blockSize);

            const json alone = rampEntries(up, kGain, 0);
            CHECK(fx.call("schedule.upload", upload(4096, alone)).value("accepted", std::size_t{0}) == alone.size());
            CHECK(fx.call("schedule.clear").value("dropped", std::size_t{0}) == alone.size());

            json together = rampEntries(up, kGain, 0);
            for (const json& e : rampEntries(rampPoints(0, 1.0, 0.0, length, blockSize), kBypass, 1))
                together.push_back(e);
            CHECK(fx.call("schedule.upload", upload(4096, together)).value("accepted", std::size_t{0}) ==
                  together.size());
            CHECK(fx.call("schedule.clear").value("dropped", std::size_t{0}) == together.size());

            json sweep = rampEntries(up, kGain, 0);
            const std::vector<RampPoint> down = rampPoints(length, 1.0, 0.0, length, blockSize);
            for (std::size_t i = 1; i < down.size(); ++i)
                sweep.push_back(paramEntry(down[i].sample, kGain, down[i].value, 0));
            CHECK(fx.call("schedule.upload", upload(4096, sweep)).value("accepted", std::size_t{0}) == sweep.size());
            CHECK(fx.call("schedule.clear").value("dropped", std::size_t{0}) == sweep.size());
        }
    }
}

// PD5, FR-033 (at least one block ahead while processing), plan §3.12 "Capacity tests" (second bullet).
TEST_CASE("KrateDemoHost_RefusesUploadTooCloseDuringRun", "[krate-demo][host][schedule]")
{
    // (1) The exact boundary on validateUpload itself, a pure function of its UploadContext.
    for (const std::uint32_t blockSize : {32u, 256u, 4096u}) {
        INFO("blockSize " << blockSize);
        constexpr std::int64_t kLoop = 96000;
        UploadContext context;
        context.dump = oneParameterDump();
        context.loopSample = kLoop;
        context.blockSize = blockSize;
        context.maxPointsPerBlock = 32;
        context.maxEventsPerBlock = 512;
        const json entry = json::array({paramEntry(0, kGain, 0.5, 0)});

        // A probe of 31 points at the boundary window: fits while the ledger is empty.
        std::vector<ScheduleEntry> probe;
        probe.reserve(31);
        for (std::uint32_t i = 0; i < 31; ++i)
            probe.push_back(ledgerParam(kLoop + blockSize + i, i));
        for (ScheduleEntry& e : probe)
            e.id = kGain;

        CapacityLedger ledger;
        auto tooClose = Krate::DemoHost::validateUpload(upload(kLoop + blockSize - 1, entry), context, ledger);
        const auto& tooCloseError = requireValue(tooClose.error);
        CHECK(tooCloseError.name == HostErrorName::ScheduleInPast);
        REQUIRE(tooCloseError.data.contains("loopSample"));
        CHECK(asSample(tooCloseError.data.at("loopSample")) == kLoop);
        CHECK_FALSE(ledger.firstOverflow(probe, blockSize, 31, 256).has_value()); // the ledger is unchanged

        auto ahead = Krate::DemoHost::validateUpload(upload(kLoop + blockSize, entry), context, ledger);
        REQUIRE(ahead.ok());
        const std::unique_ptr<Krate::DemoHost::ScheduleBatch> batch = ahead.take();
        REQUIRE(batch != nullptr);
        REQUIRE(batch->entries.size() == 1u);
        CHECK(batch->entries[0].sample == kLoop + blockSize);
        CHECK(ledger.firstOverflow(probe, blockSize, 31, 256).has_value()); // committed: now 32 in the window
    }

    // (2) A realtime run at block 4096 (no wall-clock assertion; the audio thread is never paused for a test).
    HostSessionFixture fx("KrateDemoHost_RefusesUploadTooCloseDuringRun");
    fx.loadFixture();
    fx.call("process.configure", configure(4096, "realtime"));
    startRun(fx, "too-close.wav");
    REQUIRE(waitForBlock(fx, 2, 30s));
    const json stats = fx.call("process.stats");
    REQUIRE(stats.contains("lastBlock"));
    REQUIRE(stats.at("lastBlock").is_object());
    const std::int64_t loop0 = asSample(stats.at("lastBlock").at("projectTimeSamples"));

    // The loop only moves forward, so S0 + blockSize - 1 is refused whatever happened since the stats were read.
    const json tooCloseEntries = json::array({paramEntry(0, kGain, 0.25, 0)});
    const HostReply refused = fx.request("schedule.upload", upload(loop0 + 4096 - 1, tooCloseEntries));
    REQUIRE(refused.error.has_value());
    CHECK(errorCode(refused) == -32013);
    CHECK(errorName(refused) == "schedule_in_past");
    CHECK(asSample(errorData(refused).at("loopSample")) >= loop0);

    // S0 + 8 blocks (+100, so the offset is not 0) is accepted and delivered on its sample.
    const std::int64_t target = loop0 + std::int64_t{8} * 4096 + 100;
    const json accepted = fx.call("schedule.upload", upload(target, json::array({paramEntry(0, kGain, 0.75, 0)})));
    const std::int64_t acceptedId = accepted.value("uploadId", std::int64_t{-1});
    REQUIRE(waitForBlock(fx, static_cast<std::uint64_t>(target / 4096) + 3, 30s));
    fx.call("process.stop", json::object(), 60s);

    std::size_t applied = 0;
    for (const AudioLogRecord& r : HostTestAccess::deliveryRecords(fx.app())) {
        if (r.kind != Krate::DemoHost::kAudioLogApplyParam)
            continue;
        ++applied;
        CHECK(std::cmp_equal(r.uploadId, acceptedId)); // nothing of the refused upload
        CHECK(r.a == target);
        CHECK(r.b == target);
        CHECK(r.block == target / 4096);
        CHECK(r.offset == 100);
    }
    CHECK(applied == 1u);
}

// PD5 (process.configure re-runs the ledger over the queue), plan §3.12 "Capacity tests" (third bullet), §3.15.
TEST_CASE("KrateDemoHost_ConfigureRevalidatesQueue", "[krate-demo][host][schedule]")
{
    HostSessionFixture fx("KrateDemoHost_ConfigureRevalidatesQueue");
    fx.loadFixture();
    json config = configure(256, "realtime");
    config["maxPointsPerBlock"] = 32;
    fx.call("process.configure", config);

    // While stopped: a queued batch of 31 points in one 256-sample window (1024, 1032, ..., 1264).
    json points = json::array();
    for (std::int64_t i = 0; i < 31; ++i)
        points.push_back(paramEntry(1024 + i * 8, kGain, static_cast<double>(i) / 30.0, 0));
    const json queued = fx.call("schedule.upload", upload(0, points));
    const std::int64_t uploadId = queued.value("uploadId", std::int64_t{-1});

    // A configuration under which the queued batch no longer fits is refused whole (limit 16 - 1 = 15: the 16th point).
    const HostReply refused =
        fx.request("process.configure", json{{"blockSize", 512}, {"maxPointsPerBlock", 16}});
    REQUIRE(refused.error.has_value());
    CHECK(errorCode(refused) == -32014);
    CHECK(errorName(refused) == "block_capacity_exceeded");
    CHECK(errorData(refused).value("uploadId", std::int64_t{-1}) == uploadId);
    CHECK(errorData(refused).value("index", std::int64_t{-1}) == 15);
    const json unchanged = fx.call("process.configure", json::object());
    CHECK(unchanged.value("blockSize", std::int64_t{-1}) == 256);
    CHECK(unchanged.value("maxPointsPerBlock", std::int64_t{-1}) == 32);

    // The block size alone is accepted (a 512 window holds the 31 within the limit 31).
    const json wider = fx.call("process.configure", json{{"blockSize", 512}});
    CHECK(wider.value("blockSize", std::int64_t{-1}) == 512);
    CHECK(wider.value("maxPointsPerBlock", std::int64_t{-1}) == 32);

    // While processing, any process.configure is refused processing_active and the run continues.
    startRun(fx, "revalidate.wav");
    REQUIRE(waitForBlock(fx, 4, 30s));
    const HostReply busy = fx.request("process.configure", json{{"blockSize", 256}});
    REQUIRE(busy.error.has_value());
    CHECK(errorCode(busy) == -32016);
    CHECK(errorName(busy) == "processing_active");
    const HostReply busyEmpty = fx.request("process.configure", json::object());
    REQUIRE(busyEmpty.error.has_value());
    CHECK(errorName(busyEmpty) == "processing_active");
    const std::uint64_t afterRefusal = fx.audioBlock();
    CHECK(waitForBlock(fx, afterRefusal + 3, 30s));
    fx.call("process.stop", json::object(), 60s);

    const std::optional<json> applied = waitForFinalApplied(fx, uploadId);
    const auto& appliedValue = requireValue(applied);
    CHECK(appliedValue.value("applied", std::int64_t{-1}) == 31);
    CHECK(appliedValue.value("mismatches", std::int64_t{-1}) == 0);
    CHECK(fx.call("process.configure", json::object()).value("blockSize", std::int64_t{-1}) == 512);
}

// Plan §3.12 "The dump the IPC thread reads is an immutable snapshot", "Capacity tests" (fourth bullet).
TEST_CASE("KrateDemoHost_UploadDuringResetNeverReadsFreedDump", "[krate-demo][host][schedule]")
{
    HostSessionFixture fx("KrateDemoHost_UploadDuringResetNeverReadsFreedDump");
    fx.loadFixture();
    fx.call("process.configure", configure(256, "unpaced"));

    // A test thread sends 2000 uploads (one point each, in distinct windows, the queue cleared every 100 so it never
    // fills); meanwhile state.reset runs ten times on the UI thread, sent as raw lines (ids no fixture request uses)
    // as the uploads progress. Only the upload thread waits for replies.
    constexpr int kUploads = 2000;
    std::atomic<int> sent{0};
    int acceptedCount = 0;
    int noPluginCount = 0;
    int otherCount = 0;
    std::thread uploader([&] {
        for (int i = 0; i < kUploads; ++i) {
            const HostReply reply = fx.request(
                "schedule.upload",
                upload(0, json::array({paramEntry(static_cast<std::int64_t>(i % 100) * 1024, kGain, 0.5, 0)})));
            if (reply.result.has_value() && reply.result->contains("uploadId"))
                ++acceptedCount;
            else if (errorName(reply) == "no_plugin_loaded")
                ++noPluginCount;
            else
                ++otherCount;
            if (i % 100 == 99)
                (void)fx.request("schedule.clear");
            sent.store(i + 1, std::memory_order_release);
        }
    });
    for (int r = 0; r < 10; ++r) {
        const auto deadline = std::chrono::steady_clock::now() + 60s;
        while (sent.load(std::memory_order_acquire) < r * (kUploads / 10) &&
               std::chrono::steady_clock::now() < deadline)
            std::this_thread::sleep_for(1ms);
        const json line{{"jsonrpc", "2.0"}, {"protocol", 1}, {"id", 9'000'000 + r}, {"method", "state.reset"},
                        {"params", json::object()}};
        fx.sendRawLine(line.dump());
    }
    uploader.join();

    CHECK(acceptedCount + noPluginCount == kUploads);
    CHECK(otherCount == 0);
    CHECK(acceptedCount > 0);
    // The host keeps answering, and the plugin is loaded again after the resets.
    CHECK(fx.call("host.ping").is_object());
    fx.call("state.reset");
    CHECK(fx.request("schedule.upload", upload(0, json::array({paramEntry(0, kGain, 0.5, 0)}))).result.has_value());
    const Krate::DemoHost::sync::SeamCounts counts = Krate::DemoHost::sync::seamCounts();
    CHECK(counts.offUiCalls == 0u);
    CHECK(counts.audioWaits == 0u);
    CHECK(counts.ipcWaits == 0u);
    CHECK(counts.handlerCallsOnAudio == 0u);
    CHECK(counts.handlerCallsOffUi == 0u);
}

// FR-038, FR-143.
TEST_CASE("KrateDemoHost_ClearReportsDropped", "[krate-demo][host][schedule]")
{
    HostSessionFixture fx("KrateDemoHost_ClearReportsDropped");
    fx.loadFixture();
    // Realtime at block 4096 (85 ms a block), so block 10 leaves 30 blocks of entries to drop.
    fx.call("process.configure", configure(4096, "realtime"));

    // 40 entries over 40 blocks: an immediate gain set at offset 100 of blocks 0..39.
    json entries = json::array();
    for (std::uint32_t k = 0; k < 40; ++k)
        entries.push_back(paramEntry(static_cast<std::int64_t>(k) * 4096 + 100, kGain, k % 2 == 0 ? 0.25 : 0.75, k));
    const json up = fx.call("schedule.upload", upload(0, entries));
    const std::int64_t uploadId = up.value("uploadId", std::int64_t{-1});

    startRun(fx, "clear-1.wav");
    REQUIRE(waitForBlock(fx, 10, 30s));
    const std::int64_t dropped = fx.call("schedule.clear").value("dropped", std::int64_t{-1});
    const auto clearBlock = static_cast<std::int64_t>(fx.audioBlock());
    REQUIRE(waitForBlock(fx, static_cast<std::uint64_t>(clearBlock) + 3, 30s));
    fx.call("process.stop", json::object(), 60s);

    const std::vector<AudioLogRecord> applied = paramRecords(fx, uploadId);
    CHECK(dropped >= 1);
    CHECK(dropped + static_cast<std::int64_t>(applied.size()) == 40);
    for (const AudioLogRecord& r : applied)
        CHECK(r.block <= clearBlock); // nothing delivered after the clear's block
    const std::optional<json> finalApplied = waitForFinalApplied(fx, uploadId);
    const auto& finalAppliedValue = requireValue(finalApplied);
    CHECK(finalAppliedValue.value("dropped", std::int64_t{-1}) == dropped);
    CHECK(finalAppliedValue.value("applied", std::int64_t{-1}) == static_cast<std::int64_t>(applied.size()));

    // While stopped: a clear of two queued uploads reports their total, and the next start delivers nothing.
    json three = json::array();
    json five = json::array();
    for (std::int64_t i = 0; i < 3; ++i)
        three.push_back(paramEntry(1000 + i * 4096, kGain, 0.5, 0));
    for (std::int64_t i = 0; i < 5; ++i)
        five.push_back(paramEntry(2000 + i * 4096, kBypass, 1.0, static_cast<std::uint32_t>(i)));
    fx.call("schedule.upload", upload(0, three));
    fx.call("schedule.upload", upload(0, five));
    CHECK(fx.call("schedule.clear").value("dropped", std::int64_t{-1}) == 8);

    const json second = startRun(fx, "clear-2.wav");
    const std::int64_t run2 = second.value("run", std::int64_t{-1});
    CHECK(second.value("queuedEntries", std::int64_t{-1}) == 0);
    REQUIRE(waitForBlock(fx, 6, 30s));
    fx.call("process.stop", json::object(), 60s);
    std::size_t run2Params = 0;
    for (const AudioLogRecord& r : HostTestAccess::deliveryRecords(fx.app())) {
        if (r.kind == Krate::DemoHost::kAudioLogApplyParam && std::cmp_equal(r.run, run2))
            ++run2Params;
    }
    CHECK(run2Params == 0u);
}

// SC-007, FR-034: entries of one sample land in one block at one offset, in upload order.
TEST_CASE("KrateDemoHost_SameSampleEntriesOneBlock", "[krate-demo][host][schedule]")
{
    HostSessionFixture fx("KrateDemoHost_SameSampleEntriesOneBlock");
    fx.loadFixture();
    fx.call("process.configure", configure(256, "unpaced"));

    // Five entries at sample 1000 (block 3, offset 232), in an order that is neither by ID nor by pitch.
    const json entries = json::array({paramEntry(1000, kBypass, 0.0, 0), paramEntry(1000, kGain, 0.3, 1),
                                      noteOn(1000, 0, 67), noteOn(1000, 0, 60), noteOn(1000, 0, 64),
                                      noteOff(2000, 0, 67), noteOff(2000, 0, 60), noteOff(2000, 0, 64)});
    const json up = fx.call("schedule.upload", upload(0, entries));
    const std::int64_t uploadId = up.value("uploadId", std::int64_t{-1});
    startRun(fx, "same-sample.wav");
    REQUIRE(waitForBlock(fx, 12, 60s));
    fx.call("process.stop", json::object(), 60s);

    std::vector<AudioLogRecord> at1000;
    for (const AudioLogRecord& r : HostTestAccess::deliveryRecords(fx.app())) {
        if (isScheduledRecord(r) && std::cmp_equal(r.uploadId, uploadId) && r.a == 1000)
            at1000.push_back(r);
    }
    REQUIRE(at1000.size() == 5u);
    using Krate::DemoHost::kAudioLogApplyNoteOn;
    using Krate::DemoHost::kAudioLogApplyParam;
    const std::array<std::uint32_t, 5> kinds{kAudioLogApplyParam, kAudioLogApplyParam, kAudioLogApplyNoteOn,
                                             kAudioLogApplyNoteOn, kAudioLogApplyNoteOn};
    const std::array<std::uint32_t, 5> ids{kBypass, kGain, 67, 60, 64};
    for (std::size_t i = 0; i < at1000.size(); ++i) {
        INFO("entry " << i);
        CHECK(at1000[i].kind == kinds[i]);
        CHECK(at1000[i].id == ids[i]);
        CHECK(at1000[i].b == 1000);
        CHECK(at1000[i].block == 3);
        CHECK(at1000[i].offset == 232);
    }

    // The fixture: both points and the three noteOns in one process() call at offset 232, the notes in upload order.
    FixtureProcessor* processor = fx.fixtureProcessor();
    REQUIRE(processor != nullptr);
    std::vector<FixtureReceivedEvent> ons;
    for (const FixtureReceivedEvent& ev : receivedEvents(*processor)) {
        if (ev.type == Steinberg::Vst::Event::kNoteOnEvent)
            ons.push_back(ev);
    }
    REQUIRE(ons.size() == 3u);
    CHECK(ons[0].pitch == 67);
    CHECK(ons[1].pitch == 60);
    CHECK(ons[2].pitch == 64);
    for (const FixtureReceivedEvent& ev : ons) {
        CHECK(ev.offset == 232);
        CHECK(ev.processCall == ons[0].processCall);
    }
    std::size_t pointsAt232 = 0;
    for (const FixtureReceivedPoint& p : receivedPoints(*processor)) {
        if (p.offset == 232 && p.processCall == ons[0].processCall && (p.id == kGain || p.id == kBypass))
            ++pointsAt232;
    }
    CHECK(pointsAt232 == 2u);
}

// SC-009: two fresh unpaced sessions deliver every scheduled entry on identical samples.
TEST_CASE("KrateDemoHost_UnpacedRunsDeliverIdentically", "[krate-demo][host][schedule]")
{
    const std::vector<std::string> first =
        deliveryOfOneSession("KrateDemoHost_UnpacedRunsDeliverIdentically-1", "unpaced");
    const std::vector<std::string> second =
        deliveryOfOneSession("KrateDemoHost_UnpacedRunsDeliverIdentically-2", "unpaced");
    REQUIRE_FALSE(first.empty());
    CHECK(first == second);
}

// SC-009: two fresh realtime sessions of 2 s each, the second upload sent during the run at least 1 s ahead, deliver
// identically and refuse nothing as schedule_in_past.
TEST_CASE("KrateDemoHost_RealtimeRunsDeliverIdentically", "[krate-demo][host][schedule]")
{
    const std::vector<std::string> first =
        deliveryOfOneSession("KrateDemoHost_RealtimeRunsDeliverIdentically-1", "realtime");
    const std::vector<std::string> second =
        deliveryOfOneSession("KrateDemoHost_RealtimeRunsDeliverIdentically-2", "realtime");
    REQUIRE_FALSE(first.empty());
    CHECK(first == second);
}
