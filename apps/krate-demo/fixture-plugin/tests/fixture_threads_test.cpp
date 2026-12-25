// Krate Demo fixture tests: threads and audio isolation (specs/krate-demo-phase3 tasks.md T067; plan §7.1 rows
// UiThreadDispatch, UiThreadCheckDetectsViolation, AudioThreadTakesNoPresentationLock,
// LockSeamDetectsAudioThreadAcquisition, AutomationDuringPresentation, PresentationDoesNotChangeParameters; FR-040,
// FR-048, FR-049, FR-054, FR-090, DS7, SC-005, SC-006, P3-04).
//
// Catch2 assertions run on the test thread only (this build has no CATCH_CONFIG_THREAD_SAFE_ASSERTIONS): the request
// threads issue through FixtureSession::call and the wire codec, the audio thread through the processor, and both hand
// their results back to the test thread, which asserts. The test thread is the plugin's UI thread (DS7: the thread that
// called initialize) and drains explicitly (DS6).

#include "fixture_test_optional.h"
#include "fixture_test_support.h"

#include "fixture_ids.h"

#include "presentation/presentation_wire_codec.h"

#include "base/source/fstreamer.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "public.sdk/source/vst/hosting/processdata.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <functional>
#include <iostream>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace Krate::DemoFixture::Test {

namespace {

using Steinberg::int32;
using Steinberg::IPtr;
using Steinberg::kResultOk;
using Steinberg::tresult;
using Steinberg::Vst::ParamID;
using Steinberg::Vst::ParamValue;

namespace Wire = Presentation::Wire;
using Presentation::ActionType;
using Presentation::OperationId;
using Presentation::OperationStatus;

constexpr std::chrono::seconds kHangGuard{10};   // per wait (FR-054 issuer protocol): a hang guard, not a timing bar
constexpr int kIssuerOperations = 1000;          // FR-054
constexpr std::size_t kIssuerMaxInFlight = 64;   // FR-054: K = 64
constexpr int kDispatchOperationsPerThread = 50; // UiThreadDispatch: two request threads
constexpr double kSampleRate = 48000.0;          // FR-054 workload (tasks.md T067)
constexpr int32 kBlockSamples = 128;
// The gain is continuous (stepCount 0, fixture_controller.cpp:28) and every value this file sends is a multiple of
// 1/64, so any tolerance below 1/64 rejects a wrong value; 1e-6 covers the float the processor stores.
constexpr double kGainTolerance = 1e-6;
constexpr double kSliderTolerance = 1e-5;        // CSlider holds a float
constexpr std::string_view kControlsTab = "main.controls_tab";
constexpr std::string_view kAboutTab = "main.about_tab";
constexpr std::string_view kTooManyPendingReason = "too_many_pending_operations";   // presentation-api.md:440

// Multiples of 1/64 in (0, 1), never 0 or 1, so a default (1.0) or a cleared value (0.0) never matches by accident.
double gainValueAt(std::size_t k) {
    return static_cast<double>((k % 63u) + 1u) / 64.0;
}

bool isTerminal(OperationStatus status) {
    return status == OperationStatus::Completed || status == OperationStatus::Failed ||
           status == OperationStatus::Cancelled;
}

// ------------------------------------------------------------------------------
// A worker thread joined on scope exit; the abort flag ends its waits early when the test thread unwinds
// ------------------------------------------------------------------------------

class ScopedWorker {
public:
    ScopedWorker(std::atomic<bool>& abort, std::function<void()> body) : abort_(abort), thread_(std::move(body)) {}
    ~ScopedWorker() {
        abort_.store(true, std::memory_order_release);
        join();
    }
    ScopedWorker(const ScopedWorker&) = delete;
    ScopedWorker& operator=(const ScopedWorker&) = delete;

