// Krate Demo host tests: the delivery of controllers and programs (specs/krate-demo-phase25 SC-001, FR-005 to FR-007;
// plan §3.5, §7.1). Cases: T015, T030. Every delivery is read from what the fixture's process() received
// (FixtureTestAccess::received), from the host's delivery log (HostTestAccess::deliveryRecords) and from the lines of
// the --log file. The fixture is loaded from the build tree by explicit path.

#include "host_test_support.h"

#include "fixture_test_support.h"

#include "host_log.h"

#include "public.sdk/source/vst/utility/midiconvert.h"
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
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

using Krate::DemoFixture::Test::requireValue;

namespace {

using Krate::DemoFixture::FixtureProcessor;
using Krate::DemoFixture::FixtureReceivedPoint;
using Krate::DemoFixture::FixtureTestAccess;
using Krate::DemoHost::AudioLogRecord;
using Krate::DemoHost::ControllerLogFields;
using Krate::DemoHost::ControllerLogKind;
using Krate::DemoHost::HostLog;
using Krate::DemoHost::HostTestAccess;
using Krate::DemoHost::packControllerLog;
using Krate::DemoHost::Test::HostSessionFixture;
using nlohmann::json;
using namespace std::chrono_literals;

constexpr double kValueMargin = 1e-9; // SC-001; one step of 14 bits is 6.1e-5

// One mapped target of the fixture (plan §3.15), driven on one channel.
struct Target {
    ControllerLogKind kind;
    std::string_view kindName;
    std::int16_t controller; // controlChange only, else -1
    std::int16_t channel;
    std::uint32_t id; // fixture_ids.h
    double defaultValue;
    std::int32_t defaultNumber;
    std::int32_t maxNumber;
};

constexpr Target kPitchBend{.kind = ControllerLogKind::PitchBend, .kindName = "pitchBend", .controller = -1,
                            .channel = 0, .id = 2, .defaultValue = 0.5, .defaultNumber = 8192, .maxNumber = 16383};
constexpr Target kModWheel{.kind = ControllerLogKind::ControlChange, .kindName = "controlChange", .controller = 1,
                           .channel = 1, .id = 3, .defaultValue = 0.0, .defaultNumber = 0, .maxNumber = 127};
constexpr Target kSustain{.kind = ControllerLogKind::ControlChange, .kindName = "controlChange", .controller = 64,
                          .channel = 14, .id = 4, .defaultValue = 0.0, .defaultNumber = 0, .maxNumber = 127};
constexpr Target kGain{.kind = ControllerLogKind::ControlChange, .kindName = "controlChange", .controller = 7,
                       .channel = 2, .id = 0, .defaultValue = 1.0, .defaultNumber = 127, .maxNumber = 127};
constexpr Target kPressure{.kind = ControllerLogKind::ChannelPressure, .kindName = "channelPressure", .controller = -1,
                           .channel = 5, .id = 5, .defaultValue = 0.0, .defaultNumber = 0, .maxNumber = 127};
constexpr Target kProgram{.kind = ControllerLogKind::ProgramChange, .kindName = "programChange", .controller = -1,
                          .channel = 3, .id = 6, .defaultValue = 0.0, .defaultNumber = 0, .maxNumber = 7};
constexpr std::array<Target, 6> kTargets{kPitchBend, kModWheel, kSustain, kGain, kPressure, kProgram};

// One entry of an upload with base sample 0.
struct Sent {
    Target target;
    std::int64_t sample;
    std::int32_t number;
};

json entryOf(const Sent& sent)
{
    json entry{{"sample", sent.sample}, {"kind", std::string(sent.target.kindName)}, {"channel", sent.target.channel}};
    if (sent.target.kind == ControllerLogKind::ControlChange)
        entry["controller"] = sent.target.controller;
    entry[sent.target.kind == ControllerLogKind::ProgramChange ? "program" : "value"] = sent.number;
    return entry;
}

// DS5: exact for the default number, 0 and the largest number, else within kValueMargin of the SDK's function (for a
// program, of number / stepCount).
void checkValue(double value, const Target& target, std::int32_t number)
{
    if (number == target.defaultNumber) {
        CHECK(value == target.defaultValue);
        return;
    }
    if (number == 0 || number == target.maxNumber) {
        CHECK(value == (number == 0 ? 0.0 : 1.0));
        return;
    }
    double expected = 0.0;
    if (target.kind == ControllerLogKind::ProgramChange)
        expected = static_cast<double>(number) / static_cast<double>(target.maxNumber);
    else if (target.kind == ControllerLogKind::PitchBend)
        expected = Steinberg::Vst::midi14BitToNormalized<double>(static_cast<std::uint16_t>(number));
    else
        expected = Steinberg::Vst::midi7BitToNormalized<double>(static_cast<std::uint8_t>(number));
    INFO("value " << value << " expected " << expected);
    CHECK(std::abs(value - expected) <= kValueMargin);
}

std::vector<FixtureReceivedPoint> receivedPoints(FixtureProcessor& processor)
{
    const auto& record = FixtureTestAccess::received(processor);
    const std::size_t count =
        std::min<std::size_t>(record.pointCount.load(std::memory_order_acquire), record.points.size());
    return {record.points.begin(), record.points.begin() + static_cast<std::ptrdiff_t>(count)};
}

std::string utf8(const std::filesystem::path& path)
{
    const std::u8string text = path.u8string();
    return {text.begin(), text.end()};
}

// Polls the run's audio block counter; false when the guard expires first.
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

// The params of the upload's final schedule.applied; nullopt when the guard expires first.
std::optional<json> waitForFinalApplied(const HostSessionFixture& fixture, std::int64_t uploadId)
{
    const auto end = std::chrono::steady_clock::now() + 30s;
    for (;;) {
        for (const json& n : fixture.notifications("schedule.applied")) {
            const json& p = n.contains("method") && n.contains("params") ? n.at("params") : n;
            if (p.value("uploadId", std::int64_t{-1}) == uploadId && p.value("final", false))
                return p;
        }
        if (std::chrono::steady_clock::now() > end)
            return std::nullopt;
        std::this_thread::sleep_for(10ms);
    }
}

// What one unpaced run delivered.
struct Delivery {
    std::vector<FixtureReceivedPoint> points; // processCall counted from the run's first block
    std::vector<AudioLogRecord> records;      // apply_controller, in log order
    std::vector<std::string> lines;           // the same, as lines of the --log file
    std::int64_t uploadId = -1;
    json applied; // the final schedule.applied
    json panic;   // transport.panic's reply, when asked for
};

// Loads the fixture, uploads `sent`, runs past its last sample, sends a panic when asked to and stops. `sent` is in
// (sample, upload) order.
Delivery deliver(HostSessionFixture& fx, std::int64_t sampleRate, std::int64_t blockSize, const std::vector<Sent>& sent,
                 bool panicBeforeStop = false)
{
    fx.loadFixture();
    fx.call("process.configure", json{{"sampleRate", sampleRate}, {"blockSize", blockSize}, {"pacing", "unpaced"}});

    json entries = json::array();
    for (const Sent& s : sent)
        entries.push_back(entryOf(s));
    const json accepted = fx.call("schedule.upload", json{{"baseSample", 0}, {"entries", std::move(entries)}});
    CHECK(accepted.value("accepted", std::size_t{0}) == sent.size());

    FixtureProcessor* processor = fx.fixtureProcessor();
    REQUIRE(processor != nullptr);
    const std::uint64_t callsBeforeRun = FixtureTestAccess::processCalls(*processor);
    fx.call("process.start", json{{"wavPath", utf8(fx.path("controllers.wav"))}});
    REQUIRE(waitForBlock(fx, static_cast<std::uint64_t>(sent.back().sample / blockSize) + 4, 60s));
    Delivery out;
    if (panicBeforeStop)
        out.panic = fx.call("transport.panic");
    fx.call("process.stop", json::object(), 60s);

    out.uploadId = accepted.value("uploadId", std::int64_t{-1});
    const std::optional<json> applied = waitForFinalApplied(fx, out.uploadId);
    out.applied = requireValue(applied);
    out.points = receivedPoints(*processor);
    for (FixtureReceivedPoint& point : out.points) {
        REQUIRE(point.processCall >= callsBeforeRun);
        point.processCall -= callsBeforeRun;
    }
    for (const AudioLogRecord& r : HostTestAccess::deliveryRecords(fx.app())) {
        if (r.kind == Krate::DemoHost::kAudioLogApplyController)
            out.records.push_back(r);
    }
    out.lines = fx.hostLogEvents("apply_controller");
    return out;
}

// FR-007: the upload's counters, then one log record and one line per entry with every field.
void checkLogAndCounters(const Delivery& delivery, const std::vector<Sent>& sent, std::int64_t blockSize)
{
    CHECK(delivery.applied.value("applied", std::size_t{0}) == sent.size());
    CHECK(delivery.applied.value("dropped", std::int64_t{-1}) == 0);
    CHECK(delivery.applied.value("mismatches", std::int64_t{-1}) == 0);
    REQUIRE(delivery.records.size() == sent.size());
    REQUIRE(delivery.lines.size() == sent.size());
    for (std::size_t i = 0; i < sent.size(); ++i) {
        const Sent& s = sent[i];
        INFO("entry " << i << ": " << s.target.kindName << " number " << s.number << " at " << s.sample);
        const AudioLogRecord& r = delivery.records[i];
        CHECK(r.a == s.sample);
        CHECK(r.b == s.sample);
        CHECK(r.block == s.sample / blockSize);
        CHECK(r.offset == s.sample % blockSize);
        CHECK(r.id == s.target.id);
        CHECK(std::cmp_equal(r.uploadId, delivery.uploadId));
        CHECK(r.transition == packControllerLog(ControllerLogFields{.kind = s.target.kind,
                                                                    .controller = s.target.controller,
                                                                    .channel = s.target.channel,
                                                                    .number = s.number}));
        checkValue(r.v, s.target, s.number);

        json expected{{"run", r.run},
                      {"block", s.sample / blockSize},
                      {"uploadId", delivery.uploadId},
                      {"kind", std::string(s.target.kindName)},
                      {"channel", s.target.channel},
                      {"number", s.number},
                      {"id", s.target.id},
                      {"value", r.v},
                      {"scheduled", s.sample},
                      {"applied", s.sample},
                      {"offset", s.sample % blockSize}};
        if (s.target.kind == ControllerLogKind::ControlChange)
            expected["controller"] = s.target.controller;
        const json line = json::parse(delivery.lines[i]);
        CHECK(line.at("thread") == "audio");
        CHECK(line.at("fields") == expected);
    }
}

// Every target at the first, the middle and the last sample of blocks 2 to 4, then a stream of 20 values on
// each of the two targets that are not automatable, from block 6. The numbers of each target hold 0, its default and its
// largest number. Each controller ends at its default, so the end of the run has nothing to return and the received
// points are exactly the entries.
std::vector<Sent> everyKind(std::int64_t blockSize)
{
    constexpr std::array<std::array<std::int32_t, 9>, kTargets.size()> kNumbers{{
        {0, 8192, 16383, 1, 5000, 12288, 8191, 8193, 8192}, // pitch bend
        {127, 0, 64, 1, 126, 65, 63, 100, 0},               // CC 1
        {127, 0, 127, 63, 64, 0, 1, 127, 0},                // CC 64
        {0, 127, 64, 1, 126, 65, 63, 100, 127},             // CC 7, default 1.0
        {127, 0, 64, 1, 126, 65, 63, 100, 0},               // channel pressure
        {7, 0, 1, 2, 3, 4, 5, 6, 0},                        // programs 0 to 7
    }};
    const std::array<std::int64_t, 3> offsets{0, blockSize / 2, blockSize - 1};
    std::vector<Sent> sent;
    for (std::size_t t = 0; t < kTargets.size(); ++t) {
        for (std::size_t i = 0; i < kNumbers[t].size(); ++i) {
            const auto block = static_cast<std::int64_t>(2 + i / offsets.size());
            sent.push_back(Sent{.target = kTargets[t], .sample = block * blockSize + offsets[i % offsets.size()],
                                .number = kNumbers[t][i]});
        }
    }
    for (std::int32_t i = 0; i < 20; ++i) {
        const std::int64_t sample = 6 * blockSize + 3 + std::int64_t{7} * i;
        const std::int32_t number = (i + 1) * 6 % 120; // 6, 12, ... 114, 0
        sent.push_back(Sent{.target = kModWheel, .sample = sample, .number = number});
        sent.push_back(Sent{.target = kPressure, .sample = sample, .number = number});
    }
    std::stable_sort(sent.begin(), sent.end(), [](const Sent& l, const Sent& r) { return l.sample < r.sample; });
    return sent;
}

// One record written through a HostLog of its own: the first line of its file.
json lineOf(const std::filesystem::path& file, const AudioLogRecord& record)
{
    HostLog log;
    REQUIRE(log.open(file));
    REQUIRE(log.pushAudio(record));
    CHECK(log.drainAudio().empty());
    log.close();
    std::ifstream in(file, std::ios::binary);
    std::string text;
    REQUIRE(std::getline(in, text).good());
    return json::parse(text);
}

} // namespace

