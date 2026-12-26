// The conformance checks of the Presentation API (presentation_conformance_checks.h). Includes no header of a plugin.
//
// Every request goes through IPresentationTransport as a wire document. Each check starts with an editor of its own, so
// it knows the state it starts from, and leaves an editor open exactly when it found one.

#include "presentation_conformance_checks.h"

#include "presentation/presentation_wire_codec.h"
#include "presentation/vst3/presentation_response_stream.h"

#include "pluginterfaces/base/smartpointer.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_container_properties.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace SeraphisTest {

namespace {

namespace Wire = Presentation::Wire;

using Presentation::ActionRequest;
using Presentation::ActionType;
using Presentation::ApiVersion;
using Presentation::ElementDefinition;
using Presentation::ElementState;
using Presentation::ElementType;
using Presentation::ErrorCode;
using Presentation::EventType;
using Presentation::OperationId;
using Presentation::OperationOptions;
using Presentation::OperationRecord;
using Presentation::OperationStatus;
using Presentation::PresentationError;
using Presentation::PresentationEvent;
using Presentation::PresentationOperation;
using Presentation::PresentationSchema;
using Presentation::PresentationState;
using Presentation::StateChange;
using Presentation::StateChangeRequest;
using Presentation::StateProperty;
using Presentation::StateQuery;

constexpr std::chrono::seconds kHangGuard{10};  // stops a hang; not a measured bar
constexpr std::string_view kDigits = "0123456789";

// Well-formed, and checked against the schema before they are used.
constexpr std::string_view kUnknownElement = "conformance.absent_element";
constexpr std::string_view kUndeclaredStyle = "conformance_undeclared_style";
constexpr std::string_view kMalformedElement = "Conformance..Malformed";

// ==============================================================================
// Values
// ==============================================================================

/// The value of an optional the check needs. A failed REQUIRE has already thrown; the second test is the one that
/// clang-tidy's optional analysis can follow.
template <class T>
[[nodiscard]] const T& requireValue(const std::optional<T>& value) {
    REQUIRE(value.has_value());
    if (!value.has_value()) {
        throw std::logic_error("requireValue: REQUIRE did not end the case");
    }
    return *value;
}

// A temporary would leave the returned reference dangling: name it first.
template <class T>
void requireValue(const std::optional<T>&& value) = delete;

[[nodiscard]] std::string codeOf(const std::optional<PresentationError>& error) {
    return error.has_value() ? std::string(Presentation::toWireName(error->code)) : "no error";
}

[[nodiscard]] std::string reasonOf(const std::optional<PresentationError>& error) {
    return error.has_value() ? error->reason.value_or("no reason") : "no error";
}

[[nodiscard]] std::string failureOf(const std::optional<Presentation::ValidationFailure>& failure) {
    return failure.has_value() ? std::string(failure->field) + ": " + std::string(failure->reason) : "valid";
}

[[nodiscard]] bool isTerminal(OperationStatus status) {
    return status == OperationStatus::Completed || status == OperationStatus::Failed ||
           status == OperationStatus::Cancelled;
}

[[nodiscard]] std::string shortened(const std::string& text) { return text.substr(0, 400); }

// ==============================================================================
// Text that no document may hold (Phase 11's SC-032)
// ==============================================================================

[[nodiscard]] bool isDigit(char c) { return c >= '0' && c <= '9'; }

[[nodiscard]] bool isHexDigit(char c) { return isDigit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }

[[nodiscard]] bool isWordCharacter(char c) {
    return isDigit(c) || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

/// "0x7ff6a1", or a bare run of 12 or more hexadecimal digits, which is what "%p" prints with MSVC.
[[nodiscard]] bool isAddress(std::string_view word) {
    const bool prefixed = word.size() > 2 && (word.starts_with("0x") || word.starts_with("0X"));
    const std::string_view digits = prefixed ? word.substr(2) : word;
    return (prefixed || digits.size() >= 12) && std::all_of(digits.begin(), digits.end(), isHexDigit);
}

/// The names a document is searched for: a name anywhere in it, a number only as a whole number.
class ForbiddenText {
public:
    explicit ForbiddenText(const std::vector<std::string>& entries) {
        for (const std::string& entry : entries) {
            if (entry.empty()) {
                continue;
            }
            if (entry.find_first_not_of(kDigits) == std::string::npos) {
                numbers_.insert(entry);
            } else {
                names_.push_back(entry);
            }
        }
    }

    /// The first forbidden name, number or address in the document; empty when there is none.
    [[nodiscard]] std::string firstHit(std::string_view document) const {
        for (const std::string& name : names_) {
            if (document.find(name) != std::string_view::npos) {
                return name;
            }
        }
        std::size_t begin = 0;
        while (begin < document.size()) {
            std::size_t end = begin;
            while (end < document.size() && isWordCharacter(document[end])) {
                ++end;
            }
            const std::string_view word = document.substr(begin, end - begin);
            if (isAddress(word) || holdsForbiddenNumber(word)) {
                return std::string(word);
            }
            begin = end + 1;
        }
        return {};
    }

private:
    [[nodiscard]] bool holdsForbiddenNumber(std::string_view word) const {
        std::size_t begin = word.find_first_of(kDigits);
        while (begin != std::string_view::npos) {
            const std::size_t end = std::min(word.find_first_not_of(kDigits, begin), word.size());
            if (numbers_.contains(word.substr(begin, end - begin))) {
                return true;
            }
            begin = word.find_first_of(kDigits, end);
        }
        return false;
    }

    std::vector<std::string> names_;
    std::set<std::string, std::less<>> numbers_;
};

// ==============================================================================
// Requests and answers
// ==============================================================================

[[nodiscard]] ActionRequest action(std::string_view elementId, ActionType type) {
    ActionRequest request;
    request.elementId = std::string(elementId);
    request.action = type;
    return request;
}

[[nodiscard]] ActionRequest highlightWith(std::string_view elementId,
                                          const Presentation::HighlightArguments& arguments) {
    ActionRequest request = action(elementId, ActionType::Highlight);
    request.arguments = arguments;
    return request;
}

[[nodiscard]] ActionRequest undeclaredHighlight(std::string_view elementId) {
    return highlightWith(elementId, {.style = std::string(kUndeclaredStyle), .durationMs = std::nullopt});
}

[[nodiscard]] ActionRequest guarded(ActionRequest request, std::int64_t schemaRevision) {
    request.schemaRevision = schemaRevision;
    return request;
}

/// `count` times "highlight this element"; every one but the first changes nothing.
[[nodiscard]] StateChangeRequest highlightChanges(std::string_view elementId, std::size_t count) {
    StateChangeRequest request;
    request.changes.assign(count, StateChange{.elementId = std::string(elementId),
                                              .property = StateProperty::Highlighted,
                                              .value = true});
    return request;
}

/// What a request was answered with. The final outcome of an operation is in its record.
struct Answer {
    std::string document;
    OperationId operationId = 0;  // 0: the answer names no operation
    OperationStatus status = OperationStatus::Failed;
    std::optional<PresentationError> error;
};

struct RawAnswer {
    Steinberg::tresult result = Steinberg::kResultFalse;
    std::string document;
};

struct ReportedState {
    std::string document;
    PresentationState state;
};

[[nodiscard]] bool queryDecodes(PresentationOperation operation, std::string_view document) {
    switch (operation) {
        case PresentationOperation::NegotiatePresentationVersion:
            return Wire::decodeNegotiateResponse(document).value.has_value();
        case PresentationOperation::GetPresentationCapabilities:
            return Wire::decodeCapabilitiesResponse(document).value.has_value();
        case PresentationOperation::GetLifecycleStatus:
            return Wire::decodeLifecycleResponse(document).value.has_value();
        case PresentationOperation::GetPresentationSchema:
            return Wire::decodeSchemaResponse(document).value.has_value();
        case PresentationOperation::GetPresentationState:
            return Wire::decodeStateResponse(document).value.has_value();
        case PresentationOperation::GetOperationStatus:
            return Wire::decodeOperationStatusResponse(document).value.has_value();
        case PresentationOperation::CancelOperation:
            return Wire::decodeCancelResponse(document).value.has_value();
        default:
            return false;
    }
}

/// The request as it is. Asserts nothing, so it is safe inside the plugin's receiver call, where nothing may throw.
[[nodiscard]] RawAnswer askTransport(Presentation::IPresentationTransport& transport, std::string_view operationName,
                                     const std::string& request) {
    const std::string name(operationName);  // the transport takes a NUL-terminated name
    const auto stream = Steinberg::owned(new Presentation::PresentationResponseStream());
    const Steinberg::tresult result = transport.invokePresentationOperation(
        name.c_str(), request.data(), static_cast<Steinberg::int32>(request.size()), stream.get());
    return {.result = result, .document = stream->bytes()};
}

/// The plugin as a host sees it. Every document that it sends is searched for forbidden text.
class ConformanceClient {
public:
    explicit ConformanceClient(const ConformanceHooks& hooks)
        : hooks_(&hooks), forbidden_(hooks.forbiddenText), outsideSchema_(hooks.forbiddenOutsideSchema),
          foundOpen_(lifecycle().editorExists) {}

    // ---- The editor ----

    /// A new editor in its default state, with nothing left to send.
    void startFreshEditor() {
        hooks_->closeEditor();
        hooks_->openEditor();
        hooks_->drain();
        static_cast<void>(takeEvents());
    }

    /// Ends a check: an editor is open exactly when one was open before it.
    void leaveAsFound() {
        if (foundOpen_) {
            startFreshEditor();
        } else {
            hooks_->closeEditor();
        }
    }

    void drain() { hooks_->drain(); }

    // ---- Requests ----

    [[nodiscard]] RawAnswer callRaw(std::string_view operationName, const std::string& request) {
        Presentation::IPresentationTransport* const transport = hooks_->transport();
        REQUIRE(transport != nullptr);
        if (transport == nullptr) {
            throw std::logic_error("callRaw: REQUIRE did not end the case");
        }
        return askTransport(*transport, operationName, request);
    }

    /// The response document; it may hold a contract error.
    [[nodiscard]] std::string call(PresentationOperation operation, const std::string& request) {
        INFO(Presentation::toWireName(operation) << " " << shortened(request));
        const RawAnswer answer = callRaw(Presentation::toWireName(operation), request);
        REQUIRE(answer.result == Steinberg::kResultOk);
        search(answer.document, operation == PresentationOperation::GetPresentationSchema);
        return answer.document;
    }

    /// Any operation, its answer reduced to what a refusal is judged by.
    [[nodiscard]] Answer ask(PresentationOperation operation, const std::string& request) {
        Answer answer;
        answer.document = call(operation, request);
        INFO(Presentation::toWireName(operation) << " answered " << shortened(answer.document));

        // The bare error document has one shape for every operation.
        const auto bare = Wire::decodeCancelResponse(answer.document);
        if (bare.value.has_value() && bare.value->error.has_value()) {
            answer.error = bare.value->error;
            return answer;
        }
        switch (operation) {
            case PresentationOperation::SetPresentationState: {
                const auto decoded = Wire::decodeStateChangeResponse(answer.document);
                const Presentation::StateChangeResponse& response = requireValue(decoded.value);
                answer.operationId = response.operationId;
                answer.status = response.status;
                answer.error = response.error;
                break;
            }
            case PresentationOperation::PerformPresentationAction:
            case PresentationOperation::ClearAllHighlights:
            case PresentationOperation::ResetPresentationState: {
                const auto decoded = Wire::decodeActionResponse(answer.document);
                const Presentation::ActionResponse& response = requireValue(decoded.value);
                answer.operationId = response.operationId;
                answer.status = response.status;
                answer.error = response.error;
                break;
            }
            default:
                REQUIRE(queryDecodes(operation, answer.document));
                break;
        }
        return answer;
    }

    /// An operation that must succeed: accepted, then completed.
    OperationId complete(PresentationOperation operation, const std::string& request) {
        INFO(Presentation::toWireName(operation) << " " << shortened(request));
        const Answer answer = ask(operation, request);
        REQUIRE(codeOf(answer.error) == "no error");
        const OperationRecord ended = settle(answer.operationId);
        REQUIRE(codeOf(ended.error) == "no error");
        REQUIRE(ended.status == OperationStatus::Completed);
        return answer.operationId;
    }

    OperationId complete(const ActionRequest& request) {
        return complete(PresentationOperation::PerformPresentationAction, Wire::encodePresentationRequest(request));
    }

    void reset() {
        complete(PresentationOperation::ResetPresentationState, Wire::encodePresentationRequest(OperationOptions{}));
    }

    /// Drains until the operation has ended, and once more: its events are out then, and so is anything that wrongly
    /// follows them. Needs an open editor.
    [[nodiscard]] OperationRecord settle(OperationId operationId) {
        const auto deadline = std::chrono::steady_clock::now() + kHangGuard;
        OperationRecord current = record(operationId);
        while (!isTerminal(current.status)) {
            REQUIRE(std::chrono::steady_clock::now() < deadline);
            drain();
            current = record(operationId);
        }
        drain();
        return current;
    }

    // ---- Typed queries; each must be answered with a result ----

    [[nodiscard]] Presentation::NegotiateResponse negotiate(const Presentation::VersionRange& offered) {
        const std::string document =
            call(PresentationOperation::NegotiatePresentationVersion, Wire::encodePresentationRequest(offered));
        INFO(document);
        const auto decoded = Wire::decodeNegotiateResponse(document);
        return requireValue(decoded.value);
    }

    [[nodiscard]] Presentation::LifecycleStatus lifecycle() {
        const std::string document = call(PresentationOperation::GetLifecycleStatus, Wire::encodeEmptyRequest());
        return resultOf(Wire::decodeLifecycleResponse(document), document);
    }

    [[nodiscard]] PresentationSchema schema() {
        const std::string document = call(PresentationOperation::GetPresentationSchema, Wire::encodeEmptyRequest());
        PresentationSchema result = resultOf(Wire::decodeSchemaResponse(document), document);
        REQUIRE_FALSE(result.elements.empty());
        return result;
    }

    [[nodiscard]] ReportedState state() {
        ReportedState reported;
        reported.document =
            call(PresentationOperation::GetPresentationState, Wire::encodePresentationRequest(StateQuery{}));
        reported.state = stateFrom(reported.document);
        return reported;
    }

    /// The state in an answer that was asked for elsewhere.
    [[nodiscard]] PresentationState stateFrom(const std::string& document) {
        search(document, false);
        return resultOf(Wire::decodeStateResponse(document), document).state;
    }

    [[nodiscard]] OperationRecord record(OperationId operationId) {
        const std::string document =
            call(PresentationOperation::GetOperationStatus, Wire::encodeOperationIdRequest(operationId));
        return resultOf(Wire::decodeOperationStatusResponse(document), document);
    }

    [[nodiscard]] Presentation::CancelResult cancel(OperationId operationId) {
        const std::string document =
            call(PresentationOperation::CancelOperation, Wire::encodeOperationIdRequest(operationId));
        return resultOf(Wire::decodeCancelResponse(document), document);
    }

    // ---- Events ----

    [[nodiscard]] std::vector<PresentationEvent> takeEvents() {
        std::vector<PresentationEvent> events = hooks_->takeEvents();
        for (const PresentationEvent& event : events) {
            search(Wire::encodePresentationEvent(event), false);
        }
        return events;
    }

private:
    template <typename Payload>
    [[nodiscard]] static Payload resultOf(const Wire::Decoded<Presentation::QueryResult<Payload>>& decoded,
                                          const std::string& document) {
        INFO(shortened(document));
        return requireValue(requireValue(decoded.value).result);
    }

    void search(const std::string& document, bool isSchema) {
        if (!searched_.insert(document).second) {
            return;  // the same text was searched before
        }
        std::string hit = forbidden_.firstHit(document);
        if (hit.empty() && !isSchema) {
            hit = outsideSchema_.firstHit(document);
        }
        if (!hit.empty()) {
            FAIL_CHECK("\"" << hit << "\" in " << shortened(document));
        }
    }

    const ConformanceHooks* hooks_;
    ForbiddenText forbidden_;
    ForbiddenText outsideSchema_;
    std::set<std::string> searched_;
    bool foundOpen_;  // last: its initialiser sends a request
};

// ==============================================================================
// Elements, picked out of the schema and the state
// ==============================================================================

[[nodiscard]] bool offers(const ElementDefinition& element, ActionType type) {
    return std::find(element.actions.begin(), element.actions.end(), type) != element.actions.end();
}

[[nodiscard]] ElementState stateOf(const PresentationState& state, std::string_view elementId) {
    const auto found = std::find_if(state.elements.begin(), state.elements.end(),
                                    [elementId](const auto& entry) { return entry.elementId == elementId; });
    INFO("the state of " << elementId);
    const bool reported = found != state.elements.end();
    REQUIRE(reported);
    return reported ? found->state : ElementState{};
}

[[nodiscard]] bool isAvailable(const PresentationState& state, const ElementDefinition& element) {
    return stateOf(state, element.elementId).available.value_or(false);
}

template <typename Predicate>
[[nodiscard]] const ElementDefinition* findElement(const PresentationSchema& schema, Predicate matches) {
    const auto found = std::find_if(schema.elements.begin(), schema.elements.end(), matches);
    return found == schema.elements.end() ? nullptr : &*found;
}

/// The first element that matches. A plugin without one cannot be checked, which is red and never skipped.
template <typename Predicate>
[[nodiscard]] const ElementDefinition& requireElement(const PresentationSchema& schema, std::string_view what,
                                                      Predicate matches) {
    const ElementDefinition* const found = findElement(schema, matches);
    INFO("the check needs " << what);
    REQUIRE(found != nullptr);
    if (found == nullptr) {
        throw std::logic_error("requireElement: REQUIRE did not end the case");
    }
    return *found;
}

/// Available, and in no collapsed panel or section. The contract calls an element inside a collapsed one `visible`, but
/// an action that needs it on the screen may fail there. What an expanded panel covers cannot be told from the schema,
/// so the checks pick their elements while the panels are in their default state.
[[nodiscard]] bool isInSight(const PresentationSchema& schema, const PresentationState& state,
                             const ElementDefinition& element) {
    if (!isAvailable(state, element)) {
        return false;
    }
    const ElementDefinition* current = &element;
    // Bounded by the number of elements, so that a wrong schema with a cycle of parents cannot hang the check.
    for (std::size_t steps = 0; current != nullptr && steps < schema.elements.size(); ++steps) {
        const std::string parent = current->parent.value_or("");
        if (parent.empty()) {
            return true;
        }
        if (!stateOf(state, parent).expanded.value_or(true)) {
            return false;
        }
        current = findElement(schema, [&parent](const auto& candidate) { return candidate.elementId == parent; });
    }
    return false;
}

[[nodiscard]] const ElementDefinition& requireHighlightable(const PresentationSchema& schema,
                                                            const PresentationState& state) {
    return requireElement(schema, "an element in sight that can be highlighted", [&](const auto& element) {
        return offers(element, ActionType::Highlight) && offers(element, ActionType::ClearHighlight) &&
               isInSight(schema, state, element);
    });
}

/// Every element below this one: its children, their children and so on.
[[nodiscard]] std::set<std::string> elementsBelow(const PresentationSchema& schema, const std::string& elementId) {
    std::set<std::string> below;
    bool grew = true;
    while (grew) {
        grew = false;
        for (const ElementDefinition& element : schema.elements) {
            const std::string parent = element.parent.value_or("");
            if (!parent.empty() && (parent == elementId || below.contains(parent))) {
                grew = below.insert(element.elementId).second || grew;
            }
        }
    }
    return below;
}

void requireUnknown(const PresentationSchema& schema, std::string_view elementId) {
    REQUIRE(Presentation::isValidElementId(elementId));
    const ElementDefinition* const found =
        findElement(schema, [elementId](const auto& element) { return element.elementId == elementId; });
    REQUIRE(found == nullptr);
}

// ==============================================================================
// Comparing states
// ==============================================================================

/// Every property of an element's state as text, in the codec's fixed order.
[[nodiscard]] std::string describe(const ElementState& state) {
    PresentationEvent carrier;
    carrier.state = state;
    return Wire::encodePresentationEvent(carrier);
}

[[nodiscard]] std::map<std::string, std::string> describeAll(const PresentationState& state) {
    std::map<std::string, std::string> described;
    for (const Presentation::ElementStateEntry& entry : state.elements) {
        described[entry.elementId] = describe(entry.state);
    }
    return described;
}

/// The elements of `after` whose state is not the one in `before`, with the state they have now.
[[nodiscard]] std::map<std::string, std::string> changedElements(const PresentationState& before,
                                                                 const PresentationState& after) {
    const std::map<std::string, std::string> old = describeAll(before);
    std::map<std::string, std::string> changed = describeAll(after);
    std::erase_if(changed, [&old](const auto& entry) {
        const auto was = old.find(entry.first);
        return was != old.end() && was->second == entry.second;
    });
    return changed;
}

/// One readable line per element, for a comparison that prints what differs.
[[nodiscard]] std::vector<std::string> linesOf(const std::map<std::string, std::string>& described) {
    std::vector<std::string> lines;
    lines.reserve(described.size());
    for (const auto& [elementId, text] : described) {
        lines.push_back(std::format("{} {}", elementId, text));
    }
    return lines;
}

void checkEqualStates(const PresentationState& reported, const PresentationState& shown) {
    CHECK(reported.elements.size() == shown.elements.size());
    CHECK(reported.selectedTab.value_or("none") == shown.selectedTab.value_or("none"));
    CHECK(reported.presentationMode.value_or("none") == shown.presentationMode.value_or("none"));
    CHECK_THAT(linesOf(changedElements(shown, reported)), Catch::Matchers::IsEmpty());  // reported, but not shown so
    CHECK_THAT(linesOf(changedElements(reported, shown)), Catch::Matchers::IsEmpty());  // shown, but not reported so
}

/// A complete report: every element of the schema in its order, with the properties that its type carries.
void checkReportIsComplete(const PresentationSchema& schema, const PresentationState& state) {
    REQUIRE(state.elements.size() == schema.elements.size());
    for (std::size_t i = 0; i < schema.elements.size(); ++i) {
        const ElementDefinition& element = schema.elements[i];
        const ElementState& reported = state.elements[i].state;
        INFO(element.elementId << " " << describe(reported));
        CHECK(state.elements[i].elementId == element.elementId);
        CHECK(reported.visible.has_value());
        CHECK(reported.available.has_value());
        CHECK(reported.selected.has_value() == (element.type == ElementType::Tab));
        CHECK(reported.open.has_value() == (element.type == ElementType::Popup));
        CHECK(reported.tooltipVisible.has_value() == (element.type == ElementType::Tooltip));
        CHECK(reported.expanded.has_value() == offers(element, ActionType::Expand));
    }
}

/// The schema's declared defaults, and nothing shown that a request would have to show.
void checkDefaultState(const PresentationSchema& schema, const PresentationState& state) {
    for (const ElementDefinition& element : schema.elements) {
        const ElementState reported = stateOf(state, element.elementId);
        const Presentation::ElementDefault defaults = element.defaultState.value_or(Presentation::ElementDefault{});
        INFO(element.elementId << " " << describe(reported));
        if (element.type == ElementType::Tab) {
            CHECK(reported.selected.value_or(false) == defaults.selected.value_or(false));
        }
        if (defaults.expanded.has_value()) {
            CHECK(reported.expanded.value_or(false) == defaults.expanded.value_or(false));
        }
        CHECK_FALSE(reported.open.value_or(false));
        CHECK_FALSE(reported.tooltipVisible.value_or(false));
        CHECK_FALSE(reported.highlighted.has_value());
    }
}

// ==============================================================================
// Refused requests
// ==============================================================================

/// The request is refused with this code in its own response, and changes nothing. The drain makes a change that was
/// queued in spite of the error.
Answer expectRefused(ConformanceClient& client, PresentationOperation operation, const std::string& request,
                     ErrorCode code) {
    INFO(Presentation::toWireName(operation) << " " << shortened(request));
    const bool editorOpen = client.lifecycle().editorExists;
    const std::string before = editorOpen ? client.state().document : std::string();

    Answer answer = client.ask(operation, request);
    CHECK(codeOf(answer.error) == Presentation::toWireName(code));

    if (editorOpen) {
        client.drain();
        const bool stateUnchanged = client.state().document == before;
        CHECK(stateUnchanged);
    }
    const std::int64_t notEnded = client.lifecycle().nonTerminalOperations;
    CHECK(notEnded == 0);
    return answer;
}

Answer expectRefused(ConformanceClient& client, const ActionRequest& request, ErrorCode code) {
    return expectRefused(client, PresentationOperation::PerformPresentationAction,
                         Wire::encodePresentationRequest(request), code);
}

struct EditorRequest {
    PresentationOperation operation;
    std::string request;
};

/// The five operations that need an editor, each with a request that an open editor in its default state completes.
[[nodiscard]] std::vector<EditorRequest> editorRequests(std::string_view highlightable) {
    return {
        {.operation = PresentationOperation::GetPresentationState,
         .request = Wire::encodePresentationRequest(StateQuery{})},
        {.operation = PresentationOperation::PerformPresentationAction,
         .request = Wire::encodePresentationRequest(action(highlightable, ActionType::Highlight))},
        {.operation = PresentationOperation::SetPresentationState,
         .request = Wire::encodePresentationRequest(highlightChanges(highlightable, 1))},
        {.operation = PresentationOperation::ClearAllHighlights,
         .request = Wire::encodePresentationRequest(OperationOptions{})},
        {.operation = PresentationOperation::ResetPresentationState,
         .request = Wire::encodePresentationRequest(OperationOptions{})},
    };
}

// ==============================================================================
// Discovery
// ==============================================================================

struct DiscoveryDocuments {
    std::string capabilities;
    std::string schema;
};

DiscoveryDocuments discover(ConformanceClient& client) {
    constexpr ApiVersion kOne{.major = 1, .minor = 0};

    const Presentation::NegotiateResponse agreed = client.negotiate({.min = kOne, .max = kOne});
    CHECK(codeOf(agreed.error) == "no error");
    const ApiVersion& agreedVersion = requireValue(agreed.result);
    CHECK(agreedVersion == kOne);
    for (const Presentation::VersionRange& withoutOne :
         {Presentation::VersionRange{.min = {.major = 2, .minor = 0}, .max = {.major = 3, .minor = 1}},
          Presentation::VersionRange{.min = {.major = 0, .minor = 1}, .max = {.major = 0, .minor = 9}}}) {
        INFO("a range from major " << withoutOne.min.major << " to " << withoutOne.max.major);
        const Presentation::NegotiateResponse refused = client.negotiate(withoutOne);
        CHECK_FALSE(refused.result.has_value());
        CHECK(codeOf(refused.error) == "unsupported_api_version");
        CHECK(refused.apiVersion == kOne);
    }

    DiscoveryDocuments documents;
    documents.capabilities =
        client.call(PresentationOperation::GetPresentationCapabilities, Wire::encodeEmptyRequest());
    INFO(documents.capabilities);
    const auto decoded = Wire::decodeCapabilitiesResponse(documents.capabilities);
    const Presentation::PresentationCapabilities& capabilities = requireValue(requireValue(decoded.value).result);
    CHECK(failureOf(Presentation::validateCapabilities(capabilities)) == "valid");
    const std::set<PresentationOperation> withoutEditor(capabilities.editorIndependentOperations.begin(),
                                                        capabilities.editorIndependentOperations.end());
    CHECK(withoutEditor == std::set<PresentationOperation>{
                               PresentationOperation::NegotiatePresentationVersion,
                               PresentationOperation::GetPresentationCapabilities,
                               PresentationOperation::GetLifecycleStatus, PresentationOperation::GetPresentationSchema,
                               PresentationOperation::GetOperationStatus, PresentationOperation::CancelOperation});

    documents.schema = client.call(PresentationOperation::GetPresentationSchema, Wire::encodeEmptyRequest());
    const bool sameTwice =
        client.call(PresentationOperation::GetPresentationSchema, Wire::encodeEmptyRequest()) == documents.schema;
    CHECK(sameTwice);
    const PresentationSchema schema = client.schema();
    CHECK(failureOf(Presentation::validateSchemaDocument(schema)) == "valid");
    CHECK(schema.pluginId == capabilities.pluginId);
    CHECK(schema.capabilities == capabilities.capabilities);
    CHECK(schema.highlightStyles == capabilities.highlightStyles);
    return documents;
}

// ==============================================================================
// A run of every action on one element per type
// ==============================================================================

struct ActionStep {
    std::string what;
    PresentationState before;
    PresentationState after;
    OperationId operationId = 0;
    std::vector<PresentationEvent> events;  // everything received since the step before
    bool repeated = false;                  // the same request once more, which changes nothing
};

ActionStep takeStep(ConformanceClient& client, PresentationOperation operation, const std::string& request,
                    bool repeated) {
    ActionStep step;
    step.what = std::string(Presentation::toWireName(operation)) + " " + request + (repeated ? " (repeated)" : "");
    step.repeated = repeated;
    step.before = client.state().state;
    step.operationId = client.complete(operation, request);
    step.after = client.state().state;
    step.events = client.takeEvents();
    return step;
}

/// Performs each action that the schema offers, on one element of each type that the schema has, each twice in a row,
/// and a reset after each element. Every highlight is persistent, because the views do not show a duration. Needs an
/// editor in its default state and leaves it so.
void runEveryAction(ConformanceClient& client, const std::function<void(const ActionStep&)>& visit) {
    const PresentationSchema schema = client.schema();
    std::size_t changes = 0;
    for (std::size_t t = 0; t < Presentation::WireNameTable<ElementType>::kNames.size(); ++t) {
        const auto type = static_cast<ElementType>(t);
        const auto isOfType = [type](const auto& element) { return element.type == type; };
        if (findElement(schema, isOfType) == nullptr) {
            continue;
        }
        const PresentationState start = client.state().state;
        // An unselected tab if there is one, so that `select` has something to change. An element in sight goes first,
        // but the tabs of a collapsed panel are taken too, because its strip can stay on the screen.
        const auto isUnselected = [&](const auto& candidate) {
            return isOfType(candidate) && isAvailable(start, candidate) &&
                   !stateOf(start, candidate.elementId).selected.value_or(false);
        };
        const ElementDefinition* element = findElement(schema, [&](const auto& candidate) {
            return isUnselected(candidate) && isInSight(schema, start, candidate);
        });
        if (element == nullptr) {
            element = findElement(schema, isUnselected);
        }
        if (element == nullptr) {
            element = &requireElement(schema, "an available element of each type", [&](const auto& candidate) {
                return isOfType(candidate) && isAvailable(start, candidate);
            });
        }

        // In the contract's order: open before close, highlight before clear_highlight.
        for (std::size_t a = 0; a < Presentation::WireNameTable<ActionType>::kNames.size(); ++a) {
            const auto offered = static_cast<ActionType>(a);
            if (!offers(*element, offered)) {
                continue;
            }
            const std::string request = Wire::encodePresentationRequest(action(element->elementId, offered));
            for (const bool repeated : {false, true}) {
                const ActionStep step =
                    takeStep(client, PresentationOperation::PerformPresentationAction, request, repeated);
                changes += changedElements(step.before, step.after).empty() ? 0U : 1U;
                visit(step);
            }
        }
        visit(takeStep(client, PresentationOperation::ResetPresentationState,
                       Wire::encodePresentationRequest(OperationOptions{}), false));
    }
    CHECK(changes > 0);  // otherwise the run has shown nothing
}

// ==============================================================================
// The emission rules
// ==============================================================================

/// The events of one completed operation. `lastSequence` is the number of the event before them, 0 when not known.
void checkStepEvents(const ActionStep& step, std::uint64_t& lastSequence) {
    INFO(step.what);
    REQUIRE_FALSE(step.events.empty());

    std::map<std::string, std::string> reported;  // the last state sent for each element
    std::set<std::string> selected;
    std::set<std::string> flipped;
    for (std::size_t i = 0; i < step.events.size(); ++i) {
        const PresentationEvent& event = step.events[i];
        INFO("event " << i << ": " << Wire::encodePresentationEvent(event));
        if (lastSequence != 0) {
            CHECK(event.sequence == lastSequence + 1);
        }
        lastSequence = event.sequence;
        CHECK(event.operationId.value_or(0) == step.operationId);

        const std::string elementId = event.elementId.value_or("");
        const ElementState state = event.state.value_or(ElementState{});
        const bool last = i + 1 == step.events.size();
        switch (event.type) {
            case EventType::PresentationStateChanged:
                CHECK_FALSE(last);
                reported[elementId] = describe(state);
                break;
            case EventType::SelectedTabChanged:
                CHECK_FALSE(last);
                CHECK(state.selected.value_or(false));
                selected.insert(elementId);
                break;
            case EventType::ElementVisibilityChanged:
                CHECK_FALSE(last);
                flipped.insert(elementId);
                break;
            case EventType::ActionCompleted:
                CHECK(last);  // one terminal event, after every state event
                CHECK(codeOf(event.error) == "no error");
                break;
            default:
                FAIL_CHECK("an event that this operation does not cause");
                break;
        }
    }
    CHECK(step.events.back().type == EventType::ActionCompleted);

    // Exactly the changes that were made, and for each element the state it has now.
    const std::map<std::string, std::string> changed = changedElements(step.before, step.after);
    CHECK(linesOf(reported) == linesOf(changed));
    std::set<std::string> newlySelected;
    std::set<std::string> newlyFlipped;
    for (const auto& [elementId, text] : changed) {
        const ElementState before = stateOf(step.before, elementId);
        const ElementState after = stateOf(step.after, elementId);
        if (after.selected.value_or(false) && !before.selected.value_or(false)) {
            newlySelected.insert(elementId);
        }
        if (after.visible != before.visible || after.available != before.available) {
            newlyFlipped.insert(elementId);
        }
    }
    CHECK(selected == newlySelected);
    CHECK(flipped == newlyFlipped);

    if (step.repeated) {
        CHECK(changed.empty());
        CHECK(step.events.size() == 1);
    }
}

// ==============================================================================
// Bounds
// ==============================================================================

/// Segments of the given lengths. The letter is no hexadecimal digit, so nothing here looks like an address.
[[nodiscard]] std::string identifierOf(const std::vector<std::size_t>& segmentLengths) {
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
[[nodiscard]] StateQuery unknownElements(std::size_t count) {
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

/// A request document filled up to `bytes` with white space, which JSON allows after a value.
[[nodiscard]] std::string padded(std::string request, std::size_t bytes) {
    REQUIRE(request.size() <= bytes);
    request.resize(bytes, ' ');
    return request;
}

/// Just inside a bound: whatever else the plugin answers, and however the operation ends, it is never
/// `invalid_action_arguments`. Leaves the default state.
void expectInside(ConformanceClient& client, PresentationOperation operation, const std::string& request) {
    INFO("inside: " << Presentation::toWireName(operation) << " " << shortened(request));
    const Answer answer = client.ask(operation, request);
    CHECK(codeOf(answer.error) != "invalid_action_arguments");
    if (answer.operationId != 0) {
        const OperationRecord ended = client.settle(answer.operationId);
        CHECK(codeOf(ended.error) != "invalid_action_arguments");
    }
    client.reset();
}

void expectBound(ConformanceClient& client, PresentationOperation operation, const std::string& request, bool inside) {
    if (inside) {
        expectInside(client, operation, request);
    } else {
        INFO("outside");
        expectRefused(client, operation, request, ErrorCode::InvalidActionArguments);
    }
}

void checkIdentifierBounds(ConformanceClient& client) {
    struct Row {
        std::vector<std::size_t> segments;
        std::size_t characters;
        bool inside;
    };
    const std::vector<Row> rows{
        {.segments = {48, 48, 30}, .characters = 128, .inside = true},
        {.segments = {48, 48, 31}, .characters = 129, .inside = false},
        {.segments = std::vector<std::size_t>(8, 2), .characters = 23, .inside = true},
        {.segments = std::vector<std::size_t>(9, 2), .characters = 26, .inside = false},
        {.segments = {48}, .characters = 48, .inside = true},
        {.segments = {49}, .characters = 49, .inside = false},
    };
    for (const Row& row : rows) {
        const std::string id = identifierOf(row.segments);
        INFO(row.segments.size() << " segments, " << id.size() << " characters");
        REQUIRE(id.size() == row.characters);
        expectBound(client, PresentationOperation::PerformPresentationAction,
                    Wire::encodePresentationRequest(action(id, ActionType::Highlight)), row.inside);
        expectBound(client, PresentationOperation::GetPresentationState,
                    Wire::encodePresentationRequest(StateQuery{.elementIds = std::vector<std::string>{id}}),
                    row.inside);
        expectBound(client, PresentationOperation::SetPresentationState,
                    Wire::encodePresentationRequest(highlightChanges(id, 1)), row.inside);
    }
}

void checkCollectionBounds(ConformanceClient& client, const std::string& target) {
    for (const std::size_t count : {std::size_t{4096}, std::size_t{4097}}) {
        INFO(count << " elements in a state query");
        expectBound(client, PresentationOperation::GetPresentationState,
                    Wire::encodePresentationRequest(unknownElements(count)), count == 4096);
    }
    for (const std::size_t count : {std::size_t{0}, std::size_t{1}, std::size_t{64}, std::size_t{65}}) {
        INFO(count << " changes");
        const std::string request = Wire::encodePresentationRequest(highlightChanges(target, count));
        const bool inside = count == 1 || count == 64;
        expectBound(client, PresentationOperation::SetPresentationState, request, inside);
        if (!inside) {  // the contract's ruling R-1: the error is the whole answer
            const Answer answer = client.ask(PresentationOperation::SetPresentationState, request);
            CHECK(answer.document.find("\"results\"") == std::string::npos);
        }
    }
}

void checkNumberBounds(ConformanceClient& client, const std::string& target) {
    struct Row {
        std::int64_t value;
        bool inside;
    };
    const ActionRequest highlight = action(target, ActionType::Highlight);

    for (const Row& row : {Row{.value = 0, .inside = false}, Row{.value = 1, .inside = true},
                           Row{.value = 600000, .inside = true}, Row{.value = 600001, .inside = false}}) {
        expectBound(client, PresentationOperation::PerformPresentationAction,
                    Wire::encodePresentationRequest(
                        highlightWith(target, {.style = std::nullopt, .durationMs = row.value})),
                    row.inside);
    }

    for (const Row& row : {Row{.value = 0, .inside = false}, Row{.value = 1, .inside = true},
                           Row{.value = 60000, .inside = true}, Row{.value = 60001, .inside = false}}) {
        ActionRequest perform = highlight;
        perform.timeoutMs = row.value;
        StateChangeRequest set = highlightChanges(target, 1);
        set.timeoutMs = row.value;
        const std::string options = Wire::encodePresentationRequest(OperationOptions{.timeoutMs = row.value});
        expectBound(client, PresentationOperation::PerformPresentationAction, Wire::encodePresentationRequest(perform),
                    row.inside);
        expectBound(client, PresentationOperation::SetPresentationState, Wire::encodePresentationRequest(set),
                    row.inside);
        expectBound(client, PresentationOperation::ClearAllHighlights, options, row.inside);
        expectBound(client, PresentationOperation::ResetPresentationState, options, row.inside);
    }

    // Inside, a number that is not the plugin's own is a mismatch, which is not an invalid argument.
    for (const Row& row : {Row{.value = 0, .inside = false}, Row{.value = 1, .inside = true},
                           Row{.value = 2147483647, .inside = true}, Row{.value = 2147483648, .inside = false}}) {
        for (const bool generation : {false, true}) {
            ActionRequest perform = highlight;
            StateChangeRequest set = highlightChanges(target, 1);
            (generation ? perform.schemaGeneration : perform.schemaRevision) = row.value;
            (generation ? set.schemaGeneration : set.schemaRevision) = row.value;
            expectBound(client, PresentationOperation::PerformPresentationAction,
                        Wire::encodePresentationRequest(perform), row.inside);
            expectBound(client, PresentationOperation::SetPresentationState, Wire::encodePresentationRequest(set),
                        row.inside);
        }
    }
}

/// Requests that the typed structures cannot express, or that the transport itself refuses.
void checkMalformedRequests(ConformanceClient& client, const std::string& target, const std::string& declaredStyle) {
    const std::string element = R"({"elementId":")" + target + R"(","action":)";
    expectRefused(client, PresentationOperation::PerformPresentationAction,
                  element + R"("highlight","arguments":{"colour":"red"}})", ErrorCode::InvalidActionArguments);
    std::string clearWithStyle = element + R"("clear_highlight","arguments":{"style":")";
    clearWithStyle += declaredStyle + R"("}})";
    expectRefused(client, PresentationOperation::PerformPresentationAction, clearWithStyle,
                  ErrorCode::InvalidActionArguments);
    expectRefused(client, PresentationOperation::PerformPresentationAction,
                  element + R"("clear_highlight","arguments":{}})", ErrorCode::InvalidActionArguments);