    void join() {
        if (thread_.joinable())
            thread_.join();
    }

private:
    std::atomic<bool>& abort_;
    std::thread thread_;
};

// ------------------------------------------------------------------------------
// Off-UI-thread issuing: FixtureSession::call plus the codec, no Catch2 macro (FR-054 issuer protocol)
// ------------------------------------------------------------------------------

struct IssueStep {
    std::string_view elementId;
    ActionType action = ActionType::Select;
    bool settleAfter = false;   // retire every operation in flight before the next request
};

struct IssuerCounts {
    int issued = 0;
    int completed = 0;
    int rejected = 0;          // a response that is neither accepted nor pending
    int failed = 0;            // terminal, but not completed
    int tooManyPending = 0;    // rejected with the reason too_many_pending_operations
    bool hung = false;         // a wait passed its hang guard, or the test thread aborted the run
    std::string firstProblem;  // the first non-completed outcome, for the failure message
};

void noteProblem(IssuerCounts& counts, std::string text) {
    if (counts.firstProblem.empty())
        counts.firstProblem = std::move(text);
}

std::optional<OperationStatus> queryStatusOffUi(FixtureSession& session, OperationId operationId) {
    const FixtureTransportReply reply =
        session.call(Presentation::toWireName(Presentation::PresentationOperation::GetOperationStatus),
                     Wire::encodeOperationIdRequest(operationId));
    if (reply.result != kResultOk)
        return std::nullopt;
    const auto decoded = Wire::decodeOperationStatusResponse(reply.document);
    if (!decoded.value || !decoded.value->result)
        return std::nullopt;
    return decoded.value->result->status;
}

// Polls get_operation_status until the operation is terminal; nullopt at the guard or on abort.
std::optional<OperationStatus> waitTerminalOffUi(FixtureSession& session, OperationId operationId,
                                                 const std::atomic<bool>& abort) {
    const auto deadline = std::chrono::steady_clock::now() + kHangGuard;
    for (;;) {
        const std::optional<OperationStatus> status = queryStatusOffUi(session, operationId);
        if (status && isTerminal(*status))
            return status;
        if (abort.load(std::memory_order_acquire) || std::chrono::steady_clock::now() >= deadline)
            return std::nullopt;
        std::this_thread::yield();
    }
}

// Retires the oldest operation in flight; false when the run must stop.
bool retireOldest(FixtureSession& session, std::deque<OperationId>& inFlight, IssuerCounts& counts,
                  const std::atomic<bool>& abort) {
    const OperationId operationId = inFlight.front();
    const std::optional<OperationStatus> status = waitTerminalOffUi(session, operationId, abort);
    if (!status) {
        counts.hung = true;
        noteProblem(counts, "operation " + std::to_string(operationId) + " not terminal within the hang guard");
        return false;
    }
    inFlight.pop_front();
    if (*status == OperationStatus::Completed) {
        ++counts.completed;
    } else {
        ++counts.failed;
        noteProblem(counts, "operation " + std::to_string(operationId) + " ended " +
                                std::string(Presentation::toWireName(*status)));
    }
    return true;
}

// FR-054 issuer protocol over a cycle of steps: at most maxInFlight non-terminal operations, the next request only
// when fewer are in flight, every response that is not accepted or pending counted. Runs on a non-UI thread.
IssuerCounts runIssuerOffUi(FixtureSession& session, std::span<const IssueStep> cycle, int operations,
                            std::size_t maxInFlight, const std::atomic<bool>& abort) {
    IssuerCounts counts;
    std::deque<OperationId> inFlight;
    try {
        for (int i = 0; i < operations; ++i) {
            while (inFlight.size() >= maxInFlight) {
                if (!retireOldest(session, inFlight, counts, abort))
                    return counts;
            }
            const IssueStep& step = cycle[static_cast<std::size_t>(i) % cycle.size()];
            Presentation::ActionRequest request;
            request.elementId = std::string(step.elementId);
            request.action = step.action;
            const FixtureTransportReply reply =
                session.call(Presentation::toWireName(Presentation::PresentationOperation::PerformPresentationAction),
                             Wire::encodePresentationRequest(request));
            ++counts.issued;
            const auto decoded = reply.result == kResultOk ? Wire::decodeActionResponse(reply.document)
                                                           : Wire::Decoded<Presentation::ActionResponse>{};
            if (!decoded.value || (decoded.value->status != OperationStatus::Accepted &&
                                   decoded.value->status != OperationStatus::Pending)) {
                ++counts.rejected;
                if (decoded.value && decoded.value->error && decoded.value->error->reason == kTooManyPendingReason)
                    ++counts.tooManyPending;
                noteProblem(counts, std::string(Presentation::toWireName(step.action)) + " " +
                                        std::string(step.elementId) + " rejected: " + reply.document);
                continue;
            }
            inFlight.push_back(decoded.value->operationId);
            if (step.settleAfter) {
                while (!inFlight.empty()) {
                    if (!retireOldest(session, inFlight, counts, abort))
                        return counts;
                }
            }
        }
        while (!inFlight.empty()) {
            if (!retireOldest(session, inFlight, counts, abort))
                return counts;
        }
    } catch (const std::exception& error) {
        counts.hung = true;
        noteProblem(counts, std::string("issuer threw: ") + error.what());
    } catch (...) {
        counts.hung = true;
        noteProblem(counts, "issuer threw an unknown exception");
    }
    return counts;
}

void requireIssuerCounts(const IssuerCounts& counts, int expected) {
    INFO("first problem: " << counts.firstProblem);
    REQUIRE_FALSE(counts.hung);
    REQUIRE(counts.issued == expected);
    REQUIRE(counts.completed == expected);
    REQUIRE(counts.rejected == 0);
    REQUIRE(counts.failed == 0);
    REQUIRE(counts.tooManyPending == 0);
}

// ------------------------------------------------------------------------------
// Typed calls on the UI thread (Catch2 allowed)
// ------------------------------------------------------------------------------

void performAndComplete(FixtureSession& session, const Presentation::ActionRequest& request) {
    INFO(Presentation::toWireName(request.action) << " " << request.elementId);
    const Presentation::ActionResponse response = session.perform(request);
    REQUIRE((response.status == OperationStatus::Accepted || response.status == OperationStatus::Pending));
    const Presentation::OperationRecord record = session.waitTerminal(response.operationId);
    REQUIRE(record.status == OperationStatus::Completed);
}

bool elementVisible(FixtureSession& session, const std::string& elementId) {
    Presentation::StateQuery query;
    query.elementIds = std::vector<std::string>{elementId};
    const Presentation::StateResponse response = session.state(query);
    REQUIRE(response.result.has_value());
    REQUIRE(requireValue(response.result).state.elements.size() == 1u);
    return requireValue(response.result).state.elements.front().state.visible.value_or(false);
}

// An element of one page is hidden while the other page is shown; the two tabs are always visible.
void makeVisible(FixtureSession& session, const std::string& elementId) {
    if (elementVisible(session, elementId))
        return;
    Presentation::ActionRequest select;
    select.elementId = std::string(elementId.starts_with("about.") ? kAboutTab : kControlsTab);
    select.action = ActionType::Select;
    performAndComplete(session, select);
    REQUIRE(elementVisible(session, elementId));
}

// ------------------------------------------------------------------------------
// Host side of the processor: 48 kHz, 128-sample stereo, preallocated ProcessData (tasks.md T067)
// ------------------------------------------------------------------------------

class ThreadsProcessHost {
public:
    explicit ThreadsProcessHost(FixtureProcessor& processor) : processor_(processor), changes_(2) {
        Steinberg::Vst::ProcessSetup setup{.processMode = Steinberg::Vst::kRealtime, .symbolicSampleSize = Steinberg::Vst::kSample32, .maxSamplesPerBlock = kBlockSamples,
                                           .sampleRate = kSampleRate};
        REQUIRE(processor_.setupProcessing(setup) == kResultOk);
        REQUIRE(processor_.setActive(true) == kResultOk);
        active_ = true;
        REQUIRE(data_.prepare(processor_, kBlockSamples, Steinberg::Vst::kSample32));
        REQUIRE(data_.numInputs == 1);
        REQUIRE(data_.numOutputs == 1);
        data_.processMode = Steinberg::Vst::kRealtime;
        data_.numSamples = kBlockSamples;
        data_.inputParameterChanges = &changes_;
        for (int32 c = 0; c < data_.inputs[0].numChannels; ++c)
            std::fill_n(data_.inputs[0].channelBuffers32[c], kBlockSamples, 0.25f);
        static_cast<void>(processor_.setProcessing(1u));   // AudioEffect answers kNotImplemented; not a precondition
    }
    ~ThreadsProcessHost() {
        static_cast<void>(processor_.setProcessing(0u));
        if (active_)
            static_cast<void>(processor_.setActive(0u));
    }
    ThreadsProcessHost(const ThreadsProcessHost&) = delete;
    ThreadsProcessHost& operator=(const ThreadsProcessHost&) = delete;

