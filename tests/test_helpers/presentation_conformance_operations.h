#pragma once

// ==============================================================================
// Presentation conformance probe: changes, reset, restore, operations (Krate Demo Phase 17, FR-030, FR-031)
// ==============================================================================
// `changes.atomic`, `reset.defaults`, `restore.state` in the same and in a new editor, and the five `operations.*`
// checks. ConformanceClient::operationIds() holds every identifier of the run so far, over all its editors.
//
// Each check starts with an editor of its own, so that none depends on what the one before it left behind.
//
// A part of presentation_conformance_probe.h, the only file a caller includes. The signature is frozen by T090; helpers
// go into namespace detail::OperationsPart.
// ==============================================================================

#include "presentation_conformance_run.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Krate::TestSupport::detail {

namespace OperationsPart {

namespace Limits = Presentation::PresentationLimits;

using Presentation::ChangeOutcome;
using Presentation::ChangeResult;
using Presentation::ErrorCode;
using Presentation::StateChange;
using Presentation::StateChangeRequest;
using Presentation::StateProperty;

/// Well-formed, and in no schema.
inline constexpr std::string_view kNoSuchElement = "conformance.no_such_element";

// ==============================================================================
// Requests and comparisons
// ==============================================================================

[[nodiscard]] inline bool hasCode(const std::optional<PresentationError>& error, ErrorCode code) {
    return error.has_value() && error->code == code;
}

/// For clear_all_highlights and reset_presentation_state.
[[nodiscard]] inline std::string withoutOptions() { return Wire::encodePresentationRequest(OperationOptions{}); }

/// The first tick ends what waits and what has run out of time, the second sends whatever is left.
inline void tickTwice(ConformanceClient& client) {
    client.tick();
    client.tick();
}

/// The identifier of a request that now waits for the next tick. A refusal ends the check.
[[nodiscard]] inline OperationId acceptedId(ConformanceClient& client, PresentationOperation operation,
                                            const std::string& request) {
    const Answer answer = client.ask(operation, request);
    if (answer.error.has_value() || answer.operationId == 0) {
        stopCheck({.check = {},
                   .elementId = {},
                   .text = std::format("{}: not accepted, {}", Presentation::toWireName(operation),
                                       errorText(answer.error))});
    }
    return answer.operationId;
}

[[nodiscard]] inline PresentationState shownState(ProbeRun& run) {
    return run.recorder().hook("readViews", run.hooks().readViews)();
}

/// Neither the reported state nor the views differ from `before`. `cause` begins the text of a finding.
inline void expectUnchanged(ProbeRun& run, std::string_view check, const PresentationState& before,
                            std::string_view cause) {
    const auto compare = [&run, check, &before, cause](std::string_view source, const PresentationState& now) {
        const std::map<std::string, std::string> changed = changedElements(before, now);
        const std::string first = changed.empty() ? std::string() : changed.begin()->first;
        run.recorder().expect(check, first, changed.empty(), [&changed, cause, source] {
            return std::format("{} changed the {} state of {} elements, here to {}", cause, source, changed.size(),
                               changed.begin()->second);
        });
    };
    compare("reported", run.client().state().state);
    compare("shown", shownState(run));
}

// ==============================================================================
// Arrangements: what a capture holds (contract, "Capture and restore")
// ==============================================================================

/// The two restorable properties of every element that has one.
struct Arrangement {
    std::set<std::string> selected;  // the tabs
    std::map<std::string, bool> expanded;