    // An operation name outside the eleven is no contract error: the transport refuses it and writes nothing.
    const std::string before = client.state().document;
    for (const std::string_view name :
         {"", "highlight", "get_presentation", "reset_presentation_state_now", "RESET_PRESENTATION_STATE"}) {
        INFO("operation name \"" << name << "\"");
        const RawAnswer answer = client.callRaw(name, Wire::encodeEmptyRequest());
        CHECK(answer.result == Steinberg::kInvalidArgument);
        CHECK(answer.document.empty());
    }
    client.drain();
    const bool stateUnchanged = client.state().document == before;
    CHECK(stateUnchanged);
}

// ==============================================================================
// Lifecycle
// ==============================================================================

void checkLifecycleStatus(ConformanceClient& client, bool editorOpen, std::int64_t notEnded) {
    const Presentation::LifecycleStatus status = client.lifecycle();
    CHECK(status.editorExists == editorOpen);
    CHECK(status.editorVisible == editorOpen);
    CHECK(status.operationsAvailable == editorOpen);
    CHECK(status.nonTerminalOperations == notEnded);
}

/// Without an editor: the five editor operations are refused, the other six answer.
void checkWithoutEditor(ConformanceClient& client, const std::string& highlightable) {
    checkLifecycleStatus(client, false, 0);
    for (const EditorRequest& row : editorRequests(highlightable)) {
        const Answer refused = expectRefused(client, row.operation, row.request, ErrorCode::EditorUnavailable);
        if (row.operation == PresentationOperation::GetPresentationState) {
            continue;  // a query is no operation and has no record
        }
        REQUIRE(refused.operationId != 0);
        const OperationRecord record = client.record(refused.operationId);
        CHECK(record.status == OperationStatus::Failed);
        CHECK(codeOf(record.error) == "editor_unavailable");
        const Presentation::CancelResult cancelled = client.cancel(refused.operationId);
        CHECK(cancelled.alreadyTerminal);
        CHECK(cancelled.status == OperationStatus::Failed);
    }
    static_cast<void>(discover(client));
    checkLifecycleStatus(client, false, 0);
}

