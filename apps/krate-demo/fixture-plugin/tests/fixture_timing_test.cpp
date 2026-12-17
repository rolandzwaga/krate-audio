// Krate Demo fixture tests: the audio bar (specs/krate-demo-phase3 tasks.md T070; spec.md DS9, FR-055, SC-008;
// plan §7.1 row PresentationDoesNotDelayProcess). Lane T only: the [performance] tag keeps it out of every gate, and
// only the main loop runs it, alone, through tools/run-cpu-tests.js
// (specs/krate-demo-phase3/evidence/lane-t-timing.mjs).
//
// DS9 exactly: 48 kHz, 128-sample stereo blocks, a process thread paced at the block period by spinning on
// steady_clock, N = 20,000 calls per run, each call's duration into a vector reserved before the run. Three baseline
// runs (editor open, no operation), then one measured run while a non-UI, non-audio issuer keeps at most K = 64
// operations in flight and issues 1,000 `select` evenly over the first 16,000 calls (one per 16 blocks) and the UI
// thread drains. Bar: 1.5 x the largest baseline p99.9. Prints one P3-06-RESULT line with every number FR-055 lists.
//
// The issuer is local to this case: the shared runIssuerWhileDraining (fixture_test_support.h) follows the same FR-054
// protocol but takes no pacing input, and DS9 ties each issue to the audio thread's call count. In every run the UI
// thread (the test thread) drains at the editor's timer interval, so a baseline and the measured run differ only by the
// operations.
//
// Catch2 assertions are not thread-safe: the audio thread asserts nothing, and the issuer thread is the only thread
// that reaches one (inside FixtureSession's typed calls) while it runs; an exception it throws is rethrown after join.

#include "fixture_test_support.h"

#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "public.sdk/source/vst/hosting/processdata.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/vstspeaker.h"

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <iostream>
#include <numbers>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace Krate::DemoFixture::Test {

namespace {

using Steinberg::int32;
using Steinberg::kResultOk;
using Steinberg::tresult;
using Steinberg::Vst::ProcessSetup;
using Steinberg::Vst::SpeakerArrangement;
using Clock = std::chrono::steady_clock;
using std::chrono::nanoseconds;

// DS9 workload (spec.md "DS9, audio-bar definition", ruled final by the user 2026-12-15).
constexpr double kSampleRate = 48000.0;
constexpr int32 kBlockSize = 128;
constexpr int32 kChannels = 2;
constexpr int kCalls = 20000;                                      // N
constexpr int kOperations = 1000;
constexpr int kSpreadCalls = 16000;                                // the operations spread over the first 16,000 calls
constexpr int kCallsPerOperation = kSpreadCalls / kOperations;     // one per 16 blocks
static_assert(kCallsPerOperation * kOperations == kSpreadCalls);
constexpr std::size_t kMaxInFlight = 64;                           // K (FR-054 issuer protocol)
constexpr int kBaselineRuns = 3;
constexpr double kBarMargin = 1.5;
constexpr std::chrono::seconds kHangGuard{10};                     // per wait (FR-054); not a timing bar
constexpr std::chrono::milliseconds kDrainInterval{10};            // the editor's timer tick (fixture_editor.cpp:14)
constexpr std::chrono::milliseconds kIssuerPoll{1};                // 16 blocks are 42.7 ms
constexpr double kSineHz = 997.0;
constexpr float kSineAmplitude = 0.25f;

// The two tabs, alternated so every operation is a real change; the default selection is the controls tab (FR-004).
constexpr std::array<const char*, 2> kSelectTargets{"main.about_tab", "main.controls_tab"};
constexpr std::string_view kTooManyPending = "too_many_pending_operations";

// Start of block `call` from the run's start; rounded, never truncated (root CLAUDE.md, musical time to samples).
nanoseconds blockOffset(int call) {
    const double ns = static_cast<double>(call) * static_cast<double>(kBlockSize) * 1.0e9 / kSampleRate;
    return nanoseconds{std::llround(ns)};
}

struct RunStats {
    std::int64_t p50Ns = 0;
    std::int64_t p99Ns = 0;
    std::int64_t p999Ns = 0;
    std::int64_t maxNs = 0;
};

// The element at index n - ceil((10000 - perTenThousand) / 10000 x n) of the ascending durations, so p99.9 of 20,000
// calls is the 20th-largest call, as DS9 defines it.
std::int64_t percentileNs(const std::vector<nanoseconds>& sorted, std::size_t perTenThousand) {
    const std::size_t n = sorted.size();
    const std::size_t tail = ((10000u - perTenThousand) * n + 9999u) / 10000u;
    const std::size_t index = tail == 0 ? n - 1 : n - tail;
    return sorted[index].count();
}

RunStats statsOf(std::vector<nanoseconds> durations) {
    std::sort(durations.begin(), durations.end());
    return RunStats{.p50Ns = percentileNs(durations, 5000), .p99Ns = percentileNs(durations, 9900), .p999Ns = percentileNs(durations, 9990),
                    .maxNs = durations.back().count()};
}

nlohmann::ordered_json statsJson(const RunStats& stats) {
    nlohmann::ordered_json json;
    json["p50Ns"] = stats.p50Ns;
    json["p99Ns"] = stats.p99Ns;
    json["p999Ns"] = stats.p999Ns;
    json["maxNs"] = stats.maxNs;
    return json;
}

// The processor set up and active for the DS9 workload, with the SDK's host-side buffers (processdata.h:35-47). The
// input carries a sine so the gain stage works on real samples. Created and destroyed on the test thread.
class AudioRig {
public:
    explicit AudioRig(FixtureProcessor& processor) : processor_(processor) {
        SpeakerArrangement in = Steinberg::Vst::SpeakerArr::kStereo;
        SpeakerArrangement out = Steinberg::Vst::SpeakerArr::kStereo;
        REQUIRE(processor_.setBusArrangements(&in, 1, &out, 1) == kResultOk);
        ProcessSetup setup{.processMode = Steinberg::Vst::kRealtime,
                           .symbolicSampleSize = Steinberg::Vst::kSample32,
                           .maxSamplesPerBlock = kBlockSize,
                           .sampleRate = kSampleRate};
        REQUIRE(processor_.setupProcessing(setup) == kResultOk);
        REQUIRE(data_.prepare(processor_, kBlockSize, Steinberg::Vst::kSample32));
        REQUIRE(data_.numInputs == 1);
        REQUIRE(data_.numOutputs == 1);
        REQUIRE(data_.inputs[0].numChannels == kChannels);
        REQUIRE(data_.outputs[0].numChannels == kChannels);
        for (int32 c = 0; c < kChannels; ++c) {
            Steinberg::Vst::Sample32* samples = data_.inputs[0].channelBuffers32[c];
            for (int32 i = 0; i < kBlockSize; ++i)
                samples[i] = kSineAmplitude * static_cast<float>(std::sin(2.0 * std::numbers::pi * kSineHz *
                                                                          static_cast<double>(i) / kSampleRate));
        }
        data_.processMode = Steinberg::Vst::kRealtime;
        data_.numSamples = kBlockSize;
        data_.inputParameterChanges = &inputChanges_;
        data_.outputParameterChanges = &outputChanges_;
        REQUIRE(processor_.setActive(true) == kResultOk);
        static_cast<void>(processor_.setProcessing(1u));   // AudioEffect answers kNotImplemented; not a precondition
    }

