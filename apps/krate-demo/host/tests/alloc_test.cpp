// Krate Demo host tests: the allocation-free audio thread and its positive control (specs/krate-demo-phase5 tasks.md
// T029; plan §7.1 row SC-017, "Executable rules"; FR-029, FR-125; spec SC-017). Red until the host core (G5 / G6) and
// the test support (T058) exist.
//
// The detector counts operator new only, through allocation_operator_overrides.h, which host_alloc_overrides.cpp alone
// includes (dsp/CLAUDE.md:230). The audio thread opts itself in at its start through TestSeams::onAudioThreadStart
// (tAllocationTrackThisThread, allocation_detector.h:41) and the case turns the detector's thread filter on
// (setThreadFilterEnabled, :74-77), so only the audio thread's allocations count. The run is over the in-process test
// double (DS15), which allocates nothing in process(), so any count is host or SDK code on the audio path.
// Phase 9 (specs/krate-demo-phase9 plan §7.1 alloc row, SC-008): the run also applies kSlates slate entries, so the
// slate path of applyEntry (the signal ring, the slate log, the log record) is inside the count.
// Phase 25 (specs/krate-demo-phase25 plan §7.1 row 006, SC-006): the double also maps three controllers and has a
// program parameter. Run 1 delivers all four kinds and a panic returns the controllers; run 2 lets the stop return them,
// beside more held notes than the double has parameters. The count stays 0 over both.

#include "host_test_support.h"

#include "schedule.h"
#include "test_seams.h"

#include <allocation_detector.h>

#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstmidicontrollers.h"
#include "public.sdk/source/vst/utility/midiconvert.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace Krate::DemoHost::Test {

namespace {

using namespace std::chrono_literals;

constexpr std::int64_t kBlockSize = 256;
constexpr std::uint64_t kRunBlocks = 10000;          // SC-017
constexpr std::chrono::milliseconds kSafety{60000};  // a safety timeout, never a measurement
constexpr Steinberg::Vst::ParamID kRampParam = 10;   // defaultTestDoubleParams(): continuous, kCanAutomate
constexpr Steinberg::Vst::ParamID kLiveParam = 13;   // stepCount 256, kCanAutomate
constexpr int kRampPoints = 64;
constexpr int kNotes = 16;
constexpr int kLiveSets = 8;
constexpr std::size_t kSlates = 4;                // specs/krate-demo-phase9 plan §7.1 alloc row
constexpr std::uint32_t kSlateHoldMs = 1000;      // 187.5 blocks: the holds (2000 blocks apart) never overlap

// Phase 25: the controllers and the program parameter of the double.
constexpr Steinberg::Vst::ParamID kBendParam = 20;     // pitch bend on channel 0
constexpr Steinberg::Vst::ParamID kWheelParam = 21;    // CC 1 on channel 1
constexpr Steinberg::Vst::ParamID kPressureParam = 22; // channel pressure on channel 2
constexpr Steinberg::Vst::ParamID kProgramParam = 23;  // 8 programs, on every channel
constexpr int kBendPoints = 64;
constexpr int kBendTarget = 12288;
constexpr int kWheelNumber = 100;
constexpr int kPressureNumber = 90;
constexpr int kProgram = 5;
constexpr int kProgramSteps = 7;
constexpr int kHeldChannels = 4;
constexpr int kHeldNotes = 64;                  // run 2: more than the double has parameters
constexpr std::uint64_t kSecondRunBlocks = 200; // every entry of heldNotesAndControllers lies earlier
constexpr double kValueMargin = 1e-9;           // SC-001: a controller's normalized value

template <class Pred>
bool waitUntil(const Pred& pred, std::chrono::milliseconds guard)
{
    const auto deadline = std::chrono::steady_clock::now() + guard;
    while (!pred()) {
        if (std::chrono::steady_clock::now() >= deadline)
            return false;
        std::this_thread::sleep_for(1ms);
    }
    return true;
}

// onAudioThreadStart, audio thread: opt this thread into the detector and read the flag back (FR-125).
void optInAudioThread() noexcept
{
    TestHelpers::tAllocationTrackThisThread = true;
    testSeams().audioThreadOptedIn.store(TestHelpers::tAllocationTrackThisThread, std::memory_order_release);
}

std::atomic<bool>& newSeeded()
{
    static std::atomic<bool> seeded{false};
    return seeded;
}

// onAudioBlock, audio thread: exactly one observable operator new, once per case (the positive control).
void seedOneNewOnce()
{
    if (newSeeded().exchange(true))
        return;
    TestHelpers::allocateObservably();
}

// The seams and the detector back to their defaults. Declared after the fixture, so they are restored before the
// fixture shuts the host down.
struct AllocationCaseGuard {
    AllocationCaseGuard()
    {
        resetSeams();
        auto& detector = TestHelpers::AllocationDetector::instance();
        detector.setThreadFilterEnabled(true);
        detector.startTracking();
    }
    ~AllocationCaseGuard()
    {
        auto& detector = TestHelpers::AllocationDetector::instance();
        (void)detector.stopTracking();
        detector.setThreadFilterEnabled(false);
        resetSeams();
    }
    AllocationCaseGuard(const AllocationCaseGuard&) = delete;
    AllocationCaseGuard& operator=(const AllocationCaseGuard&) = delete;