    // One block; each given normalized value arrives as one point at sample offset 0. Allocates nothing (the queues
    // exist from the constructor, each reserves its points).
    tresult processBlock(std::optional<ParamValue> gain, std::optional<ParamValue> bypass = std::nullopt) {
        changes_.clearQueue();
        if (gain)
            addPoint(kGainId, *gain);
        if (bypass)
            addPoint(kBypassId, *bypass);
        return processor_.process(data_);
    }

private:
    void addPoint(ParamID id, ParamValue value) {
        int32 index = 0;
        Steinberg::Vst::IParamValueQueue* queue = changes_.addParameterData(id, index);
        if (queue != nullptr)
            static_cast<void>(queue->addPoint(0, value, index));
    }

    FixtureProcessor& processor_;
    Steinberg::Vst::HostProcessData data_;
    Steinberg::Vst::ParameterChanges changes_;
    bool active_ = false;
};

// The audio thread: process() in a loop on its own std::thread, named to the lock probe (FR-054). The test thread
// hands it one gain change at a time and reads back the calls around the block that carried it (FR-090).
class ThreadsAudioLoop {
public:
    struct CarriedGain {
        bool carried = false;
        std::uint64_t callsBefore = 0;   // processCalls read just before the carrying call
        std::uint64_t callsAfter = 0;    // processCalls read just after it returned
    };

