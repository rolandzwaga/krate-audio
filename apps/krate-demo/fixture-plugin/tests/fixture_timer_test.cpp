// Krate Demo fixture tests: timer-driven completion and timeout on Win32 (specs/krate-demo-phase3 tasks.md T069; plan
// §7.1 row KrateDemoFixture_TimerDrivenCompletionWin32; FR-041, FR-058, SC-009, P3-10).
// No drain seam: the editor's real CVSTGUITimer drains the queue. The Win32 timer is a thread timer
// (SetTimer(nullptr, 0, ...), vstgui4/vstgui/lib/platform/win32/wintimer.cpp:38), delivered only to the thread that
// created it, so the test thread (the UI thread) pumps its own message queue. The 10 s deadline is a hang guard, not a
// timing bar.

#include "fixture_test_optional.h"
#include "fixture_test_support.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <functional>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <thread>

namespace Krate::DemoFixture::Test {

namespace {

using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

constexpr std::chrono::seconds kDeadline{10};   // FR-058: a hang guard, not a timing bar

bool isTerminal(Presentation::OperationStatus status) {
    return status == Presentation::OperationStatus::Completed || status == Presentation::OperationStatus::Failed ||
           status == Presentation::OperationStatus::Cancelled;
}

// Pumps this thread's queue (PeekMessageW / TranslateMessage / DispatchMessageW) and asks done() after each pass, until
// done() answers true or the deadline passes. Nothing else runs: no explicit drain, no further request.
bool pumpUntil(const std::function<bool()>& done, Clock::time_point deadline) {
    for (;;) {
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE) != 0) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        if (done())
            return true;
        if (Clock::now() >= deadline)
            return false;
        std::this_thread::sleep_for(1ms);
    }
}

// The operation's record once it is terminal (a query: answered from the snapshot, never drains).
std::optional<Presentation::OperationRecord> terminalRecord(FixtureSession& session,
                                                            Presentation::OperationId operationId) {
    const Presentation::OperationStatusResponse response = session.status(operationId);
    if (!response.result.has_value() || !isTerminal(response.result->status))
        return std::nullopt;
    return response.result;
}

// The operation's one terminal event (action_completed or action_failed), once the receiver has it.
std::optional<FixtureRecordingReceiver::Record> terminalEvent(FixtureSession& session,
                                                              Presentation::OperationId operationId) {
    for (const FixtureRecordingReceiver::Record& record : session.receiver().records()) {
        if (!record.event.has_value() || record.event->operationId != operationId)
            continue;
        if (record.event->type == Presentation::EventType::ActionCompleted ||
            record.event->type == Presentation::EventType::ActionFailed)
            return record;
    }
    return std::nullopt;
}

Presentation::ActionRequest selectRequest(const char* elementId) {
    Presentation::ActionRequest request;
    request.elementId = elementId;
    request.action = Presentation::ActionType::Select;
    return request;
}

} // namespace

