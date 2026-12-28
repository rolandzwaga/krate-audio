// Krate Demo fixture tests: the seeded negatives of the interface table (specs/krate-demo-phase17 tasks.md T101; plan §7.2;
// FR-023 to FR-025, FR-039).

#include "fixture_conformance_support.h"

#include "fixture_ids.h"

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Krate::DemoFixture::Test {

namespace {

namespace Wire = Presentation::Wire;

using Presentation::ActionType;
using Presentation::ErrorCode;
using Presentation::PresentationOperation;
using RawAnswer = BrokenFixture::RawAnswer;
using RealCall = BrokenFixture::RealCall;

constexpr std::string_view kControlsTab = "main.controls_tab";
constexpr std::string_view kAboutTab = "main.about_tab";
constexpr std::string_view kHeaderSection = "main.header_section";

[[nodiscard]] bool isPerform(std::string_view operation) {
    return operation == Presentation::toWireName(PresentationOperation::PerformPresentationAction);
}

void acceptAnyVersionRange(BrokenFixture& broken) {
    broken.changeAnswers<Presentation::NegotiateResponse>(
        PresentationOperation::NegotiatePresentationVersion, [](Presentation::NegotiateResponse& response) {
            if (!response.error.has_value() || response.error->code != ErrorCode::UnsupportedApiVersion)
                return;
            response.error.reset();
            response.result = Presentation::kApiVersion;
        });
}

// Every document after the first has a label of its own, so any two that the probe compares differ.
void changeOneLabelAfterTheFirstSchema(BrokenFixture& broken) {
    broken.changeAnswers<Presentation::SchemaResponse>(
        PresentationOperation::GetPresentationSchema,
        [calls = std::size_t{0}](Presentation::SchemaResponse& response) mutable {
            if (++calls > 1 && response.result.has_value() && !response.result->elements.empty())
                response.result->elements.front().label += " " + std::to_string(calls);
        });
}

void breakOneIdentifier(BrokenFixture& broken) {
    broken.changeAnswers<Presentation::SchemaResponse>(
        PresentationOperation::GetPresentationSchema, [](Presentation::SchemaResponse& response) {
            if (!response.result.has_value())
                return;
            for (Presentation::ElementDefinition& element : response.result->elements) {
                if (element.elementId == kHeaderSection)
                    element.elementId = "main.header__section";   // no segment may hold "__"
            }
        });
}

void callUnknownElementsUnavailable(BrokenFixture& broken) {
    broken.changeAnswers<Presentation::ActionResponse>(
        PresentationOperation::PerformPresentationAction, [](Presentation::ActionResponse& response) {
            if (response.error.has_value() && response.error->code == ErrorCode::UnknownElement)
                response.error->code = ErrorCode::ElementUnavailable;
        });
}

// Steps 2 and 3 of the contract's precedence: without an editor, a wrong schemaRevision is what the answer names.
void checkTheGuardBeforeTheEditor(BrokenFixture& broken) {
    broken.changeCalls([](std::string_view operation, const std::string& request, const RealCall& real) {
        RawAnswer answer = real(operation, request);
        if (!isPerform(operation))
            return answer;
        const auto asked = Wire::decodeActionRequest(request);
        auto response = Wire::decodeActionResponse(answer.document);
        if (!asked.value.has_value() || !response.value.has_value() || !response.value->error.has_value())
            return answer;
        const auto guard = asked.value->schemaRevision;
        if (response.value->error->code != ErrorCode::EditorUnavailable || !guard.has_value() ||
            *guard == kFixtureSchemaRevision)
            return answer;
        Presentation::PresentationError higher;
        higher.code = ErrorCode::SchemaRevisionMismatch;
        higher.message = "the schema revision differs";
        higher.expectedSchemaRevision = guard;
        higher.actualSchemaRevision = kFixtureSchemaRevision;
        response.value->error = std::move(higher);
        answer.document = Wire::encodePresentationResponse(*response.value);
        return answer;
    });
}

// The refusal itself is the right one. The tab changes at once and not with the next tick of the probe.
void selectAnotherTabOnRefusal(BrokenFixture& broken) {
    broken.changeCalls([&session = broken.session(), tick = broken.hooks().tick](
                           std::string_view operation, const std::string& request, const RealCall& real) {
        RawAnswer answer = real(operation, request);
        if (!isPerform(operation))
            return answer;
        const auto response = Wire::decodeActionResponse(answer.document);
        if (!response.value.has_value() || !response.value->error.has_value())
            return answer;
        const FixtureViewState views = FixtureTestAccess::views(session.controller());
        if (!views.editorOpen)
            return answer;
        const std::string_view other = views.selectedTab == kControlsTab ? kAboutTab : kControlsTab;
        static_cast<void>(real(operation, Wire::encodePresentationRequest(
                                              TestSupport::detail::actionRequest(other, ActionType::Select))));
        tick();
        return answer;
    });
}

void leaveOutTheActualValue(BrokenFixture& broken) {
    broken.changeAnswers<Presentation::ActionResponse>(
        PresentationOperation::PerformPresentationAction, [](Presentation::ActionResponse& response) {
            if (!response.error.has_value() || response.error->code != ErrorCode::SchemaRevisionMismatch)
                return;
            response.error->actualSchemaRevision.reset();
            response.error->actualSchemaGeneration.reset();
        });
}

// The state query lets the tick that applies the open operation go first, and so answers with the state after it.
void waitForTheOpenOperation(BrokenFixture& broken) {
    broken.changeCalls([tick = broken.hooks().tick](std::string_view operation, const std::string& request,
                                                    const RealCall& real) {
        if (operation == Presentation::toWireName(PresentationOperation::GetPresentationState)) {
            const auto status = Wire::decodeLifecycleResponse(
                real(Presentation::toWireName(PresentationOperation::GetLifecycleStatus), Wire::encodeEmptyRequest())
                    .document);
            if (status.value.has_value() && status.value->result.has_value() &&
                status.value->result->nonTerminalOperations > 0)
                tick();
        }
        return real(operation, request);
    });
}

// The request is changed as text: one with a duration outside its bound does not decode.
void acceptOneMillisecondTooMany(BrokenFixture& broken) {
    broken.changeCalls([](std::string_view operation, const std::string& request, const RealCall& real) {
        constexpr std::string_view kOutside = "600001";
        const std::size_t place = isPerform(operation) ? request.find(kOutside) : std::string::npos;
        if (place == std::string::npos)
            return real(operation, request);
        std::string inside = request;
        inside.replace(place, kOutside.size(), "600000");
        return real(operation, inside);
    });
}

void putAnAddressIntoAnError(BrokenFixture& broken) {
    broken.changeAnswers<Presentation::ActionResponse>(
        PresentationOperation::PerformPresentationAction, [](Presentation::ActionResponse& response) {
            if (response.error.has_value())
                response.error->message += " at 0x7ff6a1b2c3d4";
        });
}

void putAnInternalNameIntoTheSchema(BrokenFixture& broken) {
    broken.changeAnswers<Presentation::SchemaResponse>(
        PresentationOperation::GetPresentationSchema,
        [name = broken.hooks().forbiddenNames.front()](Presentation::SchemaResponse& response) {
            if (response.result.has_value() && !response.result->elements.empty())
                response.result->elements.front().description = "Drawn by " + name;
        });
}

void putACoordinateIntoAnError(BrokenFixture& broken) {
    broken.changeAnswers<Presentation::ActionResponse>(
        PresentationOperation::PerformPresentationAction, [](Presentation::ActionResponse& response) {
            if (response.error.has_value())
                response.error->message += " at (120, 45)";
        });
}

// The label is in every schema from the first on, long before the probe can know the tag from the live editor.
void putAViewTagIntoTheSchema(BrokenFixture& broken) {
    constexpr std::int32_t kTag = 9100;
    std::function<TestSupport::FrameWalk()>& walk = broken.hooks().walkEditor;
    walk = [real = std::move(walk)] {
        TestSupport::FrameWalk found = real();
        if (!found.views.empty())
            found.views.front().tag = kTag;
        return found;
    };
    broken.changeAnswers<Presentation::SchemaResponse>(
        PresentationOperation::GetPresentationSchema, [](Presentation::SchemaResponse& response) {
            if (response.result.has_value() && !response.result->elements.empty())
                response.result->elements.front().description = "The view " + std::to_string(kTag);
        });
}

void answerUnknownOperations(BrokenFixture& broken) {
    broken.changeCalls([](std::string_view operation, const std::string& request, const RealCall& real) {
        if (Presentation::parseWireName<PresentationOperation>(operation).has_value())
            return real(operation, request);
        return real(Presentation::toWireName(PresentationOperation::GetLifecycleStatus), Wire::encodeEmptyRequest());
    });
}

} // namespace

std::vector<Negative> interfaceNegatives() {
    return {
        // plan §7.2, discovery.version
        {.name = "a version range without major 1 is accepted",
         .group = TestSupport::kInterfaceGroup,
         .expectedCheck = "discovery.version",
         .expectedElement = {},
         .breakIt = acceptAnyVersionRange},
        // FR-046, contract row FR-011
        {.name = "the second schema document differs in one label",
         .group = TestSupport::kInterfaceGroup,
         .expectedCheck = "schema.equal",
         .expectedElement = {},
         .breakIt = changeOneLabelAfterTheFirstSchema},
        // plan §7.2, schema.valid
        {.name = "an element has an identifier that breaks the rules",
         .group = TestSupport::kInterfaceGroup,
         .expectedCheck = "schema.valid",
         .expectedElement = {},
         .breakIt = breakOneIdentifier},
        // plan §7.2, errors.code
        {.name = "an unknown element is answered element_unavailable",
         .group = TestSupport::kInterfaceGroup,
         .expectedCheck = "errors.code",
         .expectedElement = {},
         .breakIt = callUnknownElementsUnavailable},
        // FR-046, contract row FR-029
        {.name = "the higher step's error is returned",
         .group = TestSupport::kInterfaceGroup,
         .expectedCheck = "errors.lowest_step",
         .expectedElement = {},
         .breakIt = checkTheGuardBeforeTheEditor},
        // plan §7.2, errors.state_unchanged
        {.name = "a refused request selects another tab",
         .group = TestSupport::kInterfaceGroup,
         .expectedCheck = "errors.state_unchanged",
         .expectedElement = {},
         .breakIt = selectAnotherTabOnRefusal},
        // FR-046, contract row FR-048
        {.name = "the actual value is missing in schema_revision_mismatch",
         .group = TestSupport::kInterfaceGroup,
         .expectedCheck = "errors.guard_values",
         .expectedElement = {},
         .breakIt = leaveOutTheActualValue},
        // FR-046, contract row FR-093
        {.name = "a query waits for the open operation",
         .group = TestSupport::kInterfaceGroup,
         .expectedCheck = "queries.at_once",
         .expectedElement = {},
         .breakIt = waitForTheOpenOperation},
        // plan §7.2, bounds.limit
        {.name = "durationMs 600001 is accepted",
         .group = TestSupport::kInterfaceGroup,
         .expectedCheck = "bounds.limit",
         .expectedElement = {},
         .breakIt = acceptOneMillisecondTooMany},
        // SC-013, documents: an address
        {.name = "a document holds an address",
         .group = TestSupport::kInterfaceGroup,
         .expectedCheck = "bounds.forbidden_text",
         .expectedElement = {},
         .breakIt = putAnAddressIntoAnError},
        // SC-013, documents: a name from the caller's list
        {.name = "a document holds a name from the caller's list",
         .group = TestSupport::kInterfaceGroup,
         .expectedCheck = "bounds.forbidden_text",
         .expectedElement = {},
         .breakIt = putAnInternalNameIntoTheSchema},
        // FR-025, documents: a coordinate
        {.name = "a document holds a coordinate",
         .group = TestSupport::kInterfaceGroup,
         .expectedCheck = "bounds.forbidden_text",
         .expectedElement = {},
         .breakIt = putACoordinateIntoAnError},
        // FR-025, documents: the tag of a live view
        {.name = "a document holds a view tag",
         .group = TestSupport::kInterfaceGroup,
         .expectedCheck = "bounds.forbidden_text",
         .expectedElement = {},
         .breakIt = putAViewTagIntoTheSchema},
        // plan §7.2, bounds.unknown_operation
        {.name = "an operation name outside the eleven gets an answer",
         .group = TestSupport::kInterfaceGroup,
         .expectedCheck = "bounds.unknown_operation",
         .expectedElement = {},
         .breakIt = answerUnknownOperations},
    };
}

TEST_CASE("KrateDemoFixture_ConformanceNegatives_Interface", "[krate-demo][fixture][conformance]") {
    const std::vector<Negative> negatives = interfaceNegatives();
    runNegatives(negatives);
}

} // namespace Krate::DemoFixture::Test