void checkNoEventOf(ConformanceClient& client, OperationId operationId) {
    for (const PresentationEvent& event : client.takeEvents()) {
        INFO(Wire::encodePresentationEvent(event));
        CHECK(event.operationId.value_or(0) != operationId);
    }
}

void checkEditorClosedRecord(const OperationRecord& record) {
    CHECK(record.status == OperationStatus::Cancelled);
    CHECK(codeOf(record.error) == "operation_cancelled");
    CHECK(reasonOf(record.error) == "editor_closed");
}

// ==============================================================================
// Panels
// ==============================================================================

struct StateAtCompletion {
    OperationId operationId = 0;
    std::string document;  // the answer to a state query sent while `action_completed` was being delivered
};

/// Asks for the state inside the receiver call of each `action_completed`, for as long as it lives. The contract
/// answers a query there normally.
class CompletionWatch {
public:
    explicit CompletionWatch(const ConformanceHooks& hooks) : hooks_(&hooks) {
        hooks.observeEvents([this](const PresentationEvent& event) { onEvent(event); });
    }
    ~CompletionWatch() { hooks_->observeEvents({}); }
    CompletionWatch(const CompletionWatch&) = delete;
    CompletionWatch& operator=(const CompletionWatch&) = delete;
    CompletionWatch(CompletionWatch&&) = delete;
    CompletionWatch& operator=(CompletionWatch&&) = delete;