    ~AudioRig() {
        static_cast<void>(processor_.setProcessing(0u));
        static_cast<void>(processor_.setActive(0u));
    }

    AudioRig(const AudioRig&) = delete;
    AudioRig& operator=(const AudioRig&) = delete;

    // One process() call on the calling thread: the code under measurement, nothing else.
    tresult process() { return processor_.process(data_); }

private:
    FixtureProcessor& processor_;
    Steinberg::Vst::HostProcessData data_;
    Steinberg::Vst::ParameterChanges inputChanges_;    // empty: no parameter moves in any run
    Steinberg::Vst::ParameterChanges outputChanges_;
};

struct IssuerCounts {
    FixtureIssuerResult result;
    int issued = 0;
    int hungWaits = 0;
};

// The FR-054 issuer protocol, paced by the audio thread's call count (DS9): operation i is issued once callsDone has
// reached 16 x i; before each issue fewer than K operations are non-terminal, read through get_operation_status with a
// 10 s hang guard per wait; a response that is not accepted or pending counts as rejected. The fixture drains in issue
// order, so the oldest in-flight operation is the one to wait for.
IssuerCounts issuePaced(FixtureSession& session, const std::atomic<int>& callsDone,
                        const std::atomic<bool>& stopRequested) {
    IssuerCounts counts;
    std::deque<Presentation::OperationId> inFlight;

    // True once the operation is terminal; each operation is counted exactly once, on the call that returns true.
    const auto settle = [&](Presentation::OperationId id) {
        const Presentation::OperationStatusResponse response = session.status(id);
        if (!response.result) {
            ++counts.result.failed;   // no record: never completed
            return true;
        }
        switch (response.result->status) {
        case Presentation::OperationStatus::Completed:
            ++counts.result.completed;
            return true;
        case Presentation::OperationStatus::Failed:
        case Presentation::OperationStatus::Cancelled:
            ++counts.result.failed;
            return true;
        case Presentation::OperationStatus::Accepted:
        case Presentation::OperationStatus::Pending:
            return false;
        }
        return false;
    };
    const auto waitTerminal = [&](Presentation::OperationId id) {
        const Clock::time_point guard = Clock::now() + kHangGuard;
        while (!settle(id)) {
            if (stopRequested.load(std::memory_order_acquire) || Clock::now() >= guard)
                return false;
            std::this_thread::sleep_for(kIssuerPoll);
        }
        return true;
    };

    for (int i = 0; i < kOperations; ++i) {
        while (callsDone.load(std::memory_order_acquire) < i * kCallsPerOperation) {
            if (stopRequested.load(std::memory_order_acquire))
                return counts;
            std::this_thread::sleep_for(kIssuerPoll);
        }
        while (!inFlight.empty() && settle(inFlight.front()))
            inFlight.pop_front();
        while (inFlight.size() >= kMaxInFlight) {
            if (!waitTerminal(inFlight.front())) {
                ++counts.hungWaits;
                return counts;
            }
            inFlight.pop_front();
        }

        Presentation::ActionRequest request;
        request.elementId = kSelectTargets[static_cast<std::size_t>(i % 2)];
        request.action = Presentation::ActionType::Select;
        const Presentation::ActionResponse response = session.perform(request);
        ++counts.issued;
        if (response.status == Presentation::OperationStatus::Accepted ||
            response.status == Presentation::OperationStatus::Pending) {
            inFlight.push_back(response.operationId);
        } else {
            ++counts.result.rejected;
            if (response.error && response.error->reason && *response.error->reason == kTooManyPending)
                ++counts.result.tooManyPending;
        }
    }
    while (!inFlight.empty()) {
        if (!waitTerminal(inFlight.front())) {
            ++counts.hungWaits;
            return counts;
        }
        inFlight.pop_front();
    }
    return counts;
}

struct RunResult {
    std::vector<nanoseconds> durations;
    int badProcessResults = 0;
    bool overallGuardExpired = false;
    IssuerCounts issuer;
};

// One DS9 run. The calling thread is the UI thread: it drains every kDrainInterval until the audio thread has made its
// N calls and (measured run) the issuer has finished.
RunResult runOnce(FixtureSession& session, AudioRig& rig, bool withOperations) {
    RunResult run;
    run.durations.reserve(static_cast<std::size_t>(kCalls));   // no allocation inside the run

    std::atomic<int> callsDone{0};
    std::atomic<bool> audioDone{false};
    std::atomic<bool> issuerDone{!withOperations};
    std::atomic<bool> stopRequested{false};
    std::exception_ptr issuerError;
    int badProcessResults = 0;   // audio thread only; read after join

    std::thread audio([&] {
        const Clock::time_point start = Clock::now();
        for (int call = 0; call < kCalls; ++call) {
            const Clock::time_point deadline = start + blockOffset(call);
            while (Clock::now() < deadline) {
                // DS9: spin to the deadline, never a sleep (its granularity is the OS's)
            }
            const Clock::time_point before = Clock::now();
            const tresult result = rig.process();
            const Clock::time_point after = Clock::now();
            run.durations.push_back(std::chrono::duration_cast<nanoseconds>(after - before));   // reserved above
            if (result != kResultOk)
                ++badProcessResults;
            callsDone.store(call + 1, std::memory_order_release);
        }
        audioDone.store(true, std::memory_order_release);
    });

    std::thread issuer;
    if (withOperations) {
        issuer = std::thread([&] {
            try {
                run.issuer = issuePaced(session, callsDone, stopRequested);
            } catch (...) {
                issuerError = std::current_exception();
            }
            issuerDone.store(true, std::memory_order_release);
        });
    }

    const Clock::time_point overallGuard = Clock::now() + blockOffset(kCalls) + 6 * kHangGuard;
    Clock::time_point nextTick = Clock::now() + kDrainInterval;
    while (!(audioDone.load(std::memory_order_acquire) && issuerDone.load(std::memory_order_acquire))) {
        std::this_thread::sleep_until(nextTick);
        nextTick += kDrainInterval;
        session.drain();
        if (!run.overallGuardExpired && Clock::now() >= overallGuard) {
            run.overallGuardExpired = true;
            stopRequested.store(true, std::memory_order_release);
        }
    }

    audio.join();
    if (issuer.joinable())
        issuer.join();
    session.drain();   // terminal events of the last operations reach the receiver on the UI thread

    run.badProcessResults = badProcessResults;
    if (issuerError)
        std::rethrow_exception(issuerError);
    return run;
}

} // namespace

