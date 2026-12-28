#pragma once

// ==============================================================================
// Presentation conformance probe: the interface group (Krate Demo Phase 17, FR-023 to FR-025)
// ==============================================================================
// The version, the capabilities and the schema; the error codes and their order; every bound of the contract's table on
// both sides; what no document may hold. The client searches each document that it receives, under
// `bounds.forbidden_text`. An empty `forbiddenNames` is a missing hook, because the search would then prove nothing.
//
// Three rows of the bounds table are the behaviour group's: the maximum of highlights (`highlight.maximum`), the open
// operations (`operations.open_limit`) and the kept records (`operations.kept`).
//
// A part of presentation_conformance_probe.h, the only file a caller includes. The signature is frozen by T090; helpers
// go into namespace detail::InterfacePart.
// ==============================================================================

#include "presentation_conformance_run.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Krate::TestSupport::detail {

namespace InterfacePart {

namespace Limits = Presentation::PresentationLimits;

using Presentation::ActionRequest;
using Presentation::ApiVersion;
using Presentation::ErrorCode;
using Presentation::StateChange;
using Presentation::StateChangeRequest;
using Presentation::StateProperty;

// Well-formed, and compared with the schema before they are used.
inline constexpr std::string_view kUnknownElement = "conformance_absent_element";
inline constexpr std::string_view kUndeclaredStyle = "conformance_undeclared_style";
static_assert(Presentation::isValidElementId(kUnknownElement) && Presentation::isValidSegmentId(kUndeclaredStyle));

inline constexpr std::string_view kMalformedElement = "Conformance Malformed";
static_assert(!Presentation::isValidElementId(kMalformedElement));

/// No run issues that many. Short enough not to be taken for an address where an error repeats it.
inline constexpr OperationId kNeverIssued = 4'000'000'000;

// ==============================================================================
// Requests
// ==============================================================================

[[nodiscard]] inline ActionRequest undeclaredHighlight(std::string_view elementId) {
    return highlightRequest(elementId, {.style = std::string(kUndeclaredStyle), .durationMs = std::nullopt});
}

/// A number that the plugin does not have, and that is inside its bound.
[[nodiscard]] inline std::int64_t anotherNumber(std::int64_t current) {
    return current < Limits::kMaxSchemaNumber ? current + 1 : current - 1;
}

[[nodiscard]] inline ActionRequest guarded(ActionRequest request, std::int64_t schemaRevision) {
    request.schemaRevision = schemaRevision;
    return request;
}

[[nodiscard]] inline std::string oneChange(std::string_view elementId, StateProperty property, bool value) {
    StateChangeRequest request;
    request.changes.push_back(
        StateChange{.elementId = std::string(elementId), .property = property, .value = value});
    return Wire::encodePresentationRequest(request);
}

/// The state as the plugin wrote it, for a comparison of the whole document. Needs an open editor.
[[nodiscard]] inline std::string stateDocument(ConformanceClient& client) {
    return client.call(PresentationOperation::GetPresentationState, Wire::encodePresentationRequest(StateQuery{}));
}

// ==============================================================================
// Refused requests
// ==============================================================================

struct RefusedRequest {
    std::string_view check;  // under which the code is compared
    std::string what;        // names the request in a finding
    PresentationOperation operation = PresentationOperation::PerformPresentationAction;
    std::string request;
    ErrorCode code = ErrorCode::InvalidActionArguments;
    std::string elementId;
};

/// The request is refused with this code in its own answer, and changes nothing. The tick makes a change that was
/// queued in spite of the error.
inline Answer expectRefused(ProbeRun& run, const RefusedRequest& refused) {
    ConformanceClient& client = run.client();
    CheckRecorder& recorder = run.recorder();
    const bool editorOpen = client.lifecycle().editorExists;
    const std::string before = editorOpen ? stateDocument(client) : std::string();

    Answer answer = client.ask(refused.operation, refused.request);
    const bool asExpected = answer.error.has_value() && answer.error->code == refused.code;
    recorder.expect(refused.check, refused.elementId, asExpected, [&refused, &answer] {
        return std::format("{}, {}: expected {}, answered with {}", Presentation::toWireName(refused.operation),
                           refused.what, Presentation::toWireName(refused.code), errorText(answer.error));
    });

    if (editorOpen) {
        client.tick();
        recorder.expect("errors.state_unchanged", refused.elementId, stateDocument(client) == before, [&refused] {
            return std::format("{}, {}: the state is another one afterwards",
                               Presentation::toWireName(refused.operation), refused.what);
        });
    }
    const std::int64_t notEnded = client.lifecycle().nonTerminalOperations;
    recorder.expect("errors.state_unchanged", refused.elementId, notEnded == 0, [&refused, notEnded] {
        return std::format("{}, {}: {} operations are open afterwards", Presentation::toWireName(refused.operation),
                           refused.what, notEnded);
    });
    return answer;
}

inline Answer expectRefusedAction(ProbeRun& run, std::string_view check, std::string_view what,
                                  const ActionRequest& request, ErrorCode code) {
    return expectRefused(run, {.check = check,
                               .what = std::string(what),
                               .operation = PresentationOperation::PerformPresentationAction,
                               .request = Wire::encodePresentationRequest(request),
                               .code = code,
                               .elementId = request.elementId});
}

// ==============================================================================
// Version, capabilities, schema (FR-023)
// ==============================================================================

/// With or without an editor.
inline void versionChecks(ProbeRun& run) {
    struct OfferedRange {
        ApiVersion lowest, highest;
        std::optional<ErrorCode> refusedWith;
    };
    const std::array<OfferedRange, 5> ranges{{
        {.lowest = Presentation::kApiVersion, .highest = Presentation::kApiVersion, .refusedWith = std::nullopt},
        {.lowest = {.major = 0, .minor = 3}, .highest = {.major = 2, .minor = 2}, .refusedWith = std::nullopt},
        {.lowest = {.major = 2, .minor = 0},
         .highest = {.major = 3, .minor = 1},
         .refusedWith = ErrorCode::UnsupportedApiVersion},
        {.lowest = {.major = 0, .minor = 1},
         .highest = {.major = 0, .minor = 9},
         .refusedWith = ErrorCode::UnsupportedApiVersion},
        {.lowest = {.major = 2, .minor = 0},
         .highest = {.major = 1, .minor = 0},
         .refusedWith = ErrorCode::InvalidActionArguments},
    }};
    for (const OfferedRange& offered : ranges) {
        const Presentation::NegotiateResponse response =
            run.client().negotiate({.min = offered.lowest, .max = offered.highest});
        const bool asExpected = offered.refusedWith.has_value()
                                    ? !response.result.has_value() && response.error.has_value() &&
                                          response.error->code == *offered.refusedWith
                                    : !response.error.has_value() && response.result == Presentation::kApiVersion;
        run.recorder().expect("discovery.version", {}, asExpected, [&offered, &response] {
            return std::format("the range {}.{} to {}.{}: expected {}, answered with {}", offered.lowest.major,
                               offered.lowest.minor, offered.highest.major, offered.highest.minor,
                               offered.refusedWith.has_value() ? Presentation::toWireName(*offered.refusedWith)
                                                               : std::string_view("the version of the contract"),
                               response.result.has_value() ? std::string("a version") : errorText(response.error));
        });
        run.recorder().expect("discovery.version", {}, response.apiVersion == Presentation::kApiVersion,
                              "an answer names another version of the plugin than the contract's");
    }
}

/// The version with and without an editor, and the two descriptions: asked for twice without an editor and twice with
/// one, all four the same. Leaves an editor open.
inline void discoveryChecks(ProbeRun& run) {
    ConformanceClient& client = run.client();
    std::string capabilities;
    std::string schema;
    const auto compareWithFirst = [&run, &client](PresentationOperation operation, std::string& first,
                                                  bool withEditor) {
        std::string document = client.call(operation, Wire::encodeEmptyRequest());
        if (first.empty()) {
            first = std::move(document);
            return;
        }
        run.recorder().expect("schema.equal", {}, document == first, [operation, withEditor] {
            return std::format("{}: an answer {} an editor is not the first one", Presentation::toWireName(operation),
                               withEditor ? "with" : "without");
        });
    };
    for (const bool withEditor : {false, true}) {
        if (withEditor) {
            client.startFreshEditor();
        } else {
            client.closeEditor();
        }
        run.recorder().runCheck("discovery.version", [&run] { versionChecks(run); });
        for (int call = 0; call < 2; ++call) {
            compareWithFirst(PresentationOperation::GetPresentationCapabilities, capabilities, withEditor);
            compareWithFirst(PresentationOperation::GetPresentationSchema, schema, withEditor);
        }
    }
}

/// `what`, and with a failure its field and reason, which are fixed words of the contract.
[[nodiscard]] inline std::string failureText(std::string_view what,
                                             const std::optional<Presentation::ValidationFailure>& failure) {
    return failure.has_value() ? std::format("{}: {} {}", what, failure->field, failure->reason) : std::string(what);
}

/// The contract's own validators over what the plugin says of itself.
inline void schemaRuleChecks(ProbeRun& run) {
    CheckRecorder& recorder = run.recorder();
    const PresentationSchema& schema = run.schema();
    const Presentation::PresentationCapabilities& capabilities = run.capabilities();

    const auto ofCapabilities = Presentation::validateCapabilities(capabilities);
    recorder.expect("schema.valid", {}, !ofCapabilities.has_value(), failureText("the capabilities", ofCapabilities));
    const std::set<PresentationOperation> withoutEditor(capabilities.editorIndependentOperations.begin(),
                                                        capabilities.editorIndependentOperations.end());
    const std::set<PresentationOperation> contractSix{
        PresentationOperation::NegotiatePresentationVersion, PresentationOperation::GetPresentationCapabilities,
        PresentationOperation::GetLifecycleStatus,           PresentationOperation::GetPresentationSchema,
        PresentationOperation::GetOperationStatus,           PresentationOperation::CancelOperation};
    recorder.expect("schema.valid", {}, withoutEditor == contractSix,
                    "the operations that need no editor are not the contract's six");

    recorder.expect("schema.valid", {}, !schema.elements.empty(), "the schema holds no element");
    for (const ElementDefinition& element : schema.elements) {
        // The identifiers, and that each action belongs to the type.
        const auto ofElement = Presentation::validateElementDefinition(element);
        recorder.expect("schema.valid", element.elementId, !ofElement.has_value(),
                        failureText("the element", ofElement));
        for (const ActionType action : element.actions) {
            const auto needed = Presentation::capabilityForAction(element.type, action);
            recorder.expect("schema.valid", element.elementId,
                            needed.has_value() && schema.capabilities.hasCapability(*needed), [action] {
                                return std::format("{}: the capability of the action is not declared",
                                                   Presentation::toWireName(action));
                            });
        }
    }
    const auto ofSchema = Presentation::validateSchemaDocument(schema);
    recorder.expect("schema.valid", {}, !ofSchema.has_value(), failureText("the schema", ofSchema));
    recorder.expect("schema.valid", {},
                    schema.pluginId == capabilities.pluginId && schema.capabilities == capabilities.capabilities &&
                        schema.highlightStyles == capabilities.highlightStyles,
                    "the schema and the capabilities say different things");
}

// ==============================================================================
// Errors (FR-024)
// ==============================================================================

/// What the requests name that are refused in an open editor.
struct ErrorTargets {
    PresentationSchema schema;  // with the numbers of now
    PresentationState fresh;
    ElementDefinition shown;            // in sight, can be highlighted
    std::optional<std::string> hidden;  // can be highlighted, is not available; empty when the schema has none
};

[[nodiscard]] inline ErrorTargets errorTargets(ProbeRun& run) {
    ErrorTargets targets;
    targets.schema = run.client().schema();
    targets.fresh = run.client().state().state;
    targets.shown = requireHighlightable(targets.schema, targets.fresh);
    const ElementDefinition* const hidden = findElement(targets.schema, [&targets](const auto& element) {
        return offers(element, ActionType::Highlight) && !isAvailable(targets.fresh, element);
    });
    if (hidden != nullptr) {
        targets.hidden = hidden->elementId;
    }
    return targets;
}

/// The names that the probe uses as unknown ones are unknown to this plugin.
inline void requireUnknownNames(const PresentationSchema& schema) {
    const ElementDefinition* const known =
        findElement(schema, [](const auto& element) { return element.elementId == kUnknownElement; });
    const auto& styles = schema.highlightStyles;
    if (known != nullptr || std::find(styles.begin(), styles.end(), kUndeclaredStyle) != styles.end()) {
        stopCheck({.check = {}, .elementId = {}, .text = "the schema holds a name that the probe uses as unknown"});
    }
}

/// Without an editor: the five operations that need one, and the precedence pairs of steps 1 and 2, 2 and 3.
inline void noEditorChecks(ProbeRun& run) {
    run.client().closeEditor();
    const PresentationSchema schema = run.client().schema();
    const std::string target = requireElement(schema, "an element that can be highlighted", [](const auto& element) {
                                   return offers(element, ActionType::Highlight);
                               }).elementId;

    for (const EditorRequest& row : editorRequests(target)) {
        expectRefused(run, {.check = "errors.code",
                            .what = "without an editor",
                            .operation = row.operation,
                            .request = row.request,
                            .code = ErrorCode::EditorUnavailable,
                            .elementId = {}});
    }
    expectRefusedAction(run, "errors.lowest_step", "a malformed identifier, without an editor",
                        actionRequest(kMalformedElement, ActionType::Highlight), ErrorCode::InvalidActionArguments);
    expectRefusedAction(run, "errors.lowest_step", "a wrong schemaRevision, without an editor",
                        guarded(actionRequest(target, ActionType::Highlight), anotherNumber(schema.schemaRevision)),
                        ErrorCode::EditorUnavailable);
}

/// Each guard alone and both together, on both operations that have them: the expected and the actual value of each one
/// that differs, and nothing of one that was not sent.
inline void guardChecks(ProbeRun& run, const ErrorTargets& targets) {
    struct SentGuards {
        std::string_view what;
        std::optional<std::int64_t> revision, generation;
    };
    const std::string& elementId = targets.shown.elementId;
    const std::int64_t revision = targets.schema.schemaRevision;
    const std::int64_t generation = targets.schema.schemaGeneration;
    const std::array<SentGuards, 3> rows{{
        {.what = "a wrong schemaRevision", .revision = anotherNumber(revision), .generation = std::nullopt},
        {.what = "a wrong schemaGeneration", .revision = std::nullopt, .generation = anotherNumber(generation)},
        {.what = "a wrong schemaRevision and a wrong schemaGeneration",
         .revision = anotherNumber(revision),
         .generation = anotherNumber(generation)},
    }};
    const auto actualOf = [](const std::optional<std::int64_t>& sent, std::int64_t current) {
        return sent.has_value() ? std::optional<std::int64_t>(current) : std::nullopt;
    };
    for (const SentGuards& sent : rows) {
        ActionRequest perform = actionRequest(elementId, ActionType::Highlight);
        perform.schemaRevision = sent.revision;
        perform.schemaGeneration = sent.generation;
        StateChangeRequest set = highlightChanges(elementId, 1);
        set.schemaRevision = sent.revision;
        set.schemaGeneration = sent.generation;

        const std::array<EditorRequest, 2> requests{{
            {.operation = PresentationOperation::PerformPresentationAction,
             .request = Wire::encodePresentationRequest(perform)},
            {.operation = PresentationOperation::SetPresentationState,
             .request = Wire::encodePresentationRequest(set)},
        }};
        for (const EditorRequest& row : requests) {
            const Answer answer = expectRefused(run, {.check = "errors.code",
                                                      .what = std::string(sent.what),
                                                      .operation = row.operation,
                                                      .request = row.request,
                                                      .code = ErrorCode::SchemaRevisionMismatch,
                                                      .elementId = elementId});
            const PresentationError error = answer.error.value_or(PresentationError{});
            const bool valuesAreRight = error.expectedSchemaRevision == sent.revision &&
                                        error.actualSchemaRevision == actualOf(sent.revision, revision) &&
                                        error.expectedSchemaGeneration == sent.generation &&
                                        error.actualSchemaGeneration == actualOf(sent.generation, generation);
            run.recorder().expect("errors.guard_values", elementId, valuesAreRight, [&row, &sent] {
                return std::format("{}, {}: the error does not hold the expected and the actual value of each guard "
                                   "that differs",
                                   Presentation::toWireName(row.operation), sent.what);
            });
        }
    }
}

/// Unknown elements, and every action that an element does not offer, on one element of each type. With them the
/// precedence pairs of steps 3 and 4, 4 and 5.
inline void elementErrorChecks(ProbeRun& run, const ErrorTargets& targets) {
    const ActionRequest unknown = actionRequest(kUnknownElement, ActionType::Highlight);
    const std::vector<std::string> knownAndUnknown{targets.shown.elementId, std::string(kUnknownElement)};
    expectRefusedAction(run, "errors.code", "an unknown element", unknown, ErrorCode::UnknownElement);
    expectRefused(run, {.check = "errors.code",
                        .what = "a known and an unknown element",
                        .operation = PresentationOperation::GetPresentationState,
                        .request = Wire::encodePresentationRequest(StateQuery{.elementIds = knownAndUnknown}),
                        .code = ErrorCode::UnknownElement,
                        .elementId = {}});
    expectRefused(run, {.check = "errors.code",
                        .what = "an unknown element",
                        .operation = PresentationOperation::SetPresentationState,
                        .request = oneChange(kUnknownElement, StateProperty::Highlighted, true),
                        .code = ErrorCode::UnknownElement,
                        .elementId = {}});
    expectRefusedAction(run, "errors.lowest_step", "a wrong schemaRevision and an unknown element",
                        guarded(unknown, anotherNumber(targets.schema.schemaRevision)),
                        ErrorCode::SchemaRevisionMismatch);
    expectRefusedAction(run, "errors.lowest_step", "an unknown element, and an action that it cannot offer",
                        actionRequest(kUnknownElement, ActionType::Expand), ErrorCode::UnknownElement);

    for (std::size_t t = 0; t < Presentation::WireNameTable<ElementType>::kNames.size(); ++t) {
        const auto type = static_cast<ElementType>(t);
        const ElementDefinition* const element =
            findElement(targets.schema, [type](const auto& candidate) { return candidate.type == type; });
        for (std::size_t a = 0; element != nullptr && a < Presentation::WireNameTable<ActionType>::kNames.size(); ++a) {
            const auto action = static_cast<ActionType>(a);
            if (!offers(*element, action)) {
                expectRefusedAction(
                    run, "errors.code",
                    std::format("{}, which the element does not offer", Presentation::toWireName(action)),
                    actionRequest(element->elementId, action), ErrorCode::UnsupportedAction);
            }
        }
    }
}

/// Wrong arguments, also those that the typed structures cannot express. With them the precedence pairs of steps 5 and
/// 6, 6 and 7, where the schema has an element for them.
inline void argumentErrorChecks(ProbeRun& run, const ErrorTargets& targets) {
    const std::string& shown = targets.shown.elementId;
    expectRefusedAction(run, "errors.code", "an undeclared style", undeclaredHighlight(shown),
                        ErrorCode::InvalidActionArguments);

    const std::string element = R"({"elementId":")" + shown + R"(","action":)";
    const std::array<std::pair<std::string_view, std::string>, 6> documents{{
        {"an argument that the contract does not know", element + R"("highlight","arguments":{"colour":"red"}})"},
        {"an argument of another action", element + R"("clear_highlight","arguments":{"style":"demo_focus"}})"},
        {"empty arguments of an action without any", element + R"("clear_highlight","arguments":{}})"},
        {"an action that the contract does not know", element + R"("press"})"},
        {"a member that the contract does not know", element + R"("highlight","colour":"red"})"},
        {"a text that is no document", "{"},
    }};
    for (const auto& [what, document] : documents) {
        expectRefused(run, {.check = "errors.code",
                            .what = std::string(what),
                            .operation = PresentationOperation::PerformPresentationAction,
                            .request = document,
                            .code = ErrorCode::InvalidActionArguments,
                            .elementId = shown});
    }

    // No tab has `open`, and nothing but a tab has `selected`. A tab cannot be deselected.
    const StateProperty foreign =
        targets.shown.type == ElementType::Tab ? StateProperty::Open : StateProperty::Selected;
    expectRefused(run, {.check = "errors.code",
                        .what = "a property that the type does not have",
                        .operation = PresentationOperation::SetPresentationState,
                        .request = oneChange(shown, foreign, true),
                        .code = ErrorCode::InvalidActionArguments,
                        .elementId = shown});
    expectRefused(run, {.check = "errors.code",
                        .what = "selected set to false",
                        .operation = PresentationOperation::SetPresentationState,
                        .request = oneChange(shown, StateProperty::Selected, false),
                        .code = ErrorCode::InvalidActionArguments,
                        .elementId = shown});

    for (const PresentationOperation operation :
         {PresentationOperation::GetOperationStatus, PresentationOperation::CancelOperation}) {
        for (const OperationId operationId : {OperationId{0}, kNeverIssued}) {
            expectRefused(run, {.check = "errors.code",
                                .what = "an operation that was never issued",
                                .operation = operation,
                                .request = Wire::encodeOperationIdRequest(operationId),
                                .code = ErrorCode::InvalidActionArguments,
                                .elementId = {}});
        }
    }

    const ElementDefinition* const withoutHighlight = findElement(
        targets.schema, [](const auto& candidate) { return !offers(candidate, ActionType::Highlight); });
    if (withoutHighlight != nullptr) {
        expectRefusedAction(run, "errors.lowest_step", "highlight where it is not offered, with an undeclared style",
                            undeclaredHighlight(withoutHighlight->elementId), ErrorCode::UnsupportedAction);
    }
    if (targets.hidden.has_value()) {
        expectRefusedAction(run, "errors.lowest_step", "an undeclared style on a hidden element",
                            undeclaredHighlight(*targets.hidden), ErrorCode::InvalidActionArguments);
    }
}

/// An element that is not available, and as many highlights as the plugin shows. Together they are the precedence pair
/// of steps 7 and 8, which a schema with too few elements in sight does not allow.
inline void availabilityChecks(ProbeRun& run, const ErrorTargets& targets) {
    ConformanceClient& client = run.client();
    if (targets.hidden.has_value()) {
        expectRefusedAction(run, "errors.code", "a hidden element",
                            actionRequest(*targets.hidden, ActionType::Highlight), ErrorCode::ElementUnavailable);
    }

    std::vector<std::string> inSight;
    for (const ElementDefinition& element : targets.schema.elements) {
        if (offers(element, ActionType::Highlight) && isInSight(targets.schema, targets.fresh, element)) {
            inSight.push_back(element.elementId);
        }
    }
    const auto maximum = static_cast<std::size_t>(run.capabilities().maxHighlights);
    if (inSight.size() < maximum) {
        return;
    }
    for (std::size_t i = 0; i < maximum; ++i) {
        client.complete(actionRequest(inSight[i], ActionType::Highlight));
    }
    if (targets.hidden.has_value()) {
        expectRefusedAction(run, "errors.lowest_step", "a hidden element, with every highlight in use",
                            actionRequest(*targets.hidden, ActionType::Highlight), ErrorCode::ElementUnavailable);
    }
    if (inSight.size() > maximum) {
        // The plugin may find this in its answer or when the turn of the request comes.
        const std::string& oneTooMany = inSight[maximum];
        const std::string before = stateDocument(client);
        const OperationOutcome outcome = client.attempt(actionRequest(oneTooMany, ActionType::Highlight));
        const std::optional<PresentationError> error =
            outcome.record.has_value() ? outcome.record->error : outcome.answer.error;
        const bool asExpected = error.has_value() && error->code == ErrorCode::ActionExecutionFailed &&
                                error->reason.value_or("") == "too_many_highlights";
        run.recorder().expect("errors.code", oneTooMany, asExpected, [&error] {
            return "one highlight too many: expected action_execution_failed (too_many_highlights), ended with " +
                   errorText(error);
        });
        client.tick();
        run.recorder().expect("errors.state_unchanged", oneTooMany, stateDocument(client) == before,
                              "one highlight too many: the state is another one afterwards");
    }
    client.reset();
}

/// With an open editor. Each step can end alone.
inline void errorChecks(ProbeRun& run) {
    CheckRecorder& recorder = run.recorder();
    run.client().startFreshEditor();
    const ErrorTargets targets = errorTargets(run);
    requireUnknownNames(targets.schema);
    recorder.runCheck("errors.guard_values", [&run, &targets] { guardChecks(run, targets); });
    recorder.runCheck("errors.code", [&run, &targets] { elementErrorChecks(run, targets); });
    recorder.runCheck("errors.code", [&run, &targets] { argumentErrorChecks(run, targets); });
    recorder.runCheck("errors.code", [&run, &targets] { availabilityChecks(run, targets); });
}

// ==============================================================================
// Queries beside an open operation (FR-024)
// ==============================================================================

/// While a mutating request waits for the next tick, every query is answered, and as before the request. One request of
/// each of the four kinds; each changes the state that the one before it has left.
inline void queryChecks(ProbeRun& run) {
    ConformanceClient& client = run.client();
    CheckRecorder& recorder = run.recorder();
    client.startFreshEditor();
    const std::string target = requireHighlightable(run.schema(), client.state().state).elementId;

    const std::string options = Wire::encodePresentationRequest(OperationOptions{});
    const std::vector<EditorRequest> mutations{
        {.operation = PresentationOperation::PerformPresentationAction,
         .request = Wire::encodePresentationRequest(actionRequest(target, ActionType::Highlight))},
        {.operation = PresentationOperation::ClearAllHighlights, .request = options},
        {.operation = PresentationOperation::SetPresentationState,
         .request = Wire::encodePresentationRequest(highlightChanges(target, 1))},
        {.operation = PresentationOperation::ResetPresentationState, .request = options},
    };
    const std::vector<EditorRequest> queries{
        {.operation = PresentationOperation::GetPresentationState,
         .request = Wire::encodePresentationRequest(StateQuery{})},
        {.operation = PresentationOperation::GetPresentationSchema, .request = Wire::encodeEmptyRequest()},
        {.operation = PresentationOperation::GetPresentationCapabilities, .request = Wire::encodeEmptyRequest()},
        {.operation = PresentationOperation::NegotiatePresentationVersion,
         .request = Wire::encodePresentationRequest(
             Presentation::VersionRange{.min = Presentation::kApiVersion, .max = Presentation::kApiVersion})},
    };

    for (const EditorRequest& mutation : mutations) {
        const std::string_view name = Presentation::toWireName(mutation.operation);
        const std::string stateBefore = stateDocument(client);
        std::vector<std::string> before;
        before.reserve(queries.size());
        for (const EditorRequest& query : queries) {
            before.push_back(client.call(query.operation, query.request));
        }

        const Answer answer = client.ask(mutation.operation, mutation.request);
        recorder.require("queries.at_once", target,
                         !answer.error.has_value() && answer.operationId != 0 && !isTerminal(answer.status),
                         [name, &answer] {
                             return std::format("{}: the request does not wait for the next tick, {} with {}", name,
                                                Presentation::toWireName(answer.status), errorText(answer.error));
                         });
        for (std::size_t i = 0; i < queries.size(); ++i) {
            const PresentationOperation query = queries[i].operation;
            const bool asBefore = client.call(query, queries[i].request) == before[i];
            recorder.expect("queries.at_once", target, asBefore, [name, query] {
                return std::format("{} while {} waits: not the answer from before the request",
                                   Presentation::toWireName(query), name);
            });
        }
        recorder.expect("queries.at_once", target, client.lifecycle().nonTerminalOperations == 1, [name] {
            return std::format("get_lifecycle_status while {} waits: not one open operation", name);
        });
        recorder.expect("queries.at_once", target, !isTerminal(client.record(answer.operationId).status), [name] {
            return std::format("get_operation_status while {} waits: the operation has ended without a tick", name);
        });

        // Without a change, "as before" would have shown nothing.
        const OperationRecord ended = client.settle(answer.operationId);
        const bool changed = ended.status == OperationStatus::Completed && stateDocument(client) != stateBefore;
        recorder.expect("queries.at_once", target, changed, [name, &ended] {
            return std::format("{}: ended {} with {}, or left the state as it was", name,
                               Presentation::toWireName(ended.status), errorText(ended.error));
        });
    }
}

// ==============================================================================
// Bounds (FR-025)
// ==============================================================================

struct NumberAtBound {
    std::int64_t value = 0;
    bool inside = false;
};

/// The two numbers just inside and the two just outside.
[[nodiscard]] inline std::array<NumberAtBound, 4> numbersAround(std::int64_t lowest, std::int64_t highest) {
    return {{{.value = lowest - 1, .inside = false},
             {.value = lowest, .inside = true},
             {.value = highest, .inside = true},
             {.value = highest + 1, .inside = false}}};
}

/// Segments of these lengths. The letter is no hexadecimal digit, so nothing here looks like an address.
[[nodiscard]] inline std::string identifierOf(const std::vector<std::size_t>& segmentLengths) {
    std::string id;
    for (const std::size_t length : segmentLengths) {
        if (!id.empty()) {
            id += '.';
        }
        id.append(length, 'n');
    }
    return id;
}

/// `count` different well-formed identifiers that are in no schema.
[[nodiscard]] inline StateQuery unknownElements(std::size_t count) {
    std::vector<std::string> ids;
    ids.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        std::string id = std::string(kUnknownElement) + "_";
        for (std::size_t rest = i, letter = 0; letter < 3; ++letter, rest /= 26) {
            id += static_cast<char>('a' + static_cast<int>(rest % 26));
        }
        ids.push_back(std::move(id));
    }
    return {.elementIds = std::move(ids)};
}