    static void resetSeams() noexcept
    {
        TestSeams& seams = HostTestAccess::seams();
        seams.onAudioBlock.store(nullptr);
        seams.onAudioThreadStart.store(nullptr);
        seams.audioThreadOptedIn.store(false);
    }
};

void configureUnpaced(HostSessionFixture& fixture)
{
    (void)fixture.call("process.configure",
                       {{"sampleRate", 48000}, {"blockSize", kBlockSize}, {"pacing", "unpaced"}});
}

void startRun(HostSessionFixture& fixture, std::string_view wavName = "run.wav")
{
    (void)fixture.call("process.start", {{"wavPath", fixture.path(wavName).string()}});
}

// A mapped controller's parameter: where the schedules leave it, and its default.
struct MappedParam {
    Steinberg::Vst::ParamID id;
    double away;
    double rest;
};

std::array<MappedParam, 3> mappedParams()
{
    using Steinberg::Vst::midi14BitToNormalized;
    using Steinberg::Vst::midi7BitToNormalized;
    return {MappedParam{.id = kBendParam, .away = midi14BitToNormalized<double>(kBendTarget), .rest = 0.5},
            MappedParam{.id = kWheelParam, .away = midi7BitToNormalized<double>(kWheelNumber), .rest = 0.3},
            MappedParam{.id = kPressureParam, .away = midi7BitToNormalized<double>(kPressureNumber), .rest = 0.0}};
}

// The default double with the three mapped parameters and the program parameter.
TestDoubleOptions doubleWithControllers()
{
    TestDoubleOptions options;
    for (const MappedParam& mapped : mappedParams())
        options.params.push_back({.id = mapped.id, .title = u"Mapped", .defaultValue = mapped.rest});
    options.params.push_back({.id = kProgramParam,
                              .title = u"Program",
                              .stepCount = kProgramSteps,
                              .flags = Steinberg::Vst::ParameterInfo::kIsProgramChange});
    options.midiMapping = std::vector<TestDoubleAssignment>{
        {.channel = 0, .controller = Steinberg::Vst::kPitchBend, .id = kBendParam},
        {.channel = 1, .controller = Steinberg::Vst::kCtrlModWheel, .id = kWheelParam},
        {.channel = 2, .controller = Steinberg::Vst::kAfterTouch, .id = kPressureParam}};
    return options;
}

// The control change and the channel pressure of both runs, from `sample` on.
void pushWheelAndPressure(nlohmann::json& entries, std::int64_t sample)
{
    entries.push_back({{"sample", sample},
                       {"kind", "controlChange"},
                       {"channel", 1},
                       {"controller", 1},
                       {"value", kWheelNumber}});
    entries.push_back(
        {{"sample", sample + 10}, {"kind", "channelPressure"}, {"channel", 2}, {"value", kPressureNumber}});
}

// The pitch-bend number of point k (1 .. kBendPoints) of run 1's ramp from the centre to kBendTarget.
int bendNumber(int k)
{
    return 8192 + k * (kBendTarget - 8192) / kBendPoints;
}

// A ramp of kRampPoints points on kRampParam (one transition, blocks 100 to 226) and kNotes notes (on at block
// 300 + 40k, off 20 blocks later); phase 25: a pitch-bend ramp (one point per 2 blocks from block 1002), a control
// change, a channel pressure and a program (from block 1200). All inside the first kRunBlocks blocks.
nlohmann::json firstRunEntries()
{
    nlohmann::json entries = nlohmann::json::array();
    const std::int64_t rampStart = 100 * kBlockSize;
    for (int k = 0; k < kRampPoints; ++k) {
        entries.push_back({{"sample", rampStart + static_cast<std::int64_t>(k) * 2 * kBlockSize},
                           {"kind", "param"},
                           {"id", kRampParam},
                           {"value", static_cast<double>(k) / static_cast<double>(kRampPoints - 1)},
                           {"transition", 0}});
    }
    for (int k = 0; k < kNotes; ++k) {
        const std::int64_t on = (300 + static_cast<std::int64_t>(k) * 40) * kBlockSize + 33;
        const std::int64_t off = on + 20 * kBlockSize;
        entries.push_back({{"sample", on}, {"kind", "noteOn"}, {"channel", k}, {"note", 48 + k}, {"velocity", 100}});
        entries.push_back({{"sample", off}, {"kind", "noteOff"}, {"channel", k}, {"note", 48 + k}});
    }
    for (int k = 1; k <= kBendPoints; ++k) {
        entries.push_back({{"sample", (1000 + static_cast<std::int64_t>(k) * 2) * kBlockSize},
                           {"kind", "pitchBend"},
                           {"channel", 0},
                           {"value", bendNumber(k)}});
    }
    pushWheelAndPressure(entries, 1200 * kBlockSize);
    entries.push_back(
        {{"sample", 1210 * kBlockSize}, {"kind", "programChange"}, {"channel", 0}, {"program", kProgram}});
    return {{"baseSample", 0}, {"entries", entries}}; // entries land at baseSample + sample (FR-033)
}

// Run 2: every mapped controller away again (block 10) and kHeldNotes notes on kHeldChannels channels, one per block
// from block 20, none of them released.
nlohmann::json heldNotesAndControllers()
{
    nlohmann::json entries = nlohmann::json::array();
    entries.push_back({{"sample", 10 * kBlockSize}, {"kind", "pitchBend"}, {"channel", 0}, {"value", kBendTarget}});
    pushWheelAndPressure(entries, 10 * kBlockSize);
    for (int k = 0; k < kHeldNotes; ++k) {
        entries.push_back({{"sample", (20 + static_cast<std::int64_t>(k)) * kBlockSize},
                           {"kind", "noteOn"},
                           {"channel", k % kHeldChannels},
                           {"note", 40 + k / kHeldChannels},
                           {"velocity", 100}});
    }
    return {{"baseSample", 0}, {"entries", entries}};
}

std::vector<TestDoubleHandle::ReceivedPoint> pointsOf(const std::vector<TestDoubleHandle::ReceivedPoint>& points,
                                                      Steinberg::Vst::ParamID id)
{
    std::vector<TestDoubleHandle::ReceivedPoint> found;
    std::ranges::copy_if(points, std::back_inserter(found), [id](const auto& point) { return point.id == id; });
    return found;
}

// FR-009, FR-010: a reply's returnedControllers names every mapped parameter once, with its exact default.
void checkReturned(const nlohmann::json& reply)
{
    const nlohmann::json& returned = reply.at("returnedControllers");
    CHECK(returned.size() == mappedParams().size());
    std::map<Steinberg::Vst::ParamID, double> values;
    for (const nlohmann::json& entry : returned)
        values.emplace(entry.at("id").get<Steinberg::Vst::ParamID>(), entry.at("value").get<double>());
    std::map<Steinberg::Vst::ParamID, double> defaults;
    for (const MappedParam& mapped : mappedParams())
        defaults.emplace(mapped.id, mapped.rest);
    CHECK(values == defaults);
}

// What the double got in one run: `bendMoves` points of the pitch bend and one of each other mapped parameter, the last
// of them away from the default, then one return point with the exact default at offset 0, all returns in one block.
void checkMovedAndReturned(const std::vector<TestDoubleHandle::ReceivedPoint>& run, std::size_t bendMoves)
{
    std::set<std::uint64_t> returnBlocks;
    for (const MappedParam& mapped : mappedParams()) {
        INFO("ParamID " << mapped.id);
        const auto points = pointsOf(run, mapped.id);
        const std::size_t moves = mapped.id == kBendParam ? bendMoves : 1u;
        REQUIRE(points.size() == moves + 1u);
        const auto& lastMove = points[moves - 1];
        CHECK(lastMove.value == Catch::Approx(mapped.away).margin(kValueMargin));
        CHECK(points.back().block > lastMove.block);
        CHECK(points.back().sampleOffset == 0);
        CHECK(points.back().value == mapped.rest);
        returnBlocks.insert(points.back().block);
    }
    CHECK(returnBlocks.size() == 1u);
}

// Phase 9 (plan §7.1 alloc row): kSlates slate entries at distinct samples inside kRunBlocks (blocks 500, 2500, 4500,
// 6500, 17 samples in), injected through HostTestAccess::enqueueBatch. The protocol upload cannot carry them: no
// editor is open, so a slate entry there is refused editor_unavailable (PD3).
std::unique_ptr<ScheduleBatch> slateBatch()
{
    auto batch = std::make_unique<ScheduleBatch>();
    for (std::size_t k = 0; k < kSlates; ++k) {
        ScheduleEntry entry;
        entry.sample = (500 + static_cast<std::int64_t>(k) * 2000) * kBlockSize + 17;
        entry.kind = ScheduleEntry::Kind::Slate;
        entry.uploadOrder = static_cast<std::uint32_t>(k);
        entry.slateId = static_cast<std::uint32_t>(k + 1);
        entry.token = 0x5A5A0000u + static_cast<std::uint32_t>(k);
        entry.holdMs = kSlateHoldMs;
        batch->entries.push_back(entry);
    }
    return batch;
}

} // namespace

