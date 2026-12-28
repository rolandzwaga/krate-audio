// Krate Demo host tests: the upload checks of controllers and programs (specs/krate-demo-phase25 SC-004, plan §3.3 and
// §7.1; FR-005, FR-006, the index half of FR-020). The fixture maps CC 1, 64 and 7 (to Gain), pitch bend, channel
// pressure and 8 programs on channels 0 to 14 (plan §3.15); it is loaded from the build tree by explicit path. What a
// refused upload left behind is read from what the fixture's process() received (FixtureTestAccess::received).

#include "host_test_support.h"

#include "fixture_test_support.h"

#include "capacity_ledger.h"
#include "errors.h"
#include "midi_mapping.h"
#include "plugin_session.h"
#include "schedule.h"

#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstmidicontrollers.h"
#include "fixture_test_optional.h"

#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <iterator>
#include <memory>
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
using Krate::DemoHost::CapacityLedger;
using Krate::DemoHost::DumpSnapshot;
using Krate::DemoHost::HostErrorName;
using Krate::DemoHost::ScheduleEntry;
using Krate::DemoHost::UploadContext;
using Krate::DemoHost::Test::HostReply;
using Krate::DemoHost::Test::HostSessionFixture;
using nlohmann::json;
using namespace std::chrono_literals;

constexpr std::int64_t kBlockSize = 256;
constexpr Steinberg::Vst::ParamID kGain = 0; // kGainId (fixture_ids.h)

std::string utf8(const std::filesystem::path& path)
{
    const std::u8string text = path.u8string();
    return {text.begin(), text.end()};
}

json gainEntry(std::int64_t sample, double value)
{
    return json{{"sample", sample}, {"kind", "param"}, {"id", kGain}, {"value", value}, {"transition", 0}};
}

json controlChange(std::int64_t sample, int controller, int value, int channel = 0)
{
    return json{{"sample", sample}, {"kind", "controlChange"}, {"channel", channel}, {"controller", controller},
                {"value", value}};
}

// A pitchBend or a channelPressure entry.
json valueEntry(std::string_view kind, int value, int channel = 0)
{
    return json{{"sample", 0}, {"kind", std::string(kind)}, {"channel", channel}, {"value", value}};
}

json programChange(int program, int channel = 0)
{
    return json{{"sample", 0}, {"kind", "programChange"}, {"channel", channel}, {"program", program}};
}

json upload(std::int64_t baseSample, json entries)
{
    return json{{"baseSample", baseSample}, {"entries", std::move(entries)}};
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

// One refused entry: its error, the member the path names, and the members of `data` beside name and path.
struct Refusal {
    std::string what;
    json entry;
    std::string name;
    std::int64_t code;
    std::string member;
    json extras = json::object();
};

Refusal outOfRange(std::string what, json entry, std::string member, json extras = json::object())
{
    return {.what = std::move(what), .entry = std::move(entry), .name = "value_out_of_range", .code = -32008,
            .member = std::move(member), .extras = std::move(extras)};
}

Refusal notMapped(std::string what, json entry)
{
    json extras{{"kind", entry.at("kind")}, {"channel", entry.at("channel")}};
    if (entry.contains("controller"))
        extras["controller"] = entry.at("controller");
    return {.what = std::move(what), .entry = std::move(entry), .name = "controller_not_mapped", .code = -32023,
            .member = "kind", .extras = std::move(extras)};
}

// SC-004's table on the fixture.
std::vector<Refusal> refusals()
{
    return {
        outOfRange("controller 128", controlChange(0, 128, 64), "controller"),
        outOfRange("controller -1", controlChange(0, -1, 64), "controller"),
        outOfRange("controlChange value -1", controlChange(0, 1, -1), "value"),
        outOfRange("controlChange value 128", controlChange(0, 1, 128), "value"),
        outOfRange("controlChange channel 16", controlChange(0, 1, 64, 16), "channel"),
        outOfRange("controlChange channel -1", controlChange(0, 1, 64, -1), "channel"),
        outOfRange("pitchBend value -1", valueEntry("pitchBend", -1), "value"),
        outOfRange("pitchBend value 16384", valueEntry("pitchBend", 16384), "value"),
        outOfRange("pitchBend channel 16", valueEntry("pitchBend", 8192, 16), "channel"),
        outOfRange("channelPressure value -1", valueEntry("channelPressure", -1), "value"),
        outOfRange("channelPressure value 128", valueEntry("channelPressure", 128), "value"),
        outOfRange("channelPressure channel 16", valueEntry("channelPressure", 64, 16), "channel"),
        outOfRange("program -1", programChange(-1), "program"),
        outOfRange("programChange channel 16", programChange(0, 16), "channel"),
        outOfRange("program 8 of 8", programChange(8), "program", json{{"min", 0}, {"max", 7}}),
        notMapped("controller 2", controlChange(0, 2, 64)),
        notMapped("controlChange on channel 15", controlChange(0, 1, 64, 15)),
        notMapped("pitchBend on channel 15", valueEntry("pitchBend", 8192, 15)),
        notMapped("channelPressure on channel 15", valueEntry("channelPressure", 64, 15)),
        notMapped("programChange on channel 15", programChange(0, 15)),
    };
}

// Parameters of an in-process snapshot, in dump order: every one is writable with a step count of 7 and a default of 0.
std::shared_ptr<DumpSnapshot> snapshotOf(const std::vector<Steinberg::Vst::ParamID>& ids)
{
    auto dump = std::make_shared<DumpSnapshot>();
    for (const Steinberg::Vst::ParamID id : ids) {
        dump->indexOf[id] = static_cast<std::int32_t>(dump->ids.size());
        dump->ids.push_back(id);
        dump->flags.push_back(Steinberg::Vst::ParameterInfo::kCanAutomate);
        dump->defaults.push_back(0.0);
        dump->stepCounts.push_back(7);
        dump->units.push_back(0);
    }
    dump->hasEventBus = true;
    return dump;
}

} // namespace