    /// What was seen since the last call.
    [[nodiscard]] std::vector<StateAtCompletion> take() { return std::exchange(seen_, {}); }

private:
    /// Runs inside the plugin, so it asserts nothing. A query that fails leaves a document that does not decode.
    void onEvent(const PresentationEvent& event) {
        if (event.type != EventType::ActionCompleted) {
            return;
        }
        StateAtCompletion seen{.operationId = event.operationId.value_or(0), .document = {}};
        Presentation::IPresentationTransport* const transport = hooks_->transport();
        if (transport != nullptr) {
            const std::string_view query = Presentation::toWireName(PresentationOperation::GetPresentationState);
            seen.document = askTransport(*transport, query, request_).document;
        }
        seen_.push_back(std::move(seen));
    }

    const ConformanceHooks* hooks_;
    std::string request_ = Wire::encodePresentationRequest(StateQuery{});
    std::vector<StateAtCompletion> seen_;
};

/// `visible` of each of these elements, one line each.
[[nodiscard]] std::vector<std::string> visibilityOf(const PresentationState& state,
                                                    const std::set<std::string>& elementIds) {
    std::vector<std::string> lines;
    lines.reserve(elementIds.size());
    for (const std::string& elementId : elementIds) {
        const std::optional<bool> visible = stateOf(state, elementId).visible;
        CHECK(visible.has_value());
        lines.push_back(std::format("{} {}", elementId, visible.value_or(false) ? "visible" : "hidden"));
    }
    return lines;
}

