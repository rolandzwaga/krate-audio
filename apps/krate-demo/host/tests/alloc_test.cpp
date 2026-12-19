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

#include "host_test_support.h"

#include "schedule.h"
#include "test_seams.h"

#include <allocation_detector.h>

#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <thread>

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

void startRun(HostSessionFixture& fixture)
{
    (void)fixture.call("process.start", {{"wavPath", fixture.path("run.wav").string()}});
}

// A ramp of kRampPoints points on kRampParam (one transition, blocks 100 to 226) and kNotes notes (on at block
// 300 + 40k, off 20 blocks later), all inside the first kRunBlocks blocks.
nlohmann::json rampAndNotes()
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
    return {{"baseSample", 0}, {"entries", entries}}; // entries land at baseSample + sample (FR-033)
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
    TestDoubleHandle& handle = fixture.loadDouble(TestDoubleOptions{});
    configureUnpaced(fixture);
    const nlohmann::json upload = fixture.call("schedule.upload", rampAndNotes());
    REQUIRE(upload.at("accepted").get<int>() == kRampPoints + 2 * kNotes);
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
    const nlohmann::json stop = fixture.call("process.stop");

    CHECK(TestHelpers::AllocationDetector::instance().getAllocationCount() == 0);
    CHECK(HostTestAccess::seams().audioThreadOptedIn.load(std::memory_order_acquire));

    // Non-vacuity: the ramp, the notes, the live sets and the slates went through the audio thread.
    CHECK(stop.at("blocks").get<std::uint64_t>() >= kRunBlocks);
    CHECK(handle.points().size() >= static_cast<std::size_t>(kRampPoints + kLiveSets));
    CHECK(handle.events().size() >= static_cast<std::size_t>(2 * kNotes));
    CHECK(HostTestAccess::slateLog(fixture.app()).size() == kSlates);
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
