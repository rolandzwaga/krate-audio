#pragma once

// ==============================================================================
// Presentation conformance probe: highlights (Krate Demo Phase 17, FR-027; Phase 23, FR-009)
// ==============================================================================
// The drawn highlight against the rectangle that the element shows, at every zoom step and content scale, and the rules
// of a highlight's life. An element whose `highlight` fails is one `highlight.failed` finding with the reason, and
// nothing else follows from it.
//
// A part of presentation_conformance_probe.h, the only file a caller includes. The signatures are frozen by T090;
// helpers go into namespace detail::HighlightPart.
// ==============================================================================

#include "presentation_conformance_run.h"

#include "vstgui/lib/crect.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Krate::TestSupport::detail {

namespace HighlightPart {

// The bars of FR-027, for each edge.
inline constexpr double kDesignTolerance = 0.01;  // design units
inline constexpr double kWindowTolerance = 0.05;  // window pixels

/// The style that the contract gives a `highlight` without one.
inline constexpr std::string_view kDefaultStyle = "demo_focus";

/// The time that a timed highlight gets, and a part of it: one part does not end it, two do. Passes on the clock hook.
inline constexpr std::int64_t kDurationMs = 60'000;
inline constexpr std::int64_t kPartOfDurationMs = 40'000;

struct ScaleStep {
    int percent;
    double contentScale;
};

/// The five zoom steps, and the other content scales at 100 %.
inline constexpr std::array kScaleSteps{
    ScaleStep{.percent = 100, .contentScale = 1.0},  ScaleStep{.percent = 125, .contentScale = 1.0},
    ScaleStep{.percent = 150, .contentScale = 1.0},  ScaleStep{.percent = 175, .contentScale = 1.0},
    ScaleStep{.percent = 200, .contentScale = 1.0},  ScaleStep{.percent = 100, .contentScale = 1.25},
    ScaleStep{.percent = 100, .contentScale = 2.0},
};

[[nodiscard]] inline bool edgesWithin(const VSTGUI::CRect& a, const VSTGUI::CRect& b, double tolerance) {
    return std::abs(a.left - b.left) <= tolerance && std::abs(a.top - b.top) <= tolerance &&
           std::abs(a.right - b.right) <= tolerance && std::abs(a.bottom - b.bottom) <= tolerance;
}

[[nodiscard]] inline std::size_t maximumOf(const ProbeRun& run) {
    return static_cast<std::size_t>(std::max<std::int64_t>(run.capabilities().maxHighlights, 1));
}

[[nodiscard]] inline std::vector<ShownRect> drawnHighlights(ProbeRun& run) {
    return run.recorder().hook("drawnHighlights", run.hooks().drawnHighlights)();
}

[[nodiscard]] inline bool shows(ProbeRun& run, const std::string& elementId) {
    return run.recorder().hook("shownRect", run.hooks().shownRect)(elementId).has_value();
}

// ==============================================================================
// Rectangles
// ==============================================================================

/// One highlight on the shown part of each of these elements, and no other.
inline void expectDrawnOn(ProbeRun& run, const std::vector<std::string>& elementIds, const std::string& where) {
    CheckRecorder& recorder = run.recorder();
    std::vector<ShownRect> drawn = drawnHighlights(run);
    recorder.expect("highlight.rect", {}, drawn.size() == elementIds.size(), [&] {
        return std::format("{}: {} highlights are drawn for {} elements", where, drawn.size(), elementIds.size());
    });

    const auto& shownRect = recorder.hook("shownRect", run.hooks().shownRect);
    for (const std::string& elementId : elementIds) {
        const std::optional<ShownRect> shown = shownRect(elementId);
        const auto own = std::find_if(drawn.begin(), drawn.end(), [&shown](const ShownRect& candidate) {
            return shown.has_value() && edgesWithin(candidate.design, shown->design, kDesignTolerance) &&
                   edgesWithin(candidate.window, shown->window, kWindowTolerance);
        });
        const bool found = own != drawn.end();
        recorder.expect("highlight.rect", elementId, found,
                        [&where] { return where + ": no highlight lies on the part of the element that shows"; });
        if (found) {
            drawn.erase(own);  // so that one highlight does not stand for two elements
        }
    }
}

/// While these are highlighted. Sends no request: the highlights follow a change of scale by themselves.
inline void expectDrawnAtEveryScale(ProbeRun& run, const std::vector<std::string>& elementIds,
                                    std::string_view place) {
    const ZoomHooks* const zoom = run.zoomHooks();
    if (zoom == nullptr) {
        expectDrawnOn(run, elementIds, std::string(place));
        return;
    }
    const auto useScale = [&run, zoom](const ScaleStep& step) {
        zoom->setZoom(step.percent);
        zoom->setContentScale(step.contentScale);
        run.client().tick();
    };
    // A check of its own, so that the scale is set back also when it stops.
    run.recorder().runCheck("highlight.rect", [&] {
        for (const ScaleStep& step : kScaleSteps) {
            useScale(step);
            expectDrawnOn(run, elementIds,
                          std::format("{}, zoom {} %, content scale {}", place, step.percent, step.contentScale));
        }
    });
    useScale(kScaleSteps.front());
}

/// At most as many elements as can be highlighted at once. Leaves them highlighted.
inline void highlightTogether(ProbeRun& run, std::span<const std::string> elementIds, std::string_view place) {
    std::vector<std::string> highlighted;
    for (const std::string& elementId : elementIds) {
        const std::string failure =
            run.client().attempt(actionRequest(elementId, ActionType::Highlight)).failureText();
        const bool worked = run.recorder().expect("highlight.failed", elementId, failure.empty(),
                                                  [&] { return std::format("{}: {}", place, failure); });
        if (worked) {
            run.noteHighlightWorked(elementId);
            highlighted.push_back(elementId);
        }
    }
    if (!highlighted.empty()) {
        expectDrawnAtEveryScale(run, highlighted, place);
    }
}

// ==============================================================================
// Rules
// ==============================================================================

/// The operation completes, and at that moment, before another tick, so many highlights are left in the frame.
inline void expectClearedBy(ProbeRun& run, PresentationOperation operation, const std::string& request,
                            std::size_t left) {
    ConformanceClient& client = run.client();
    OperationOutcome outcome{.answer = client.ask(operation, request), .record = std::nullopt};
    if (!outcome.answer.error.has_value()) {
        client.waitUntil("the end of the clearing", [&client, &outcome] {
            OperationRecord current = client.record(outcome.answer.operationId);
            const bool ended = isTerminal(current.status);
            outcome.record = std::move(current);
            return ended;
        });
    }
    const std::size_t drawn = drawnHighlights(run).size();
    const std::string failure = outcome.failureText();
    run.recorder().expect("highlight.cleared", {}, failure.empty(), failure);
    run.recorder().expect("highlight.cleared", {}, drawn == left, [&] {
        return std::format("{} has ended: {} highlights are drawn, expected {}", Presentation::toWireName(operation),
                           drawn, left);
    });
    client.tick();  // its events are out then
}

inline void expectAllCleared(ProbeRun& run) {
    expectClearedBy(run, PresentationOperation::ClearAllHighlights,
                    Wire::encodePresentationRequest(OperationOptions{}), 0);
}

/// Lets the time pass on the clock hook, then one tick.
inline void passTime(ProbeRun& run, std::int64_t durationMs) {
    run.recorder().hook("advanceClock", run.hooks().advanceClock)(std::chrono::milliseconds(durationMs));
    run.client().tick();
}

inline void highlightPersistently(ProbeRun& run, const std::string& elementId) {
    run.client().complete(actionRequest(elementId, ActionType::Highlight));
}

inline void highlightForDuration(ProbeRun& run, const std::string& elementId) {
    run.client().complete(highlightRequest(elementId, {.style = std::nullopt, .durationMs = kDurationMs}));
}

[[nodiscard]] inline std::optional<Presentation::HighlightState> reportedHighlight(ProbeRun& run,
                                                                                   const std::string& elementId) {
    return stateOf(run.client().state().state, elementId).highlighted;
}

/// Reported with this persistence, and the only highlight in the frame. `when` begins the text of a finding.
inline void expectOnlyHighlight(ProbeRun& run, std::string_view check, const std::string& elementId, bool persistent,
                                std::string_view when) {
    const std::optional<Presentation::HighlightState> reported = reportedHighlight(run, elementId);
    run.recorder().expect(
        check, elementId, reported.has_value() && reported->persistent == persistent,
        [&] { return std::format("{}: no {} highlight is reported", when, persistent ? "persistent" : "timed"); });
    const std::size_t drawn = drawnHighlights(run).size();
    run.recorder().expect(check, elementId, drawn == 1,
                          [&] { return std::format("{}: {} highlights are drawn, expected 1", when, drawn); });
}

inline void expectNotReported(ProbeRun& run, std::string_view check, const std::string& elementId) {
    run.recorder().expect(check, elementId, !reportedHighlight(run, elementId).has_value(),
                          "a highlight is reported that must be gone");
}

/// The elements that a new editor shows and whose highlight has worked in the sweep, in the schema's order.
[[nodiscard]] inline std::vector<std::string> targetsInNewEditor(ProbeRun& run) {
    run.client().startFreshEditor();
    const PresentationState state = run.client().state().state;
    std::vector<std::string> targets;
    for (const ElementDefinition& element : run.schema().elements) {
        if (run.workingHighlights().contains(element.elementId) && offers(element, ActionType::ClearHighlight) &&
            isInSight(run.schema(), state, element) && shows(run, element.elementId)) {
            targets.push_back(element.elementId);
        }
    }
    return targets;
}

inline void checkDefaultStyle(ProbeRun& run, const std::string& target) {
    highlightPersistently(run, target);
    const std::optional<Presentation::HighlightState> reported = reportedHighlight(run, target);
    run.recorder().expect("highlight.default_style", target,
                          reported.has_value() && reported->style == kDefaultStyle, [&reported] {
                              return std::format("a highlight without a style is reported with {}",
                                                 reported.has_value() ? reported->style : "no highlight");
                          });
}

/// Phase 23, FR-009: each declared style is reported by its name and lies on the element at every scale. The styles
/// follow each other without a clearing between them.
inline void checkEveryStyle(ProbeRun& run, const std::string& target) {
    for (const std::string& style : run.capabilities().highlightStyles) {
        run.client().complete(highlightRequest(target, {.style = style, .durationMs = std::nullopt}));
        const std::optional<Presentation::HighlightState> reported = reportedHighlight(run, target);
        run.recorder().expect("highlight.style", target, reported.has_value() && reported->style == style, [&] {
            return std::format("a highlight with the style {} is reported with {}", style,
                               reported.has_value() ? reported->style : "no highlight");
        });
        expectDrawnAtEveryScale(run, {target}, "the style " + style);
    }
}

inline void checkReplacement(ProbeRun& run, const std::string& target) {
    constexpr std::string_view kCheck = "highlight.replaced";
    highlightPersistently(run, target);
    highlightForDuration(run, target);
    expectOnlyHighlight(run, kCheck, target, false, "a timed highlight over a persistent one");

    // The same again: the state stays and the time starts again. The first one's time is over after two parts.
    passTime(run, kPartOfDurationMs);
    highlightForDuration(run, target);
    passTime(run, kPartOfDurationMs);
    expectOnlyHighlight(run, kCheck, target, false, "a second timed highlight, after the time of the first");

    highlightPersistently(run, target);
    passTime(run, 2 * kDurationMs);
    expectOnlyHighlight(run, kCheck, target, true, "a persistent highlight over a timed one, after its time");

    const std::vector<std::string>& styles = run.capabilities().highlightStyles;
    const auto other = std::find_if(styles.begin(), styles.end(),
                                    [](const std::string& style) { return style != kDefaultStyle; });
    if (other != styles.end()) {
        run.client().complete(highlightRequest(target, {.style = *other, .durationMs = std::nullopt}));
        const std::optional<Presentation::HighlightState> reported = reportedHighlight(run, target);
        run.recorder().expect(kCheck, target, reported.has_value() && reported->style == *other,
                              "a second highlight with another style: that style is not reported");
    }
}

inline void checkExpiry(ProbeRun& run, const std::string& target) {
    constexpr std::string_view kCheck = "highlight.expired";
    ConformanceClient& client = run.client();
    highlightForDuration(run, target);
    passTime(run, kPartOfDurationMs);
    expectOnlyHighlight(run, kCheck, target, false, "a timed highlight before its end");
    static_cast<void>(client.takeEvents());

    passTime(run, kPartOfDurationMs);
    run.recorder().expect(kCheck, target, drawnHighlights(run).empty(),
                          "the time is over and a highlight is still drawn");
    expectNotReported(run, kCheck, target);

    std::size_t ends = 0;
    std::size_t others = 0;
    for (const ReceivedEvent& received : client.takeEvents()) {
        const PresentationEvent& event = received.event;
        if (!event.state.has_value() || event.elementId != target) {
            continue;
        }
        const bool isTheEnd = event.type == Presentation::EventType::PresentationStateChanged &&
                              !event.operationId.has_value() && !event.state->highlighted.has_value();
        ++(isTheEnd ? ends : others);
    }
    run.recorder().expect(kCheck, target, ends == 1 && others == 0,
                          "the end of the time is not one state event without an operation");
}

/// The first one with `clear_highlight`, then all of them with `clear_all_highlights`.
inline void checkClearing(ProbeRun& run, std::span<const std::string> targets) {
    for (const std::string& elementId : targets) {
        highlightPersistently(run, elementId);
    }
    expectClearedBy(run, PresentationOperation::PerformPresentationAction,
                    Wire::encodePresentationRequest(actionRequest(targets.front(), ActionType::ClearHighlight)),
                    targets.size() - 1);
    expectNotReported(run, "highlight.cleared", targets.front());

    highlightPersistently(run, targets.front());
    expectAllCleared(run);
    for (const std::string& elementId : targets) {
        expectNotReported(run, "highlight.cleared", elementId);
    }
}

inline void checkMaximum(ProbeRun& run, std::span<const std::string> targets, const std::string& oneTooMany) {
    constexpr std::string_view kCheck = "highlight.maximum";
    for (const std::string& elementId : targets) {
        highlightPersistently(run, elementId);
    }
    const OperationOutcome outcome = run.client().attempt(actionRequest(oneTooMany, ActionType::Highlight));
    const std::optional<PresentationError> error =
        outcome.record.has_value() ? outcome.record->error : outcome.answer.error;
    run.recorder().expect(kCheck, oneTooMany,
                          error.has_value() && error->code == Presentation::ErrorCode::ActionExecutionFailed &&
                              error->reason == "too_many_highlights",
                          [&error] { return "one more than the declared maximum: " + errorText(error); });
    const std::size_t drawn = drawnHighlights(run).size();
    run.recorder().expect(kCheck, oneTooMany, drawn == targets.size(), [&] {
        return std::format("one more than the declared maximum: {} highlights are drawn, expected {}", drawn,
                           targets.size());
    });
}

}  // namespace HighlightPart