/// Outside its bound a request is refused with `invalid_action_arguments`. Inside it is never that, whatever else the
/// plugin answers and however the operation ends; the state is the default one afterwards. Returns the answer.
inline Answer expectBound(ProbeRun& run, const std::string& what, PresentationOperation operation,
                          const std::string& request, bool inside) {
    if (!inside) {
        return expectRefused(run, {.check = "bounds.limit",
                                   .what = what,
                                   .operation = operation,
                                   .request = request,
                                   .code = ErrorCode::InvalidActionArguments,
                                   .elementId = {}});
    }
    ConformanceClient& client = run.client();
    Answer answer = client.ask(operation, request);
    std::optional<PresentationError> error = answer.error;
    if (answer.operationId != 0) {
        error = client.settle(answer.operationId).error;
        client.reset();
    }
    run.recorder().expect("bounds.limit", {},
                          !error.has_value() || error->code != ErrorCode::InvalidActionArguments,
                          [operation, &what, &error] {
                              return std::format("{}, {}: inside the bound and refused with {}",
                                                 Presentation::toWireName(operation), what, errorText(error));
                          });
    return answer;
}

inline void identifierBounds(ProbeRun& run) {
    struct SegmentsAtBound {
        std::vector<std::size_t> lengths;
        bool inside = false;
    };
    constexpr std::size_t kLongest = Limits::kMaxSegmentLength;
    constexpr std::size_t kMost = Limits::kMaxElementIdSegments;
    constexpr std::size_t kRest = Limits::kMaxElementIdLength - (2 * (kLongest + 1));  // behind two and their dots
    const std::vector<SegmentsAtBound> rows{
        {.lengths = {kLongest, kLongest, kRest}, .inside = true},
        {.lengths = {kLongest, kLongest, kRest + 1}, .inside = false},
        {.lengths = std::vector<std::size_t>(kMost, 2), .inside = true},
        {.lengths = std::vector<std::size_t>(kMost + 1, 2), .inside = false},
        {.lengths = {kLongest}, .inside = true},
        {.lengths = {kLongest + 1}, .inside = false},
    };
    for (const SegmentsAtBound& row : rows) {
        const std::string id = identifierOf(row.lengths);
        const std::string what =
            std::format("an identifier of {} characters in {} segments", id.size(), row.lengths.size());
        expectBound(run, what, PresentationOperation::PerformPresentationAction,
                    Wire::encodePresentationRequest(actionRequest(id, ActionType::Highlight)), row.inside);
        expectBound(run, what, PresentationOperation::GetPresentationState,
                    Wire::encodePresentationRequest(StateQuery{.elementIds = std::vector<std::string>{id}}),
                    row.inside);
        expectBound(run, what, PresentationOperation::SetPresentationState,
                    Wire::encodePresentationRequest(highlightChanges(id, 1)), row.inside);
    }
}