    ThreadsAudioLoop(ThreadsProcessHost& host, FixtureProcessor& processor, std::function<void()> oneShot = {})
        : host_(host), processor_(processor), oneShot_(std::move(oneShot)) {
        thread_ = std::thread([this] { run(); });
        const auto deadline = std::chrono::steady_clock::now() + kHangGuard;
        while (!started_.load(std::memory_order_acquire) && std::chrono::steady_clock::now() < deadline)
            std::this_thread::yield();
        if (!started_.load(std::memory_order_acquire)) {
            stop();
            FAIL("the audio thread did not start within the hang guard");
        }
    }
    ~ThreadsAudioLoop() { stop(); }
    ThreadsAudioLoop(const ThreadsAudioLoop&) = delete;
    ThreadsAudioLoop& operator=(const ThreadsAudioLoop&) = delete;

    void stop() {
        stop_.store(true, std::memory_order_release);
        if (thread_.joinable())
            thread_.join();
        FixtureLockProbe::clear();
    }

    [[nodiscard]] std::thread::id audioThread() const { return audioThread_; }
    [[nodiscard]] std::uint64_t blocks() const { return blocks_.load(std::memory_order_acquire); }
    [[nodiscard]] bool oneShotDone() const { return oneShotDone_.load(std::memory_order_acquire); }
    [[nodiscard]] bool processFailed() const { return processFailed_.load(std::memory_order_acquire); }

    // Posts one normalized gain for the processor's input parameter changes and waits until a process() call carried it.
    CarriedGain sendGain(ParamValue normalized) {
        gainValue_.store(normalized, std::memory_order_relaxed);
        const std::uint32_t seq = gainSeq_.fetch_add(1, std::memory_order_acq_rel) + 1;
        const auto deadline = std::chrono::steady_clock::now() + kHangGuard;
        while (carriedSeq_.load(std::memory_order_acquire) != seq) {
            if (std::chrono::steady_clock::now() >= deadline)
                return {};
            std::this_thread::yield();
        }
        return {.carried = true, .callsBefore = callsBefore_, .callsAfter = callsAfter_};
    }

private:
    void run() {
        audioThread_ = std::this_thread::get_id();
        FixtureLockProbe::setAudioThread(audioThread_);
        started_.store(true, std::memory_order_release);
        std::uint32_t lastCarried = 0;
        while (!stop_.load(std::memory_order_acquire)) {
            const std::uint32_t seq = gainSeq_.load(std::memory_order_acquire);
            const bool carry = seq != lastCarried;
            const std::uint64_t before = FixtureTestAccess::processCalls(processor_);
            const tresult result = host_.processBlock(
                carry ? std::optional<ParamValue>(gainValue_.load(std::memory_order_relaxed)) : std::nullopt);
            if (result != kResultOk)
                processFailed_.store(true, std::memory_order_release);
            if (carry) {
                callsBefore_ = before;
                callsAfter_ = FixtureTestAccess::processCalls(processor_);
                lastCarried = seq;
                carriedSeq_.store(seq, std::memory_order_release);
            }
            blocks_.fetch_add(1, std::memory_order_acq_rel);
            if (oneShot_ && !oneShotDone_.load(std::memory_order_relaxed)) {
                oneShot_();
                oneShotDone_.store(true, std::memory_order_release);
            }
            std::this_thread::yield();
        }
    }