TEST_CASE("KrateDemoFixture_PresentationDoesNotDelayProcess", "[krate-demo][fixture][performance]") {
    FixtureDs7DeltaGuard ds7;
    FixtureSession session;
    session.openEditor();
    AudioRig rig(session.processor());   // destroyed before the session

    std::array<RunStats, kBaselineRuns> baselines{};
    int baselineBadResults = 0;
    for (RunStats& baseline : baselines) {
        RunResult run = runOnce(session, rig, false);
        REQUIRE(run.durations.size() == static_cast<std::size_t>(kCalls));
        baselineBadResults += run.badProcessResults;
        baseline = statsOf(std::move(run.durations));
    }

    RunResult measuredRun = runOnce(session, rig, true);
    REQUIRE(measuredRun.durations.size() == static_cast<std::size_t>(kCalls));

    const auto byP999 = [](const RunStats& a, const RunStats& b) { return a.p999Ns < b.p999Ns; };
    const auto byMax = [](const RunStats& a, const RunStats& b) { return a.maxNs < b.maxNs; };
    const std::int64_t largestBaselineP999 = std::max_element(baselines.begin(), baselines.end(), byP999)->p999Ns;
    const std::int64_t smallestBaselineP999 = std::min_element(baselines.begin(), baselines.end(), byP999)->p999Ns;
    const std::int64_t largestBaselineMax = std::max_element(baselines.begin(), baselines.end(), byMax)->maxNs;
    const double barNs = kBarMargin * static_cast<double>(largestBaselineP999);
    const auto callsAboveLargestBaselineMax =
        std::count_if(measuredRun.durations.begin(), measuredRun.durations.end(),
                      [largestBaselineMax](nanoseconds d) { return d.count() > largestBaselineMax; });
    const RunStats measured = statsOf(std::move(measuredRun.durations));
    const FixtureIssuerResult& ops = measuredRun.issuer.result;
    const bool pass =
        static_cast<double>(measured.p999Ns) <= barNs && ops.completed == kOperations && ops.rejected == 0;

    // Printed before the assertions, so lane T records the numbers of a red run too.
    nlohmann::ordered_json record;
    record["case"] = "KrateDemoFixture_PresentationDoesNotDelayProcess";
    nlohmann::ordered_json workload;
    workload["sampleRate"] = kSampleRate;
    workload["blockSize"] = kBlockSize;
    workload["channels"] = kChannels;
    workload["calls"] = kCalls;
    workload["maxInFlight"] = kMaxInFlight;
    workload["operationsPlanned"] = kOperations;
    workload["operationsIssued"] = measuredRun.issuer.issued;
    workload["spreadOverCalls"] = kSpreadCalls;
    workload["drainIntervalMs"] = kDrainInterval.count();
    record["workload"] = workload;
    nlohmann::ordered_json baselineJson = nlohmann::ordered_json::array();
    for (const RunStats& baseline : baselines)
        baselineJson.push_back(statsJson(baseline));
    record["baseline"] = baselineJson;
    record["baselineP999Spread"] =
        smallestBaselineP999 > 0 ? static_cast<double>(largestBaselineP999) / static_cast<double>(smallestBaselineP999)
                                 : 0.0;
    record["barNs"] = barNs;
    nlohmann::ordered_json measuredJson = statsJson(measured);
    measuredJson["callsAboveLargestBaselineMax"] = callsAboveLargestBaselineMax;
    measuredJson["largestBaselineMaxNs"] = largestBaselineMax;
    record["measured"] = measuredJson;
    nlohmann::ordered_json operations;
    operations["completed"] = ops.completed;
    operations["rejected"] = ops.rejected;
    operations["failed"] = ops.failed;
    operations["tooManyPending"] = ops.tooManyPending;
    operations["hungWaits"] = measuredRun.issuer.hungWaits;
    record["operations"] = operations;
    record["badProcessResults"] = baselineBadResults + measuredRun.badProcessResults;
    record["overallGuardExpired"] = measuredRun.overallGuardExpired;
    record["pass"] = pass;
    std::cout << "P3-06-RESULT " << record.dump() << '\n';

    REQUIRE(baselineBadResults == 0);
    REQUIRE(measuredRun.badProcessResults == 0);
    REQUIRE_FALSE(measuredRun.overallGuardExpired);
    REQUIRE(measuredRun.issuer.hungWaits == 0);
    REQUIRE(measuredRun.issuer.issued == kOperations);
    REQUIRE(static_cast<double>(measured.p999Ns) <= barNs);
    REQUIRE(ops.completed == kOperations);
    REQUIRE(ops.rejected == 0);
    REQUIRE(ops.tooManyPending == 0);
    ds7.requireClean();
}

} // namespace Krate::DemoFixture::Test