/// Moves the panel out of its default position and back, each request twice in a row.
void checkOnePanel(ConformanceClient& client, CompletionWatch& watch, const PresentationSchema& schema,
                   const ElementDefinition& panel, std::uint64_t& lastSequence) {
    INFO("panel " << panel.elementId);
    REQUIRE(offers(panel, ActionType::Expand));
    REQUIRE(offers(panel, ActionType::Collapse));
    const PresentationState start = client.state().state;
    REQUIRE(isAvailable(start, panel));
    const std::set<std::string> below = elementsBelow(schema, panel.elementId);
    CHECK_FALSE(below.empty());  // otherwise nothing is shown about its children

    const bool startsExpanded = stateOf(start, panel.elementId).expanded.value_or(false);
    for (const bool expand : {!startsExpanded, startsExpanded}) {
        const std::string request = Wire::encodePresentationRequest(
            action(panel.elementId, expand ? ActionType::Expand : ActionType::Collapse));
        for (const bool repeated : {false, true}) {
            const ActionStep step =
                takeStep(client, PresentationOperation::PerformPresentationAction, request, repeated);
            INFO(step.what);

            // The first request moves the value, the second finds it moved.
            const bool was = repeated ? expand : !expand;
            CHECK(stateOf(step.before, panel.elementId).expanded.value_or(!was) == was);
            CHECK(stateOf(step.after, panel.elementId).expanded.value_or(!expand) == expand);

            // The panel's state event before the terminal event; after a repeated request the terminal event alone.
            checkStepEvents(step, lastSequence);

            const std::vector<StateAtCompletion> completions = watch.take();
            REQUIRE(completions.size() == 1);
            CHECK(completions.front().operationId == step.operationId);
            const PresentationState atCompletion = client.stateFrom(completions.front().document);
            CHECK(stateOf(atCompletion, panel.elementId).expanded.value_or(!expand) == expand);

            const std::vector<std::string> visibleBefore = visibilityOf(step.before, below);
            CHECK(visibilityOf(atCompletion, below) == visibleBefore);
            CHECK(visibilityOf(step.after, below) == visibleBefore);
        }
    }
}

}  // namespace