    ThreadsProcessHost& host_;
    FixtureProcessor& processor_;
    std::function<void()> oneShot_;
    std::thread::id audioThread_;   // written before started_ (release), read after it (acquire)
    std::atomic<bool> started_{false};
    std::atomic<bool> stop_{false};
    std::atomic<bool> oneShotDone_{false};
    std::atomic<bool> processFailed_{false};
    std::atomic<std::uint64_t> blocks_{0};
    std::atomic<ParamValue> gainValue_{0.0};
    std::atomic<std::uint32_t> gainSeq_{0};
    std::atomic<std::uint32_t> carriedSeq_{0};
    std::uint64_t callsBefore_ = 0;   // written before carriedSeq_ (release), read after it (acquire)
    std::uint64_t callsAfter_ = 0;
    std::thread thread_;
};

// ------------------------------------------------------------------------------
// Processor state: gain (float) then bypass (int32), little-endian (tasks.md T082)
// ------------------------------------------------------------------------------

std::string processorStateBytes(FixtureProcessor& processor) {
    const IPtr<Steinberg::MemoryStream> stream = Steinberg::owned(new Steinberg::MemoryStream());
    REQUIRE(processor.getState(stream) == kResultOk);
    if (stream->getSize() <= 0 || stream->getData() == nullptr)
        return {};
    return {stream->getData(), static_cast<std::size_t>(stream->getSize())};
}

struct ProcessorStateValues {
    float gain = 0.0f;
    int32 bypass = 0;
};

ProcessorStateValues decodeProcessorState(std::string bytes) {
    const IPtr<Steinberg::MemoryStream> stream =
        Steinberg::owned(new Steinberg::MemoryStream(bytes.data(), static_cast<Steinberg::TSize>(bytes.size())));
    Steinberg::IBStreamer streamer(stream, kLittleEndian);
    ProcessorStateValues values;
    REQUIRE(streamer.readFloat(values.gain));
    REQUIRE(streamer.readInt32(values.bypass));
    return values;
}

void printOwnDs7Line(std::string_view caseName, std::uint64_t checkedDelta, std::uint64_t violationDelta) {
    std::cout << R"(P3-04-RESULT {"case":")" << caseName << R"(","checkedDelta":)" << checkedDelta
              << ",\"violationDelta\":" << violationDelta << R"(,"mode":"own"})" << '\n';
}

constexpr std::array<IssueStep, 2> kAlternatingSelects{{
    {.elementId = "main.about_tab", .action = ActionType::Select, .settleAfter = false},
    {.elementId = "main.controls_tab", .action = ActionType::Select, .settleAfter = false},
}};

// FR-090's mutating operations. The controls-page operations are checked against the snapshot when they are issued
// (step 7, element available), so the cycle settles after selecting the controls tab: the selection is applied and
// published before the first controls-page request. Every other operation is pipelined (at most K in flight).
constexpr std::array<IssueStep, 8> kFr090Cycle{{
    {.elementId = "main.controls_tab", .action = ActionType::Select, .settleAfter = true},
    {.elementId = "controls.mode_popup", .action = ActionType::Open, .settleAfter = false},
    {.elementId = "controls.gain_control", .action = ActionType::Highlight, .settleAfter = false},
    {.elementId = "controls.gain_control.tooltip", .action = ActionType::ShowTooltip, .settleAfter = false},
    {.elementId = "controls.gain_control.tooltip", .action = ActionType::HideTooltip, .settleAfter = false},
    {.elementId = "controls.gain_control", .action = ActionType::ClearHighlight, .settleAfter = false},
    {.elementId = "controls.mode_popup", .action = ActionType::Close, .settleAfter = false},
    {.elementId = "main.about_tab", .action = ActionType::Select, .settleAfter = false},
}};

} // namespace

// ------------------------------------------------------------------------------
// FR-048, SC-005: requests from two non-UI threads; every view mutation on the UI thread
// ------------------------------------------------------------------------------

TEST_CASE("KrateDemoFixture_UiThreadDispatch", "[krate-demo][fixture][threads]") {
    FixtureDs7DeltaGuard guard;
    FixtureSession session;
    session.openEditor();
    FixtureController& controller = session.controller();
    const std::thread::id uiThread = std::this_thread::get_id();
    REQUIRE(FixtureTestAccess::uiThread(controller) == uiThread);
    session.receiver().clear();

    std::atomic<bool> abort{false};
    std::atomic<int> finished{0};
    IssuerCounts countsA;
    IssuerCounts countsB;
    std::thread::id threadA;
    std::thread::id threadB;
    {
        ScopedWorker workerA(abort, [&] {
            threadA = std::this_thread::get_id();
            countsA = runIssuerOffUi(session, kAlternatingSelects, kDispatchOperationsPerThread, kIssuerMaxInFlight,
                                     abort);
            finished.fetch_add(1, std::memory_order_acq_rel);
        });
        ScopedWorker workerB(abort, [&] {
            threadB = std::this_thread::get_id();
            countsB = runIssuerOffUi(session, kAlternatingSelects, kDispatchOperationsPerThread, kIssuerMaxInFlight,
                                     abort);
            finished.fetch_add(1, std::memory_order_acq_rel);
        });
        while (finished.load(std::memory_order_acquire) < 2) {
            session.drain();
            std::this_thread::yield();
        }
        workerA.join();
        workerB.join();
    }

    REQUIRE(threadA != uiThread);
    REQUIRE(threadB != uiThread);
    requireIssuerCounts(countsA, kDispatchOperationsPerThread);
    requireIssuerCounts(countsB, kDispatchOperationsPerThread);
    REQUIRE(FixtureTestAccess::lastDrainThread(controller) == uiThread);
    for (const FixtureRecordingReceiver::Record& record : session.receiver().records())
        REQUIRE(record.thread == uiThread);
    guard.requireClean();
}

// ------------------------------------------------------------------------------
// DS7, SC-005: the check has teeth (own assertion; never excluded by a tag)
// ------------------------------------------------------------------------------

