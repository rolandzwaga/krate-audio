// Krate Demo fixture tests: the popup's in-frame realisation (specs/krate-demo-phase3 tasks.md T069; plan §7.1 row
// KrateDemoFixture_PopupRealisations; FR-061). The positive half at run time: `open` and `close` of controls.mode_popup,
// each issued from a non-UI request thread, attach and detach one FixtureOverlayPopup in the headless frame, counted by
// its open / close counter, with the state equal to the views after each drain. The negative half (the fixture's popup
// path never reaches COptionMenu::popup) is static: fixture-isolation.test.mjs (T072, plan §7.3).

#include "fixture_test_optional.h"
#include "fixture_test_support.h"

#include "fixture_overlays.h"

#include <catch2/catch_test_macros.hpp>

#include <future>
#include <thread>

namespace Krate::DemoFixture::Test {

namespace {

struct RequestThreadReply {
    Presentation::ActionResponse response;
    std::thread::id thread;
};

// One perform_presentation_action issued from a new request thread. The UI thread blocks on the future meanwhile, so
// the typed call's own assertions never run beside another assertion, and a failed one is rethrown here by get().
RequestThreadReply performOnRequestThread(FixtureSession& session, const Presentation::ActionRequest& request) {
    auto future = std::async(std::launch::async, [&session, &request] {
        return RequestThreadReply{.response = session.perform(request), .thread = std::this_thread::get_id()};
    });
    return future.get();
}

Presentation::ActionRequest popupRequest(Presentation::ActionType action) {
    Presentation::ActionRequest request;
    request.elementId = "controls.mode_popup";
    request.action = action;
    return request;
}

void requireAcceptedFromRequestThread(const RequestThreadReply& reply, std::thread::id uiThread) {
    REQUIRE(reply.thread != uiThread);
    REQUIRE_FALSE(reply.response.error.has_value());
    REQUIRE((reply.response.status == Presentation::OperationStatus::Accepted ||
             reply.response.status == Presentation::OperationStatus::Pending));
}

void requireCompleted(FixtureSession& session, Presentation::OperationId operationId) {
    const Presentation::OperationStatusResponse status = session.status(operationId);
    REQUIRE(status.result.has_value());
    REQUIRE(requireValue(status.result).status == Presentation::OperationStatus::Completed);
}

} // namespace

TEST_CASE("KrateDemoFixture_PopupRealisations", "[krate-demo][fixture][popup]") {
    FixtureDs7DeltaGuard ds7;
    FixtureSession session;   // explicit drain seam: the test thread is the UI thread and drains
    session.openEditor();     // headless: no platform frame (FR-061)
    FixtureController& controller = session.controller();
    const std::thread::id uiThread = FixtureTestAccess::uiThread(controller);
    REQUIRE(uiThread == std::this_thread::get_id());

    const int opensBefore = FixtureTestAccess::overlayPopupOpens();
    const int closesBefore = FixtureTestAccess::overlayPopupCloses();
    REQUIRE(FixtureTestAccess::frameOverlayCount<FixtureOverlayPopup>(controller) == 0);

    // open, from a request thread; the drain on the UI thread attaches the overlay.
    const RequestThreadReply opened = performOnRequestThread(session, popupRequest(Presentation::ActionType::Open));
    requireAcceptedFromRequestThread(opened, uiThread);
    session.drain();
    requireCompleted(session, opened.response.operationId);
    REQUIRE(FixtureTestAccess::frameOverlayCount<FixtureOverlayPopup>(controller) == 1);
    REQUIRE(FixtureTestAccess::overlayPopupOpens() - opensBefore == 1);
    REQUIRE(FixtureTestAccess::overlayPopupCloses() - closesBefore == 0);
    requireStateEqualsViews(session);

    // close, from a request thread; the drain on the UI thread detaches it.
    const RequestThreadReply closed = performOnRequestThread(session, popupRequest(Presentation::ActionType::Close));
    requireAcceptedFromRequestThread(closed, uiThread);
    session.drain();
    requireCompleted(session, closed.response.operationId);
    REQUIRE(FixtureTestAccess::frameOverlayCount<FixtureOverlayPopup>(controller) == 0);
    REQUIRE(FixtureTestAccess::overlayPopupOpens() - opensBefore == 1);
    REQUIRE(FixtureTestAccess::overlayPopupCloses() - closesBefore == 1);
    requireStateEqualsViews(session);

    ds7.requireClean();
}

} // namespace Krate::DemoFixture::Test
