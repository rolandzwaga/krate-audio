// Krate Demo host tests: the thread seam, the wait seam and the loop that never waits on the UI thread
// (specs/krate-demo-phase5 tasks.md T029; plan §7.1 rows SC-015 and SC-016, §3.2, §3.14, §3.20; FR-004, FR-029,
// FR-039, FR-124; spec SC-015, SC-016). Red until the host core (G5 / G6) and the test support (T058) exist.
//
// SC-015: each seeded-violation case seeds exactly one violation, asserts its count is 1 and every other count 0, and
// resets the counters before HostSessionFixture's teardown CHECKs them (FR-124).
// SC-016: the UI thread is held by a closure posted to it (HostTestAccess::postToUi) until the audio thread has run
// 10000 blocks more (TestSeams::releaseUiAtBlock, ended by an onAudioBlock hook that only touches atomics). The writer
// thread, which posts the mirror drains (plan §3.10), is held (TestSeams::holdWriter) from before process.start until
// the UI hold is engaged, so no drain can run before the UI is held and every entry reaches the controller only after
// the release. No wall-clock bar: 60 s is a safety timeout that fails the case, not a measurement.

#include "host_test_support.h"

#include "host_clock.h"
#include "host_log.h"
#include "host_sync.h"
#include "plugin_ui_calls.h"
#include "test_seams.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <map>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace Krate::DemoHost::Test {

namespace {

using namespace std::chrono_literals;

constexpr std::int64_t kBlockSize = 256;
constexpr std::int64_t kHeldBlocks = 10000;              // SC-016: blocks the audio thread runs while the UI is held
constexpr std::chrono::milliseconds kSafety{60000};       // SC-016: a safety timeout, never a measurement
constexpr std::chrono::milliseconds kEngageGuard{10000};  // the posted hold closure starts running
constexpr Steinberg::Vst::ParamID kParamA = 10;           // defaultTestDoubleParams(): continuous, kCanAutomate
constexpr Steinberg::Vst::ParamID kParamB = 13;           // stepCount 256, kCanAutomate
constexpr std::size_t kEntries = 200;                     // SC-016's N
constexpr std::int64_t kFirstEntryBlock = 2000;
constexpr std::int64_t kEntryBlockStride = 10;
constexpr std::int64_t kEntryOffset = 17;                 // a non-zero offset inside each entry's block

// A 64-bit count or sample: a JSON number or a decimal string (plan §3.5).
std::int64_t toInt64(const nlohmann::json& value)
{
    return value.is_string() ? std::stoll(value.get<std::string>()) : value.get<std::int64_t>();
}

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

// Every seam back to its default at construction and destruction. Declared after the fixture, so it is destroyed
// first: a hold still running is released before the fixture shuts the host down.
struct SeamHooksGuard {
    SeamHooksGuard() { reset(); }
    ~SeamHooksGuard() { reset(); }
    SeamHooksGuard(const SeamHooksGuard&) = delete;
    SeamHooksGuard& operator=(const SeamHooksGuard&) = delete;

    static void reset() noexcept
    {
        TestSeams& seams = HostTestAccess::seams();
        seams.onAudioBlock.store(nullptr);
        seams.onAudioThreadStart.store(nullptr);
        seams.onUiTick.store(nullptr);
        seams.holdUi.store(false);
        seams.holdWriter.store(false);
        seams.releaseUiAtBlock.store(-1);
        seams.audioThreadOptedIn.store(false);
    }
};

void configureUnpaced(HostSessionFixture& fixture, const nlohmann::json& extra = nlohmann::json::object())
{
    nlohmann::json params = {{"sampleRate", 48000}, {"blockSize", kBlockSize}, {"pacing", "unpaced"}};
    params.update(extra);
    (void)fixture.call("process.configure", params);
}

void startRun(HostSessionFixture& fixture)
{
    (void)fixture.call("process.start", {{"wavPath", fixture.path("run.wav").string()}});
}

// ------------------------------------------------------------------------------
// SC-015 seeded waits
// ------------------------------------------------------------------------------

// Created on the test thread before the run, so the audio thread never runs its first-use initialisation.
sync::Mutex& seededAudioMutex()
{
    static sync::Mutex mutex;
    return mutex;
}

std::atomic<bool>& audioLockSeeded()
{
    static std::atomic<bool> seeded{false};
    return seeded;
}

// onAudioBlock: one lock through the synchronisation wrapper on the audio thread, once per case.
void lockOnceOnAudioThread()
{
    if (audioLockSeeded().exchange(true))
        return;
    const sync::Lock lock(seededAudioMutex());
}

// ------------------------------------------------------------------------------
// SC-016 hold
// ------------------------------------------------------------------------------

struct HoldState {
    std::atomic<std::int64_t> audioBlocks{0};     // onAudioBlock calls of the run
    std::atomic<std::int64_t> engagedAtBlock{-1};
    std::atomic<std::int64_t> releasedAtBlock{-1};
    std::atomic<std::int64_t> releasedNs{0};      // steadyNowNs() when the UI thread left the hold
    std::atomic<bool> engaged{false};
    std::atomic<bool> released{false};
    std::atomic<bool> timedOut{false};