TEST_CASE("KrateDemoHost_AudioThreadAllocatesNothing", "[krate-demo][host][alloc]")
{
    HostSessionFixture fixture("KrateDemoHost_AudioThreadAllocatesNothing");
    const TestDoubleOptions options = doubleWithControllers();
    TestDoubleHandle& handle = fixture.loadDouble(options);
    configureUnpaced(fixture);
    const nlohmann::json upload = fixture.call("schedule.upload", firstRunEntries());
    REQUIRE(upload.at("accepted").get<int>() == kRampPoints + 2 * kNotes + kBendPoints + 3);
    REQUIRE(HostTestAccess::enqueueBatch(fixture.app(), slateBatch()).ok());

    const AllocationCaseGuard guard; // tracking from before the audio thread exists
    HostTestAccess::seams().onAudioThreadStart.store(&optInAudioThread);
    startRun(fixture);
    for (int j = 1; j <= kLiveSets; ++j) {
        (void)fixture.call("param.set", {{"id", kLiveParam}, {"value", static_cast<double>(j) / kLiveSets}});
        // Two blocks apart, so no two sets fold into one block's point (PD6) and each reaches the double.
        const auto setAt = fixture.audioBlock();
        REQUIRE(waitUntil([&fixture, setAt] { return fixture.audioBlock() >= setAt + 2; }, kSafety));
    }
    REQUIRE(waitUntil([&fixture] { return fixture.audioBlock() >= kRunBlocks; }, kSafety));
    const nlohmann::json panic = fixture.call("transport.panic"); // the controllers are still away
    const nlohmann::json stop = fixture.call("process.stop");

    CHECK(TestHelpers::AllocationDetector::instance().getAllocationCount() == 0);
    CHECK(HostTestAccess::seams().audioThreadOptedIn.load(std::memory_order_acquire));

    // Non-vacuity: the ramp, the notes, the live sets and the slates went through the audio thread.
    CHECK(stop.at("blocks").get<std::uint64_t>() >= kRunBlocks);
    CHECK(handle.points().size() >= static_cast<std::size_t>(kRampPoints + kLiveSets));
    CHECK(handle.events().size() >= static_cast<std::size_t>(2 * kNotes));
    CHECK(HostTestAccess::slateLog(fixture.app()).size() == kSlates);

    // Every controller and program point reached the double, and the panic returned what the controllers had moved.
    const std::vector<TestDoubleHandle::ReceivedPoint> firstRun = handle.points();
    const auto bend = pointsOf(firstRun, kBendParam);
    REQUIRE(bend.size() == static_cast<std::size_t>(kBendPoints) + 1u);
    for (int k = 1; k <= kBendPoints; ++k) {
        INFO("pitch-bend point " << k);
        const double expected =
            Steinberg::Vst::midi14BitToNormalized<double>(static_cast<std::uint16_t>(bendNumber(k)));
        CHECK(bend[static_cast<std::size_t>(k) - 1].value == Catch::Approx(expected).margin(kValueMargin));
    }
    checkMovedAndReturned(firstRun, static_cast<std::size_t>(kBendPoints));
    const auto program = pointsOf(firstRun, kProgramParam);
    REQUIRE(program.size() == 1u); // a program is never returned
    CHECK(program.front().value == Catch::Approx(static_cast<double>(kProgram) / kProgramSteps).margin(kValueMargin));
    checkReturned(panic);
    CHECK(stop.at("returnedControllers").empty());

    // Run 2: no panic, so the stop's own lists carry the held notes and the controllers.
    REQUIRE(static_cast<std::size_t>(kHeldNotes) > options.params.size());
    const nlohmann::json held = fixture.call("schedule.upload", heldNotesAndControllers());
    REQUIRE(held.at("accepted").get<int>() == kHeldNotes + static_cast<int>(mappedParams().size()));
    HostTestAccess::seams().audioThreadOptedIn.store(false);
    startRun(fixture, "run-2.wav");
    REQUIRE(waitUntil([&fixture] { return fixture.audioBlock() >= kSecondRunBlocks; }, kSafety));
    const nlohmann::json secondStop = fixture.call("process.stop");

    CHECK(TestHelpers::AllocationDetector::instance().getAllocationCount() == 0); // since before run 1
    CHECK(HostTestAccess::seams().audioThreadOptedIn.load(std::memory_order_acquire));

    std::set<std::pair<int, int>> released;
    for (const nlohmann::json& note : secondStop.at("releasedNotes"))
        released.emplace(note.at("channel").get<int>(), note.at("note").get<int>());
    std::set<std::pair<int, int>> sounding;
    for (int k = 0; k < kHeldNotes; ++k)
        sounding.emplace(k % kHeldChannels, 40 + k / kHeldChannels);
    CHECK(secondStop.at("releasedNotes").size() == static_cast<std::size_t>(kHeldNotes));
    CHECK(released == sounding);
    checkReturned(secondStop);
    std::vector<TestDoubleHandle::ReceivedPoint> secondRun = handle.points();
    secondRun.erase(secondRun.begin(), secondRun.begin() + static_cast<std::ptrdiff_t>(firstRun.size()));
    checkMovedAndReturned(secondRun, 1);
}

TEST_CASE("KrateDemoHost_AllocationProbeSeesAudioThreadNew", "[krate-demo][host][alloc]")
{
    HostSessionFixture fixture("KrateDemoHost_AllocationProbeSeesAudioThreadNew");
    (void)fixture.loadDouble(TestDoubleOptions{});
    configureUnpaced(fixture);

    const AllocationCaseGuard guard;
    newSeeded().store(false);
    TestSeams& seams = HostTestAccess::seams();
    seams.onAudioThreadStart.store(&optInAudioThread);
    seams.onAudioBlock.store(&seedOneNewOnce);
    startRun(fixture);
    REQUIRE(waitUntil([&fixture] { return newSeeded().load() && fixture.audioBlock() >= 2; }, kSafety));
    (void)fixture.call("process.stop");

    CHECK(HostTestAccess::seams().audioThreadOptedIn.load(std::memory_order_acquire));
    CHECK(TestHelpers::AllocationDetector::instance().getAllocationCount() >= 1);
}

} // namespace Krate::DemoHost::Test