// ==============================================================================
// The checks
// ==============================================================================

void checkDiscovery(const ConformanceHooks& hooks) {
    ConformanceClient client(hooks);
    hooks.closeEditor();
    const DiscoveryDocuments without = discover(client);
    client.startFreshEditor();
    const DiscoveryDocuments with = discover(client);

    CHECK(without.capabilities == with.capabilities);
    const bool sameSchema = without.schema == with.schema;
    CHECK(sameSchema);
    client.leaveAsFound();
}

void checkErrors(const ConformanceHooks& hooks) {
    ConformanceClient client(hooks);
    const PresentationSchema schema = client.schema();
    requireUnknown(schema, kUnknownElement);
    REQUIRE_FALSE(Presentation::isValidElementId(kMalformedElement));
    REQUIRE(std::find(schema.highlightStyles.begin(), schema.highlightStyles.end(), kUndeclaredStyle) ==
            schema.highlightStyles.end());
    const std::int64_t wrongRevision = schema.schemaRevision + 1;
    REQUIRE(wrongRevision <= Presentation::PresentationLimits::kMaxSchemaNumber);

    client.startFreshEditor();
    const PresentationState fresh = client.state().state;
    const std::string shown = requireHighlightable(schema, fresh).elementId;
    const std::string hidden =
        requireElement(schema, "a hidden element that can be highlighted", [&fresh](const auto& element) {
            return offers(element, ActionType::Highlight) && !isAvailable(fresh, element);
        }).elementId;
    const std::string withoutExpand =
        requireElement(schema, "an element that does not offer expand", [](const auto& element) {
            return !offers(element, ActionType::Expand);
        }).elementId;
    const std::string withoutHighlight =
        requireElement(schema, "an element that does not offer highlight", [](const auto& element) {
            return !offers(element, ActionType::Highlight);
        }).elementId;

    hooks.closeEditor();
    for (const EditorRequest& row : editorRequests(shown)) {
        expectRefused(client, row.operation, row.request, ErrorCode::EditorUnavailable);
    }
    // Steps 1 and 2: a malformed identifier, no editor.
    expectRefused(client, action(kMalformedElement, ActionType::Highlight), ErrorCode::InvalidActionArguments);
    expectRefused(client, action(shown, ActionType::Highlight), ErrorCode::EditorUnavailable);
    // Steps 2 and 3: no editor, a wrong schemaRevision. The control needs the editor.
    expectRefused(client, guarded(action(shown, ActionType::Highlight), wrongRevision), ErrorCode::EditorUnavailable);
    client.startFreshEditor();
    const Answer mismatch = expectRefused(client, guarded(action(shown, ActionType::Highlight), wrongRevision),
                                          ErrorCode::SchemaRevisionMismatch);
    const PresentationError& mismatchError = requireValue(mismatch.error);
    CHECK(mismatchError.expectedSchemaRevision.value_or(0) == wrongRevision);
    CHECK(mismatchError.actualSchemaRevision.value_or(0) == schema.schemaRevision);

    // Every action that an element does not offer, on one element of each type.
    std::size_t unsupported = 0;
    for (std::size_t t = 0; t < Presentation::WireNameTable<ElementType>::kNames.size(); ++t) {
        const auto type = static_cast<ElementType>(t);
        const ElementDefinition* const element =
            findElement(schema, [type](const auto& candidate) { return candidate.type == type; });
        for (std::size_t a = 0; element != nullptr && a < Presentation::WireNameTable<ActionType>::kNames.size(); ++a) {
            const auto unlisted = static_cast<ActionType>(a);
            if (!offers(*element, unlisted)) {
                expectRefused(client, action(element->elementId, unlisted), ErrorCode::UnsupportedAction);
                ++unsupported;
            }
        }
    }
    CHECK(unsupported > 0);

    // Steps 3 and 4: a wrong schemaRevision, an unknown element.
    expectRefused(client, guarded(action(kUnknownElement, ActionType::Highlight), wrongRevision),
                  ErrorCode::SchemaRevisionMismatch);
    expectRefused(client, action(kUnknownElement, ActionType::Highlight), ErrorCode::UnknownElement);
    expectRefused(client, PresentationOperation::GetPresentationState,
                  Wire::encodePresentationRequest(
                      StateQuery{.elementIds = std::vector<std::string>{shown, std::string(kUnknownElement)}}),
                  ErrorCode::UnknownElement);
    // Steps 4 and 5: an unknown element, `expand`. The control names a known element that does not offer it.
    expectRefused(client, action(kUnknownElement, ActionType::Expand), ErrorCode::UnknownElement);
    expectRefused(client, action(withoutExpand, ActionType::Expand), ErrorCode::UnsupportedAction);
    // Steps 5 and 6: `highlight` where it is not offered, an undeclared style.
    expectRefused(client, undeclaredHighlight(withoutHighlight), ErrorCode::UnsupportedAction);
    expectRefused(client, undeclaredHighlight(shown), ErrorCode::InvalidActionArguments);
    // Steps 6 and 7: an undeclared style, a hidden element.
    expectRefused(client, undeclaredHighlight(hidden), ErrorCode::InvalidActionArguments);
    expectRefused(client, action(hidden, ActionType::Highlight), ErrorCode::ElementUnavailable);

    // Steps 7 and 8: a hidden element, as many highlights as the plugin shows.
    const std::string capabilitiesDocument =
        client.call(PresentationOperation::GetPresentationCapabilities, Wire::encodeEmptyRequest());
    const auto capabilities = Wire::decodeCapabilitiesResponse(capabilitiesDocument);
    const auto maxHighlights =
        static_cast<std::size_t>(requireValue(requireValue(capabilities.value).result).maxHighlights);
    std::vector<std::string> candidates;
    for (const ElementDefinition& element : schema.elements) {
        if (candidates.size() <= maxHighlights && offers(element, ActionType::Highlight) &&
            isInSight(schema, fresh, element)) {
            candidates.push_back(element.elementId);
        }
    }
    REQUIRE(candidates.size() == maxHighlights + 1);
    const std::string oneTooMany = candidates.back();
    candidates.pop_back();
    for (const std::string& elementId : candidates) {
        client.complete(action(elementId, ActionType::Highlight));
    }
    expectRefused(client, action(hidden, ActionType::Highlight), ErrorCode::ElementUnavailable);

    // The control. The limit may be met in the response or when the request's turn comes, so the record is read.
    const std::string full = client.state().document;
    const Answer refused =
        client.ask(PresentationOperation::PerformPresentationAction,
                   Wire::encodePresentationRequest(action(oneTooMany, ActionType::Highlight)));
    const OperationRecord ended = client.settle(refused.operationId);
    CHECK(ended.status == OperationStatus::Failed);
    CHECK(codeOf(ended.error) == "action_execution_failed");
    CHECK(reasonOf(ended.error) == "too_many_highlights");
    const bool stateUnchanged = client.state().document == full;
    CHECK(stateUnchanged);

    client.leaveAsFound();
}