/// A style that is too long breaks step 1, one that is only undeclared step 6, and both have the same code. So the
/// request breaks step 3 as well: inside the bound that is what the plugin answers.
inline void styleBound(ProbeRun& run, const std::string& target, std::int64_t schemaRevision) {
    for (const std::size_t length : {Limits::kMaxSegmentLength, Limits::kMaxSegmentLength + 1}) {
        const ActionRequest request =
            guarded(highlightRequest(target, {.style = std::string(length, 'n'), .durationMs = std::nullopt}),
                    anotherNumber(schemaRevision));
        expectBound(run, std::format("a style of {} characters", length),
                    PresentationOperation::PerformPresentationAction, Wire::encodePresentationRequest(request),
                    length == Limits::kMaxSegmentLength);
    }
}

inline void collectionBounds(ProbeRun& run, const std::string& target) {
    for (const std::size_t count : {Limits::kMaxStateQueryElements, Limits::kMaxStateQueryElements + 1}) {
        expectBound(run, std::format("{} elements", count), PresentationOperation::GetPresentationState,
                    Wire::encodePresentationRequest(unknownElements(count)),
                    count == Limits::kMaxStateQueryElements);
    }
    for (const NumberAtBound& row : numbersAround(static_cast<std::int64_t>(Limits::kMinChangesPerRequest),
                                                  static_cast<std::int64_t>(Limits::kMaxChangesPerRequest))) {
        const std::string what = std::format("{} changes", row.value);
        const Answer answer = expectBound(
            run, what, PresentationOperation::SetPresentationState,
            Wire::encodePresentationRequest(highlightChanges(target, static_cast<std::size_t>(row.value))),
            row.inside);
        if (!row.inside) {  // the contract's ruling R-1
            run.recorder().expect("bounds.limit", {}, answer.document.find("\"results\"") == std::string::npos,
                                  what + ": the error is not the whole answer");
        }
    }
}

