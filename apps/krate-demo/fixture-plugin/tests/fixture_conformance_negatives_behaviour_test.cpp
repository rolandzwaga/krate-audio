// Krate Demo fixture tests: the seeded negatives of the behaviour table (specs/krate-demo-phase17 tasks.md T102; plan §7.2;
// FR-026 to FR-031, FR-039).

#include "fixture_conformance_support.h"

#include "vstgui/lib/crect.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Krate::DemoFixture::Test {

namespace {

namespace Wire = Presentation::Wire;

using Presentation::ActionType;
using Presentation::ElementState;
using Presentation::EventType;
using Presentation::OperationId;
using Presentation::OperationStatus;
using Presentation::PresentationEvent;
using Presentation::PresentationOperation;
using RawAnswer = BrokenFixture::RawAnswer;
using RealCall = BrokenFixture::RealCall;
using TestSupport::ShownRect;

constexpr std::string_view kControlsTab = "main.controls_tab";
constexpr std::string_view kAboutTab = "main.about_tab";
constexpr std::string_view kHeaderSection = "main.header_section";
constexpr std::string_view kModePopup = "controls.mode_popup";
constexpr std::string_view kGainControl = "controls.gain_control";
constexpr std::string_view kTonePanel = "controls.tone_panel";

constexpr std::string_view kDefaultStyle = "demo_focus";
// The style that these breaks change. Not measure_dark: the probe also uses the first style behind the default to
// replace a highlight, and a fault there is a finding of highlight.replaced too.
constexpr std::string_view kSecondStyle = "measure_light";

// The operations that an ActionResponse answers.
constexpr std::array kActionOperations{PresentationOperation::PerformPresentationAction,
                                       PresentationOperation::ClearAllHighlights,
                                       PresentationOperation::ResetPresentationState};

[[nodiscard]] bool isCall(std::string_view operation, PresentationOperation expected) {
    return operation == Presentation::toWireName(expected);
}

[[nodiscard]] bool isTerminalEvent(const PresentationEvent& event) {
    return event.type == EventType::ActionCompleted || event.type == EventType::ActionFailed;
}

[[nodiscard]] FixtureViewState viewsOf(FixtureSession& session) {
    return FixtureTestAccess::views(session.controller());
}

// ------------------------------------------------------------------------------
// What several breaks need
// ------------------------------------------------------------------------------

// The fixture gets each action request as `change` leaves it. The record of the operation still names what was asked for.
void changeActions(BrokenFixture& broken, std::function<void(Presentation::ActionRequest&)> change) {
    const auto asked = std::make_shared<std::map<OperationId, Presentation::ActionRequest>>();
    broken.changeCalls([asked, change = std::move(change)](std::string_view operation, const std::string& request,
                                                           const RealCall& real) {
        if (!isCall(operation, PresentationOperation::PerformPresentationAction))
            return real(operation, request);
        const auto decoded = Wire::decodeActionRequest(request);
        if (!decoded.value.has_value())
            return real(operation, request);
        Presentation::ActionRequest changed = *decoded.value;
        change(changed);
        RawAnswer answer = real(operation, Wire::encodePresentationRequest(changed));
        if (const auto response = Wire::decodeActionResponse(answer.document); response.value.has_value())
            asked->insert_or_assign(response.value->operationId, *decoded.value);
        return answer;
    });
    broken.changeAnswers<Presentation::OperationStatusResponse>(
        PresentationOperation::GetOperationStatus, [asked](Presentation::OperationStatusResponse& response) {
            if (!response.result.has_value())
                return;
            const auto request = asked->find(response.result->operationId);
            if (request == asked->end())
                return;
            response.result->elementId = request->second.elementId;
            response.result->action = request->second.action;
        });
}

// Makes the request one that completes and changes nothing: the selection of the tab that is selected already.
void makeNoOp(Presentation::ActionRequest& request, const FixtureViewState& views) {
    request.elementId = views.selectedTab;
    request.action = ActionType::Select;
    request.arguments.reset();
}

using StateChanger = std::function<void(const std::string& elementId, ElementState& state)>;

// In every state answer and in every event.
void changeReportedStates(BrokenFixture& broken, const StateChanger& change) {
    broken.changeAnswers<Presentation::StateResponse>(
        PresentationOperation::GetPresentationState, [change](Presentation::StateResponse& response) {
            if (!response.result.has_value())
                return;
            for (Presentation::ElementStateEntry& entry : response.result->state.elements)
                change(entry.elementId, entry.state);
        });
    broken.changeEvents([change](const PresentationEvent& event) {
        PresentationEvent changed = event;
        if (changed.elementId.has_value() && changed.state.has_value())
            change(*changed.elementId, *changed.state);
        return std::vector<PresentationEvent>{std::move(changed)};
    });
}

// The views show it too, so what is reported still equals them.
void changeReportedAndShownStates(BrokenFixture& broken, const StateChanger& change) {
    changeReportedStates(broken, change);
    auto& hooks = broken.hooks();
    hooks.readViews = [change, read = std::move(hooks.readViews)] {
        Presentation::PresentationState state = read();
        for (Presentation::ElementStateEntry& entry : state.elements)
            change(entry.elementId, entry.state);
        return state;
    };
}

// Numbers the events that `change` returns, so that the sequence stays without a gap whatever it adds or leaves out.
void changeNumberedEvents(BrokenFixture& broken, BrokenFixture::EventChange change) {
    broken.changeEvents([change = std::move(change), added = std::uint64_t{0}](const PresentationEvent& event) mutable {
        std::vector<PresentationEvent> events = change(event);
        for (std::size_t i = 0; i < events.size(); ++i)
            events[i].sequence = event.sequence + added + i;
        added += events.size();
        --added;   // `event` has a number of its own; below 0 it wraps, and the sum above wraps back
        return events;
    });
}

// ------------------------------------------------------------------------------
// Tabs, popups, tooltips, panels and scrolling (FR-026)
// ------------------------------------------------------------------------------

void keepTheOldTab(BrokenFixture& broken) {
    changeActions(broken, [&session = broken.session()](Presentation::ActionRequest& request) {
        const FixtureViewState views = viewsOf(session);
        if (request.action == ActionType::Select && views.editorOpen)
            makeNoOp(request, views);
    });
}

void leaveTheHiddenPopupOpen(BrokenFixture& broken) {
    changeReportedAndShownStates(broken, [](const std::string& elementId, ElementState& state) {
        if (elementId == kModePopup && !state.visible.value_or(true))
            state.open = true;
    });
}

void drawAnotherTooltipText(BrokenFixture& broken) {
    auto& hooks = broken.hooks();
    hooks.drawnTooltips = [drawn = std::move(hooks.drawnTooltips)] {
        std::vector<TestSupport::DrawnTooltip> tooltips = drawn();
        for (TestSupport::DrawnTooltip& tooltip : tooltips)
            tooltip.text = "Mode: the kind of filter";
        return tooltips;
    };
}

void keepThePanelCollapsed(BrokenFixture& broken) {
    changeActions(broken, [](Presentation::ActionRequest& request) {
        if (request.action == ActionType::Expand)
            request.action = ActionType::Collapse;
    });
}

void reportHalfTheScroll(BrokenFixture& broken) {
    changeReportedStates(broken, [](const std::string& /*elementId*/, ElementState& state) {
        if (state.scrollFraction.has_value())
            state.scrollFraction->vertical *= 0.5;
    });
}

// ------------------------------------------------------------------------------
// Highlights (FR-027)
// ------------------------------------------------------------------------------

void drawTheGainHighlightOnThePopup(BrokenFixture& broken) {
    auto& hooks = broken.hooks();
    hooks.drawnHighlights = [rectOf = hooks.shownRect, drawn = std::move(hooks.drawnHighlights)] {
        std::vector<ShownRect> highlights = drawn();
        if (highlights.empty())
            return highlights;   // perhaps without an editor, which shownRect needs
        const std::optional<ShownRect> own = rectOf(std::string(kGainControl));
        const std::optional<ShownRect> neighbour = rectOf(std::string(kModePopup));
        if (!own.has_value() || !neighbour.has_value())
            return highlights;
        for (ShownRect& highlight : highlights) {
            if (highlight.design == own->design)
                highlight = *neighbour;
        }
        return highlights;
    };
}

void drawOneHighlightHalfAUnitOff(BrokenFixture& broken) {
    auto& hooks = broken.hooks();
    hooks.drawnHighlights = [drawn = std::move(hooks.drawnHighlights)] {
        std::vector<ShownRect> highlights = drawn();
        if (!highlights.empty()) {
            highlights.front().design.offset(0.5, 0.0);
            highlights.front().window.offset(0.5, 0.0);
        }
        return highlights;
    };
}

[[nodiscard]] VSTGUI::CRect scaled(const VSTGUI::CRect& rect, double factor) {
    return {rect.left * factor, rect.top * factor, rect.right * factor, rect.bottom * factor};
}

// The fixture has no zoom, so this one is made up. At 200 % the highlights stay in the window where they were at 100 %.
void misplaceHighlightsAt200Percent(BrokenFixture& broken) {
    struct MadeUpZoom {
        int percent = 100;
        double contentScale = 1.0;
        [[nodiscard]] double factor() const { return percent / 100.0 * contentScale; }
    };
    const auto zoom = std::make_shared<MadeUpZoom>();
    auto& hooks = broken.hooks();
    hooks.zoom = TestSupport::ZoomHooks{.setZoom = [zoom](int percent) { zoom->percent = percent; },
                                        .setContentScale = [zoom](double scale) { zoom->contentScale = scale; }};
    hooks.shownRect = [zoom, rectOf = std::move(hooks.shownRect)](const std::string& elementId) {
        std::optional<ShownRect> shown = rectOf(elementId);
        if (shown.has_value())
            shown->window = scaled(shown->design, zoom->factor());
        return shown;
    };
    hooks.drawnHighlights = [zoom, drawn = std::move(hooks.drawnHighlights)] {
        std::vector<ShownRect> highlights = drawn();
        for (ShownRect& highlight : highlights) {
            if (zoom->percent == 200)
                highlight.design = scaled(highlight.design, 0.5);
            highlight.window = scaled(highlight.design, zoom->factor());
        }
        return highlights;
    };
}

// Also after the probe has let another element fail and stopped that.
void failEveryApplyOnTheGainControl(BrokenFixture& broken) {
    auto& hooks = broken.hooks();
    hooks.stopFailing = [fail = hooks.failApplyOn] { fail(std::string(kGainControl)); };
    hooks.stopFailing();
}

void useAnotherDefaultStyle(BrokenFixture& broken) {
    changeReportedAndShownStates(broken, [](const std::string& /*elementId*/, ElementState& state) {
        if (state.highlighted.has_value())
            state.highlighted->style = "demo_outline";
    });
}

// Only after a highlight that names its style, so the default style stays right.
void reportAnotherStyleThanTheOneAskedFor(BrokenFixture& broken) {
    const auto styleNamed = std::make_shared<bool>(false);
    changeActions(broken, [styleNamed](Presentation::ActionRequest& request) {
        if (request.action == ActionType::Highlight)
            *styleNamed = request.arguments.has_value() && request.arguments->style.has_value();
    });
    changeReportedAndShownStates(broken, [styleNamed](const std::string& /*elementId*/, ElementState& state) {
        if (*styleNamed && state.highlighted.has_value())
            state.highlighted->style = "demo_outline";
    });
}

void reportTheSecondStyleAsTheDefault(BrokenFixture& broken) {
    changeReportedAndShownStates(broken, [](const std::string& /*elementId*/, ElementState& state) {
        if (state.highlighted.has_value() && state.highlighted->style == kSecondStyle)
            state.highlighted->style = std::string(kDefaultStyle);
    });
}

void drawTheSecondStyleOnTheNeighbour(BrokenFixture& broken) {
    const auto highlighted = std::make_shared<std::string>();   // the element with the second style, or empty
    changeActions(broken, [highlighted](Presentation::ActionRequest& request) {
        if (request.action != ActionType::Highlight)
            return;
        const bool isSecond = request.arguments.has_value() && request.arguments->style == kSecondStyle;
        *highlighted = isSecond ? request.elementId : std::string{};
    });
    auto& hooks = broken.hooks();
    hooks.drawnHighlights = [highlighted, rectOf = hooks.shownRect, drawn = std::move(hooks.drawnHighlights)] {
        std::vector<ShownRect> highlights = drawn();
        if (highlights.empty() || highlighted->empty())
            return highlights;
        // A tab, because both tabs always show.
        const std::string_view neighbour = *highlighted == kControlsTab ? kAboutTab : kControlsTab;
        if (const std::optional<ShownRect> place = rectOf(std::string(neighbour)); place.has_value())
            highlights.assign(highlights.size(), *place);
        return highlights;
    };
}

void ignoreTheSecondHighlight(BrokenFixture& broken) {
    changeActions(broken, [&session = broken.session()](Presentation::ActionRequest& request) {
        const FixtureViewState views = viewsOf(session);
        const bool drawn = std::find(views.highlighted.begin(), views.highlighted.end(), request.elementId) !=
                           views.highlighted.end();
        if (request.action == ActionType::Highlight && drawn)
            makeNoOp(request, views);
    });
}

// Ten minutes, the longest duration there is, in place of the one that the probe waits for.
void letNoHighlightExpire(BrokenFixture& broken) {
    changeActions(broken, [](Presentation::ActionRequest& request) {
        if (request.arguments.has_value() && request.arguments->durationMs.has_value())
            request.arguments->durationMs = Presentation::PresentationLimits::kMaxDurationMs;
    });
}

// The view of one highlight stays in the frame until the next action.
void leaveOneHighlightDrawn(BrokenFixture& broken) {
    const auto left = std::make_shared<std::vector<ShownRect>>();
    auto& hooks = broken.hooks();
    broken.changeCalls([left, drawn = hooks.drawnHighlights](std::string_view operation, const std::string& request,
                                                             const RealCall& real) {
        if (isCall(operation, PresentationOperation::ClearAllHighlights)) {
            if (const std::vector<ShownRect> highlights = drawn(); !highlights.empty())
                left->assign(1, highlights.front());
        } else if (isCall(operation, PresentationOperation::PerformPresentationAction)) {
            left->clear();
        }
        return real(operation, request);
    });
    hooks.drawnHighlights = [left, drawn = std::move(hooks.drawnHighlights)] {
        std::vector<ShownRect> highlights = drawn();
        return highlights.empty() ? *left : highlights;
    };
}

// The fixture accepts as many as before, which is one more than it declares now.
void declareOneHighlightLess(BrokenFixture& broken) {
    broken.changeAnswers<Presentation::CapabilitiesResponse>(
        PresentationOperation::GetPresentationCapabilities, [](Presentation::CapabilitiesResponse& response) {
            if (response.result.has_value())
                --response.result->maxHighlights;
        });
}

// ------------------------------------------------------------------------------
// The state (FR-028)
// ------------------------------------------------------------------------------

void lieAboutOneProperty(BrokenFixture& broken) {
    changeReportedStates(broken, [](const std::string& elementId, ElementState& state) {
        if (elementId == kGainControl)
            state.visible = !state.visible.value_or(false);
    });
}

void leaveOutOneElement(BrokenFixture& broken) {
    broken.changeAnswers<Presentation::StateResponse>(
        PresentationOperation::GetPresentationState, [](Presentation::StateResponse& response) {
            if (response.result.has_value())
                std::erase_if(response.result->state.elements,
                              [](const auto& entry) { return entry.elementId == kHeaderSection; });
        });
}

// ------------------------------------------------------------------------------
// The events (FR-029)
// ------------------------------------------------------------------------------

void sendTheTerminalEventFirst(BrokenFixture& broken) {
    changeNumberedEvents(broken, [held = std::vector<PresentationEvent>{}](const PresentationEvent& event) mutable {
        if (!isTerminalEvent(event) && event.operationId.has_value()) {
            held.push_back(event);
            return std::vector<PresentationEvent>{};
        }
        std::vector<PresentationEvent> events{event};
        if (isTerminalEvent(event)) {
            events.insert(events.end(), held.begin(), held.end());
            held.clear();
        }
        return events;
    });
}

void sendTheTerminalEventTwice(BrokenFixture& broken) {
    changeNumberedEvents(broken, [](const PresentationEvent& event) {
        return std::vector<PresentationEvent>(isTerminalEvent(event) ? 2U : 1U, event);
    });
}

void sendAStateEventForANoOp(BrokenFixture& broken) {
    changeNumberedEvents(broken, [changedBy = OperationId{0}](const PresentationEvent& event) mutable {
        const OperationId operationId = event.operationId.value_or(0);
        if (event.state.has_value())
            changedBy = operationId;
        std::vector<PresentationEvent> events;
        if (event.type == EventType::ActionCompleted && changedBy != operationId) {
            ElementState shown;
            shown.visible = true;
            shown.available = true;
            PresentationEvent change;
            change.type = EventType::PresentationStateChanged;
            change.elementId = std::string(kHeaderSection);
            change.state = shown;
            change.operationId = event.operationId;
            events.push_back(std::move(change));
        }
        events.push_back(event);
        return events;
    });
}

void reportAFailureAsCompleted(BrokenFixture& broken) {
    broken.changeEvents([](const PresentationEvent& event) {
        PresentationEvent changed = event;
        if (event.type == EventType::ActionFailed && event.status == OperationStatus::Failed) {
            changed.type = EventType::ActionCompleted;
            changed.status = OperationStatus::Completed;
            changed.error.reset();
        }
        return std::vector<PresentationEvent>{std::move(changed)};
    });
}

// While an action_completed is delivered, the views still show what they showed before the tick.
void completeBeforeTheViewsChange(BrokenFixture& broken) {
    struct LateViews {
        Presentation::PresentationState beforeTick;
        bool completing = false;
    };
    const auto late = std::make_shared<LateViews>();
    auto& hooks = broken.hooks();
    hooks.tick = [late, read = hooks.readViews, tick = std::move(hooks.tick)] {
        late->beforeTick = read();
        tick();
    };
    hooks.readViews = [late, read = std::move(hooks.readViews)] {
        return late->completing ? late->beforeTick : read();
    };
    hooks.observeEvents = [late, observe = std::move(hooks.observeEvents)](
                              std::function<void(const std::string&)> observer) {
        if (!observer) {
            observe({});
            return;
        }
        observe([late, observer = std::move(observer)](const std::string& document) {
            const auto event = Wire::decodePresentationEvent(document);
            late->completing = event.value.has_value() && event.value->type == EventType::ActionCompleted;
            observer(document);
            late->completing = false;
        });
    };
}

// ------------------------------------------------------------------------------
// Changes, reset and restore (FR-030)
// ------------------------------------------------------------------------------

// A refused request leaves its valid changes applied, at once, and says so in its results.
void applyTheValidChanges(BrokenFixture& broken) {
    broken.changeCalls([&session = broken.session()](std::string_view operation, const std::string& request,
                                                     const RealCall& real) {
        RawAnswer answer = real(operation, request);
        if (!isCall(operation, PresentationOperation::SetPresentationState))
            return answer;
        const auto asked = Wire::decodeStateChangeRequest(request);
        auto response = Wire::decodeStateChangeResponse(answer.document);
        if (!asked.value.has_value() || !response.value.has_value() || !response.value->error.has_value())
            return answer;
        std::vector<Presentation::ChangeResult>& results = response.value->results;
        const bool oneIsInvalid = std::any_of(results.begin(), results.end(), [](const auto& result) {
            return result.outcome == Presentation::ChangeOutcome::Failed;
        });
        if (!oneIsInvalid)
            return answer;   // refused as a whole

        Presentation::StateChangeRequest valid;
        for (std::size_t i = 0; i < results.size(); ++i) {
            if (results[i].outcome != Presentation::ChangeOutcome::NotApplied)
                continue;
            results[i].outcome = Presentation::ChangeOutcome::Applied;
            valid.changes.push_back(asked.value->changes[i]);
        }
        if (valid.changes.empty())
            return answer;
        static_cast<void>(real(operation, Wire::encodePresentationRequest(valid)));
        session.drain();
        answer.document = Wire::encodePresentationResponse(*response.value);
        return answer;
    });
}

// The panel is expanded again right after the reset, which has brought its page back by then.
void leaveThePanelExpanded(BrokenFixture& broken) {
    broken.changeCalls([&session = broken.session()](std::string_view operation, const std::string& request,
                                                     const RealCall& real) {
        const bool wasExpanded =
            isCall(operation, PresentationOperation::ResetPresentationState) && viewsOf(session).panelExpanded;
        RawAnswer answer = real(operation, request);
        if (wasExpanded) {
            session.drain();
            static_cast<void>(real(Presentation::toWireName(PresentationOperation::PerformPresentationAction),
                                   Wire::encodePresentationRequest(
                                       TestSupport::detail::actionRequest(kTonePanel, ActionType::Expand))));
            session.drain();
        }
        return answer;
    });
}

// In every editor, the new one included.
void restoreAnotherTab(BrokenFixture& broken) {
    broken.changeCalls([](std::string_view operation, const std::string& request, const RealCall& real) {
        if (!isCall(operation, PresentationOperation::SetPresentationState))
            return real(operation, request);
        auto asked = Wire::decodeStateChangeRequest(request);
        if (!asked.value.has_value())
            return real(operation, request);
        for (Presentation::StateChange& change : asked.value->changes) {
            if (change.elementId == kControlsTab)
                change.elementId = std::string(kAboutTab);
            else if (change.elementId == kAboutTab)
                change.elementId = std::string(kControlsTab);
        }
        return real(operation, Wire::encodePresentationRequest(*asked.value));
    });
}

// ------------------------------------------------------------------------------
// Operations (FR-031)
// ------------------------------------------------------------------------------

[[nodiscard]] bool isTimeout(const std::optional<Presentation::PresentationError>& error) {
    return error.has_value() && error->code == Presentation::ErrorCode::OperationTimeout;
}

void leaveTheTimedOutPending(BrokenFixture& broken) {
    broken.changeAnswers<Presentation::OperationStatusResponse>(
        PresentationOperation::GetOperationStatus, [](Presentation::OperationStatusResponse& response) {
            if (!response.result.has_value() || !isTimeout(response.result->error))
                return;
            response.result->status = OperationStatus::Pending;
            response.result->results.clear();   // only an ended operation has them
            response.result->error.reset();
        });
    changeNumberedEvents(broken, [](const PresentationEvent& event) {
        return std::vector<PresentationEvent>(isTimeout(event.error) ? 0U : 1U, event);
    });
}

void denyThatTheOperationHadEnded(BrokenFixture& broken) {
    broken.changeAnswers<Presentation::CancelResponse>(
        PresentationOperation::CancelOperation, [](Presentation::CancelResponse& response) {
            if (response.result.has_value())
                response.result->alreadyTerminal = false;
        });
}

void acceptBeyondTheLimit(BrokenFixture& broken) {
    const auto accept = [](auto& response) {
        if (!response.error.has_value() || response.error->reason != "too_many_pending_operations")
            return false;
        response.status = OperationStatus::Accepted;
        response.error.reset();
        return true;
    };
    for (const PresentationOperation operation : kActionOperations)
        broken.changeAnswers<Presentation::ActionResponse>(
            operation, [accept](Presentation::ActionResponse& response) { accept(response); });
    broken.changeAnswers<Presentation::StateChangeResponse>(
        PresentationOperation::SetPresentationState, [accept](Presentation::StateChangeResponse& response) {
            if (accept(response))
                response.results.clear();   // only a request that ends at once has them
        });
}

// The fixture numbers its operations without a gap, so a record is gone here once the 255th after it has ended.
void keepOneRecordLess(BrokenFixture& broken) {
    broken.changeCalls([](std::string_view operation, const std::string& request, const RealCall& real) {
        RawAnswer answer = real(operation, request);
        if (!isCall(operation, PresentationOperation::GetOperationStatus))
            return answer;
        const auto asked = Wire::decodeOperationIdRequest(request);
        if (!asked.value.has_value())
            return answer;
        const auto hasEnded = [](const RawAnswer& status) {
            const auto response = Wire::decodeOperationStatusResponse(status.document);
            return response.value.has_value() && response.value->result.has_value() &&
                   TestSupport::detail::isTerminal(response.value->result->status);
        };
        constexpr OperationId kKept = Presentation::PresentationLimits::kMaxKeptOperationRecords - 1;
        if (!hasEnded(answer) || !hasEnded(real(operation, Wire::encodeOperationIdRequest(*asked.value + kKept))))
            return answer;
        Presentation::PresentationError error;
        error.code = Presentation::ErrorCode::InvalidActionArguments;
        error.message = "no operation with this identifier is kept";
        error.operationId = *asked.value;
        Presentation::OperationStatusResponse gone;
        gone.error = std::move(error);
        answer.document = Wire::encodePresentationResponse(gone);
        return answer;
    });
}

// Each new editor counts from 1. The numbers are translated both ways, so everything else works as before.
void startTheIdentifiersAgain(BrokenFixture& broken) {
    struct Identifiers {
        OperationId latest = 0;
        OperationId beforeEditor = 0;   // the latest one when the present editor opened
    };
    const auto identifiers = std::make_shared<Identifiers>();
    auto& hooks = broken.hooks();
    hooks.openEditor = [identifiers, open = std::move(hooks.openEditor)] {
        identifiers->beforeEditor = identifiers->latest;
        return open();
    };
    broken.changeCalls([identifiers](std::string_view operation, const std::string& request, const RealCall& real) {
        if (!isCall(operation, PresentationOperation::GetOperationStatus) &&
            !isCall(operation, PresentationOperation::CancelOperation))
            return real(operation, request);
        const auto asked = Wire::decodeOperationIdRequest(request);
        if (!asked.value.has_value())
            return real(operation, request);
        return real(operation, Wire::encodeOperationIdRequest(*asked.value + identifiers->beforeEditor));
    });

    const auto translate = [identifiers](OperationId& operationId) {
        identifiers->latest = std::max(identifiers->latest, operationId);
        if (operationId > identifiers->beforeEditor)
            operationId -= identifiers->beforeEditor;
    };
    for (const PresentationOperation operation : kActionOperations)
        broken.changeAnswers<Presentation::ActionResponse>(
            operation, [translate](Presentation::ActionResponse& response) { translate(response.operationId); });
    broken.changeAnswers<Presentation::StateChangeResponse>(
        PresentationOperation::SetPresentationState,
        [translate](Presentation::StateChangeResponse& response) { translate(response.operationId); });
    broken.changeAnswers<Presentation::OperationStatusResponse>(
        PresentationOperation::GetOperationStatus, [translate](Presentation::OperationStatusResponse& response) {
            if (response.result.has_value())
                translate(response.result->operationId);
        });
    broken.changeAnswers<Presentation::CancelResponse>(
        PresentationOperation::CancelOperation, [translate](Presentation::CancelResponse& response) {
            if (response.result.has_value())
                translate(response.result->operationId);
        });
    broken.changeEvents([translate](const PresentationEvent& event) {
        PresentationEvent changed = event;
        if (changed.operationId.has_value())
            translate(*changed.operationId);
        return std::vector<PresentationEvent>{std::move(changed)};
    });
}

} // namespace