TEST_CASE("KrateDemoFixture_UiThreadCheckDetectsViolation", "[krate-demo][fixture][threads]") {
    FixtureSession session;
    session.openEditor();
    FixtureController& controller = session.controller();

    const std::uint64_t violationsAtStart = FixtureTestAccess::uiThreadViolations();
    const std::uint64_t checkedAtStart = FixtureTestAccess::checkedMutations();

    // The same mutation site on the UI thread: checked, no violation.
    FixtureTestAccess::mutateFromThisThread(controller);
    REQUIRE(FixtureTestAccess::uiThreadViolations() == violationsAtStart);
    REQUIRE(FixtureTestAccess::checkedMutations() > checkedAtStart);

    {
        ScopedExpectedUiThreadViolation expected;
        std::thread other([&controller] { FixtureTestAccess::mutateFromThisThread(controller); });
        other.join();
    }

    const std::uint64_t violationDelta = FixtureTestAccess::uiThreadViolations() - violationsAtStart;
    const std::uint64_t checkedDelta = FixtureTestAccess::checkedMutations() - checkedAtStart;
    printOwnDs7Line("KrateDemoFixture_UiThreadCheckDetectsViolation", checkedDelta, violationDelta);
    REQUIRE(violationDelta == 1u);
    REQUIRE(checkedDelta >= 2u);
}

// ------------------------------------------------------------------------------
// FR-049, FR-054, SC-006: the audio thread takes no presentation lock while 1,000 operations run
// ------------------------------------------------------------------------------

TEST_CASE("KrateDemoFixture_AudioThreadTakesNoPresentationLock", "[krate-demo][fixture][threads]") {
    FixtureDs7DeltaGuard guard;
    FixtureSession session;
    session.openEditor();
    FixtureController& controller = session.controller();
    FixtureProcessor& processor = session.processor();

    FixtureTrackedMutex& snapshotLock = FixtureTestAccess::snapshotLock(controller);
    FixtureTrackedMutex& dispatcherLock = FixtureTestAccess::dispatcherLock(controller);
    const FixtureLockStats snapshotBefore = snapshotLock.stats();
    const FixtureLockStats dispatcherBefore = dispatcherLock.stats();
    const std::uint64_t callsBefore = FixtureTestAccess::processCalls(processor);

    ThreadsProcessHost host(processor);
    FixtureIssuerResult result;
    std::uint64_t blocksDuringRun = 0;
    {
        ThreadsAudioLoop audio(host, processor);
        REQUIRE(audio.audioThread() != std::this_thread::get_id());
        const std::uint64_t blocksAtStart = audio.blocks();
        result = runIssuerWhileDraining(
            session, FixtureIssuerOptions{.operations = kIssuerOperations, .maxInFlight = static_cast<int>(kIssuerMaxInFlight), .hangGuard = kHangGuard});
        blocksDuringRun = audio.blocks() - blocksAtStart;
        audio.stop();
        REQUIRE_FALSE(audio.processFailed());
    }

    const FixtureLockStats snapshotAfter = snapshotLock.stats();
    const FixtureLockStats dispatcherAfter = dispatcherLock.stats();
    const std::uint64_t snapshotAudio = snapshotAfter.audioAcquisitions - snapshotBefore.audioAcquisitions;
    const std::uint64_t dispatcherAudio = dispatcherAfter.audioAcquisitions - dispatcherBefore.audioAcquisitions;
    const std::uint64_t snapshotOther = snapshotAfter.otherAcquisitions - snapshotBefore.otherAcquisitions;
    const std::uint64_t dispatcherOther = dispatcherAfter.otherAcquisitions - dispatcherBefore.otherAcquisitions;
    INFO("snapshot lock: audio " << snapshotAudio << ", other " << snapshotOther << "; dispatcher lock: audio "
                                 << dispatcherAudio << ", other " << dispatcherOther << "; blocks during the run "
                                 << blocksDuringRun);

    // The audio thread really ran beside the issuer, so its zero below is not vacuous.
    REQUIRE(blocksDuringRun >= 1u);
    REQUIRE(FixtureTestAccess::processCalls(processor) > callsBefore);
    REQUIRE(snapshotAudio == 0u);
    REQUIRE(dispatcherAudio == 0u);
    REQUIRE(snapshotOther >= static_cast<std::uint64_t>(kIssuerOperations));
    REQUIRE(dispatcherOther >= static_cast<std::uint64_t>(kIssuerOperations));
    REQUIRE(result.completed == kIssuerOperations);
    REQUIRE(result.rejected == 0);
    REQUIRE(result.failed == 0);
    REQUIRE(result.tooManyPending == 0);
    guard.requireClean();
}