inline void numberBounds(ProbeRun& run, const std::string& target) {
    const ActionRequest highlight = actionRequest(target, ActionType::Highlight);

    for (const NumberAtBound& row : numbersAround(Limits::kMinDurationMs, Limits::kMaxDurationMs)) {
        const ActionRequest timed = highlightRequest(target, {.style = std::nullopt, .durationMs = row.value});
        expectBound(run, std::format("durationMs {}", row.value), PresentationOperation::PerformPresentationAction,
                    Wire::encodePresentationRequest(timed), row.inside);
    }

    for (const NumberAtBound& row : numbersAround(Limits::kMinTimeoutMs, Limits::kMaxTimeoutMs)) {
        const std::string what = std::format("timeoutMs {}", row.value);
        ActionRequest perform = highlight;
        perform.timeoutMs = row.value;
        StateChangeRequest set = highlightChanges(target, 1);
        set.timeoutMs = row.value;
        const std::string options = Wire::encodePresentationRequest(OperationOptions{.timeoutMs = row.value});
        expectBound(run, what, PresentationOperation::PerformPresentationAction,
                    Wire::encodePresentationRequest(perform), row.inside);
        expectBound(run, what, PresentationOperation::SetPresentationState, Wire::encodePresentationRequest(set),
                    row.inside);
        expectBound(run, what, PresentationOperation::ClearAllHighlights, options, row.inside);
        expectBound(run, what, PresentationOperation::ResetPresentationState, options, row.inside);
    }

    // Inside, a number that is not the plugin's own is a mismatch, which is not an invalid argument.
    for (const NumberAtBound& row : numbersAround(Limits::kMinSchemaNumber, Limits::kMaxSchemaNumber)) {
        for (const bool generation : {false, true}) {
            const std::string what =
                std::format("{} {}", generation ? "schemaGeneration" : "schemaRevision", row.value);
            ActionRequest perform = highlight;
            StateChangeRequest set = highlightChanges(target, 1);
            (generation ? perform.schemaGeneration : perform.schemaRevision) = row.value;
            (generation ? set.schemaGeneration : set.schemaRevision) = row.value;
            expectBound(run, what, PresentationOperation::PerformPresentationAction,
                        Wire::encodePresentationRequest(perform), row.inside);
            expectBound(run, what, PresentationOperation::SetPresentationState, Wire::encodePresentationRequest(set),
                        row.inside);
        }
    }
}

