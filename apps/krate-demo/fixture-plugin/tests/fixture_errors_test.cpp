// Krate Demo fixture tests: error precedence (specs/krate-demo-phase3 tasks.md T065; plan §7.1 row
// KrateDemoFixture_ErrorPrecedence; FR-031). One row per reachable check step of presentation-api.md "Errors"
// (:580-630): each row is a request that fails two steps, and the lowest step's code must win. Every row is issued from
// a non-UI request thread while the UI thread is held; its error must come back while the UI thread is still held (no
// drain in between: "return the error at once"), inside a 10 s hang guard. Each row also issues a control request that
// fails only the row's higher step, so a row whose second failure is not real cannot pass. Step 8 (capacity) is the
// highest step, so it is never the lowest of two; it is the higher step of the step-7 row.
// EXPECTED RED until T090, T091, T092 (and T087 underneath).

#include "fixture_test_optional.h"
#include "fixture_test_support.h"
#include "fixture_test_thread.h"

#include "presentation/presentation_wire_codec.h"

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <future>
#include <latch>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace Krate::DemoFixture::Test {

namespace {

constexpr std::chrono::seconds kHangGuard{10};   // a hang guard per row, not a timing bar
constexpr std::string_view kUndeclaredStyle = "undeclared_style";

// Shared with the request thread, so a thread left behind by the hang guard never writes to a dead frame. The session
// itself is a stack object: after a hang the case has already failed.
struct HeldCalls {
    std::latch released{1};   // counted down by the UI thread only after the request thread returned
    std::promise<void> returned;
    std::vector<std::string> requests;
    std::vector<FixtureTransportReply> replies;
    bool latchHeldOnReturn = false;
};

// Issues every request of `requests` to perform_presentation_action on one new non-UI thread while this thread (the
// UI thread) is held. Returns the replies; `heldOnReturn` says whether all of them came back while it was held.
std::vector<FixtureTransportReply> performWhileUiThreadHeld(FixtureSession& session, std::vector<std::string> requests,
                                                            bool& heldOnReturn) {
    auto calls = std::make_shared<HeldCalls>();
    calls->requests = std::move(requests);
    std::future<void> returned = calls->returned.get_future();
    const std::string operation(
        Presentation::toWireName(Presentation::PresentationOperation::PerformPresentationAction));
    std::thread request([calls, operation, &session] {
        try {
            for (const std::string& document : calls->requests)
                calls->replies.push_back(session.call(operation, document));
            calls->latchHeldOnReturn = !calls->released.try_wait();
            calls->returned.set_value();
        } catch (...) {
            passExceptionTo(calls->returned);
        }
    });

    // The UI thread is held here: no drain can run until the request thread has returned.
    if (returned.wait_for(kHangGuard) != std::future_status::ready) {
        calls->released.count_down();
        request.detach();   // it holds its own reference to the shared state
        FAIL("a request did not return within the 10 s hang guard while the UI thread was held");
    }
    calls->released.count_down();
    request.join();
    returned.get();   // rethrows what the request thread threw
    heldOnReturn = calls->latchHeldOnReturn;
    return calls->replies;
}

nlohmann::json parseDocument(const FixtureTransportReply& reply) {
    return nlohmann::json::parse(reply.document, nullptr, false);
}

// error.<key> of a response document (an operation response or the error document) when it is a string, or "".
std::string errorMemberOf(const FixtureTransportReply& reply, const char* key) {
    const nlohmann::json json = parseDocument(reply);
    if (json.is_discarded() || !json.is_object() || !json.contains("error") || !json["error"].is_object() ||
        !json["error"].contains(key) || !json["error"][key].is_string())
        return {};
    return json["error"][key].get<std::string>();
}

std::string errorCodeOf(const FixtureTransportReply& reply) {
    return errorMemberOf(reply, "code");
}

std::string errorReasonOf(const FixtureTransportReply& reply) {
    return errorMemberOf(reply, "reason");
}

// A rejection answered at once: no accepted or pending status (an error document carries none; an operation response
// carries "failed").
bool answeredAsRejection(const FixtureTransportReply& reply) {
    const nlohmann::json json = parseDocument(reply);
    if (json.is_discarded() || !json.is_object())
        return false;
    return !json.contains("status") || json["status"] == "failed";
}

std::string expectedCode(Presentation::CheckStep step) {
    return std::string(Presentation::toWireName(Presentation::errorCodeForCheckStep(step)));
}

struct PrecedenceRow {
    Presentation::CheckStep lowest;
    Presentation::CheckStep higher;
    std::string request;          // fails `lowest` and `higher`
    std::string controlRequest;   // fails `higher` only; empty when no state makes it fail alone (step 2)
    std::string_view controlReason{};   // the control error's reason, when the step has one
};

// Runs one row on a request thread while the UI thread is held and checks it.
void checkRow(FixtureSession& session, const PrecedenceRow& row) {
    std::vector<std::string> requests{row.request};
    if (!row.controlRequest.empty())
        requests.push_back(row.controlRequest);
    bool heldOnReturn = false;
    const std::vector<FixtureTransportReply> replies = performWhileUiThreadHeld(session, requests, heldOnReturn);
    REQUIRE(replies.size() == requests.size());

    INFO("row: lowest step " << static_cast<int>(row.lowest) << ", higher step " << static_cast<int>(row.higher)
                             << "; request " << row.request << "; reply " << replies[0].document);
    CHECK(heldOnReturn);
    CHECK(replies[0].result == Steinberg::kResultOk);   // a contract failure is a document, never a tresult
    CHECK(answeredAsRejection(replies[0]));
    CHECK(errorCodeOf(replies[0]) == expectedCode(row.lowest));

    if (!row.controlRequest.empty()) {
        INFO("control request " << row.controlRequest << "; reply " << replies[1].document);
        CHECK(replies[1].result == Steinberg::kResultOk);
        CHECK(answeredAsRejection(replies[1]));
        CHECK(errorCodeOf(replies[1]) == expectedCode(row.higher));
        if (!row.controlReason.empty())
            CHECK(errorReasonOf(replies[1]) == row.controlReason);
    }
}

} // namespace