// ------------------------------------------------------------------------------
// FR-054 negative control: the lock-identity seam sees an audio-thread acquisition
// ------------------------------------------------------------------------------

TEST_CASE("KrateDemoFixture_LockSeamDetectsAudioThreadAcquisition", "[krate-demo][fixture][threads]") {
    FixtureDs7DeltaGuard guard(Ds7Mode::ViolationsOnly);   // no view mutation
    FixtureSession session;
    FixtureController& controller = session.controller();
    FixtureProcessor& processor = session.processor();

    FixtureTrackedMutex& snapshotLock = FixtureTestAccess::snapshotLock(controller);
    FixtureTrackedMutex& dispatcherLock = FixtureTestAccess::dispatcherLock(controller);
    const FixtureLockStats snapshotBefore = snapshotLock.stats();
    const FixtureLockStats dispatcherBefore = dispatcherLock.stats();

    ThreadsProcessHost host(processor);
    {
        // Test-only: from inside the audio loop, each presentation lock once.
        ThreadsAudioLoop audio(host, processor, [&snapshotLock, &dispatcherLock] {
            snapshotLock.lock();
            snapshotLock.unlock();
            dispatcherLock.lock();
            dispatcherLock.unlock();
        });
        const auto deadline = std::chrono::steady_clock::now() + kHangGuard;
        while (!audio.oneShotDone() && std::chrono::steady_clock::now() < deadline)
            std::this_thread::yield();
        const bool done = audio.oneShotDone();
        audio.stop();
        REQUIRE(done);
    }

    const std::uint64_t snapshotAudio =
        snapshotLock.stats().audioAcquisitions - snapshotBefore.audioAcquisitions;
    const std::uint64_t dispatcherAudio =
        dispatcherLock.stats().audioAcquisitions - dispatcherBefore.audioAcquisitions;
    INFO("snapshot lock audio acquisitions " << snapshotAudio << ", dispatcher lock " << dispatcherAudio);
    REQUIRE(snapshotAudio >= 1u);
    REQUIRE(dispatcherAudio >= 1u);
    guard.requireClean();
}

// ------------------------------------------------------------------------------
// FR-090: automation through both parameter paths while the FR-054 issuer runs FR-090's operations
// ------------------------------------------------------------------------------

TEST_CASE("KrateDemoFixture_AutomationDuringPresentation", "[krate-demo][fixture][threads]") {
    FixtureDs7DeltaGuard guard;
    FixtureSession session;
    session.openEditor();
    FixtureController& controller = session.controller();
    FixtureProcessor& processor = session.processor();

    const ParamValue controllerBypassBefore = controller.getParamNormalized(kBypassId);
    const ProcessorStateValues processorBefore = decodeProcessorState(processorStateBytes(processor));

    ThreadsProcessHost host(processor);
    IssuerCounts counts;
    int controllerSends = 0;
    int visibleSliderChecks = 0;
    int processorSends = 0;
    ParamValue lastProcessorGain = 0.0;
    {
        ThreadsAudioLoop audio(host, processor);
        std::atomic<bool> abort{false};
        std::atomic<bool> issuerDone{false};
        ScopedWorker issuer(abort, [&] {
            counts = runIssuerOffUi(session, kFr090Cycle, kIssuerOperations, kIssuerMaxInFlight, abort);
            issuerDone.store(true, std::memory_order_release);
        });

        std::size_t k = 0;
        while (!issuerDone.load(std::memory_order_acquire)) {
            // The controller's path, on the UI thread; the slider is read once the UI thread has drained.
            const ParamValue controllerGain = gainValueAt(k);
            REQUIRE(controller.setParamNormalized(kGainId, controllerGain) == kResultOk);
            ++controllerSends;
            session.drain();
            const FixtureViewState views = FixtureTestAccess::views(controller);
            if (views.controlsPageVisible) {
                REQUIRE(views.gainSliderValue ==
                        Catch::Approx(controller.getParamNormalized(kGainId)).margin(kSliderTolerance));
                ++visibleSliderChecks;
            }

            // The processor's path: the input parameter changes of one process() call.
            const ParamValue processorGain = gainValueAt(k * 5u + 17u);
            const ThreadsAudioLoop::CarriedGain carried = audio.sendGain(processorGain);
            REQUIRE(carried.carried);
            REQUIRE(carried.callsAfter > carried.callsBefore);
            REQUIRE(FixtureTestAccess::processCalls(processor) >= carried.callsAfter);
            REQUIRE(FixtureTestAccess::appliedGain(processor) ==
                    Catch::Approx(controller.normalizedParamToPlain(kGainId, processorGain)).margin(kGainTolerance));
            lastProcessorGain = processorGain;
            ++processorSends;
            ++k;
        }
        issuer.join();
        audio.stop();
        REQUIRE_FALSE(audio.processFailed());
    }

    INFO("controller sends " << controllerSends << ", visible slider checks " << visibleSliderChecks
                             << ", processor sends " << processorSends);
    requireIssuerCounts(counts, kIssuerOperations);
    REQUIRE(processorSends >= 1);
    REQUIRE(visibleSliderChecks >= 1);

    // Again at the end, with the controls page selected.
    Presentation::ActionRequest selectControls;
    selectControls.elementId = std::string(kControlsTab);
    selectControls.action = ActionType::Select;
    performAndComplete(session, selectControls);
    const ParamValue finalGain = gainValueAt(41);
    REQUIRE(controller.setParamNormalized(kGainId, finalGain) == kResultOk);
    session.drain();
    const FixtureViewState finalViews = FixtureTestAccess::views(controller);
    REQUIRE(finalViews.controlsPageVisible);
    REQUIRE(finalViews.gainSliderValue == Catch::Approx(finalGain).margin(kSliderTolerance));

    // Bypass: the test sent none, so neither path changed it; the processor kept the last gain it was sent.
    REQUIRE(controller.getParamNormalized(kBypassId) == controllerBypassBefore);
    const ProcessorStateValues processorAfter = decodeProcessorState(processorStateBytes(processor));
    REQUIRE(processorAfter.bypass == processorBefore.bypass);
    REQUIRE(static_cast<double>(processorAfter.gain) ==
            Catch::Approx(controller.normalizedParamToPlain(kGainId, lastProcessorGain)).margin(kGainTolerance));
    guard.requireClean();
}