// SC-004, FR-005, FR-006.
TEST_CASE("KrateDemoHost_RefusesUnmappedControllers", "[krate-demo][host][midi]")
{
    SECTION("the table and the point limit, on the fixture")
    {
        HostSessionFixture fx("KrateDemoHost_RefusesUnmappedControllers");
        fx.loadFixture();
        fx.call("process.configure", json{{"sampleRate", 48000}, {"blockSize", kBlockSize}, {"pacing", "realtime"},
                                          {"maxPointsPerBlock", 32}});
        FixtureProcessor* processor = fx.fixtureProcessor();
        REQUIRE(processor != nullptr);
        const auto& received = FixtureTestAccess::received(*processor);

        // Gain points inside one block (block 4, samples 1024 to 1272), alternately from param and controlChange 7.
        json points = json::array();
        for (std::int64_t i = 0; i < 32; ++i) {
            const std::int64_t sample = 4 * kBlockSize + i * 8;
            points.push_back(i % 2 == 0 ? gainEntry(sample, 0.5) : controlChange(sample, 7, 64));
        }
        json points31 = points;
        points31.erase(points31.size() - 1);

        // 32 of them are refused whole at the 32nd, a controlChange, with the limit of one parameter's points.
        const HostReply over = fx.request("schedule.upload", upload(0, points));
        const auto& overError = requireValue(over.error);
        CHECK(overError.value("code", std::int64_t{0}) == -32014);
        CHECK(overError.at("data") ==
              json{{"name", "block_capacity_exceeded"}, {"path", "/params/entries/31"}, {"index", 31}, {"limit", 31}});

        // The run delivers nothing of that upload.
        fx.call("process.start", json{{"wavPath", utf8(fx.path("refused.wav"))}});
        REQUIRE(waitForBlock(fx, 8, 30s));
        CHECK(received.pointCount.load(std::memory_order_acquire) == 0u);

        // Every row, uploaded into the run a few blocks ahead, behind a Gain entry that is valid by itself: refused at
        // the second entry, and the Gain entry never arrives.
        for (const Refusal& row : refusals()) {
            INFO(row.what);
            const std::uint64_t target = fx.audioBlock() + 8;
            const HostReply reply =
                fx.request("schedule.upload", upload(static_cast<std::int64_t>(target) * kBlockSize,
                                                     json::array({gainEntry(0, 0.25), row.entry})));
            const auto& error = requireValue(reply.error);
            CHECK(error.value("code", std::int64_t{0}) == row.code);
            json data = row.extras;
            data["name"] = row.name;
            data["path"] = "/params/entries/1/" + row.member;
            CHECK(error.at("data") == data);
            REQUIRE(waitForBlock(fx, target + 2, 30s));
            CHECK(received.pointCount.load(std::memory_order_acquire) == 0u);
            CHECK(received.eventCount.load(std::memory_order_acquire) == 0u);
        }
        fx.call("process.stop", json::object(), 60s);

        // 31 of the mixed Gain points fit, and the same record shows them: it was empty because nothing was applied.
        CHECK(fx.call("schedule.upload", upload(0, points31)).value("accepted", std::int64_t{-1}) == 31);
        fx.call("process.start", json{{"wavPath", utf8(fx.path("accepted.wav"))}});
        REQUIRE(waitForBlock(fx, 8, 30s));
        const json stopped = fx.call("process.stop", json::object(), 60s);
        const std::size_t count =
            std::min<std::size_t>(received.pointCount.load(std::memory_order_acquire), received.points.size());
        std::vector<FixtureReceivedPoint> gainPoints;
        std::copy_if(received.points.begin(), received.points.begin() + static_cast<std::ptrdiff_t>(count),
                     std::back_inserter(gainPoints), [](const auto& point) { return point.id == kGain; });
        REQUIRE(gainPoints.size() == 32u);
        const std::uint64_t uploadCall = gainPoints.front().processCall;
        CHECK(std::count_if(gainPoints.begin(), gainPoints.end(),
                            [&](const auto& point) { return point.processCall == uploadCall; }) == 31);

        // The other one is not of the upload: controlChange 7 left Gain away from its default 1, so the stop returns it
        // (FR-010).
        CHECK(gainPoints.back().processCall > uploadCall);
        CHECK(gainPoints.back().offset == 0);
        CHECK(gainPoints.back().value == 1.0);
        CHECK(stopped.at("returnedControllers") == json::array({json{{"id", kGain}, {"value", 1.0}}}));
    }

    // FR-020: `dump` decides what is accepted, `runDump` gives the index the run's tables use.
    SECTION("the indices of a run")
    {
        constexpr Steinberg::Vst::ParamID kPlain = 10;
        constexpr Steinberg::Vst::ParamID kWheel = 11;
        constexpr Steinberg::Vst::ParamID kProgram = 12;
        constexpr Steinberg::Vst::ParamID kNew = 13;
        const auto newest = snapshotOf({kNew, kProgram, kWheel, kPlain});
        newest->midi.controllerIndex[0][2] = 0;                          // CC 2 moves the new parameter
        newest->midi.controllerIndex[0][1] = 2;                          // CC 1 moves the wheel
        newest->midi.controllerIndex[0][Steinberg::Vst::kPitchBend] = 2; // so does the bend
        newest->midi.programIndex[0] = 1;
        newest->midi.programIndex[1] = 0; // channel 1: the new parameter selects the program

        UploadContext context;
        context.dump = newest;

        const json accepted = json::array({
            json{{"sample", 0}, {"kind", "param"}, {"id", kPlain}, {"value", 0.5}, {"transition", 0}},
            json{{"sample", 1}, {"kind", "param"}, {"id", kNew}, {"value", 0.5}, {"transition", 1}},
            json{{"sample", 2}, {"kind", "controlChange"}, {"controller", 1}, {"value", 127}}, // no channel: 0
            json{{"sample", 3}, {"kind", "pitchBend"}, {"value", 16383}},
            json{{"sample", 4}, {"kind", "programChange"}, {"program", 7}},
        });
        const std::vector<Steinberg::Vst::ParamID> ids{kPlain, kNew, kWheel, kWheel, kProgram};
        const auto checkEntries = [&](const std::vector<std::int32_t>& indices) {
            CapacityLedger ledger;
            auto outcome = Krate::DemoHost::validateUpload(upload(0, accepted), context, ledger);
            REQUIRE(outcome.ok());
            const auto batch = outcome.take();
            REQUIRE(batch->entries.size() == ids.size());
            for (std::size_t i = 0; i < ids.size(); ++i) {
                INFO("entry " << i);
                CHECK(batch->entries[i].id == ids[i]);
                CHECK(batch->entries[i].dumpIndex == indices[i]);
            }
            const ScheduleEntry& wheel = batch->entries[2];
            CHECK(wheel.kind == ScheduleEntry::Kind::ControlChange);
            CHECK(wheel.controller == 1);
            CHECK(wheel.number == 127);
            CHECK(wheel.channel == 0);
            CHECK(wheel.value == 1.0);
            CHECK(wheel.restValue == 0.0);
            CHECK(batch->entries[3].kind == ScheduleEntry::Kind::PitchBend);
            CHECK(batch->entries[3].controller == -1);
            CHECK(batch->entries[3].number == 16383);
            CHECK(batch->entries[4].kind == ScheduleEntry::Kind::ProgramChange);
            CHECK(batch->entries[4].number == 7);
            CHECK(batch->entries[4].value == 1.0);
        };

        // No run: the newest dump's indices.
        checkEntries({3, 0, 2, 2, 1});

        // A run that started with a shorter list in another order: its indices, -1 for the parameter it does not know.
        context.runDump = snapshotOf({kPlain, kWheel, kProgram});
        checkEntries({0, -1, 1, 1, 2});

        // A controller or a program of the new parameter is refused with the advice to start again.
        for (const json& entry : {json{{"sample", 0}, {"kind", "controlChange"}, {"controller", 2}, {"value", 1}},
                                  json{{"sample", 0}, {"kind", "programChange"}, {"channel", 1}, {"program", 1}}}) {
            INFO(entry.dump());
            CapacityLedger ledger;
            const auto refused = Krate::DemoHost::validateUpload(upload(0, json::array({entry})), context, ledger);
            const auto& error = requireValue(refused.error);
            CHECK(error.name == HostErrorName::ControllerNotMapped);
            CHECK(error.path == "/params/entries/0/kind");
            CHECK(error.message.find("new since this run started; stop the run and start it again") !=
                  std::string::npos);
        }
    }
}