/// The request document itself, filled up with white space, which JSON allows behind a value.
inline void requestSizeBound(ProbeRun& run, const std::string& target) {
    for (const std::size_t bytes : {Limits::kMaxRequestBytes, Limits::kMaxRequestBytes + 1}) {
        std::string request = Wire::encodePresentationRequest(actionRequest(target, ActionType::Highlight));
        request.resize(bytes, ' ');
        expectBound(run, std::format("a request of {} bytes", bytes),
                    PresentationOperation::PerformPresentationAction, request, bytes == Limits::kMaxRequestBytes);
    }
}

inline void limitChecks(ProbeRun& run) {
    run.client().startFreshEditor();
    const PresentationSchema schema = run.client().schema();
    requireUnknownNames(schema);
    const std::string target = requireHighlightable(schema, run.client().state().state).elementId;
    identifierBounds(run);
    styleBound(run, target, schema.schemaRevision);
    collectionBounds(run, target);
    numberBounds(run, target);
    requestSizeBound(run, target);
}

/// A name outside the eleven is no contract error: the transport refuses it, writes nothing and changes nothing. Needs
/// an open editor.
inline void unknownOperationChecks(ProbeRun& run) {
    ConformanceClient& client = run.client();
    const std::string before = stateDocument(client);
    for (const std::string_view name :
         {"", "highlight", "get_presentation", "reset_presentation_state_now", "reset_presentation_state ",
          "RESET_PRESENTATION_STATE"}) {
        const RawAnswer answer = client.callRaw(name, Wire::encodeEmptyRequest());
        run.recorder().expect("bounds.unknown_operation", {},
                              answer.result == Steinberg::kInvalidArgument && answer.document.empty(),
                              [name] { return std::format("the operation name \"{}\" is not refused", name); });
    }
    client.tick();
    run.recorder().expect("bounds.unknown_operation", {}, stateDocument(client) == before,
                          "an operation name outside the eleven changes the state");
}