    void reset() noexcept
    {
        audioBlocks.store(0);
        engagedAtBlock.store(-1);
        releasedAtBlock.store(-1);
        releasedNs.store(0);
        engaged.store(false);
        released.store(false);
        timedOut.store(false);
    }
};

HoldState& holdState()
{
    static HoldState state;
    return state;
}

// onAudioBlock, audio thread: counts the block and ends the hold at releaseUiAtBlock. Atomics only: it never waits,
// never allocates and never signals.
void countBlockAndRelease() noexcept
{
    TestSeams& seams = testSeams();
    const std::int64_t blocks = holdState().audioBlocks.fetch_add(1, std::memory_order_acq_rel) + 1;
    const std::int64_t releaseAt = seams.releaseUiAtBlock.load(std::memory_order_acquire);
    if (releaseAt >= 0 && blocks >= releaseAt)
        seams.holdUi.store(false, std::memory_order_release);
}

// Posted to the UI thread: holds it until the audio thread has run kHeldBlocks more blocks (or the safety timeout).
void holdUiThread()
{
    HoldState& state = holdState();
    TestSeams& seams = testSeams();
    const std::int64_t engagedAt = state.audioBlocks.load(std::memory_order_acquire);
    state.engagedAtBlock.store(engagedAt);
    seams.releaseUiAtBlock.store(engagedAt + kHeldBlocks, std::memory_order_release);
    state.engaged.store(true, std::memory_order_release);
    const auto deadline = std::chrono::steady_clock::now() + kSafety;
    while (seams.holdUi.load(std::memory_order_acquire)) {
        if (std::chrono::steady_clock::now() >= deadline) {
            state.timedOut.store(true);
            break;
        }
        std::this_thread::sleep_for(1ms);
    }
    state.releasedAtBlock.store(state.audioBlocks.load(std::memory_order_acquire));
    state.releasedNs.store(steadyNowNs());
    state.released.store(true, std::memory_order_release);
}

struct PlannedEntry {
    std::int64_t sample;
    Steinberg::Vst::ParamID id;
    double value;
};

// Entry i: block kFirstEntryBlock + i * kEntryBlockStride at offset kEntryOffset, its own transition i, value
// (i + 1) / 256 (an exact step of parameter 13 too). `alternate` puts the even entries on A and the odd ones on B.
std::vector<PlannedEntry> planEntries(bool alternate)
{
    std::vector<PlannedEntry> planned;
    planned.reserve(kEntries);
    for (std::size_t i = 0; i < kEntries; ++i) {
        const auto index = static_cast<std::int64_t>(i);
        planned.push_back({.sample = (kFirstEntryBlock + index * kEntryBlockStride) * kBlockSize + kEntryOffset,
                           .id = (alternate && (i % 2) == 1) ? kParamB : kParamA,
                           .value = static_cast<double>(i + 1) / 256.0});
    }
    return planned;
}

struct HeldRun {
    std::int64_t uploadId = 0;
    nlohmann::json stopReply;
    nlohmann::json stats;
    sync::SeamCounts countsAfterRelease;
    std::vector<AudioLogRecord> delivery;
    std::vector<nlohmann::json> transitions;
};

// Loads the double, queues `planned` while stopped (FR-143), runs unpaced with the UI held for kHeldBlocks blocks and
// stops. Every REQUIRE here is a precondition of the SC, not one of its assertions.
HeldRun runWithUiHeld(HostSessionFixture& fixture, std::uint32_t mirrorCapacity, const std::vector<PlannedEntry>& planned)
{
    HeldRun run;
    (void)fixture.loadDouble(TestDoubleOptions{});
    configureUnpaced(fixture, {{"mirrorCapacity", mirrorCapacity}});

    nlohmann::json entries = nlohmann::json::array();
    for (std::size_t i = 0; i < planned.size(); ++i) {
        entries.push_back({{"sample", planned[i].sample},
                           {"kind", "param"},
                           {"id", planned[i].id},
                           {"value", planned[i].value},
                           {"transition", i}});
    }
    const nlohmann::json upload =
        fixture.call("schedule.upload", {{"baseSample", 0}, {"entries", entries}});
    REQUIRE(upload.at("accepted").get<std::size_t>() == planned.size());
    run.uploadId = toInt64(upload.at("uploadId"));

    holdState().reset();
    TestSeams& seams = HostTestAccess::seams();
    seams.releaseUiAtBlock.store(-1);
    seams.onAudioBlock.store(&countBlockAndRelease);
    seams.holdWriter.store(true); // no mirror drain is posted until the UI hold is engaged
    startRun(fixture);            // a UI-thread method, so it runs before the hold
    seams.holdUi.store(true);
    HostTestAccess::postToUi(fixture.app(), &holdUiThread);
    REQUIRE(waitUntil([] { return holdState().engaged.load(); }, kEngageGuard));
    seams.holdWriter.store(false); // the writer now posts drains to a UI thread that cannot run them

    // The IPC thread meanwhile: a UI-thread request stays unanswered while the hold lasts, and the IPC thread itself
    // keeps answering.
    fixture.sendRawLine(R"({"jsonrpc":"2.0","protocol":1,"id":900001,"method":"param.get","params":{"id":10}})");
    (void)fixture.call("host.ping");

    REQUIRE(waitUntil([] { return holdState().released.load(); }, kSafety + kEngageGuard));
    REQUIRE_FALSE(holdState().timedOut.load());
    run.countsAfterRelease = sync::seamCounts();

    run.stopReply = fixture.call("process.stop");
    run.stats = fixture.call("process.stats");
    run.delivery = HostTestAccess::deliveryRecords(fixture.app());
    run.transitions = HostTestAccess::transitionRecords(fixture.app());
    return run;
}

// The apply_param records of `uploadId`, in drain order.
std::vector<AudioLogRecord> appliedParams(const std::vector<AudioLogRecord>& delivery, std::int64_t uploadId)
{
    std::vector<AudioLogRecord> applied;
    for (const AudioLogRecord& record : delivery) {
        if (record.kind == kAudioLogApplyParam && std::cmp_equal(record.uploadId, uploadId))
            applied.push_back(record);
    }
    return applied;
}

// transition index -> its FR-037 record, for `uploadId`.
std::map<std::int64_t, nlohmann::json> transitionsByIndex(const std::vector<nlohmann::json>& records,
                                                          std::int64_t uploadId)
{
    std::map<std::int64_t, nlohmann::json> byIndex;
    for (const nlohmann::json& record : records) {
        if (toInt64(record.at("uploadId")) == uploadId)
            byIndex.emplace(toInt64(record.at("transition")), record);
    }
    return byIndex;
}

// The SC-016 assertions both cases share: the hold lasted kHeldBlocks blocks, the audio thread never waited, the
// audio thread applied every entry on its sample in sample order.
void checkHeldRun(const HeldRun& run, const std::vector<PlannedEntry>& planned, HostSessionFixture& fixture)
{
    const HoldState& state = holdState();
    CHECK(state.releasedAtBlock.load() - state.engagedAtBlock.load() >= kHeldBlocks);
    CHECK(static_cast<std::int64_t>(fixture.audioBlock()) >= state.engagedAtBlock.load() + kHeldBlocks);
    CHECK(run.countsAfterRelease.audioWaits == 0);
    CHECK(sync::seamCounts().audioWaits == 0);

    const std::vector<AudioLogRecord> applied = appliedParams(run.delivery, run.uploadId);
    REQUIRE(applied.size() == planned.size());
    for (std::size_t i = 0; i < planned.size(); ++i) {
        INFO("entry " << i);
        CHECK(applied[i].a == planned[i].sample);
        CHECK(applied[i].b == planned[i].sample);
        CHECK(applied[i].id == planned[i].id);
        CHECK(applied[i].v == Catch::Approx(planned[i].value).margin(1e-12));
    }
}

// Transitions 0..count-1 reached the controller after the release, in sample order (non-decreasing UI time).
void checkMirroredInOrder(const HeldRun& run, const std::vector<PlannedEntry>& planned, std::size_t count)
{
    const std::map<std::int64_t, nlohmann::json> byIndex = transitionsByIndex(run.transitions, run.uploadId);
    const std::int64_t releasedNs = holdState().releasedNs.load();
    std::int64_t previousUiNs = 0;
    for (std::size_t i = 0; i < count; ++i) {
        INFO("transition " << i);
        const auto found = byIndex.find(static_cast<std::int64_t>(i));
        REQUIRE(found != byIndex.end());
        const nlohmann::json& record = found->second;
        CHECK(toInt64(record.at("firstApplied")) == planned[i].sample);
        const std::int64_t uiNs = toInt64(record.at("mirroredUiNs"));
        CHECK(uiNs >= releasedNs);
        CHECK(uiNs >= previousUiNs);
        previousUiNs = uiNs;
    }
}

double controllerValue(HostSessionFixture& fixture, Steinberg::Vst::ParamID id)
{
    return fixture.call("param.get", {{"id", id}}).at("value").get<double>();
}

} // namespace