    friend bool operator==(const Arrangement&, const Arrangement&) = default;
};

[[nodiscard]] inline std::string arrangementText(const Arrangement& arrangement) {
    std::string text = "selected";
    for (const std::string& tab : arrangement.selected) {
        text += " " + tab;
    }
    text += ", expanded";
    for (const auto& [elementId, expanded] : arrangement.expanded) {
        text += std::format(" {}={}", elementId, expanded);
    }
    return text;
}

[[nodiscard]] inline Arrangement captureOf(const PresentationState& state) {
    Arrangement captured;
    for (const Presentation::ElementStateEntry& entry : state.elements) {
        if (entry.state.selected.value_or(false)) {
            captured.selected.insert(entry.elementId);
        }
        if (entry.state.expanded.has_value()) {
            captured.expanded[entry.elementId] = *entry.state.expanded;
        }
    }
    return captured;
}

/// nullptr for a top-level element.
[[nodiscard]] inline const ElementDefinition* parentOf(const PresentationSchema& schema,
                                                       const ElementDefinition& element) {
    const std::string parent = element.parent.value_or("");
    return parent.empty() ? nullptr : findElement(schema, [&parent](const ElementDefinition& candidate) {
        return candidate.elementId == parent;
    });
}

/// The tabs that must be selected for this element to be visible, the outermost first.
[[nodiscard]] inline std::vector<const ElementDefinition*> tabsAbove(const PresentationSchema& schema,
                                                                     const ElementDefinition& element) {
    std::vector<const ElementDefinition*> tabs;
    const ElementDefinition* above = parentOf(schema, element);
    // Bounded by the number of elements, so that a wrong schema with a cycle of parents cannot hang the check.
    for (std::size_t steps = 0; above != nullptr && steps < schema.elements.size(); ++steps) {
        if (above->type == ElementType::Tab) {
            tabs.push_back(above);
        }
        above = parentOf(schema, *above);
    }
    std::reverse(tabs.begin(), tabs.end());
    return tabs;
}

[[nodiscard]] inline StateChange selection(const ElementDefinition& tab) {
    return {.elementId = tab.elementId, .property = StateProperty::Selected, .value = true};
}

/// The contract's restore: each `expanded` value after the tabs that make its element visible, then the selections. The
/// deepest groups come first, because reaching them selects the tabs above them.
[[nodiscard]] inline std::vector<StateChange> changesTo(const PresentationSchema& schema, const Arrangement& wanted) {
    std::vector<StateChange> changes;
    const auto reach = [&schema, &changes](const ElementDefinition& element) {
        for (const ElementDefinition* const tab : tabsAbove(schema, element)) {
            changes.push_back(selection(*tab));
        }
    };
    std::vector<const ElementDefinition*> selected;
    for (const ElementDefinition& element : schema.elements) {
        if (const auto expanded = wanted.expanded.find(element.elementId); expanded != wanted.expanded.end()) {
            reach(element);
            changes.push_back(
                {.elementId = element.elementId, .property = StateProperty::Expanded, .value = expanded->second});
        }
        if (wanted.selected.contains(element.elementId)) {
            selected.push_back(&element);
        }
    }
    std::stable_sort(selected.begin(), selected.end(),
                     [&schema](const ElementDefinition* first, const ElementDefinition* second) {
                         return tabsAbove(schema, *first).size() > tabsAbove(schema, *second).size();
                     });
    for (const ElementDefinition* const tab : selected) {
        reach(*tab);
        changes.push_back(selection(*tab));
    }
    return changes;
}

/// The schema's defaults, of the tabs and panels that a request can move.
[[nodiscard]] inline Arrangement defaultArrangement(const PresentationSchema& schema) {
    Arrangement arrangement;
    for (const ElementDefinition& element : schema.elements) {
        const Presentation::ElementDefault defaults = element.defaultState.value_or(Presentation::ElementDefault{});
        if (offers(element, ActionType::Select) && defaults.selected.value_or(false)) {
            arrangement.selected.insert(element.elementId);
        }
        if (offers(element, ActionType::Expand) && offers(element, ActionType::Collapse)) {
            arrangement.expanded[element.elementId] = defaults.expanded.value_or(false);
        }
    }
    return arrangement;
}

/// This tab, and the tabs above it, in place of the selected ones of their groups.
inline void selectIn(const PresentationSchema& schema, Arrangement& arrangement, const ElementDefinition& tab) {
    std::vector<const ElementDefinition*> wanted = tabsAbove(schema, tab);
    wanted.push_back(&tab);
    for (const ElementDefinition* const chosen : wanted) {
        for (const ElementDefinition& other : schema.elements) {
            if (other.type == ElementType::Tab && other.parent.value_or("") == chosen->parent.value_or("")) {
                arrangement.selected.erase(other.elementId);
            }
        }
        arrangement.selected.insert(chosen->elementId);
    }
}

/// Each tab of each group, with every panel at its default and with every panel at its other position.
[[nodiscard]] inline std::vector<Arrangement> everyPlace(const PresentationSchema& schema) {
    std::vector<Arrangement> places{defaultArrangement(schema)};
    const auto add = [&places](Arrangement place) {
        if (std::find(places.begin(), places.end(), place) == places.end()) {
            places.push_back(std::move(place));
        }
    };
    for (const ElementDefinition& element : schema.elements) {
        if (offers(element, ActionType::Select)) {
            Arrangement place = places.front();
            selectIn(schema, place, element);
            add(std::move(place));
        }
    }
    const std::vector<Arrangement> withDefaultPanels = places;
    for (Arrangement place : withDefaultPanels) {
        for (auto& panel : place.expanded) {
            panel.second = !panel.second;
        }
        add(std::move(place));
    }
    return places;
}

/// By actions, so that a wrong set_presentation_state cannot hide itself. An action that fails ends the check.
inline void goTo(ProbeRun& run, const Arrangement& place) {
    for (const StateChange& change : changesTo(run.schema(), place)) {
        ActionType action = ActionType::Select;
        if (change.property == StateProperty::Expanded) {
            action = change.value ? ActionType::Expand : ActionType::Collapse;
        }
        static_cast<void>(run.client().complete(actionRequest(change.elementId, action)));
    }
}

// ==============================================================================
// changes.atomic (FR-030)
// ==============================================================================

[[nodiscard]] inline std::string resultsText(const std::vector<ChangeResult>& results) {
    std::string text;
    for (const ChangeResult& result : results) {
        text += std::format("{}{}.{} {} with {}", text.empty() ? "" : ", ", result.elementId,
                            Presentation::toWireName(result.property), Presentation::toWireName(result.outcome),
                            errorText(result.error));
    }
    return text.empty() ? "none" : text;
}

/// One result per change, in request order, with these outcomes, and an error exactly where the outcome is `failed`.
inline void expectResults(ProbeRun& run, std::string_view source, const std::vector<StateChange>& changes,
                          const std::vector<ChangeResult>& results, const std::vector<ChangeOutcome>& outcomes) {
    bool matches = results.size() == changes.size() && outcomes.size() == changes.size();
    for (std::size_t i = 0; matches && i < changes.size(); ++i) {
        matches = results[i].elementId == changes[i].elementId && results[i].property == changes[i].property &&
                  results[i].outcome == outcomes[i] &&
                  results[i].error.has_value() == (outcomes[i] == ChangeOutcome::Failed);
    }
    run.recorder().expect("changes.atomic", {}, matches, [&] {
        std::string expected;
        for (const ChangeOutcome outcome : outcomes) {
            expected += " " + std::string(Presentation::toWireName(outcome));
        }
        return std::format("{}: the results are {}; expected{}", source, resultsText(results), expected);
    });
}

/// Refused at once and as a whole: the invalid change in the middle keeps the valid ones around it from being applied.
inline void expectNothingApplied(ProbeRun& run, const std::vector<StateChange>& changes, std::string_view reason) {
    ConformanceClient& client = run.client();
    const PresentationState before = client.state().state;
    const Answer answer = client.ask(PresentationOperation::SetPresentationState,
                                     Wire::encodePresentationRequest(StateChangeRequest{.changes = changes}));
    run.recorder().expect("changes.atomic", {},
                          answer.status == OperationStatus::Failed && answer.error.has_value(), [&answer, reason] {
                              return std::format("a request with {} is answered {} with {}", reason,
                                                 Presentation::toWireName(answer.status), errorText(answer.error));
                          });
    const std::vector<ChangeOutcome> outcomes{ChangeOutcome::NotApplied, ChangeOutcome::Failed,
                                              ChangeOutcome::NotApplied};
    const Presentation::StateChangeResponse response =
        decodedValue(Wire::decodeStateChangeResponse(answer.document), "the refused request");
    expectResults(run, std::format("the answer to a request with {}", reason), changes, response.results, outcomes);

    tickTwice(client);
    expectResults(run, std::format("the record of a request with {}", reason), changes,
                  client.record(response.operationId).results, outcomes);
    expectUnchanged(run, "changes.atomic", before, std::format("a request with {}", reason));
}

/// A change that fails while the request runs does not undo the one before it.
inline void expectEarlierChangeStays(ProbeRun& run, const StateChange& first, const StateChange& failing) {
    ConformanceClient& client = run.client();
    const std::vector<StateChange> changes{first, failing};
    // Both hooks first: without the second one the first must not be used.
    const std::function<void()>& stopFailing = run.recorder().hook("stopFailing", run.hooks().stopFailing);
    run.recorder().hook("failApplyOn", run.hooks().failApplyOn)(failing.elementId);
    run.recorder().runCheck("changes.atomic", [&run, &client, &changes, &first, &failing] {
        const OperationId operationId =
            acceptedId(client, PresentationOperation::SetPresentationState,
                       Wire::encodePresentationRequest(StateChangeRequest{.changes = changes}));
        const OperationRecord record = client.settle(operationId);
        run.recorder().expect("changes.atomic", failing.elementId, record.status == OperationStatus::Failed, [&record] {
            return std::format("a request of which one change fails ends {}", Presentation::toWireName(record.status));
        });
        expectResults(run, "a request of which the second change fails", changes, record.results,
                      {ChangeOutcome::Applied, ChangeOutcome::Failed});
        const PresentationState now = client.state().state;
        run.recorder().expect("changes.atomic", first.elementId,
                              stateOf(now, first.elementId).highlighted.has_value(),
                              "the change before the one that failed is gone");
        run.recorder().expect("changes.atomic", failing.elementId,
                              !stateOf(now, failing.elementId).highlighted.has_value(),
                              "the change that failed shows in the state");
    });
    stopFailing();
}

inline void changesAreAtomic(ProbeRun& run) {
    ConformanceClient& client = run.client();
    const PresentationSchema& schema = run.schema();
    client.startFreshEditor();
    const PresentationState before = client.state().state;

    const ElementDefinition& target = requireHighlightable(schema, before);
    const auto change = [](std::string_view elementId, StateProperty property) {
        return StateChange{.elementId = std::string(elementId), .property = property, .value = true};
    };
    const StateChange highlight = change(target.elementId, StateProperty::Highlighted);
    const ElementDefinition* const otherTab = findElement(schema, [&before](const ElementDefinition& element) {
        return offers(element, ActionType::Select) && isAvailable(before, element) &&
               !stateOf(before, element.elementId).selected.value_or(false);
    });
    // Without a tab to select: the same again, which is a success that changes nothing.
    const StateChange second = otherTab == nullptr ? highlight : selection(*otherTab);

    expectNothingApplied(run, {highlight, change(kNoSuchElement, StateProperty::Highlighted), second},
                         "an unknown element");
    // Only a tooltip has this property, and no tooltip can be highlighted.
    expectNothingApplied(run, {highlight, change(target.elementId, StateProperty::TooltipVisible), second},
                         "a property that the element does not have");

    // The valid changes alone, so that it was the invalid one that kept them from being applied.
    const std::vector<StateChange> valid{highlight, second};
    const OperationId applied =
        client.complete(PresentationOperation::SetPresentationState,
                        Wire::encodePresentationRequest(StateChangeRequest{.changes = valid}));
    expectResults(run, "a request with valid changes", valid, client.record(applied).results,
                  {ChangeOutcome::Applied, ChangeOutcome::Applied});
    const ElementState shown = stateOf(client.state().state, second.elementId);
    run.recorder().expect("changes.atomic", second.elementId,
                          otherTab == nullptr ? shown.highlighted.has_value() : shown.selected.value_or(false),
                          [&shown] { return "applied, but the state is " + describe(shown); });

    client.reset();
    const ElementDefinition* const failing = findElement(schema, [&](const ElementDefinition& element) {
        return element.elementId != target.elementId && element.type != ElementType::Tab &&
               offers(element, ActionType::Highlight) && isInSight(schema, before, element);
    });
    if (failing != nullptr) {
        expectEarlierChangeStays(run, highlight, change(failing->elementId, StateProperty::Highlighted));
    }
}

// ==============================================================================
// reset.defaults, restore.state (FR-030)
// ==============================================================================

/// On the first element in sight where it completes. A failure is no finding here: an expanded panel can cover an
/// element, which the schema does not say, and the sweep judges each action of each element.
inline void doSomewhere(ProbeRun& run, ActionType action) {
    const PresentationState state = run.client().state().state;
    for (const ElementDefinition& element : run.schema().elements) {
        // `open` on a panel is its `expand`, which goTo() has done.
        if (offers(element, action) && element.type != ElementType::Panel && isInSight(run.schema(), state, element) &&
            run.client().attempt(actionRequest(element.elementId, action)).failureText().empty()) {
            return;
        }
    }
}

/// Every element at its declared default, nothing open, shown or highlighted, and each scroll container at its start.
inline void expectDefaultState(ProbeRun& run, std::string_view source, const PresentationState& state) {
    std::vector<StateDifference> differences = differencesFromDefault(run.schema(), state);
    for (const Presentation::ElementStateEntry& entry : state.elements) {
        const Presentation::ScrollFraction scrolled =
            entry.state.scrollFraction.value_or(Presentation::ScrollFraction{});
        if (scrolled.vertical > 0.0 || scrolled.horizontal > 0.0) {
            differences.push_back(
                {.elementId = entry.elementId, .text = "not scrolled to its start: " + describe(entry.state)});
        }
    }
    if (differences.empty()) {
        run.recorder().expect("reset.defaults", {}, true, "");
    }
    for (const StateDifference& difference : differences) {
        run.recorder().expect("reset.defaults", difference.elementId, false,
                              std::format("{} after a reset: {}", source, difference.text));
    }
}

inline void resetRestoresDefaults(ProbeRun& run) {
    ConformanceClient& client = run.client();
    client.startFreshEditor();
    for (const Arrangement& place : everyPlace(run.schema())) {
        goTo(run, place);
        // The popup last: a menu that is open lies over everything else.
        for (const ActionType action :
             {ActionType::ScrollTo, ActionType::Highlight, ActionType::ShowTooltip, ActionType::Open}) {
            doSomewhere(run, action);
        }
        const OperationOutcome outcome =
            client.attempt(PresentationOperation::ResetPresentationState, withoutOptions());
        run.recorder().expect("reset.defaults", {}, outcome.failureText().empty(), [&outcome, &place] {
            return std::format("a reset from {}: {}", arrangementText(place), outcome.failureText());
        });
        expectDefaultState(run, "reported", client.state().state);
        expectDefaultState(run, "shown", shownState(run));
    }
}

/// The restore completes, and the reported `selected` and `expanded` values are the captured ones.
inline void expectRestored(ProbeRun& run, const Arrangement& captured, std::string_view where) {
    const std::vector<StateChange> changes = changesTo(run.schema(), captured);
    for (std::size_t first = 0; first < changes.size(); first += Limits::kMaxChangesPerRequest) {
        const std::size_t last = std::min(first + Limits::kMaxChangesPerRequest, changes.size());
        StateChangeRequest request;
        request.changes.assign(std::next(changes.begin(), static_cast<std::ptrdiff_t>(first)),
                               std::next(changes.begin(), static_cast<std::ptrdiff_t>(last)));
        const std::string failure = run.client()
                                        .attempt(PresentationOperation::SetPresentationState,
                                                 Wire::encodePresentationRequest(request))
                                        .failureText();
        if (!run.recorder().expect("restore.state", {}, failure.empty(), [&failure, &captured, where] {
                return std::format("{}: the restore of {} is {}", where, arrangementText(captured), failure);
            })) {
            return;
        }
    }
    const Arrangement restored = captureOf(run.client().state().state);
    run.recorder().expect("restore.state", {}, restored == captured, [&restored, &captured, where] {
        return std::format("{}: captured {}; restored {}", where, arrangementText(captured), arrangementText(restored));
    });
}

inline void stateIsRestored(ProbeRun& run) {
    ConformanceClient& client = run.client();
    client.startFreshEditor();
    std::vector<Arrangement> captures;
    for (const Arrangement& place : everyPlace(run.schema())) {
        goTo(run, place);
        captures.push_back(captureOf(client.state().state));
        client.reset();
        expectRestored(run, captures.back(), "in the same editor");
    }
    client.startFreshEditor();
    for (const Arrangement& captured : captures) {
        expectRestored(run, captured, "in a new editor");
        client.reset();
    }
}

// ==============================================================================
// operations.* (FR-031)
// ==============================================================================

inline void operationsTimeOut(ProbeRun& run) {
    ConformanceClient& client = run.client();
    client.startFreshEditor();
    const PresentationState before = client.state().state;
    const ElementDefinition& target = requireHighlightable(run.schema(), before);

    constexpr std::int64_t kShortMs = 1000;
    Presentation::ActionRequest request = actionRequest(target.elementId, ActionType::Highlight);
    request.timeoutMs = kShortMs;
    const OperationId late = acceptedId(client, PresentationOperation::PerformPresentationAction,
                                        Wire::encodePresentationRequest(request));
    // This one changes nothing, so that any change comes from the one that is too late.
    const OperationId inTime =
        acceptedId(client, PresentationOperation::ClearAllHighlights,
                   Wire::encodePresentationRequest(OperationOptions{.timeoutMs = Limits::kMaxTimeoutMs}));
    run.recorder().hook("advanceClock", run.hooks().advanceClock)(std::chrono::milliseconds{kShortMs + 1});
    // No wait for the end of the operation: an operation that stays open is what this check looks for.
    tickTwice(client);

    const OperationRecord ended = client.record(late);
    run.recorder().expect(
        "operations.timeout", target.elementId,
        ended.status == OperationStatus::Failed && hasCode(ended.error, ErrorCode::OperationTimeout), [&ended] {
            return std::format("an operation is {} with {} after its time", Presentation::toWireName(ended.status),
                               errorText(ended.error));
        });
    const OperationRecord other = client.record(inTime);
    run.recorder().expect("operations.timeout", {}, other.status == OperationStatus::Completed, [&other] {
        return std::format("an operation with time left is {} with {}", Presentation::toWireName(other.status),
                           errorText(other.error));
    });
    expectUnchanged(run, "operations.timeout", before, "an operation that timed out");
}

inline void expectCancelAnswer(ProbeRun& run, std::string_view what, OperationId operationId, OperationStatus status,
                               bool alreadyTerminal) {
    const Presentation::CancelResult result = run.client().cancel(operationId);
    run.recorder().expect("operations.cancel", {},
                          result.operationId == operationId && result.status == status &&
                              result.alreadyTerminal == alreadyTerminal,
                          [&result, what, status, alreadyTerminal] {
                              return std::format("a cancel of {} says {}, alreadyTerminal {}; expected {}, {}", what,
                                                 Presentation::toWireName(result.status), result.alreadyTerminal,
                                                 Presentation::toWireName(status), alreadyTerminal);
                          });
}

inline void operationsAreCancelled(ProbeRun& run) {
    ConformanceClient& client = run.client();
    client.startFreshEditor();
    const PresentationState before = client.state().state;
    const ElementDefinition& target = requireHighlightable(run.schema(), before);

    const OperationId waiting =
        acceptedId(client, PresentationOperation::PerformPresentationAction,
                   Wire::encodePresentationRequest(actionRequest(target.elementId, ActionType::Highlight)));
    expectCancelAnswer(run, "a waiting operation", waiting, OperationStatus::Cancelled, false);
    tickTwice(client);
    const OperationRecord record = client.record(waiting);
    run.recorder().expect(
        "operations.cancel", target.elementId,
        record.status == OperationStatus::Cancelled && hasCode(record.error, ErrorCode::OperationCancelled), [&record] {
            return std::format("the record of a cancelled operation says {} with {}",
                               Presentation::toWireName(record.status), errorText(record.error));
        });
    expectUnchanged(run, "operations.cancel", before, "a cancelled operation");
    expectCancelAnswer(run, "a cancelled operation", waiting, OperationStatus::Cancelled, true);

    const OperationId done = client.complete(PresentationOperation::ClearAllHighlights, withoutOptions());
    expectCancelAnswer(run, "a completed operation", done, OperationStatus::Completed, true);
}

inline void openOperationsAreLimited(ProbeRun& run) {
    constexpr std::string_view kCheck = "operations.open_limit";
    ConformanceClient& client = run.client();
    client.startFreshEditor();
    const std::string highlightable = requireHighlightable(run.schema(), client.state().state).elementId;

    const auto expectOpen = [&run, &client, kCheck](std::size_t expected, std::string_view when) {
        const std::int64_t open = client.lifecycle().nonTerminalOperations;
        run.recorder().expect(kCheck, {}, open == static_cast<std::int64_t>(expected), [open, expected, when] {
            return std::format("{}: {} operations are open, expected {}", when, open, expected);
        });
    };
    for (std::size_t i = 0; i < Limits::kMaxNonTerminalOperations; ++i) {
        static_cast<void>(acceptedId(client, PresentationOperation::ClearAllHighlights, withoutOptions()));
    }
    expectOpen(Limits::kMaxNonTerminalOperations, "before the one too many");

    // One too many of each operation that would have to wait.
    for (const EditorRequest& surplus : editorRequests(highlightable)) {
        if (surplus.operation == PresentationOperation::GetPresentationState) {
            continue;
        }
        const Answer answer = client.ask(surplus.operation, surplus.request);
        const bool refused = hasCode(answer.error, ErrorCode::ActionExecutionFailed) &&
                             answer.error->reason == "too_many_pending_operations";
        run.recorder().expect(kCheck, {}, refused, [&answer, &surplus] {
            return std::format("{} beyond the limit is answered {} with {}",
                               Presentation::toWireName(surplus.operation), Presentation::toWireName(answer.status),
                               errorText(answer.error));
        });
    }
    expectOpen(Limits::kMaxNonTerminalOperations, "after the one too many");

    client.waitUntil("the end of every open operation",
                     [&client] { return client.lifecycle().nonTerminalOperations == 0; });
    const std::string failure =
        client.attempt(PresentationOperation::ClearAllHighlights, withoutOptions()).failureText();
    run.recorder().expect(kCheck, {}, failure.empty(),
                          [&failure] { return "a request after the others have ended: " + failure; });
}

inline void endedOperationsAreKept(ProbeRun& run) {
    constexpr std::string_view kCheck = "operations.kept";
    ConformanceClient& client = run.client();
    client.startFreshEditor();

    // The first one ends before the others are asked for, so it is the oldest record.
    std::vector<OperationId> ids{client.complete(PresentationOperation::ClearAllHighlights, withoutOptions())};
    for (std::size_t i = 0; i < Limits::kMaxKeptOperationRecords; ++i) {
        ids.push_back(acceptedId(client, PresentationOperation::ClearAllHighlights, withoutOptions()));
    }
    client.waitUntil("the end of every open operation",
                     [&client] { return client.lifecycle().nonTerminalOperations == 0; });

    const auto statusOf = [&client](OperationId operationId) {
        return client.ask(PresentationOperation::GetOperationStatus, Wire::encodeOperationIdRequest(operationId));
    };
    const Answer dropped = statusOf(ids.front());
    run.recorder().expect(kCheck, {}, hasCode(dropped.error, ErrorCode::InvalidActionArguments), [&dropped] {
        return std::format("the record before the last {} is answered with {}", Limits::kMaxKeptOperationRecords,
                           errorText(dropped.error));
    });
    for (std::size_t i = 1; i < ids.size(); ++i) {
        const Answer kept = statusOf(ids[i]);
        if (!run.recorder().expect(kCheck, {}, !kept.error.has_value(), [&kept, &ids, i] {
                return std::format("the record of the operation {} before the last is gone: {}", ids.size() - 1 - i,
                                   errorText(kept.error));
            })) {
            continue;
        }
        const OperationRecord record = client.record(ids[i]);
        run.recorder().expect(kCheck, {},
                              record.operationId == ids[i] && record.status == OperationStatus::Completed, [&record] {
                                  return std::format("a kept record says {} with {}",
                                                     Presentation::toWireName(record.status), errorText(record.error));
                              });
    }
}

/// Over every request of the run, and at least over the two editors that this check opens.
inline void identifiersRise(ProbeRun& run) {
    ConformanceClient& client = run.client();
    for (int editor = 0; editor < 2; ++editor) {
        client.startFreshEditor();
        for (int request = 0; request < 2; ++request) {
            static_cast<void>(client.complete(PresentationOperation::ClearAllHighlights, withoutOptions()));
        }
    }
    const std::vector<OperationId>& ids = client.operationIds();
    const auto wrong = std::adjacent_find(ids.begin(), ids.end(),
                                          [](OperationId earlier, OperationId later) { return later <= earlier; });
    run.recorder().expect("operations.identifiers", {}, wrong == ids.end(), [wrong] {
        return std::format("operation {} came after operation {}", *std::next(wrong), *wrong);
    });
}

}  // namespace OperationsPart

/// The checks of the behaviour group that need no sweep. Opens and closes the editor itself.
inline void operationChecks(ProbeRun& run) {
    CheckRecorder& recorder = run.recorder();
    recorder.runCheck("changes.atomic", [&run] { OperationsPart::changesAreAtomic(run); });
    recorder.runCheck("reset.defaults", [&run] { OperationsPart::resetRestoresDefaults(run); });
    if (dueWithRestoration(run.offered())) {
        recorder.runCheck("restore.state", [&run] { OperationsPart::stateIsRestored(run); });
    }
    recorder.runCheck("operations.timeout", [&run] { OperationsPart::operationsTimeOut(run); });
    recorder.runCheck("operations.cancel", [&run] { OperationsPart::operationsAreCancelled(run); });
    recorder.runCheck("operations.open_limit", [&run] { OperationsPart::openOperationsAreLimited(run); });
    recorder.runCheck("operations.kept", [&run] { OperationsPart::endedOperationsAreKept(run); });
    recorder.runCheck("operations.identifiers", [&run] { OperationsPart::identifiersRise(run); });
    run.client().closeEditor();
}

}  // namespace Krate::TestSupport::detail