/// The search finds what it is told to find, knows the tags of the live views, and has seen the documents that no other check of the group asks for: the
/// answer to a cancel that is no error, and the events. Needs an open editor.
inline void forbiddenTextChecks(ProbeRun& run) {
    ConformanceClient& client = run.client();
    CheckRecorder& recorder = run.recorder();
    const std::vector<std::string>& names = run.hooks().forbiddenNames;
    recorder.hasHook("forbiddenNames", !names.empty());

    const ForbiddenText search(names);
    for (const std::string& name : names) {
        recorder.expect("bounds.forbidden_text", {}, !search.firstHit("\"" + name + "\"").empty(),
                        "the search does not find a name of the caller's list");
    }
    for (const std::string_view text : {"at 0x7ff6a1b2", "at 00007FF6A1B2C3D4"}) {
        recorder.expect("bounds.forbidden_text", {}, !search.firstHit(text).empty(),
                        "the search does not find an address");
    }
    constexpr std::int32_t kTag = 9100;
    DocumentSearch documents({}, {});
    const auto holds = [&documents](std::string_view text) {
        return !documents.firstHit(std::format("{{\"message\":\"{}\"}}", text), false).empty();
    };
    for (const std::string_view text : {"at (120, 45)", "at 120, 45", "it is 640x480", "x = 120", "120 px"}) {
        recorder.expect("bounds.forbidden_text", {}, holds(text), "the search does not find a coordinate");
    }
    recorder.expect("bounds.forbidden_text", {}, !documents.firstHit("{\"width\":120}", false).empty(),
                    "the search does not find a field that is named after a position");
    recorder.expect("bounds.forbidden_text", {},
                    !documents.learnViewTag(kTag) && documents.firstHit("{\"sequence\":9100}", false).empty(),
                    "the search takes a counter for a view tag");
    for (const std::string_view text : {"Macro 1, or \\\"9 to 5\\\"", "0.9100 of it", "-9100 to +9100", "up to 9100 Hz",
                                        "between 9100 and 2", "9100 000 ms", "9 9100"}) {
        recorder.expect("bounds.forbidden_text", {}, !holds(text),
                        "the search takes an amount for a coordinate or a view tag");
    }
    for (const std::string_view text : {"view 9100", "9100", "the control (tag 9100) is hidden", "id9100."}) {
        recorder.expect("bounds.forbidden_text", {}, holds(text), "the search does not find a view tag");
    }
    static_cast<void>(run.walk());  // the tags of the live views

    client.reset();
    const std::string target = requireHighlightable(run.schema(), client.state().state).elementId;
    const OperationId ended = client.complete(actionRequest(target, ActionType::Highlight));
    static_cast<void>(client.cancel(ended));
    recorder.expect("bounds.forbidden_text", {}, !client.takeEvents().empty(), "no event came, so none was searched");
}

}  // namespace InterfacePart

/// The eleven checks of the group. Opens and closes the editor itself.
inline void interfaceChecks(ProbeRun& run) {
    CheckRecorder& recorder = run.recorder();
    recorder.runCheck("schema.equal", [&run] { InterfacePart::discoveryChecks(run); });
    recorder.runCheck("schema.valid", [&run] { InterfacePart::schemaRuleChecks(run); });
    recorder.runCheck("errors.code", [&run] { InterfacePart::noEditorChecks(run); });
    recorder.runCheck("errors.code", [&run] { InterfacePart::errorChecks(run); });
    recorder.runCheck("queries.at_once", [&run] { InterfacePart::queryChecks(run); });
    recorder.runCheck("bounds.limit", [&run] { InterfacePart::limitChecks(run); });
    recorder.runCheck("bounds.unknown_operation", [&run] { InterfacePart::unknownOperationChecks(run); });
    recorder.runCheck("bounds.forbidden_text", [&run] { InterfacePart::forbiddenTextChecks(run); });
    run.client().closeEditor();
}

}  // namespace Krate::TestSupport::detail