TEST_CASE("KrateDemoFixture_TimerDrivenCompletionWin32", "[krate-demo][fixture][timer]") {
    // The injected clock of the timeout row (DS6). Declared before the session, so it outlives every reader.
    std::atomic<Clock::rep> injectedTicks{0};

    FixtureDs7DeltaGuard ds7;
    FixtureSession session(FixtureSession::Drain::Timer);
    FixtureController& controller = session.controller();
    FixtureTestSeams& seams = FixtureTestAccess::seams(controller);
    REQUIRE(seams.drain == DrainTrigger::Timer);   // no drain seam (FR-058)
    seams.applyDelay = 50ms;

    session.openEditor();   // headless; the editor's open hook creates the drain timer on this thread (FR-058)
    const std::thread::id uiThread = FixtureTestAccess::uiThread(controller);
    REQUIRE(uiThread == std::this_thread::get_id());

    // Row 1: a delayed operation completes through the real timer, with no explicit drain.
    const Clock::time_point issuedAt = Clock::now();
    const Presentation::ActionResponse delayed = session.perform(selectRequest("main.about_tab"));
    REQUIRE_FALSE(delayed.error.has_value());
    REQUIRE((delayed.status == Presentation::OperationStatus::Accepted ||
             delayed.status == Presentation::OperationStatus::Pending));

    std::optional<Presentation::OperationRecord> completion;
    const bool completedInTime = pumpUntil(
        [&] {
            completion = terminalRecord(session, delayed.operationId);
            return completion.has_value();
        },
        issuedAt + kDeadline);
    if (!completedInTime)
        FAIL("the delayed select did not reach a terminal status within the 10 s deadline (FR-058 hang guard)");
    const auto completionMs = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - issuedAt).count();
    REQUIRE(requireValue(completion).status == Presentation::OperationStatus::Completed);
    REQUIRE_FALSE(requireValue(completion).error.has_value());

    const std::thread::id drainThread = FixtureTestAccess::lastDrainThread(controller);
    REQUIRE(drainThread == uiThread);

    const Presentation::StateResponse afterSelect = session.state();
    REQUIRE(afterSelect.result.has_value());
    REQUIRE(requireValue(afterSelect.result).state.selectedTab == std::optional<std::string>{"main.about_tab"});
    requireStateEqualsViews(session);

    // Row 2 (FR-041, "and by the editor's timer"): timeoutMs 50 under a longer apply delay; the injected clock is
    // advanced past timeoutMs and short of the apply delay; only the message pump runs after that.
    injectedTicks.store(Clock::now().time_since_epoch().count());
    seams.clock = [&injectedTicks] { return Clock::time_point(Clock::duration(injectedTicks.load())); };
    seams.applyDelay = 2000ms;

    Presentation::ActionRequest timed = selectRequest("main.controls_tab");
    timed.timeoutMs = 50;
    const Clock::time_point timedIssuedAt = Clock::now();
    const Presentation::ActionResponse timedResponse = session.perform(timed);
    REQUIRE_FALSE(timedResponse.error.has_value());
    REQUIRE((timedResponse.status == Presentation::OperationStatus::Accepted ||
             timedResponse.status == Presentation::OperationStatus::Pending));

    injectedTicks.fetch_add(std::chrono::duration_cast<Clock::duration>(100ms).count());

    std::optional<Presentation::OperationRecord> timedOut;
    std::optional<FixtureRecordingReceiver::Record> timeoutEvent;
    const bool timedOutInTime = pumpUntil(
        [&] {
            timedOut = terminalRecord(session, timedResponse.operationId);
            timeoutEvent = terminalEvent(session, timedResponse.operationId);
            return timedOut.has_value() && timeoutEvent.has_value();
        },
        timedIssuedAt + kDeadline);
    if (!timedOutInTime)
        FAIL("the timed-out select and its terminal event did not arrive within the 10 s deadline (FR-058 hang guard)");

    const auto& timedOutRecord = requireValue(timedOut);
    REQUIRE(timedOutRecord.status == Presentation::OperationStatus::Failed);
    const auto& timedOutError = requireValue(timedOutRecord.error);
    REQUIRE(timedOutError.code == Presentation::ErrorCode::OperationTimeout);
    const auto& timeoutRecord = requireValue(timeoutEvent);
    REQUIRE(timeoutRecord.thread == uiThread);
    const auto& timeoutPayload = requireValue(timeoutRecord.event);
    REQUIRE(timeoutPayload.type == Presentation::EventType::ActionFailed);
    REQUIRE(requireValue(timeoutPayload.error).code == Presentation::ErrorCode::OperationTimeout);
    requireStateEqualsViews(session);

    std::ostringstream line;
    line << R"(P3-10-RESULT {"case":"KrateDemoFixture_TimerDrivenCompletionWin32","completedWithinDeadline":true)"
         << ",\"completionMs\":" << completionMs
         << ",\"deadlineMs\":" << std::chrono::duration_cast<std::chrono::milliseconds>(kDeadline).count()
         << R"(,"completionStatus":")" << Presentation::toWireName(requireValue(completion).status) << "\""
         << ",\"drainThreadIsUi\":" << (drainThread == uiThread ? "true" : "false")
         << R"(,"timeoutRow":{"status":")" << Presentation::toWireName(timedOutRecord.status) << "\""
         << R"(,"reason":")" << Presentation::toWireName(timedOutError.code) << "\""
         << ",\"terminalEventOnUiThread\":" << (timeoutRecord.thread == uiThread ? "true" : "false") << "}}";
    std::cout << line.str() << '\n';

    ds7.requireClean();
}

} // namespace Krate::DemoFixture::Test