void checkBounds(const ConformanceHooks& hooks) {
    // The search finds what it is told to find; without a name it would prove nothing.
    REQUIRE_FALSE(hooks.forbiddenText.empty());
    const ForbiddenText forbidden(hooks.forbiddenText);
    CHECK_FALSE(forbidden.firstHit("\"" + hooks.forbiddenText.front() + "\"").empty());
    CHECK_FALSE(forbidden.firstHit("\"" + hooks.forbiddenText.back() + "\"").empty());
    CHECK(forbidden.firstHit("at 0x7ff6a1b2") == "0x7ff6a1b2");
    CHECK(forbidden.firstHit("at 00007FF6A1B2C3D4") == "00007FF6A1B2C3D4");

    ConformanceClient client(hooks);
    client.startFreshEditor();
    const PresentationSchema schema = client.schema();
    const std::string target = requireHighlightable(schema, client.state().state).elementId;
    REQUIRE_FALSE(schema.highlightStyles.empty());

    checkIdentifierBounds(client);
    checkCollectionBounds(client, target);
    checkNumberBounds(client, target);

    const std::string highlight = Wire::encodePresentationRequest(action(target, ActionType::Highlight));
    for (const std::size_t bytes : {std::size_t{1048576}, std::size_t{1048577}}) {
        INFO("a request document of " << bytes << " bytes");
        expectBound(client, PresentationOperation::PerformPresentationAction, padded(highlight, bytes),
                    bytes == 1048576);
    }
    checkMalformedRequests(client, target, schema.highlightStyles.front());

    // The client searches every document. The operations that the table does not reach send theirs here.
    static_cast<void>(discover(client));
    const OperationId last = client.complete(action(target, ActionType::ClearHighlight));
    const Presentation::CancelResult cancelled = client.cancel(last);
    CHECK(cancelled.alreadyTerminal);
    const std::vector<PresentationEvent> events = client.takeEvents();
    CHECK_FALSE(events.empty());
    client.leaveAsFound();
}