// ------------------------------------------------------------------------------
// SC-015
// ------------------------------------------------------------------------------

TEST_CASE("KrateDemoHost_ThreadSeamCatchesViolation", "[krate-demo][host][threads]")
{
    HostSessionFixture fixture("KrateDemoHost_ThreadSeamCatchesViolation");
    (void)fixture.loadDouble(TestDoubleOptions{});
    PluginUiCalls* ui = HostTestAccess::uiCalls(fixture.app());
    REQUIRE(ui != nullptr);
    REQUIRE(ui->bound());
    REQUIRE(sync::thisThreadRole() != sync::ThreadRole::Ui);
    REQUIRE(sync::seamCounts().offUiCalls == 0); // the load ran every controller call on the UI thread

    (void)ui->getParameterCount(); // the seeded violation: one controller call from the test thread

    const sync::SeamCounts counts = sync::seamCounts();
    CHECK(counts.offUiCalls == 1);
    CHECK(counts.audioWaits == 0);
    CHECK(counts.ipcWaits == 0);
    HostTestAccess::resetSeamCounts(); // FR-124: before the fixture's teardown CHECKs
}

TEST_CASE("KrateDemoHost_WaitSeamCatchesAudioWait", "[krate-demo][host][threads]")
{
    HostSessionFixture fixture("KrateDemoHost_WaitSeamCatchesAudioWait");
    const SeamHooksGuard hooks;
    (void)fixture.loadDouble(TestDoubleOptions{});
    configureUnpaced(fixture);
    (void)seededAudioMutex();
    audioLockSeeded().store(false);
    HostTestAccess::seams().onAudioBlock.store(&lockOnceOnAudioThread);

    startRun(fixture);
    REQUIRE(waitUntil([&fixture] { return audioLockSeeded().load() && fixture.audioBlock() >= 2; }, kSafety));
    (void)fixture.call("process.stop");

    // The seeded lock is the only audio-thread wait of the whole run, its tail and its stop.
    const sync::SeamCounts counts = sync::seamCounts();
    CHECK(counts.audioWaits == 1);
    CHECK(counts.ipcWaits == 0);
    CHECK(counts.offUiCalls == 0);
    HostTestAccess::resetSeamCounts(); // FR-124: before the fixture's teardown CHECKs
}