/// Highlights these elements in groups of `maxHighlights` and measures each group at every scale. The sweep calls it at
/// each place, with the elements in sight there that offer `highlight`. `place` says in words where the editor stands
/// and goes into the text of a finding. Notes each element that worked (ProbeRun::noteHighlightWorked) and leaves none
/// highlighted, and no event waiting. An element of which nothing shows, because a panel covers it or it is scrolled
/// out of view, is left out: a plugin may refuse it there.
inline void highlightsAtPlace(ProbeRun& run, std::span<const std::string> elementIds, std::string_view place) {
    CheckRecorder& recorder = run.recorder();
    std::vector<std::string> shown;
    recorder.runCheck("highlight.rect", [&] {
        for (const std::string& elementId : elementIds) {
            if (HighlightPart::shows(run, elementId)) {
                shown.push_back(elementId);
            }
        }
    });

    const std::size_t most = HighlightPart::maximumOf(run);
    for (std::size_t first = 0; first < shown.size(); first += most) {
        const std::span<const std::string> group =
            std::span<const std::string>(shown).subspan(first, std::min(most, shown.size() - first));
        recorder.runCheck("highlight.failed", [&] { HighlightPart::highlightTogether(run, group, place); });
        recorder.runCheck("highlight.cleared", [&] {
            HighlightPart::expectAllCleared(run);
            static_cast<void>(run.client().takeEvents());
        });
    }
}