// SC-001, FR-005 to FR-007.
TEST_CASE("KrateDemoHost_DeliversControllers", "[krate-demo][host][midi]")
{
    // The two JSON lines of plan §3.5, with the run, the block and the upload of every audio record.
    SECTION("the log line's members")
    {
        const HostSessionFixture fx("KrateDemoHost_DeliversControllers-fields");
        const std::filesystem::path file = fx.path("fields.log");
        AudioLogRecord record{};
        record.tNs = 123;
        record.kind = Krate::DemoHost::kAudioLogApplyController;
        record.run = 1;
        record.block = 187;
        record.a = 48000;
        record.b = 48001; // never apart in a run: here to tell the two members apart
        record.v = 1.0;
        record.id = 6;
        record.offset = 128;
        record.uploadId = 3;
        for (const Target& target : kTargets) {
            INFO(target.kindName);
            record.transition = packControllerLog(
                ControllerLogFields{.kind = target.kind, .controller = target.controller, .channel = 9, .number = 5});
            json expected{{"run", 1},      {"block", 187},       {"uploadId", 3},
                          {"channel", 9},  {"number", 5},        {"id", 6},
                          {"value", 1.0},  {"kind", std::string(target.kindName)},
                          {"offset", 128}, {"scheduled", 48000}, {"applied", 48001}};
            if (target.kind == ControllerLogKind::ControlChange)
                expected["controller"] = target.controller;
            const json line = lineOf(file, record);
            CHECK(line.at("event") == "apply_controller");
            CHECK(line.at("thread") == "audio");
            CHECK(line.at("tNs") == "123");
            CHECK(line.at("fields") == expected);
        }

        record.kind = Krate::DemoHost::kAudioLogReturnController;
        record.a = 96000;
        record.b = 96000;
        record.v = 0.5;
        record.offset = 0;
        record.uploadId = 0;
        record.transition = 0;
        const json line = lineOf(file, record);
        CHECK(line.at("event") == "return_controller");
        CHECK(line.at("fields") ==
              json{{"run", 1}, {"block", 187}, {"uploadId", 0}, {"id", 6}, {"value", 0.5}, {"sample", 96000}});
    }

    SECTION("every kind at every block size and rate")
    {
        for (const std::int64_t blockSize : {32, 256, 480, 4096}) {
            for (const std::int64_t sampleRate : {44100, 48000, 96000}) {
                INFO("block size " << blockSize << ", sample rate " << sampleRate);
                const std::vector<Sent> sent = everyKind(blockSize);
                HostSessionFixture fx("KrateDemoHost_DeliversControllers-" + std::to_string(blockSize) + "-" +
                                      std::to_string(sampleRate));
                const Delivery delivery = deliver(fx, sampleRate, blockSize, sent);

                // Exactly one point per entry, and no other point.
                CHECK(delivery.points.size() == sent.size());
                for (const Target& target : kTargets) {
                    std::vector<Sent> expected;
                    std::copy_if(sent.begin(), sent.end(), std::back_inserter(expected),
                                 [&target](const Sent& s) { return s.target.id == target.id; });
                    std::vector<FixtureReceivedPoint> received;
                    std::copy_if(delivery.points.begin(), delivery.points.end(), std::back_inserter(received),
                                 [&target](const FixtureReceivedPoint& p) { return p.id == target.id; });
                    INFO("ParamID " << target.id);
                    REQUIRE(received.size() == expected.size());
                    for (std::size_t i = 0; i < expected.size(); ++i) {
                        INFO("point " << i << ", number " << expected[i].number);
                        const std::int64_t sample =
                            static_cast<std::int64_t>(received[i].processCall) * blockSize + received[i].offset;
                        CHECK(sample - expected[i].sample == 0);
                        CHECK(received[i].offset == expected[i].sample % blockSize);
                        checkValue(received[i].value, target, expected[i].number);
                    }
                }
                checkLogAndCounters(delivery, sent, blockSize);
            }
        }
    }

    // FR-006: two channels of one parameter at one sample keep their upload order, so the last one decides whether a
    // panic finds the parameter away from its default (FR-009, FR-010).
    SECTION("one sample, one target")
    {
        constexpr std::int64_t kBlockSize = 256;
        static constexpr std::int64_t kBlock = 5; // static: the lambda below reads it without a capture
        constexpr std::int64_t kSample = kBlock * kBlockSize + 77;
        Target otherChannel = kPitchBend;
        otherChannel.channel = 1;
        const Sent away{.target = kPitchBend, .sample = kSample, .number = 12288};
        const Sent centre{.target = otherChannel, .sample = kSample, .number = 8192};
        for (const bool awayLast : {false, true}) {
            const std::string order = awayLast ? "away-last" : "centre-last";
            INFO(order);
            const std::vector<Sent> sent = awayLast ? std::vector<Sent>{centre, away} : std::vector<Sent>{away, centre};
            HostSessionFixture fx("KrateDemoHost_DeliversControllers-" + order);
            const Delivery delivery = deliver(fx, 48000, kBlockSize, sent, true);

            // The points up to the entries' block; what the panic returns comes in a later one.
            std::vector<FixtureReceivedPoint> received;
            std::vector<FixtureReceivedPoint> later;
            std::partition_copy(
                delivery.points.begin(), delivery.points.end(), std::back_inserter(received), std::back_inserter(later),
                [](const FixtureReceivedPoint& p) { return std::cmp_less_equal(p.processCall, kBlock); });
            REQUIRE(received.size() == 2u);
            for (std::size_t i = 0; i < received.size(); ++i) {
                INFO("point " << i);
                CHECK(received[i].id == kPitchBend.id);
                CHECK(std::cmp_equal(received[i].processCall, kBlock));
                CHECK(received[i].offset == 77);
                checkValue(received[i].value, sent[i].target, sent[i].number);
            }
            checkLogAndCounters(delivery, sent, kBlockSize);

            const std::size_t returns = awayLast ? 1 : 0;
            REQUIRE(delivery.panic.contains("returnedControllers"));
            REQUIRE(delivery.panic.at("returnedControllers").size() == returns);
            REQUIRE(later.size() == returns);
            for (std::size_t i = 0; i < returns; ++i) {
                const json& returned = delivery.panic.at("returnedControllers").at(i);
                CHECK(returned.at("id").get<std::uint32_t>() == kPitchBend.id);
                CHECK(returned.at("value").get<double>() == kPitchBend.defaultValue);
                CHECK(later[i].id == kPitchBend.id);
                CHECK(later[i].offset == 0);
                CHECK(later[i].value == kPitchBend.defaultValue);
            }
        }
    }
}