// The seeded wait runs on a test thread that takes the ipc role (the role is what the wrapper counts by, plan §3.2),
// while the host's own IPC thread keeps polling: its idle poll is not counted, so the count is exactly the seed.
TEST_CASE("KrateDemoHost_WaitSeamCatchesIpcWait", "[krate-demo][host][threads]")
{
    HostSessionFixture fixture("KrateDemoHost_WaitSeamCatchesIpcWait");
    (void)fixture.call("host.ping"); // the host's IPC loop is running
    REQUIRE(sync::seamCounts().ipcWaits == 0);

    bool signalled = true;
    std::thread ipcRole([&signalled] {
        sync::setThisThreadRole(sync::ThreadRole::Ipc, L"krate-demo-test-ipc");
        sync::Event neverSet;
        signalled = neverSet.waitFor(1ms); // the seeded violation: one blocking wait on an ipc-role thread
    });
    ipcRole.join();
    (void)fixture.call("host.ping");

    CHECK_FALSE(signalled);
    const sync::SeamCounts counts = sync::seamCounts();
    CHECK(counts.ipcWaits == 1);
    CHECK(counts.audioWaits == 0);
    CHECK(counts.offUiCalls == 0);
    HostTestAccess::resetSeamCounts(); // FR-124: before the fixture's teardown CHECKs
}