std::vector<Negative> behaviourNegatives() {
    const auto row = [](std::string_view name, std::string_view expectedCheck,
                        std::function<void(BrokenFixture&)> breakIt, std::string_view expectedElement = {}) {
        return Negative{.name = name,
                        .group = TestSupport::kBehaviourGroup,
                        .expectedCheck = expectedCheck,
                        .expectedElement = expectedElement,
                        .breakIt = std::move(breakIt)};
    };
    const auto onlyRow = [&row](std::string_view name, std::string_view expectedCheck,
                                std::function<void(BrokenFixture&)> breakIt) {
        Negative negative = row(name, expectedCheck, std::move(breakIt));
        negative.nothingElse = true;
        return negative;
    };
    return {
        // plan §7.2, tabs.selected
        row("select completes and the old tab still shows", "tabs.selected", keepTheOldTab),
        // FR-046, contract row FR-037
        row("a hidden popup still says open", "tabs.hidden_subtree", leaveTheHiddenPopupOpen),
        // FR-046, contract row FR-038
        row("two popups open", "popups.one_open", [](BrokenFixture& broken) { broken.addSecondPopup(); }),
        // FR-046, contract row FR-038
        row("two tooltips visible", "tooltip.one_visible", [](BrokenFixture& broken) { broken.addSecondTooltip(); }),
        // FR-046, contract row FR-014
        row("a tooltip with another element's text", "tooltip.text", drawAnotherTooltipText),
        // plan §7.2, panels.moved
        row("expand completes and the panel is still collapsed", "panels.moved", keepThePanelCollapsed),
        // plan §7.2, scroll.in_view
        row("the reported scrollFraction is not the live view's", "scroll.in_view", reportHalfTheScroll),

        // SC-013, highlights
        row("a highlight on the neighbour", "highlight.rect", drawTheGainHighlightOnThePopup),
        // SC-013, highlights
        row("a highlight off by 0.5 design units", "highlight.rect", drawOneHighlightHalfAUnitOff),
        // SC-013, highlights
        row("a highlight right at 100 % and wrong at 200 %", "highlight.rect", misplaceHighlightsAt200Percent),
        // plan §7.2, highlight.failed
        row("the apply of one element fails during the sweep", "highlight.failed", failEveryApplyOnTheGainControl,
            kGainControl),
        // FR-046, contract row FR-014
        row("another default style", "highlight.default_style", useAnotherDefaultStyle),
        // krate-demo-phase23 FR-009
        row("a named style is reported as another one", "highlight.style", reportAnotherStyleThanTheOneAskedFor),
        // krate-demo-phase23 SC-019
        onlyRow("a second style is reported as the first", "highlight.style", reportTheSecondStyleAsTheDefault),
        // krate-demo-phase23 SC-019
        onlyRow("a second style is drawn on the neighbour", "highlight.rect", drawTheSecondStyleOnTheNeighbour),
        // FR-046, contract row FR-035
        row("the old duration stays after a second highlight", "highlight.replaced", ignoreTheSecondHighlight),
        // FR-046, contract row FR-035
        row("an expired highlight stays", "highlight.expired", letNoHighlightExpire),
        // FR-046, contract row FR-018
        row("one highlight view stays after clear_all_highlights", "highlight.cleared", leaveOneHighlightDrawn),
        // FR-046, contract row FR-035
        row("one highlight too many is accepted", "highlight.maximum", declareOneHighlightLess),

        // FR-046, contract row FR-012
        row("the state lies about one property", "state.equals_views", lieAboutOneProperty),
        // FR-046, contract row FR-020
        row("one element is left out of the state", "state.complete", leaveOutOneElement),

        // plan §7.2, events.order
        row("the terminal event comes before the state event", "events.order", sendTheTerminalEventFirst),
        // FR-046, contract row FR-028
        row("a second terminal event", "events.one_terminal", sendTheTerminalEventTwice),
        // FR-046, contract row FR-039
        row("a no-op sends a state event", "events.no_op", sendAStateEventForANoOp),
        // plan §7.2, events.failure
        row("a failed action is completed in its event", "events.failure", reportAFailureAsCompleted),
        // FR-046, contract row FR-031
        row("action_completed before the views change", "events.after_views", completeBeforeTheViewsChange),

        // FR-046, contract row FR-015
        row("a valid change is applied beside an invalid one", "changes.atomic", applyTheValidChanges),
        // FR-046, contract row FR-019
        row("the reset leaves a panel expanded", "reset.defaults", leaveThePanelExpanded),
        // FR-046, contract row FR-049
        row("the new editor restores another tab", "restore.state", restoreAnotherTab),

        // FR-046, contract row FR-033
        row("an operation stays pending after its time", "operations.timeout", leaveTheTimedOutPending),
        // FR-046, contract row FR-017
        row("a cancel after the end says alreadyTerminal false", "operations.cancel", denyThatTheOperationHadEnded),
        // FR-046, contract row FR-034
        row("the 257th open operation is accepted", "operations.open_limit", acceptBeyondTheLimit),
        // FR-046, contract row FR-016
        row("the oldest record is gone after 255", "operations.kept", keepOneRecordLess),
        // FR-046, contract row FR-032
        row("the second editor starts at 1 again", "operations.identifiers", startTheIdentifiersAgain),
    };
}

TEST_CASE("KrateDemoFixture_ConformanceNegatives_Behaviour", "[krate-demo][fixture][conformance]") {
    runNegatives(behaviourNegatives());
}

} // namespace Krate::DemoFixture::Test