// ------------------------------------------------------------------------------
// FR-040: a sweep of every advertised action changes no parameter and no component state
// ------------------------------------------------------------------------------

TEST_CASE("KrateDemoFixture_PresentationDoesNotChangeParameters", "[krate-demo][fixture][threads]") {
    FixtureDs7DeltaGuard guard;
    FixtureSession session;
    session.openEditor();
    FixtureController& controller = session.controller();
    FixtureProcessor& processor = session.processor();

    // Non-default values through both host paths first, so a presentation operation that reset them would show.
    constexpr ParamValue kGain = 0.375;
    constexpr ParamValue kBypass = 1.0;
    ThreadsProcessHost host(processor);
    REQUIRE(host.processBlock(kGain, kBypass) == kResultOk);
    REQUIRE(controller.setParamNormalized(kGainId, kGain) == kResultOk);
    REQUIRE(controller.setParamNormalized(kBypassId, kBypass) == kResultOk);

    const ParamValue gainBefore = controller.getParamNormalized(kGainId);
    const ParamValue bypassBefore = controller.getParamNormalized(kBypassId);
    const std::string stateBefore = processorStateBytes(processor);
    REQUIRE_FALSE(stateBefore.empty());

    const auto requireUnchanged = [&] {
        REQUIRE(controller.getParamNormalized(kGainId) == gainBefore);
        REQUIRE(controller.getParamNormalized(kBypassId) == bypassBefore);
        REQUIRE(processorStateBytes(processor) == stateBefore);
    };

    const Presentation::SchemaResponse schema = session.schema();
    REQUIRE(schema.result.has_value());
    std::optional<std::string> style;
    if (!requireValue(schema.result).highlightStyles.empty())
        style = requireValue(schema.result).highlightStyles.front();

    int swept = 0;
    for (const Presentation::ElementDefinition& element : requireValue(schema.result).elements) {
        for (const ActionType action : element.actions) {
            makeVisible(session, element.elementId);
            Presentation::ActionRequest request;
            request.elementId = element.elementId;
            request.action = action;
            if (action == ActionType::Highlight && style)
                request.arguments = Presentation::HighlightArguments{.style = style, .durationMs = std::nullopt};
            performAndComplete(session, request);
            requireUnchanged();
            ++swept;
        }
    }
    REQUIRE(swept >= 1);

    // The two element-free mutating operations.
    const Presentation::ActionResponse cleared = session.clearAll();
    REQUIRE((cleared.status == OperationStatus::Accepted || cleared.status == OperationStatus::Pending));
    REQUIRE(session.waitTerminal(cleared.operationId).status == OperationStatus::Completed);
    requireUnchanged();
    const Presentation::ActionResponse reset = session.reset();
    REQUIRE((reset.status == OperationStatus::Accepted || reset.status == OperationStatus::Pending));
    REQUIRE(session.waitTerminal(reset.operationId).status == OperationStatus::Completed);
    requireUnchanged();
    guard.requireClean();
}

} // namespace Krate::DemoFixture::Test