// ------------------------------------------------------------------------------
// SC-016
// ------------------------------------------------------------------------------

// Case A: mirrorCapacity >= N. 0 overflows, and the controller receives all N entries in sample order after release.
TEST_CASE("KrateDemoHost_LoopNeverWaitsOnUi_CapacityHolds", "[krate-demo][host][threads]")
{
    HostSessionFixture fixture("KrateDemoHost_LoopNeverWaitsOnUi_CapacityHolds");
    const SeamHooksGuard hooks;
    const std::vector<PlannedEntry> planned = planEntries(false);

    const HeldRun run = runWithUiHeld(fixture, 256, planned);

    checkHeldRun(run, planned, fixture);
    CHECK(run.stopReply.at("mirrorOverflows").get<std::uint64_t>() == 0);
    CHECK(run.stats.at("mirrorOverflows").get<std::uint64_t>() == 0);
    CHECK(transitionsByIndex(run.transitions, run.uploadId).size() == kEntries);
    checkMirroredInOrder(run, planned, kEntries);
    CHECK(controllerValue(fixture, kParamA) == Catch::Approx(planned.back().value).margin(1e-9));
}

// Case B: mirrorCapacity 64, N = 200 on two parameters. 136 overflows, the first 64 entries in sample order, and each
// parameter's final controller value is its last applied value.
TEST_CASE("KrateDemoHost_LoopNeverWaitsOnUi_Overflow", "[krate-demo][host][threads]")
{
    constexpr std::uint32_t kCapacity = 64;
    HostSessionFixture fixture("KrateDemoHost_LoopNeverWaitsOnUi_Overflow");
    const SeamHooksGuard hooks;
    const std::vector<PlannedEntry> planned = planEntries(true);

    const HeldRun run = runWithUiHeld(fixture, kCapacity, planned);

    checkHeldRun(run, planned, fixture);
    CHECK(run.stopReply.at("mirrorOverflows").get<std::uint64_t>() == kEntries - kCapacity);
    CHECK(run.stats.at("mirrorOverflows").get<std::uint64_t>() == kEntries - kCapacity);
    checkMirroredInOrder(run, planned, kCapacity);

    const PlannedEntry& lastA = planned[kEntries - 2];
    const PlannedEntry& lastB = planned[kEntries - 1];
    REQUIRE(lastA.id == kParamA);
    REQUIRE(lastB.id == kParamB);
    CHECK(controllerValue(fixture, kParamA) == Catch::Approx(lastA.value).margin(1e-9));
    CHECK(controllerValue(fixture, kParamB) == Catch::Approx(lastB.value).margin(1e-9));
}

// FR-083: after host.ready the UI dispatcher's diagnostics go to the host log, never to stderr. A closure that throws
// is caught by the dispatcher and reported as one ui_dispatcher line in the --log file.
TEST_CASE("KrateDemoHost_DispatcherDiagnosticsGoToLog", "[krate-demo][host][threads]")
{
    HostSessionFixture fixture("KrateDemoHost_DispatcherDiagnosticsGoToLog");
    std::atomic<bool> ran{false};
    HostTestAccess::postToUi(fixture.app(), [] { throw std::runtime_error("planted by the test"); });
    HostTestAccess::postToUi(fixture.app(), [&ran] { ran.store(true); }); // runs after the throwing one
    REQUIRE(waitUntil([&ran] { return ran.load(); }, kEngageGuard));

    const std::vector<std::string> lines = fixture.hostLogEvents("ui_dispatcher");
    REQUIRE(lines.size() == 1);
    const nlohmann::json record = nlohmann::json::parse(lines.front());
    CHECK(record.value("thread", std::string{}) == "ui");
    CHECK(record.at("fields").value("message", std::string{}).find("planted by the test") != std::string::npos);
}

} // namespace Krate::DemoHost::Test
