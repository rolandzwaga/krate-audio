// Krate Demo host tests: MIDI delivery (specs/krate-demo-phase5 tasks.md T028; plan §7.1 rows SC-008, SC-011, §3.13;
// spec FR-050 to FR-054, DS10). The note, chord and sequence uploads are read from the checked-in oracle
// data/midi-expected.json (read only; tests/unit/host-midi.test.ts compares expandMidi(forms) with the same entries).
// Every delivery is read from the host's delivery log (HostTestAccess::deliveryRecords) and from what the fixture's
// process() received (FixtureTestAccess::received, DS5). The fixture is loaded from the build tree by explicit path.
// Red until G6: the scaffold fixture answers no request.

#include "host_test_support.h"

#include "fixture_test_support.h"

#include "host_log.h"

#include "pluginterfaces/vst/ivstevents.h"
#include "fixture_test_optional.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

using Krate::DemoFixture::Test::requireValue;

namespace {

using Krate::DemoFixture::FixtureProcessor;
using Krate::DemoFixture::FixtureReceivedEvent;
using Krate::DemoFixture::FixtureTestAccess;
using Krate::DemoHost::AudioLogRecord;
using Krate::DemoHost::HostTestAccess;
using Krate::DemoHost::Test::HostReply;
using Krate::DemoHost::Test::HostSessionFixture;
using Krate::DemoHost::Test::TestDoubleHandle;
using Krate::DemoHost::Test::TestDoubleOptions;
using nlohmann::json;
using namespace std::chrono_literals;

constexpr std::int64_t kBlockSize = 256;
constexpr std::uint16_t kNoteOnType = Steinberg::Vst::Event::kNoteOnEvent;   // ivstevents.h:161
constexpr std::uint16_t kNoteOffType = Steinberg::Vst::Event::kNoteOffEvent; // ivstevents.h:162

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

// data.name of a wire error object (plan §3.3), empty when absent.
std::string errorName(const HostReply& reply)
{
    if (!reply.error.has_value() || !reply.error->contains("data") || !reply.error->at("data").is_object())
        return {};
    return reply.error->at("data").value("name", std::string{});
}

std::int64_t errorCode(const HostReply& reply)
{
    if (!reply.error.has_value())
        return 0;
    return reply.error->value("code", std::int64_t{0});
}

std::string errorPath(const HostReply& reply)
{
    if (!reply.error.has_value() || !reply.error->contains("data") || !reply.error->at("data").is_object())
        return {};
    return reply.error->at("data").value("path", std::string{});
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

// The params of the first `method` notification `predicate` accepts; nullopt when the guard expires first.
std::optional<json> waitForNotification(const HostSessionFixture& fixture, std::string_view method,
                                        const std::function<bool(const json&)>& predicate, std::chrono::seconds guard)
{
    const auto end = std::chrono::steady_clock::now() + guard;
    for (;;) {
        for (const json& n : fixture.notifications(method)) {
            if (predicate(paramsOf(n)))
                return paramsOf(n);
        }
        if (std::chrono::steady_clock::now() > end)
            return std::nullopt;
        std::this_thread::sleep_for(10ms);
    }
}

std::optional<json> waitForFinalApplied(const HostSessionFixture& fixture, std::int64_t uploadId)
{
    return waitForNotification(
        fixture, "schedule.applied",
        [uploadId](const json& p) {
            return p.value("uploadId", std::int64_t{-1}) == uploadId && p.value("final", false);
        },
        30s);
}

json readMidiExpected()
{
    const std::filesystem::path file =
        std::filesystem::path(KRATE_DEMO_REPO_ROOT) / "apps" / "krate-demo" / "host" / "tests" / "data" /
        "midi-expected.json";
    std::ifstream in(file, std::ios::binary);
    REQUIRE(in.good());
    return json::parse(in);
}

json configure48k(std::string_view pacing)
{
    return json{{"sampleRate", 48000}, {"blockSize", kBlockSize}, {"pacing", std::string(pacing)}};
}

json noteEntry(std::int64_t sample, std::string_view kind, int channel, int note, std::optional<int> velocity)
{
    json entry{{"sample", sample}, {"kind", std::string(kind)}, {"channel", channel}, {"note", note}};
    if (velocity.has_value())
        entry["velocity"] = *velocity;
    return entry;
}

json upload(std::int64_t baseSample, json entries)
{
    return json{{"baseSample", baseSample}, {"entries", std::move(entries)}};
}

bool isNoteRecord(const AudioLogRecord& r)
{
    return r.kind == Krate::DemoHost::kAudioLogApplyNoteOn || r.kind == Krate::DemoHost::kAudioLogApplyNoteOff;
}

std::vector<AudioLogRecord> recordsOfKind(HostSessionFixture& fixture, std::uint32_t kind)
{
    std::vector<AudioLogRecord> out;
    for (const AudioLogRecord& r : HostTestAccess::deliveryRecords(fixture.app())) {
        if (r.kind == kind)
            out.push_back(r);
    }
    return out;
}

std::vector<FixtureReceivedEvent> receivedEvents(FixtureProcessor& processor)
{
    const auto& record = FixtureTestAccess::received(processor);
    const std::size_t count =
        std::min<std::size_t>(record.eventCount.load(std::memory_order_acquire), record.events.size());
    return {record.events.begin(), record.events.begin() + static_cast<std::ptrdiff_t>(count)};
}

using NoteKey = std::pair<int, int>; // (channel, note)

std::set<NoteKey> noteSet(const json& notes)
{
    std::set<NoteKey> out;
    for (const json& n : notes)
        out.emplace(n.at("channel").get<int>(), n.at("note").get<int>());
    return out;
}

} // namespace

// SC-008, FR-034, FR-050, FR-051, FR-053, DS10.
TEST_CASE("KrateDemoHost_DeliversNotes", "[krate-demo][host][midi]")
{
    // The oracle (tasks.md T028): its own shape first, so a broken file fails here and not as a delivery mismatch.
    const json oracle = readMidiExpected();
    REQUIRE(oracle.at("schemaVersion") == 1);
    REQUIRE(oracle.at("sampleRate") == 48000);
    const json& entries = oracle.at("entries");
    REQUIRE(entries.is_array());
    REQUIRE(entries.size() == 34u); // note (2) + chord (6) + the P1-07-shaped sequence (26)
    for (std::size_t i = 1; i < entries.size(); ++i)
        REQUIRE(asSample(entries[i - 1].at("sample")) <= asSample(entries[i].at("sample")));
    const std::int64_t lastSample = asSample(entries.back().at("sample"));
    // The sequence (entries 8..33) spans at least 7000 blocks of 256 (P1-07 shape, plan §7.1 SC-008).
    REQUIRE(lastSample - asSample(entries[8].at("sample")) >= 7000 * kBlockSize);

    HostSessionFixture fx("KrateDemoHost_DeliversNotes");
    fx.loadFixture();
    fx.call("process.configure", configure48k("unpaced"));

    // FR-005 of specs/krate-demo-phase25: a controller number out of range and an unmapped channel are refused by name
    // (the full table: midi_upload_test.cpp); DS10: a noteOn of velocity 0 is refused.
    {
        const HostReply cc = fx.request(
            "schedule.upload",
            upload(0, json::array({json{{"sample", 100}, {"kind", "controlChange"}, {"channel", 0}, {"controller", 1},
                                        {"value", 128}}})));
        REQUIRE(cc.error.has_value());
        CHECK(errorCode(cc) == -32008);
        CHECK(errorName(cc) == "value_out_of_range");
        CHECK(errorPath(cc) == "/params/entries/0/value");

        const HostReply bend = fx.request(
            "schedule.upload",
            upload(0, json::array({json{{"sample", 100}, {"kind", "pitchBend"}, {"channel", 15}, {"value", 8192}}})));
        REQUIRE(bend.error.has_value());
        CHECK(errorCode(bend) == -32023);
        CHECK(errorName(bend) == "controller_not_mapped");
        CHECK(errorPath(bend) == "/params/entries/0/kind");

        const HostReply silent =
            fx.request("schedule.upload", upload(0, json::array({noteEntry(100, "noteOn", 0, 60, 0)})));
        REQUIRE(silent.error.has_value());
        CHECK(errorCode(silent) == -32008);
        CHECK(errorName(silent) == "value_out_of_range");
    }

    // The oracle's entries, as they are (base sample 0, the run starts at transport sample 0).
    const json first = fx.call("schedule.upload", upload(0, entries));
    CHECK(first.value("accepted", std::int64_t{-1}) == 34);
    const std::int64_t firstId = first.value("uploadId", std::int64_t{-1});

    // FR-053 on channel 3: a repeated noteOn (the host inserts a noteOff at the same offset first), then a noteOff of
    // a note that is not sounding (delivered, logged note_unmatched). 3000 / 3500 / 4000 / 4500 = blocks 11 / 13 / 15
    // / 17 at offsets 184 / 172 / 160 / 148.
    const json second = fx.call("schedule.upload",
                                upload(0, json::array({noteEntry(3000, "noteOn", 3, 72, 100),
                                                       noteEntry(3500, "noteOn", 3, 72, 110),
                                                       noteEntry(4000, "noteOff", 3, 72, std::nullopt),
                                                       noteEntry(4500, "noteOff", 3, 90, std::nullopt)})));
    CHECK(second.value("accepted", std::int64_t{-1}) == 4);
    const std::int64_t secondId = second.value("uploadId", std::int64_t{-1});

    fx.call("process.start", json{{"wavPath", utf8(fx.path("notes.wav"))}});
    REQUIRE(waitForBlock(fx, static_cast<std::uint64_t>(lastSample / kBlockSize) + 4, 120s));
    fx.call("process.stop", json::object(), 60s);

    const std::optional<json> applied = waitForFinalApplied(fx, firstId);
    const auto& appliedValue = requireValue(applied);
    CHECK(appliedValue.value("applied", std::int64_t{-1}) == 34);
    CHECK(appliedValue.value("dropped", std::int64_t{-1}) == 0);
    CHECK(appliedValue.value("mismatches", std::int64_t{-1}) == 0);

    // The delivery log: every oracle entry in the block FR-034 gives, at offset sample - blockStart.
    std::vector<AudioLogRecord> delivered;
    for (const AudioLogRecord& r : HostTestAccess::deliveryRecords(fx.app())) {
        if (isNoteRecord(r) && std::cmp_equal(r.uploadId, firstId))
            delivered.push_back(r);
    }
    REQUIRE(delivered.size() == entries.size());
    for (std::size_t i = 0; i < entries.size(); ++i) {
        INFO("oracle entry " << i);
        const json& e = entries[i];
        const std::int64_t sample = asSample(e.at("sample"));
        const bool on = e.at("kind") == "noteOn";
        const double velocity = e.value("velocity", 0) / 127.0; // DS10: velocity / 127, noteOff default 0
        const AudioLogRecord& r = delivered[i];
        CHECK(r.kind == (on ? Krate::DemoHost::kAudioLogApplyNoteOn : Krate::DemoHost::kAudioLogApplyNoteOff));
        CHECK(r.a == sample);
        CHECK(r.b == sample);
        CHECK(r.block == sample / kBlockSize);
        CHECK(r.offset == sample % kBlockSize);
        CHECK(r.id == e.at("note").get<std::uint32_t>());
        CHECK(r.transition == e.at("channel").get<std::uint32_t>());
        CHECK(r.v == Catch::Approx(velocity).margin(1e-6));
    }

    // What the fixture's process() received (DS5): the same events, same order, same offsets, in the same blocks.
    FixtureProcessor* processor = fx.fixtureProcessor();
    REQUIRE(processor != nullptr);
    const std::vector<FixtureReceivedEvent> received = receivedEvents(*processor);
    std::vector<FixtureReceivedEvent> mainEvents;
    std::vector<FixtureReceivedEvent> channel3;
    for (const FixtureReceivedEvent& ev : received)
        (ev.channel == 3 ? channel3 : mainEvents).push_back(ev);
    REQUIRE(mainEvents.size() == entries.size());
    const std::int64_t callBase =
        static_cast<std::int64_t>(mainEvents[0].processCall) - asSample(entries[0].at("sample")) / kBlockSize;
    for (std::size_t i = 0; i < entries.size(); ++i) {
        INFO("received event " << i);
        const json& e = entries[i];
        const std::int64_t sample = asSample(e.at("sample"));
        const bool on = e.at("kind") == "noteOn";
        const FixtureReceivedEvent& ev = mainEvents[i];
        CHECK(ev.type == (on ? kNoteOnType : kNoteOffType));
        CHECK(ev.channel == e.at("channel").get<int>());
        CHECK(ev.pitch == e.at("note").get<int>());
        CHECK(ev.offset == sample % kBlockSize);
        CHECK(static_cast<std::int64_t>(ev.processCall) - callBase == sample / kBlockSize);
        CHECK(ev.velocity == Catch::Approx(e.value("velocity", 0) / 127.0).margin(1e-6));
    }
    // DS10's edges, read from the record: velocity 1 -> 1/127, velocity 127 -> 1.0, channels 0 and 15.
    CHECK(std::any_of(mainEvents.begin(), mainEvents.end(), [](const FixtureReceivedEvent& ev) {
        return ev.type == kNoteOnType && ev.velocity == Catch::Approx(1.0 / 127.0).margin(1e-6);
    }));
    CHECK(std::any_of(mainEvents.begin(), mainEvents.end(), [](const FixtureReceivedEvent& ev) {
        return ev.type == kNoteOnType && ev.velocity == Catch::Approx(1.0).margin(1e-6);
    }));
    CHECK(std::any_of(mainEvents.begin(), mainEvents.end(),
                      [](const FixtureReceivedEvent& ev) { return ev.channel == 15; }));
    CHECK(std::any_of(mainEvents.begin(), mainEvents.end(),
                      [](const FixtureReceivedEvent& ev) { return ev.channel == 0; }));

    // FR-053, received: on 72 (block 11, 184); inserted off 72 then on 72 (block 13, both at 172); off 72 (block 15,
    // 160); off 90 (block 17, 148), delivered although unmatched.
    REQUIRE(channel3.size() == 5u);
    const std::int64_t call3 = static_cast<std::int64_t>(channel3[0].processCall) - 11;
    const std::array<std::uint16_t, 5> types{kNoteOnType, kNoteOffType, kNoteOnType, kNoteOffType, kNoteOffType};
    const std::array<int, 5> pitches{72, 72, 72, 72, 90};
    const std::array<std::int32_t, 5> offsets{184, 172, 172, 160, 148};
    const std::array<std::int64_t, 5> blocks{11, 13, 13, 15, 17};
    for (std::size_t i = 0; i < 5; ++i) {
        INFO("channel 3 event " << i);
        CHECK(channel3[i].type == types[i]);
        CHECK(channel3[i].pitch == pitches[i]);
        CHECK(channel3[i].offset == offsets[i]);
        CHECK(static_cast<std::int64_t>(channel3[i].processCall) - call3 == blocks[i]);
    }

    // FR-053, delivery log: the inserted noteOff (uploadId 0) at 3500 comes before the repeated noteOn; 90 is logged
    // note_unmatched.
    const std::vector<AudioLogRecord> all = HostTestAccess::deliveryRecords(fx.app());
    std::vector<AudioLogRecord> at3500;
    for (const AudioLogRecord& r : all) {
        if (isNoteRecord(r) && r.transition == 3 && r.b == 3500)
            at3500.push_back(r);
    }
    REQUIRE(at3500.size() == 2u);
    CHECK(at3500[0].kind == Krate::DemoHost::kAudioLogApplyNoteOff);
    CHECK(at3500[0].uploadId == 0);
    CHECK(at3500[0].id == 72);
    CHECK(at3500[0].block == 13);
    CHECK(at3500[0].offset == 172);
    CHECK(at3500[1].kind == Krate::DemoHost::kAudioLogApplyNoteOn);
    CHECK(std::cmp_equal(at3500[1].uploadId, secondId));
    CHECK(at3500[1].offset == 172);
    const std::vector<AudioLogRecord> unmatched = recordsOfKind(fx, Krate::DemoHost::kAudioLogNoteUnmatched);
    REQUIRE(unmatched.size() == 1u);
    CHECK(unmatched[0].id == 90);
    CHECK(unmatched[0].transition == 3);
    CHECK(unmatched[0].b == 4500);
    CHECK(unmatched[0].offset == 148);
}

// SC-008, FR-052: a plugin without an event input bus refuses note entries by name; no event reaches it.
TEST_CASE("KrateDemoHost_RefusesNotesWithoutEventBus", "[krate-demo][host][midi]")
{
    HostSessionFixture fx("KrateDemoHost_RefusesNotesWithoutEventBus");
    TestDoubleOptions options;
    options.eventInput = false;
    TestDoubleHandle& handle = fx.loadDouble(options);
    fx.call("process.configure", configure48k("unpaced"));

    const HostReply on = fx.request("schedule.upload", upload(0, json::array({noteEntry(512, "noteOn", 0, 60, 100)})));
    REQUIRE(on.error.has_value());
    CHECK(errorCode(on) == -32012);
    CHECK(errorName(on) == "no_event_bus");

    const HostReply off =
        fx.request("schedule.upload", upload(0, json::array({noteEntry(512, "noteOff", 0, 60, std::nullopt)})));
    REQUIRE(off.error.has_value());
    CHECK(errorName(off) == "no_event_bus");

    // A mixed upload is refused whole at the note's index: its param entry (ID 10, automatable) is not applied either.
    const HostReply mixed = fx.request(
        "schedule.upload",
        upload(0, json::array({json{{"sample", 256}, {"kind", "param"}, {"id", 10}, {"value", 0.5}, {"transition", 0}},
                               noteEntry(512, "noteOn", 0, 60, 100)})));
    REQUIRE(mixed.error.has_value());
    CHECK(errorName(mixed) == "no_event_bus");
    CHECK(errorPath(mixed).rfind("/params/entries/1", 0) == 0u);

    fx.call("process.start", json{{"wavPath", utf8(fx.path("no-bus.wav"))}});
    REQUIRE(waitForBlock(fx, 8, 30s));
    fx.call("process.stop", json::object(), 60s);

    CHECK(handle.blocks() >= 8u);
    CHECK(handle.events().empty());
    CHECK(handle.points().empty());
    std::size_t noteRecords = 0;
    std::size_t paramRecords = 0;
    for (const AudioLogRecord& r : HostTestAccess::deliveryRecords(fx.app())) {
        noteRecords += isNoteRecord(r) ? 1u : 0u;
        paramRecords += r.kind == Krate::DemoHost::kAudioLogApplyParam ? 1u : 0u;
    }
    CHECK(noteRecords == 0u);
    CHECK(paramRecords == 0u);
}

// SC-011, FR-027, FR-038, FR-054, FR-087: every end of a run releases the held notes, a noteOff per held note in the
// next block at offset 0, and leaves the sounding set empty.
TEST_CASE("KrateDemoHost_ReleasesNotesOnEveryEnd", "[krate-demo][host][midi]")
{
    HostSessionFixture fx("KrateDemoHost_ReleasesNotesOnEveryEnd");
    fx.loadFixture();
    fx.call("process.configure", configure48k("realtime"));

    // Three notes on at sample 600 (block 2, offset 88), and their noteOffs queued 10 s ahead, which no section
    // reaches: they are what schedule.clear drops in the clear-then-stop section.
    constexpr std::int64_t kOnBlock = 600 / kBlockSize;
    const json held = fx.call("schedule.upload",
                              upload(0, json::array({noteEntry(600, "noteOn", 0, 60, 100),
                                                     noteEntry(600, "noteOn", 0, 64, 100),
                                                     noteEntry(600, "noteOn", 0, 67, 100),
                                                     noteEntry(480000, "noteOff", 0, 60, std::nullopt),
                                                     noteEntry(480000, "noteOff", 0, 64, std::nullopt),
                                                     noteEntry(480000, "noteOff", 0, 67, std::nullopt)})));
    CHECK(held.value("accepted", std::int64_t{-1}) == 6);
    const std::set<NoteKey> heldNotes{{0, 60}, {0, 64}, {0, 67}};

    fx.call("process.start", json{{"wavPath", utf8(fx.path("held.wav"))}});
    REQUIRE(waitForBlock(fx, static_cast<std::uint64_t>(kOnBlock) + 4, 30s));
    const auto requestBlock = static_cast<std::int64_t>(fx.audioBlock());

    // The release in the delivery log: one panic record per held note, all in one block after the request, at
    // offset 0, at that block's start sample.
    const auto checkReleaseRecords = [&](std::optional<std::int64_t> latestBlock) {
        // The writer thread drains the audio log every 1 ms (plan §3.10): give the records a moment to arrive.
        std::vector<AudioLogRecord> panic = recordsOfKind(fx, Krate::DemoHost::kAudioLogPanic);
        const auto deadline = std::chrono::steady_clock::now() + 10s;
        while (panic.size() < heldNotes.size() && std::chrono::steady_clock::now() < deadline) {
            std::this_thread::sleep_for(5ms);
            panic = recordsOfKind(fx, Krate::DemoHost::kAudioLogPanic);
        }
        REQUIRE(panic.size() == heldNotes.size());
        std::set<NoteKey> released;
        for (const AudioLogRecord& r : panic) {
            CHECK(r.block == panic[0].block);
            CHECK(r.offset == 0);
            CHECK(r.a == r.block * kBlockSize);
            CHECK(r.b == r.block * kBlockSize);
            released.emplace(static_cast<int>(r.transition), static_cast<int>(r.id));
        }
        CHECK(released == heldNotes);
        CHECK(panic[0].block > kOnBlock);
        CHECK(panic[0].block >= requestBlock);
        if (latestBlock.has_value())
            CHECK(panic[0].block <= *latestBlock);
    };

    // The release as the fixture received it: three noteOffs at offset 0 in one process() call after the noteOns.
    const auto checkReleaseReceived = [&] {
        FixtureProcessor* processor = fx.fixtureProcessor();
        REQUIRE(processor != nullptr);
        const std::vector<FixtureReceivedEvent> received = receivedEvents(*processor);
        std::vector<FixtureReceivedEvent> ons;
        std::vector<FixtureReceivedEvent> offs;
        for (const FixtureReceivedEvent& ev : received)
            (ev.type == kNoteOnType ? ons : offs).push_back(ev);
        REQUIRE(ons.size() == 3u);
        REQUIRE(offs.size() == 3u);
        std::set<NoteKey> released;
        for (const FixtureReceivedEvent& ev : offs) {
            CHECK(ev.type == kNoteOffType);
            CHECK(ev.offset == 0);
            CHECK(ev.processCall == offs[0].processCall);
            CHECK(ev.processCall > ons[0].processCall);
            released.emplace(ev.channel, ev.pitch);
        }
        CHECK(released == heldNotes);
    };

    SECTION("transport.panic")
    {
        const json reply = fx.call("transport.panic");
        const auto replyBlock = static_cast<std::int64_t>(fx.audioBlock());
        CHECK(noteSet(reply.at("released")) == heldNotes);
        checkReleaseRecords(replyBlock);
        // The sounding set is empty: a second panic releases nothing.
        CHECK(fx.call("transport.panic").at("released").empty());
        const json stop = fx.call("process.stop", json::object(), 60s);
        CHECK(stop.at("releasedNotes").empty());
        checkReleaseRecords(std::nullopt);
        checkReleaseReceived();
    }

    SECTION("process.stop")
    {
        const json stop = fx.call("process.stop", json::object(), 60s);
        CHECK(noteSet(stop.at("releasedNotes")) == heldNotes);
        REQUIRE(!stop.at("steps").empty());
        CHECK(stop.at("steps")[0].value("step", std::string{}) == "note_offs");
        checkReleaseRecords(std::nullopt);
        checkReleaseReceived();
        // The sounding set is empty: a second run has nothing to release.
        fx.call("process.start", json{{"wavPath", utf8(fx.path("after-stop.wav"))}});
        REQUIRE(waitForBlock(fx, 4, 30s));
        CHECK(fx.call("transport.panic").at("released").empty());
        CHECK(fx.call("process.stop", json::object(), 60s).at("releasedNotes").empty());
        CHECK(recordsOfKind(fx, Krate::DemoHost::kAudioLogPanic).size() == heldNotes.size());
    }

    SECTION("schedule.clear then process.stop")
    {
        // The clear drops the three queued noteOffs; the sounding notes stay tracked (FR-038), and the stop releases
        // them.
        CHECK(fx.call("schedule.clear").value("dropped", std::int64_t{-1}) == 3);
        const json stop = fx.call("process.stop", json::object(), 60s);
        CHECK(noteSet(stop.at("releasedNotes")) == heldNotes);
        checkReleaseRecords(std::nullopt);
        checkReleaseReceived();
    }

    SECTION("end of input")
    {
        fx.closeInput();
        const std::optional<json> exiting = waitForNotification(
            fx, "host.exiting", [](const json& p) { return p.value("reason", std::string{}) == "stdin_closed"; }, 30s);
        REQUIRE(exiting.has_value());
        checkReleaseRecords(std::nullopt);
    }

    SECTION("framing error")
    {
        fx.sendRawLine("{ this line is not JSON");
        const std::optional<json> exiting = waitForNotification(
            fx, "host.exiting", [](const json& p) { return p.value("reason", std::string{}) == "framing_error"; }, 30s);
        REQUIRE(exiting.has_value());
        checkReleaseRecords(std::nullopt);
    }
}