TEST_CASE("KrateDemoFixture_ErrorPrecedence", "[krate-demo][fixture][errors]") {
    FixtureDs7DeltaGuard guard(Ds7Mode::ViolationsOnly);
    FixtureSession session;
    using Presentation::CheckStep;

    // The schema revision for the guard row and the declared styles for the undeclared-style rows (editor-independent).
    const Presentation::SchemaResponse schema = session.schema();
    REQUIRE(schema.result.has_value());
    const std::int64_t otherRevision = requireValue(schema.result).schemaRevision + 1;
    REQUIRE(otherRevision <= Presentation::PresentationLimits::kMaxSchemaNumber);
    const Presentation::CapabilitiesResponse capabilities = session.capabilities();
    REQUIRE(capabilities.result.has_value());
    const std::vector<std::string>& styles = requireValue(capabilities.result).highlightStyles;
    REQUIRE(std::find(styles.begin(), styles.end(), kUndeclaredStyle) == styles.end());

    const std::string undeclaredStyleArgs = R"("arguments":{"style":")" + std::string(kUndeclaredStyle) + R"("})";

    // Step 2: no editor exists, and the element is not in the schema (step 4).
    REQUIRE_FALSE(session.editorOpen());
    checkRow(session, {.lowest = CheckStep::EditorExists, .higher = CheckStep::ElementKnown,
                       .request = R"({"elementId":"main.missing_tab","action":"select"})", .controlRequest = ""});

    // Editor open, default state: the controls page is shown, nothing is applied by these rows.
    session.openEditor();

    // Step 1: an unknown argument key, on an element that is not in the schema (step 4).
    checkRow(session, {.lowest = CheckStep::ShapeAndBounds, .higher = CheckStep::ElementKnown,
                       .request = R"({"elementId":"main.missing_tab","action":"highlight","arguments":{"colour":"red"}})",
                       .controlRequest = R"({"elementId":"main.missing_tab","action":"highlight"})"});

    // Step 3: a schemaRevision guard that differs, on an element that is not in the schema (step 4).
    checkRow(session, {.lowest = CheckStep::SchemaGuards, .higher = CheckStep::ElementKnown,
                       .request = R"({"elementId":"main.missing_tab","action":"select","schemaRevision":)" +
                           std::to_string(otherRevision) + "}",
                       .controlRequest = R"({"elementId":"main.missing_tab","action":"select"})"});

    // Step 4: an element that is not in the schema, with an undeclared highlight style (step 6).
    checkRow(session, {.lowest = CheckStep::ElementKnown, .higher = CheckStep::ArgumentValues,
                       .request = R"({"elementId":"controls.missing_control","action":"highlight",)" + undeclaredStyleArgs + "}",
                       .controlRequest = R"({"elementId":"controls.gain_control","action":"highlight",)" + undeclaredStyleArgs + "}"});

    // Step 5: the tooltip does not advertise highlight, and the style is undeclared (step 6).
    checkRow(session, {.lowest = CheckStep::ActionAdvertised, .higher = CheckStep::ArgumentValues,
                       .request = R"({"elementId":"controls.gain_control.tooltip","action":"highlight",)" + undeclaredStyleArgs +
                           "}",
                       .controlRequest = R"({"elementId":"main.controls_tab","action":"highlight",)" + undeclaredStyleArgs + "}"});

    // The about page hides the controls page, so its elements are unavailable (step 7).
    Presentation::ActionRequest selectAbout;
    selectAbout.elementId = "main.about_tab";
    selectAbout.action = Presentation::ActionType::Select;
    const Presentation::ActionResponse selected = session.perform(selectAbout);
    REQUIRE(selected.operationId != 0u);
    REQUIRE(session.waitTerminal(selected.operationId).status == Presentation::OperationStatus::Completed);

    // Step 6: an undeclared style on an element that is not available (step 7).
    checkRow(session, {.lowest = CheckStep::ArgumentValues, .higher = CheckStep::ElementAvailable,
                       .request = R"({"elementId":"controls.gain_control","action":"highlight",)" + undeclaredStyleArgs + "}",
                       .controlRequest = R"({"elementId":"controls.gain_control","action":"highlight"})"});

    // Fill the non-terminal capacity from a request thread (no drain runs until the rows are done): no-op selects of
    // the selected tab, each queued.
    const std::vector<std::string> fill(Presentation::PresentationLimits::kMaxNonTerminalOperations,
                                        R"({"elementId":"main.about_tab","action":"select"})");
    bool fillHeld = false;
    const std::vector<FixtureTransportReply> filled = performWhileUiThreadHeld(session, fill, fillHeld);
    REQUIRE(filled.size() == fill.size());
    Presentation::OperationId lastFilled = 0;
    for (const FixtureTransportReply& reply : filled) {
        const auto decoded = Presentation::Wire::decodeActionResponse(reply.document);
        REQUIRE(decoded.value.has_value());
        REQUIRE((requireValue(decoded.value).status == Presentation::OperationStatus::Accepted ||
                 requireValue(decoded.value).status == Presentation::OperationStatus::Pending));
        lastFilled = requireValue(decoded.value).operationId;
    }

    // Step 7: an unavailable element while the capacity is full (step 8). The control fails capacity alone.
    checkRow(session, {.lowest = CheckStep::ElementAvailable, .higher = CheckStep::Capacity,
                       .request = R"({"elementId":"controls.gain_control","action":"highlight"})",
                       .controlRequest = R"({"elementId":"main.controls_tab","action":"highlight"})", .controlReason = "too_many_pending_operations"});

    // Release the queued operations.
    REQUIRE(lastFilled != 0u);
    CHECK(session.waitTerminal(lastFilled).status == Presentation::OperationStatus::Completed);

    guard.requireClean();
}

} // namespace Krate::DemoFixture::Test