/// Default style, every declared style, replacement, expiry, clearing and the maximum, on elements of
/// ProbeRun::workingHighlights(). Runs after a sweep, in a new editor, which it leaves open. Without enough such
/// elements a rule makes no comparison, and the group reports it as `checks.not_run` when it is due.
inline void highlightRules(ProbeRun& run) {
    std::vector<std::string> targets;
    run.recorder().runCheck("highlight.default_style",
                            [&] { targets = HighlightPart::targetsInNewEditor(run); });
    if (targets.empty()) {
        return;
    }

    // Each rule begins with nothing highlighted, whatever the one before has left.
    const auto checkRule = [&run](std::string_view check, const auto& body) {
        run.recorder().runCheck(check, [&run, &body] {
            run.client().complete(PresentationOperation::ClearAllHighlights,
                                  Wire::encodePresentationRequest(OperationOptions{}));
            body();
        });
    };
    const std::string& target = targets.front();
    const std::size_t most = HighlightPart::maximumOf(run);
    const std::span<const std::string> together =
        std::span<const std::string>(targets).first(std::min(most, targets.size()));

    checkRule("highlight.default_style", [&] { HighlightPart::checkDefaultStyle(run, target); });
    checkRule("highlight.style", [&] { HighlightPart::checkEveryStyle(run, target); });
    checkRule("highlight.replaced", [&] { HighlightPart::checkReplacement(run, target); });
    checkRule("highlight.expired", [&] { HighlightPart::checkExpiry(run, target); });
    checkRule("highlight.cleared", [&] { HighlightPart::checkClearing(run, together); });
    if (targets.size() > most) {
        checkRule("highlight.maximum", [&] { HighlightPart::checkMaximum(run, together, targets[most]); });
    }
}

}  // namespace Krate::TestSupport::detail