void checkStateEqualsViews(const ConformanceHooks& hooks) {
    ConformanceClient client(hooks);
    client.startFreshEditor();
    const PresentationState fresh = client.state().state;
    checkReportIsComplete(client.schema(), fresh);
    checkEqualStates(fresh, hooks.readViews());

    runEveryAction(client, [&hooks](const ActionStep& step) {
        INFO(step.what);
        checkEqualStates(step.after, hooks.readViews());
    });
    client.leaveAsFound();
}

void checkEventRules(const ConformanceHooks& hooks) {
    ConformanceClient client(hooks);
    client.startFreshEditor();
    std::uint64_t lastSequence = 0;
    runEveryAction(client, [&lastSequence](const ActionStep& step) { checkStepEvents(step, lastSequence); });

    // Queries send nothing.
    static_cast<void>(discover(client));
    static_cast<void>(client.state());
    static_cast<void>(client.lifecycle());
    client.drain();
    const std::vector<PresentationEvent> ofQueries = client.takeEvents();
    CHECK(ofQueries.empty());

    // An operation that fails in its own response still sends its one terminal event.
    requireUnknown(client.schema(), kUnknownElement);
    const Answer refused =
        expectRefused(client, action(kUnknownElement, ActionType::Highlight), ErrorCode::UnknownElement);
    client.drain();
    const std::vector<PresentationEvent> events = client.takeEvents();
    REQUIRE(events.size() == 1);
    const PresentationEvent& terminal = events.front();
    INFO(Wire::encodePresentationEvent(terminal));
    CHECK(terminal.type == EventType::ActionFailed);
    CHECK(terminal.sequence == lastSequence + 1);
    CHECK(terminal.operationId.value_or(0) == refused.operationId);
    CHECK(terminal.status.value_or(OperationStatus::Accepted) == OperationStatus::Failed);
    CHECK(codeOf(terminal.error) == "unknown_element");
    client.leaveAsFound();
}

void checkLifecycle(const ConformanceHooks& hooks) {
    ConformanceClient client(hooks);
    const PresentationSchema schema = client.schema();
    const std::string highlightable =
        requireElement(schema, "an element that can be highlighted", [](const auto& element) {
            return offers(element, ActionType::Highlight);
        }).elementId;

    // Before an editor.
    hooks.closeEditor();
    checkWithoutEditor(client, highlightable);

    // With an editor: the default state, and the five editor operations answer.
    client.startFreshEditor();
    checkLifecycleStatus(client, true, 0);
    const ReportedState first = client.state();
    checkDefaultState(schema, first.state);
    const std::string shown = requireHighlightable(schema, first.state).elementId;
    for (const EditorRequest& row : editorRequests(shown)) {
        if (row.operation == PresentationOperation::GetPresentationState) {
            const Answer answer = client.ask(row.operation, row.request);
            CHECK(codeOf(answer.error) == "no error");
        } else {
            client.complete(row.operation, row.request);
        }
    }

    // Another tab, a highlight and a moved panel, which must not reach the next editor. The highlight comes before the
    // panel moves, because the panel could cover its element.
    const ElementDefinition* const otherTab = findElement(schema, [&first](const auto& element) {
        return offers(element, ActionType::Select) && isAvailable(first.state, element) &&
               !stateOf(first.state, element.elementId).selected.value_or(false);
    });
    if (otherTab != nullptr) {
        client.complete(action(otherTab->elementId, ActionType::Select));
    }
    const std::string marked = requireHighlightable(schema, client.state().state).elementId;
    client.complete(action(marked, ActionType::Highlight));
    const ElementDefinition* const panel = findElement(schema, [&first](const auto& element) {
        return element.type == ElementType::Panel && offers(element, ActionType::Expand) &&
               offers(element, ActionType::Collapse) && isAvailable(first.state, element);
    });
    if (panel != nullptr) {
        const bool expanded = stateOf(first.state, panel->elementId).expanded.value_or(false);
        client.complete(action(panel->elementId, expanded ? ActionType::Collapse : ActionType::Expand));
    }
    const bool stateChanged = client.state().document != first.document;
    CHECK(stateChanged);

    // An operation that no tick has applied yet when the editor closes.
    const Answer open = client.ask(PresentationOperation::PerformPresentationAction,
                                   Wire::encodePresentationRequest(action(marked, ActionType::ClearHighlight)));
    REQUIRE(codeOf(open.error) == "no error");
    REQUIRE_FALSE(isTerminal(open.status));
    checkLifecycleStatus(client, true, 1);
    hooks.closeEditor();
    checkNoEventOf(client, open.operationId);
    checkEditorClosedRecord(client.record(open.operationId));
    checkWithoutEditor(client, highlightable);

    // Reopened: the default state again, and the old operation's record is still there.
    hooks.openEditor();
    client.drain();
    checkLifecycleStatus(client, true, 0);
    checkNoEventOf(client, open.operationId);
    const ReportedState again = client.state();
    checkDefaultState(schema, again.state);
    const bool sameAsFirst = again.document == first.document;
    CHECK(sameAsFirst);
    checkEditorClosedRecord(client.record(open.operationId));
    client.leaveAsFound();
}

void checkPanel(const ConformanceHooks& hooks) {
    REQUIRE(static_cast<bool>(hooks.observeEvents));
    ConformanceClient client(hooks);
    client.startFreshEditor();
    const PresentationSchema schema = client.schema();

    CompletionWatch watch(hooks);
    std::uint64_t lastSequence = 0;
    std::size_t panels = 0;
    for (const ElementDefinition& element : schema.elements) {
        if (element.type == ElementType::Panel) {
            checkOnePanel(client, watch, schema, element, lastSequence);
            ++panels;
        }
    }
    CHECK(panels > 0);  // a schema without a panel has shown nothing
    client.leaveAsFound();
}

}  // namespace SeraphisTest
