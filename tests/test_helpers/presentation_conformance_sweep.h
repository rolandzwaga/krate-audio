#pragma once

// ==============================================================================
// Presentation conformance probe: the sweep (Krate Demo Phase 17, FR-022, FR-026, FR-028, FR-029)
// ==============================================================================
// One walk over every place of the editor (each tab of each group, each panel position) and, at each place, over every
// element and action in sight: request, wait, compare. No element and no action is left out.
//
// Whether an element is in sight is asked from the live views (readViews and shownRect), never from the plugin. An
// element that shows the same rectangle at a later place is not used there again. One that shows another part, because a
// panel moved, is. An element that never shows at any place is a finding of the check of its first action.
//
// Each action that completes is requested once more for each element type, which must change nothing. Besides, once in
// the sweep where the schema allows it: a second popup and a second tooltip while the first one shows; for each tab
// group and each kind of mark (popup, tooltip, highlight), a change of tab by the host and by the user that hides it;
// an action that fails when it is applied, and one that is refused.
//
// A part of presentation_conformance_probe.h, the only file a caller includes. The signature is frozen by T090; helpers
// go into namespace detail::SweepPart.
// ==============================================================================

#include "presentation_conformance_highlight.h"
#include "presentation_conformance_run.h"

#include "vstgui/lib/crect.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <format>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace Krate::TestSupport::detail {

/// HighlightsOnly goes to the same places and does nothing there but highlightsAtPlace().
enum class SweepScope : std::uint8_t { All, HighlightsOnly };

namespace SweepPart {

using Presentation::EventType;

// ==============================================================================
// States
// ==============================================================================

[[nodiscard]] inline bool sameHighlight(const std::optional<Presentation::HighlightState>& a,
                                        const std::optional<Presentation::HighlightState>& b) {
    if (!a.has_value() || !b.has_value()) {
        return a.has_value() == b.has_value();
    }
    return a->style == b->style && a->persistent == b->persistent;
}

[[nodiscard]] inline bool sameFraction(const std::optional<Presentation::ScrollFraction>& a,
                                       const std::optional<Presentation::ScrollFraction>& b) {
    if (!a.has_value() || !b.has_value()) {
        return a.has_value() == b.has_value();
    }
    return a->vertical == b->vertical && a->horizontal == b->horizontal;
}

[[nodiscard]] inline bool sameElement(const ElementState& a, const ElementState& b) {
    return a.selected == b.selected && a.open == b.open && a.expanded == b.expanded && a.visible == b.visible &&
           a.available == b.available && a.tooltipVisible == b.tooltipVisible &&
           sameHighlight(a.highlighted, b.highlighted) && sameFraction(a.scrollFraction, b.scrollFraction);
}

/// Every element in the same order with the same state. The quick answer of nearly every step: stateDifferences()
/// writes each element as text, which is slow for hundreds of elements.
[[nodiscard]] inline bool sameElements(const PresentationState& a, const PresentationState& b) {
    return std::equal(a.elements.begin(), a.elements.end(), b.elements.begin(), b.elements.end(),
                      [](const auto& one, const auto& other) {
                          return one.elementId == other.elementId && sameElement(one.state, other.state);
                      });
}

/// Unlike detail::stateOf this ends no check: an element that is left out has a state without any property.
[[nodiscard]] inline ElementState stateOrNothing(const PresentationState& state, std::string_view elementId) {
    const auto found = std::find_if(state.elements.begin(), state.elements.end(),
                                    [elementId](const auto& entry) { return entry.elementId == elementId; });
    return found == state.elements.end() ? ElementState{} : found->state;
}

/// The elements of which `property` is true.
[[nodiscard]] inline std::vector<std::string> elementsWith(const PresentationState& state,
                                                           std::optional<bool> ElementState::* property) {
    std::vector<std::string> ids;
    for (const Presentation::ElementStateEntry& entry : state.elements) {
        if ((entry.state.*property).value_or(false)) {
            ids.push_back(entry.elementId);
        }
    }
    return ids;
}

[[nodiscard]] inline std::string joined(const std::vector<std::string>& ids) {
    std::string text;
    for (const std::string& id : ids) {
        text += (text.empty() ? "" : ", ") + id;
    }
    return text.empty() ? "none" : text;
}

/// Does the state show what the action asks for? True for `scroll_to`, which is judged by its container.
[[nodiscard]] inline bool showsAsked(const PresentationState& state, const ElementDefinition& element,
                                     ActionType action) {
    const ElementState now = stateOrNothing(state, element.elementId);
    const std::optional<bool> open = element.type == ElementType::Panel ? now.expanded : now.open;
    switch (action) {
        case ActionType::Select:
            return now.selected == std::optional<bool>(true);
        case ActionType::Open:
            return open == std::optional<bool>(true);
        case ActionType::Close:
            return open == std::optional<bool>(false);
        case ActionType::Expand:
            return now.expanded == std::optional<bool>(true);
        case ActionType::Collapse:
            return now.expanded == std::optional<bool>(false);
        case ActionType::Highlight:
            return now.highlighted.has_value();
        case ActionType::ClearHighlight:
            return !now.highlighted.has_value();
        case ActionType::ShowTooltip:
            return now.tooltipVisible == std::optional<bool>(true);
        case ActionType::HideTooltip:
            return now.tooltipVisible == std::optional<bool>(false);
        case ActionType::ScrollTo:
            break;
    }
    return true;
}

/// The check that an action of this element belongs to.
[[nodiscard]] inline std::string_view checkOf(const ElementDefinition& element, ActionType action) {
    switch (action) {
        case ActionType::Select:
            return "tabs.selected";
        case ActionType::Open:
        case ActionType::Close:
            return element.type == ElementType::Panel ? "panels.moved" : "popups.one_open";
        case ActionType::Expand:
        case ActionType::Collapse:
            return "panels.moved";
        case ActionType::Highlight:
            return "highlight.failed";
        case ActionType::ClearHighlight:
            return "highlight.cleared";
        case ActionType::ShowTooltip:
        case ActionType::HideTooltip:
            return "tooltip.one_visible";
        case ActionType::ScrollTo:
            break;
    }
    return "scroll.in_view";
}

/// The first element of the schema that the state leaves out, puts elsewhere or gives other properties than its type
/// carries. No text: the state is complete.
[[nodiscard]] inline StateDifference incompleteness(const PresentationSchema& schema, const PresentationState& state) {
    for (std::size_t i = 0; i < schema.elements.size(); ++i) {
        const ElementDefinition& element = schema.elements[i];
        if (i >= state.elements.size() || state.elements[i].elementId != element.elementId) {
            return {.elementId = element.elementId, .text = "the state leaves it out, or not in the schema's order"};
        }
        const ElementState& reported = state.elements[i].state;
        if (!reported.visible.has_value() || !reported.available.has_value() ||
            reported.selected.has_value() != (element.type == ElementType::Tab) ||
            reported.open.has_value() != (element.type == ElementType::Popup) ||
            reported.tooltipVisible.has_value() != (element.type == ElementType::Tooltip) ||
            reported.expanded.has_value() != offers(element, ActionType::Expand)) {
            return {.elementId = element.elementId,
                    .text = "not the properties that its type carries: " + describe(reported)};
        }
    }
    if (state.elements.size() != schema.elements.size()) {
        return {.elementId = {}, .text = "the state holds more elements than the schema"};
    }
    return {};
}

// ==============================================================================
// Steps
// ==============================================================================

[[nodiscard]] inline bool isTerminalEvent(const PresentationEvent& event) {
    return event.type == EventType::ActionCompleted || event.type == EventType::ActionFailed;
}

/// One operation, or one change of tab by the user, with everything that belongs to it.
struct SweepStep {
    const ElementDefinition* element = nullptr;  // nullptr: the reset
    ActionType action = ActionType::Select;
    bool byUser = false;
    bool repeated = false;     // the same request once more
    OperationOutcome outcome;  // of an operation
    PresentationState before;
    PresentationState after;
    PresentationState views;  // read together with `after`
    std::vector<PresentationEvent> events;

    [[nodiscard]] std::string elementId() const { return element == nullptr ? std::string() : element->elementId; }
    [[nodiscard]] OperationId operationId() const { return byUser ? 0 : outcome.answer.operationId; }
    /// Empty when the operation completed, and for the user. An error in the answer is a failure in any case.
    [[nodiscard]] std::string failure() const {
        if (byUser) {
            return {};
        }
        return outcome.answer.error.has_value() ? "refused with " + errorText(outcome.answer.error)
                                                : outcome.failureText();
    }
    [[nodiscard]] std::string what() const {
        if (byUser) {
            return "a change of tab by the user";
        }
        const std::string_view name = element == nullptr
                                          ? Presentation::toWireName(PresentationOperation::ResetPresentationState)
                                          : Presentation::toWireName(action);
        return std::string(name) + (repeated ? " (repeated)" : "");
    }
};

/// What the state events of a step say wrongly: exactly the elements that changed must be named, each with the state it
/// has now, a tab that is selected now and an element that came or went each with its own event too. No text: nothing.
[[nodiscard]] inline StateDifference wrongStateEvents(const SweepStep& step) {
    std::map<std::string, ElementState> named;
    std::set<std::string> selected;
    std::set<std::string> flipped;
    for (const PresentationEvent& event : step.events) {
        const std::string elementId = event.elementId.value_or("");
        if (event.type == EventType::PresentationStateChanged) {
            named[elementId] = event.state.value_or(ElementState{});
        } else if (event.type == EventType::SelectedTabChanged) {
            selected.insert(elementId);
        } else if (event.type == EventType::ElementVisibilityChanged) {
            flipped.insert(elementId);
        }
    }
    for (std::size_t i = 0; i < step.after.elements.size(); ++i) {
        const std::string& elementId = step.after.elements[i].elementId;
        const ElementState& now = step.after.elements[i].state;
        const bool sameOrder = i < step.before.elements.size() && step.before.elements[i].elementId == elementId;
        const ElementState was =
            sameOrder ? step.before.elements[i].state : stateOrNothing(step.before, elementId);
        const auto event = named.find(elementId);
        const bool changed = !sameElement(was, now);
        if (changed != (event != named.end())) {
            return {.elementId = elementId,
                    .text = changed ? "it changed without a state event" : "a state event without a change"};
        }
        if (changed && !sameElement(event->second, now)) {
            return {.elementId = elementId,
                    .text = std::format("its last state event says {}, the state {}", describe(event->second),
                                        describe(now))};
        }
        const bool newlySelected = now.selected.value_or(false) && !was.selected.value_or(false);
        if (newlySelected != selected.contains(elementId)) {
            return {.elementId = elementId, .text = "selected_tab_changed does not follow its selection"};
        }
        const bool newlyFlipped = now.visible != was.visible || now.available != was.available;
        if (newlyFlipped != flipped.contains(elementId)) {
            return {.elementId = elementId, .text = "element_visibility_changed does not follow its visibility"};
        }
        named.erase(elementId);
    }
    return named.empty() ? StateDifference{}
                         : StateDifference{.elementId = named.begin()->first,
                                           .text = "a state event of an element that the state does not hold"};
}

/// What was there while an `action_completed` was being delivered.
struct SeenCompletion {
    OperationId operationId = 0;
    std::string stateDocument;  // the plugin's answer to a state query at that moment
    PresentationState views;
};

struct SeenCompletions {
    std::vector<SeenCompletion> all;
    bool failed = false;  // something threw in there
};

/// Lets every apply on one element fail for as long as it lives.
class FailingApply {
public:
    FailingApply(const std::function<void(const std::string&)>& failApplyOn, std::function<void()> stopFailing,
                 const std::string& elementId)
        : stopFailing_(std::move(stopFailing)) {
        failApplyOn(elementId);
    }
    ~FailingApply() {
        try {
            stopFailing_();
        } catch (...) {  // a failed Catch2 assertion of the hook: Catch2 has it already
            std::fputs("presentation conformance: the hook stopFailing failed\n", stderr);
        }
    }
    FailingApply(const FailingApply&) = delete;
    FailingApply& operator=(const FailingApply&) = delete;
    FailingApply(FailingApply&&) = delete;
    FailingApply& operator=(FailingApply&&) = delete;

private:
    std::function<void()> stopFailing_;
};

/// An element that shows at the present place, with the part of it that shows. A tooltip has its parent's.
struct Sight {
    const ElementDefinition* element = nullptr;
    VSTGUI::CRect part;
};

// ==============================================================================
// The walk
// ==============================================================================

/// Ordinary faults are findings and the walk goes on. What stops a check (a hook that is missing, a document that does
/// not decode, an operation that never ends) would stop every further step too, so it ends the walk.
class EditorSweep {
public:
    EditorSweep(ProbeRun& run, SweepScope scope) : run_(&run), scope_(scope) {
        for (const ElementDefinition& element : schema().elements) {
            if (offers(element, ActionType::Select)) {
                tabs_.push_back(&element);
            }
            if (offers(element, ActionType::Expand) && offers(element, ActionType::Collapse)) {
                panels_.push_back(&element);
            }
        }
        if (tabs_.empty()) {
            tabs_.push_back(nullptr);  // the editor is one place
        }
    }

    void walk() {
        client().startFreshEditor();
        const PresentationState start = readViews();
        for (const ElementDefinition* const panel : panels_) {
            startsExpanded_[panel->elementId] = isExpanded(start, *panel);
        }
        if (compares()) {
            last_ = client().state();
            compareWithViews(last_.state, start, "a new editor");
            compareWithSchema(last_.state, "a new editor");
            watchCompletions();
        }

        walkTabs(nullptr);
        for (const ElementDefinition* const panel : panels_) {
            walkTabs(panel);
        }

        reportNeverShown();
        if (compares()) {
            SweepStep reset;
            reset.before = last_.state;
            reset.outcome = client().attempt(PresentationOperation::ResetPresentationState,
                                             Wire::encodePresentationRequest(OperationOptions{}));
            complete(reset);
            static_cast<void>(judge(reset));
        } else {
            client().reset();
        }
    }

private:
    [[nodiscard]] ConformanceClient& client() { return run_->client(); }
    [[nodiscard]] CheckRecorder& recorder() { return run_->recorder(); }
    [[nodiscard]] const PresentationSchema& schema() const { return run_->schema(); }
    [[nodiscard]] bool compares() const { return scope_ == SweepScope::All; }

    [[nodiscard]] PresentationState readViews() { return recorder().hook("readViews", run_->hooks().readViews)(); }

    /// `text` is a text or a function that makes one, without the step and the place, which are added.
    template <class Text>
    bool expect(std::string_view check, const SweepStep& step, bool passed, const Text& text) {
        return recorder().expect(check, step.elementId(), passed, [this, &step, &text] {
            if constexpr (std::is_invocable_v<const Text&>) {
                return std::format("{}, {}: {}", step.what(), where_, text());
            } else {
                return std::format("{}, {}: {}", step.what(), where_, text);
            }
        });
    }

    // ---- Places ----

    /// Every tab, with every panel where a new editor has it but `moved`, which is in its other position.
    void walkTabs(const ElementDefinition* moved) {
        for (const ElementDefinition* const tab : tabs_) {
            where_ = tab == nullptr ? std::string("in the editor")
                                    : std::format("with the tab {} selected", tab->elementId);
            if (tab != nullptr && !goToTab(*tab)) {
                continue;  // the step has said why
            }
            if (moved != nullptr) {
                where_ += std::format(" and {} {}", moved->elementId,
                                      startsExpanded_[moved->elementId] ? "collapsed" : "expanded");
            }
            if (placePanels(moved)) {
                visitPlace(tab);
            }
        }
    }

    /// Selects the tabs around it first. False when it is not selected in the end.
    [[nodiscard]] bool goToTab(const ElementDefinition& tab) {
        std::vector<const ElementDefinition*> path{&tab};
        const ElementDefinition* current = parentOf(tab);
        // Bounded, so that a wrong schema with a cycle of parents cannot hang the sweep.
        for (std::size_t steps = 0; current != nullptr && steps < schema().elements.size(); ++steps) {
            if (offers(*current, ActionType::Select)) {
                path.push_back(current);
            }
            current = parentOf(*current);
        }
        for (auto each = path.rbegin(); each != path.rend(); ++each) {
            if (!selectTab(**each)) {
                return false;
            }
        }
        return true;
    }

    /// The first time, another tab is left for it, so that every tab is selected by a request that changes something.
    [[nodiscard]] bool selectTab(const ElementDefinition& tab) {
        const bool first = compares() && usedTabs_.insert(tab.elementId).second;
        const bool selected = isSelected(readViews(), tab);
        if (const ElementDefinition* const sister = sisterOf(tab); first && selected && sister != nullptr) {
            static_cast<void>(act(*sister, ActionType::Select));
        }
        if (first || !selected) {
            static_cast<void>(act(tab, ActionType::Select));
        }
        return isSelected(readViews(), tab);
    }

    /// False when `moved` is not on this place or does not move. A panel around it is expanded, or it would not show.
    [[nodiscard]] bool placePanels(const ElementDefinition* moved) {
        for (const ElementDefinition* const panel : panels_) {
            const PresentationState views = readViews();
            if (!shows(views, *panel)) {
                continue;
            }
            const bool starts = startsExpanded_[panel->elementId];
            const bool isAround =
                moved != nullptr && elementsBelow(schema(), panel->elementId).contains(moved->elementId);
            const bool wanted = panel == moved ? !starts : (starts || isAround);
            if (isExpanded(views, *panel) != wanted) {
                static_cast<void>(act(*panel, wanted ? ActionType::Expand : ActionType::Collapse));
            }
        }
        if (moved == nullptr) {
            return true;
        }
        const PresentationState views = readViews();
        return shows(views, *moved) && isExpanded(views, *moved) != startsExpanded_[moved->elementId];
    }

    void visitPlace(const ElementDefinition* tab) {
        std::vector<Sight> fresh;
        std::vector<Sight> scrolling;  // a scroll can move the others out of sight, so these come last
        for (const Sight& sight : sightsNow()) {
            if (isNewSight(sight)) {
                (offers(*sight.element, ActionType::ScrollTo) ? scrolling : fresh).push_back(sight);
            }
        }
        fresh.insert(fresh.end(), scrolling.begin(), scrolling.end());
        highlight(fresh);
        if (compares()) {
            for (const Sight& sight : fresh) {
                useElement(*sight.element);
            }
        }
        scrollToTheRest();
        if (compares()) {
            secondWhileFirstShows(ElementType::Popup, ActionType::Open, ActionType::Close, "popups.one_open");
            secondWhileFirstShows(ElementType::Tooltip, ActionType::ShowTooltip, ActionType::HideTooltip,
                                  "tooltip.one_visible");
            failures();
            if (tab != nullptr) {
                leaveTab(*tab);
            }
        }
    }

    /// What has not shown yet at any place and can be scrolled to.
    void scrollToTheRest() {
        for (const ElementDefinition& element : schema().elements) {
            if (!offers(element, ActionType::ScrollTo) || visited_.contains(element.elementId) ||
                !shows(readViews(), element) || !act(element, ActionType::ScrollTo)) {
                continue;
            }
            const std::optional<VSTGUI::CRect> part = shownPart(element);
            if (!part.has_value()) {
                continue;  // judgeScroll has said so
            }
            const Sight sight{.element = &element, .part = *part};
            visited_[element.elementId].push_back(*part);
            highlight({sight});
            if (compares()) {
                useElement(element);
            }
        }
    }

    /// Hands those that offer it to highlightsAtPlace(), which takes the events and changes the state meanwhile.
    void highlight(const std::vector<Sight>& sights) {
        std::vector<std::string> elementIds;
        for (const Sight& sight : sights) {
            if (offers(*sight.element, ActionType::Highlight)) {
                elementIds.push_back(sight.element->elementId);
                run_->countUse(sight.element->type);
                run_->countUse(ActionType::Highlight);
            }
        }
        if (elementIds.empty()) {
            return;
        }
        run_->stopObserving();
        highlightsAtPlace(*run_, elementIds, where_);
        if (compares()) {
            static_cast<void>(client().takeEvents());
            lastSequence_ = 0;
            last_ = client().state();
            watchCompletions();
        }
    }

    /// Every action of one element in sight but `select`, which goToTab() uses. Each pair ends where it began.
    void useElement(const ElementDefinition& element) {
        if (offers(element, ActionType::ScrollTo)) {
            static_cast<void>(act(element, ActionType::ScrollTo));
        }
        if (element.type == ElementType::Panel) {
            useExpansion(element, ActionType::Open, ActionType::Close);
        } else {
            useBoth(element, ActionType::Open, ActionType::Close);
        }
        useExpansion(element, ActionType::Expand, ActionType::Collapse);
        // One that does not work is a finding of highlightsAtPlace() already, and nothing else follows from it.
        if (!offers(element, ActionType::Highlight) || run_->workingHighlights().contains(element.elementId)) {
            useBoth(element, ActionType::Highlight, ActionType::ClearHighlight);
        }
        useBoth(element, ActionType::ShowTooltip, ActionType::HideTooltip);
    }

    void useBoth(const ElementDefinition& element, ActionType first, ActionType second) {
        for (const ActionType action : {first, second}) {
            if (offers(element, action)) {
                static_cast<void>(act(element, action));
            }
        }
    }

    void useExpansion(const ElementDefinition& element, ActionType on, ActionType off) {
        if (isExpanded(readViews(), element)) {
            useBoth(element, off, on);
        } else {
            useBoth(element, on, off);
        }
    }

    // ---- What happens once ----

    /// Shows a second one while the first still shows: the first goes, by a state event before the second one's.
    void secondWhileFirstShows(ElementType type, ActionType on, ActionType off, std::string_view check) {
        if (secondShown_.contains(type)) {
            return;
        }
        const auto fits = [type, on, off](const ElementDefinition& element) {
            return element.type == type && offers(element, on) && offers(element, off);
        };
        std::vector<const ElementDefinition*> candidates;
        for (const Sight& sight : sightsNow()) {
            if (fits(*sight.element)) {
                candidates.push_back(sight.element);
            }
        }
        if (candidates.empty()) {
            return;
        }
        // Without a second one that the caller sees, one that should show by the schema: it may be covered, so it is
        // allowed to fail.
        const bool isSeen = candidates.size() > 1;
        if (!isSeen) {
            const PresentationState views = readViews();
            candidates.push_back(findElement(schema(), [&](const ElementDefinition& element) {
                return fits(element) && &element != candidates.front() && isInSight(schema(), views, element);
            }));
        }
        const ElementDefinition* const first = candidates[0];
        const ElementDefinition* const second = candidates[1];
        if (second == nullptr || !act(*first, on)) {
            return;
        }
        const SweepStep step = perform(*second, on);
        if (isSeen || step.failure().empty()) {
            secondShown_.insert(type);
            static_cast<void>(judge(step));
            const std::size_t gone = eventIndex(step, *first, off);
            const std::size_t shown = eventIndex(step, *second, on);
            expect(check, step, gone < shown && shown < step.events.size(), [first] {
                return std::format("no state event says before its own that {} has gone", first->elementId);
            });
        } else {
            noteSequence(step);
        }
        for (const ElementDefinition* const element : {second, first}) {
            if (showsAsked(last_.state, *element, on)) {
                static_cast<void>(act(*element, off));
            }
        }
    }

    /// One action that fails when it is applied, and one that is refused.
    void failures() {
        if (failuresDone_) {
            return;
        }
        const std::vector<Sight> sights = sightsNow();
        const auto working = std::find_if(sights.begin(), sights.end(), [this](const Sight& sight) {
            return run_->workingHighlights().contains(sight.element->elementId);
        });
        if (working == sights.end()) {
            return;
        }
        failuresDone_ = true;
        {
            const auto& failApplyOn = recorder().hook("failApplyOn", run_->hooks().failApplyOn);
            const auto& stopFailing = recorder().hook("stopFailing", run_->hooks().stopFailing);
            const FailingApply failing(failApplyOn, stopFailing, working->element->elementId);
            const SweepStep step = perform(*working->element, ActionType::Highlight);
            expect("events.failure", step, !step.failure().empty(), "completed, but its apply had to fail");
            judgeFailure(step);
        }
        const PresentationState views = readViews();
        const ElementDefinition* const hidden = findElement(schema(), [&views](const ElementDefinition& element) {
            return offers(element, ActionType::Highlight) &&
                   stateOrNothing(views, element.elementId).available == std::optional<bool>(false);
        });
        if (hidden != nullptr) {
            const SweepStep step = perform(*hidden, ActionType::Highlight);
            expect("events.failure", step, !step.failure().empty(), "completed on an element that is not available");
            judgeFailure(step);
        }
    }

    /// Leaves the tab, by the host and then by the user, while a highlight, a tooltip and a popup show inside it.
    void leaveTab(const ElementDefinition& tab) {
        const ElementDefinition* const sister = sisterOf(tab);
        if (sister == nullptr) {
            return;
        }
        const std::set<std::string> below = elementsBelow(schema(), tab.elementId);
        std::map<ActionType, const ElementDefinition*> marks;  // `highlight` first, by the order of the actions
        for (const Sight& sight : sightsNow()) {
            const ElementDefinition& element = *sight.element;
            if (!below.contains(element.elementId)) {
                continue;
            }
            if (run_->workingHighlights().contains(element.elementId)) {
                marks.emplace(ActionType::Highlight, &element);
            }
            if (element.type == ElementType::Tooltip && offers(element, ActionType::ShowTooltip)) {
                marks.emplace(ActionType::ShowTooltip, &element);
            }
            if (element.type == ElementType::Popup && offers(element, ActionType::Open)) {
                marks.emplace(ActionType::Open, &element);
            }
        }
        std::set<ActionType>& hidden = hiddenKinds_[tab.parent.value_or("")];
        if (std::all_of(marks.begin(), marks.end(),
                        [&hidden](const auto& mark) { return hidden.contains(mark.first); })) {
            return;
        }
        for (const bool byUser : {false, true}) {
            // The popup comes last: an open menu lies over the rest.
            for (const ActionType action : {ActionType::Highlight, ActionType::ShowTooltip, ActionType::Open}) {
                const auto mark = marks.find(action);
                if (mark != marks.end() && !act(*mark->second, action)) {
                    return;
                }
            }
            const SweepStep step = byUser ? selectAsUser(*sister) : perform(*sister, ActionType::Select);
            static_cast<void>(judge(step));
            const std::size_t change =
                std::min(eventIndex(step, *sister, ActionType::Select), firstEventOf(step, tab.elementId));
            for (const auto& mark : marks) {
                hidden.insert(mark.first);
                recorder().expect("tabs.hidden_subtree", mark.second->elementId,
                                  eventIndex(step, *mark.second, oppositeOf(mark.first)) < change,
                                  [this, &step, &mark] {
                                      return std::format("{}, {}: no state event says before the change of tab that "
                                                         "what {} had shown is gone",
                                                         step.what(), where_, Presentation::toWireName(mark.first));
                                  });
            }
            if (!act(tab, ActionType::Select)) {
                return;
            }
        }
    }

    // ---- Steps ----

    /// One action, judged, and once for each element type the same request again. False when it did not complete.
    [[nodiscard]] bool act(const ElementDefinition& element, ActionType action) {
        if (!compares()) {
            run_->countUse(element.type);
            run_->countUse(action);
            return client().attempt(actionRequest(element.elementId, action)).failureText().empty();
        }
        if (!judge(perform(element, action))) {
            return false;
        }
        if (repeated_.emplace(element.type, action).second) {
            SweepStep again = perform(element, action);
            again.repeated = true;
            static_cast<void>(judge(again));
        }
        return true;
    }

    [[nodiscard]] SweepStep perform(const ElementDefinition& element, ActionType action) {
        run_->countUse(element.type);
        run_->countUse(action);
        SweepStep step;
        step.element = &element;
        step.action = action;
        step.before = last_.state;
        completions_->all.clear();
        step.outcome = client().attempt(actionRequest(element.elementId, action));
        if (!step.outcome.record.has_value()) {
            if (step.outcome.answer.operationId != 0) {
                step.outcome.record = client().record(step.outcome.answer.operationId);
            }
            client().tick();  // the terminal event of a refused request waits for it
        }
        complete(step);
        return step;
    }

    [[nodiscard]] SweepStep selectAsUser(const ElementDefinition& tab) {
        SweepStep step;
        step.element = &tab;
        step.byUser = true;
        step.before = last_.state;
        completions_->all.clear();
        recorder().hook("selectTabAsUser", run_->hooks().selectTabAsUser)(tab.elementId);
        client().tick();
        client().tick();  // anything that wrongly follows is out then
        complete(step);
        return step;
    }

    /// Fills in what is there after the step.
    void complete(SweepStep& step) {
        last_ = client().state();
        step.after = last_.state;
        step.views = readViews();
        for (ReceivedEvent& received : client().takeEvents()) {
            step.events.push_back(std::move(received.event));
        }
    }

    // ---- Judging ----

    /// False when the step did not complete, which is a finding.
    [[nodiscard]] bool judge(const SweepStep& step) {
        compareWithViews(step.after, step.views, step.what());
        compareWithSchema(step.after, step.what());
        const std::string failure = step.failure();
        if (step.element != nullptr) {
            const std::string_view check = checkOf(*step.element, step.action);
            if (!expect(check, step, failure.empty(), failure)) {
                judgeFailure(step);
                return false;
            }
            expect(check, step,
                   showsAsked(step.after, *step.element, step.action) &&
                       showsAsked(step.views, *step.element, step.action),
                   "completed, and the element does not show it");
            judgeAction(step);
        } else if (!expect("state.equals_views", step, failure.empty(), failure)) {
            judgeFailure(step);  // the reset
            return false;
        }
        judgeCompletion(step);
        judgeEvents(step);
        return true;
    }

    void judgeAction(const SweepStep& step) {
        const ElementDefinition& element = *step.element;
        switch (step.action) {
            case ActionType::Select:
                judgeSelection(step);
                break;
            case ActionType::Open:
            case ActionType::Close:
                if (element.type == ElementType::Panel) {
                    judgePanel(step);
                } else {
                    judgeOnlyOne(step, &ElementState::open, step.action == ActionType::Open);
                }
                break;
            case ActionType::Expand:
            case ActionType::Collapse:
                judgePanel(step);
                break;
            case ActionType::ShowTooltip:
            case ActionType::HideTooltip:
                judgeTooltip(step);
                break;
            case ActionType::ScrollTo:
                judgeScroll(step);
                break;
            case ActionType::Highlight:
            case ActionType::ClearHighlight:
                break;  // where it is drawn is judged by highlightsAtPlace()
        }
    }

    void judgeSelection(const SweepStep& step) {
        const std::string group = step.element->parent.value_or("");
        std::string wrong;
        for (const ElementDefinition& element : schema().elements) {
            if (element.type == ElementType::Tab && element.parent.value_or("") == group) {
                const bool wanted = element.elementId == step.element->elementId;
                if (isSelected(step.after, element) != wanted || isSelected(step.views, element) != wanted) {
                    wrong = std::format("{} is {}selected", element.elementId, wanted ? "not " : "still ");
                }
            }
        }
        for (const ElementDefinition& element : schema().elements) {
            const ElementDefinition* const parent = parentOf(element);
            if (parent == nullptr || parent->type != ElementType::Tab || parent->parent.value_or("") != group) {
                continue;
            }
            const bool wanted = parent->elementId == step.element->elementId;
            if (stateOrNothing(step.views, element.elementId).visible.value_or(!wanted) != wanted) {
                wrong = std::format("the editor {} {}, which {} holds", wanted ? "does not show" : "still shows",
                                    element.elementId, parent->elementId);
            }
        }
        expect("tabs.selected", step, wrong.empty(), wrong);

        std::string marked;
        for (const PresentationState* const state : {&step.after, &step.views}) {
            for (const Presentation::ElementStateEntry& entry : state->elements) {
                const bool isMarked = entry.state.open.value_or(false) || entry.state.tooltipVisible.value_or(false) ||
                                      entry.state.highlighted.has_value();
                if (isMarked && !entry.state.visible.value_or(true)) {
                    marked = entry.elementId;
                }
            }
        }
        recorder().expect("tabs.hidden_subtree", marked, marked.empty(), [this, &step] {
            return std::format("{}, {}: it is hidden, and still open, visible as a tooltip or highlighted", step.what(),
                               where_);
        });
    }

    /// Of the popups or of the tooltips: this one alone, or none.
    void judgeOnlyOne(const SweepStep& step, std::optional<bool> ElementState::* property, bool isOn) {
        const std::vector<std::string> wanted =
            isOn ? std::vector<std::string>{step.elementId()} : std::vector<std::string>{};
        const std::vector<std::string> reported = elementsWith(step.after, property);
        const std::vector<std::string> shown = elementsWith(step.views, property);
        expect(checkOf(*step.element, step.action), step, reported == wanted && shown == wanted, [&] {
            return std::format("wanted {}, reported {}, shown {}", joined(wanted), joined(reported), joined(shown));
        });
    }

    void judgeTooltip(const SweepStep& step) {
        const bool isOn = step.action == ActionType::ShowTooltip;
        judgeOnlyOne(step, &ElementState::tooltipVisible, isOn);
        const std::vector<DrawnTooltip> drawn =
            recorder().hook("drawnTooltips", run_->hooks().drawnTooltips)();
        const std::size_t wanted = isOn ? 1 : 0;
        expect("tooltip.one_visible", step, drawn.size() == wanted,
               [&] { return std::format("{} tooltips are drawn, wanted {}", drawn.size(), wanted); });
        if (!isOn) {
            return;
        }
        const std::string text = recorder().hook("tooltipTextOf", run_->hooks().tooltipTextOf)(step.elementId());
        expect("tooltip.text", step, !text.empty(), "the caller knows no text of this tooltip");
        expect("tooltip.text", step,
               std::any_of(drawn.begin(), drawn.end(),
                           [&text](const DrawnTooltip& tooltip) { return tooltip.text == text; }),
               "no tooltip with the text of this element is drawn");
    }

    /// The position is judged with every action. What the panel holds stays `visible` as it was.
    void judgePanel(const SweepStep& step) {
        std::string flipped;
        for (const std::string& elementId : elementsBelow(schema(), step.elementId())) {
            if (stateOrNothing(step.before, elementId).visible != stateOrNothing(step.after, elementId).visible) {
                flipped = elementId;
            }
        }
        expect("panels.moved", step, flipped.empty(), [&flipped] { return "it changed `visible` of " + flipped; });
    }

    void judgeScroll(const SweepStep& step) {
        expect("scroll.in_view", step, shownPart(*step.element).has_value(),
               "completed, and no part of the element shows");
        const ElementDefinition* const container = scrollContainerOf(*step.element);
        if (container != nullptr) {
            expect("scroll.in_view", step, sameScroll(step.after, step.views, *container), [&] {
                return std::format("scrollFraction of {} is not what the live view says", container->elementId);
            });
        }
    }

    /// What was there while the terminal event was being delivered: the views showed it, and so did the reported state.
    void judgeCompletion(const SweepStep& step) {
        if (step.byUser) {
            return;
        }
        expect("events.after_views", step, !completions_->failed,
               "the state could not be read while action_completed was being delivered");
        const auto seen =
            std::find_if(completions_->all.begin(), completions_->all.end(),
                         [&step](const SeenCompletion& one) { return one.operationId == step.operationId(); });
        if (seen == completions_->all.end()) {
            return;  // events.one_terminal says so
        }
        if (step.element != nullptr) {
            bool isShown = showsAsked(seen->views, *step.element, step.action);
            if (const ElementDefinition* const container = scrollContainerOf(*step.element);
                step.action == ActionType::ScrollTo && container != nullptr) {
                isShown = sameScroll(seen->views, step.views, *container);
            }
            expect("events.after_views", step, isShown,
                   "action_completed was delivered before the views showed what was asked for");
        }
        // Nearly always the same document as after the step.
        const PresentationState reported =
            seen->stateDocument == last_.document ? last_.state : client().stateFrom(seen->stateDocument);
        compareWithViews(reported, seen->views, step.what() + ", while action_completed was being delivered");
    }

    /// The emission rules, for a step that completed.
    void judgeEvents(const SweepStep& step) {
        const auto terminals =
            static_cast<std::size_t>(std::count_if(step.events.begin(), step.events.end(), isTerminalEvent));
        const std::size_t wanted = step.byUser ? 0 : 1;
        expect("events.one_terminal", step, terminals == wanted,
               [&] { return std::format("{} terminal events, wanted {}", terminals, wanted); });
        if (!step.byUser) {
            const auto terminal = std::find_if(step.events.begin(), step.events.end(), isTerminalEvent);
            expect("events.one_terminal", step,
                   terminal == step.events.end() ||
                       (terminal->type == EventType::ActionCompleted && !terminal->error.has_value()),
                   "the operation completed, and its terminal event says something else");
        }

        std::string wrong;
        for (std::size_t i = 0; i < step.events.size(); ++i) {
            const PresentationEvent& event = step.events[i];
            if (lastSequence_ != 0 && event.sequence != lastSequence_ + 1) {
                wrong = "the sequence number does not rise by one";
            } else if (event.operationId.value_or(0) != step.operationId()) {
                wrong = "an event names another operation, or none, or one that there is not";
            } else if (event.type == EventType::SchemaChanged) {
                wrong = "a schema_changed that nothing has caused";
            } else if (isTerminalEvent(event) && i + 1 != step.events.size()) {
                wrong = "an event follows the terminal event";
            }
            lastSequence_ = event.sequence;
        }
        expect("events.order", step, wrong.empty(), wrong);

        const bool changedNothing = sameElements(step.before, step.after);
        if (step.repeated) {
            expect("events.no_op", step, changedNothing, "the same request again changed the state");
        }
        if (changedNothing) {
            expect("events.no_op", step, step.events.size() == terminals,
                   "nothing changed, and a state event was sent");
            return;
        }
        const StateDifference difference = wrongStateEvents(step);
        expect("events.order", step, difference.text.empty(),
               [&difference] { return difference.elementId + ": " + difference.text; });
    }

    /// A step that did not complete says so in the answer or the record, and in its one event, with the same reason.
    void judgeFailure(const SweepStep& step) {
        noteSequence(step);
        if (!step.outcome.record.has_value()) {
            expect("events.failure", step, false, "refused without an operation identifier");
            return;
        }
        const OperationRecord& record = *step.outcome.record;
        const std::string reason = errorText(record.error);
        expect("events.failure", step, record.status == OperationStatus::Failed && record.error.has_value(), [&] {
            return std::format("the record says {} with {}", Presentation::toWireName(record.status), reason);
        });
        const std::optional<PresentationError>& answered = step.outcome.answer.error;
        expect("events.failure", step, !answered.has_value() || errorText(answered) == reason, [&] {
            return std::format("answered with {}, the record says {}", errorText(answered), reason);
        });
        const auto terminals = std::count_if(step.events.begin(), step.events.end(), isTerminalEvent);
        const bool isReported = terminals == 1 && step.events.back().type == EventType::ActionFailed &&
                                step.events.back().operationId.value_or(0) == step.operationId() &&
                                step.events.back().status == std::optional<OperationStatus>(record.status) &&
                                errorText(step.events.back().error) == reason;
        expect("events.failure", step, isReported,
               [&reason] { return "its last event is not its one action_failed with " + reason; });
    }

    /// The reported state against the live views. The same difference is said once in the whole sweep.
    void compareWithViews(const PresentationState& reported, const PresentationState& shown, std::string_view when) {
        std::vector<StateDifference> differences;
        if (!sameElements(reported, shown) || reported.selectedTab != shown.selectedTab ||
            reported.presentationMode != shown.presentationMode) {
            differences = stateDifferences(reported, shown);
        }
        std::erase_if(differences, [this](const StateDifference& difference) {
            return !saidDifferences_.insert(difference.elementId + " " + difference.text).second;
        });
        if (differences.empty()) {
            recorder().expect("state.equals_views", {}, true, "");
        }
        for (const StateDifference& difference : differences) {
            recorder().expect("state.equals_views", difference.elementId, false,
                              std::format("{}, {}: {}", when, where_, difference.text));
        }
    }

    void compareWithSchema(const PresentationState& reported, std::string_view when) {
        const StateDifference difference = incompleteness(schema(), reported);
        const bool isNew = !difference.text.empty() &&
                           saidDifferences_.insert(difference.elementId + " " + difference.text).second;
        recorder().expect("state.complete", difference.elementId, !isNew,
                          [&] { return std::format("{}, {}: {}", when, where_, difference.text); });
    }

    void reportNeverShown() {
        for (const ElementDefinition& element : schema().elements) {
            const bool isMeant = compares() ? !element.actions.empty() : offers(element, ActionType::Highlight);
            if (isMeant && !visited_.contains(element.elementId)) {
                const ActionType left = compares() ? element.actions.front() : ActionType::Highlight;
                recorder().expect(checkOf(element, left), element.elementId, false,
                                  "it shows at no place of the sweep, so its actions were not used there");
            }
        }
    }

    // ---- Events ----

    void noteSequence(const SweepStep& step) {
        if (!step.events.empty()) {
            lastSequence_ = step.events.back().sequence;
        }
    }

    /// The first state event that shows the element as `action` leaves it; the number of events when there is none.
    [[nodiscard]] static std::size_t eventIndex(const SweepStep& step, const ElementDefinition& element,
                                                ActionType action) {
        const auto found = std::find_if(step.events.begin(), step.events.end(), [&](const PresentationEvent& event) {
            if (event.type != EventType::PresentationStateChanged || event.elementId != element.elementId) {
                return false;
            }
            PresentationState said;
            said.elements.push_back(
                {.elementId = element.elementId, .state = event.state.value_or(ElementState{})});
            return showsAsked(said, element, action);
        });
        return static_cast<std::size_t>(found - step.events.begin());
    }

    [[nodiscard]] static std::size_t firstEventOf(const SweepStep& step, const std::string& elementId) {
        const auto found =
            std::find_if(step.events.begin(), step.events.end(),
                         [&elementId](const PresentationEvent& event) { return event.elementId == elementId; });
        return static_cast<std::size_t>(found - step.events.begin());
    }

    /// Of the three actions that leave a mark.
    [[nodiscard]] static ActionType oppositeOf(ActionType action) {
        if (action == ActionType::Open) {
            return ActionType::Close;
        }
        return action == ActionType::ShowTooltip ? ActionType::HideTooltip : ActionType::ClearHighlight;
    }

    /// The observer runs inside the plugin's delivery: it throws nothing, uses neither recorder nor client, and holds
    /// nothing of this object that could be gone.
    void watchCompletions() {
        const std::function<PresentationState()> read = recorder().hook("readViews", run_->hooks().readViews);
        Presentation::IPresentationTransport* const transport = &client().transport();
        run_->observeEvents([seen = completions_, read, transport,
                             query = Wire::encodePresentationRequest(StateQuery{})](const std::string& document) {
            try {
                const auto event = Wire::decodePresentationEvent(document);
                if (!event.value.has_value() || event.value->type != EventType::ActionCompleted) {
                    return;
                }
                const std::string_view operation =
                    Presentation::toWireName(PresentationOperation::GetPresentationState);
                seen->all.push_back({.operationId = event.value->operationId.value_or(0),
                                     .stateDocument = askTransport(*transport, operation, query).document,
                                     .views = read()});
            } catch (...) {
                seen->failed = true;
            }
        });
    }

    // ---- Elements ----

    [[nodiscard]] const ElementDefinition* parentOf(const ElementDefinition& element) const {
        const std::string parent = element.parent.value_or("");
        return parent.empty() ? nullptr : findElement(schema(), [&parent](const ElementDefinition& candidate) {
            return candidate.elementId == parent;
        });
    }

    /// Another tab of the same group.
    [[nodiscard]] const ElementDefinition* sisterOf(const ElementDefinition& tab) const {
        return findElement(schema(), [&tab](const ElementDefinition& candidate) {
            return offers(candidate, ActionType::Select) && candidate.elementId != tab.elementId &&
                   candidate.parent.value_or("") == tab.parent.value_or("");
        });
    }

    [[nodiscard]] const ElementDefinition* scrollContainerOf(const ElementDefinition& element) const {
        const ElementDefinition* current = parentOf(element);
        for (std::size_t steps = 0; current != nullptr && steps < schema().elements.size(); ++steps) {
            if (current->type == ElementType::ScrollContainer) {
                return current;
            }
            current = parentOf(*current);
        }
        return nullptr;
    }

    /// As text, as the codec writes it: the reported one has been through a document.
    [[nodiscard]] static bool sameScroll(const PresentationState& a, const PresentationState& b,
                                         const ElementDefinition& container) {
        ElementState one;
        ElementState other;
        one.scrollFraction = stateOrNothing(a, container.elementId).scrollFraction;
        other.scrollFraction = stateOrNothing(b, container.elementId).scrollFraction;
        return describe(one) == describe(other);
    }

    [[nodiscard]] static bool isSelected(const PresentationState& state, const ElementDefinition& tab) {
        return stateOrNothing(state, tab.elementId).selected.value_or(false);
    }

    [[nodiscard]] static bool isExpanded(const PresentationState& state, const ElementDefinition& panel) {
        return stateOrNothing(state, panel.elementId).expanded.value_or(false);
    }

    [[nodiscard]] static bool shows(const PresentationState& views, const ElementDefinition& element) {
        const ElementState state = stateOrNothing(views, element.elementId);
        return state.visible.value_or(false) && state.available.value_or(false);
    }

    /// The part of the element that shows now, from the live views. A tooltip shows where its parent does.
    [[nodiscard]] std::optional<VSTGUI::CRect> shownPart(const ElementDefinition& element) {
        const std::string elementId =
            element.type == ElementType::Tooltip ? element.parent.value_or("") : element.elementId;
        const std::optional<ShownRect> shown = recorder().hook("shownRect", run_->hooks().shownRect)(elementId);
        if (!shown.has_value() || shown->design.isEmpty()) {
            return std::nullopt;
        }
        return shown->design;
    }

    [[nodiscard]] std::vector<Sight> sightsNow() {
        const PresentationState views = readViews();
        std::vector<Sight> sights;
        for (const ElementDefinition& element : schema().elements) {
            if (!shows(views, element)) {
                continue;
            }
            if (const std::optional<VSTGUI::CRect> part = shownPart(element); part.has_value()) {
                sights.push_back({.element = &element, .part = *part});
            }
        }
        return sights;
    }

    /// True once for each element and shown part.
    [[nodiscard]] bool isNewSight(const Sight& sight) {
        std::vector<VSTGUI::CRect>& parts = visited_[sight.element->elementId];
        if (std::find(parts.begin(), parts.end(), sight.part) != parts.end()) {
            return false;
        }
        parts.push_back(sight.part);
        return true;
    }

    ProbeRun* run_;
    SweepScope scope_;
    std::vector<const ElementDefinition*> tabs_;  // one nullptr when there is none
    std::vector<const ElementDefinition*> panels_;
    std::map<std::string, bool> startsExpanded_;  // by panel
    std::string where_ = "in the editor";         // the place, in words
    ReportedState last_;
    std::uint64_t lastSequence_ = 0;  // 0: not known
    std::shared_ptr<SeenCompletions> completions_ = std::make_shared<SeenCompletions>();

    std::map<std::string, std::vector<VSTGUI::CRect>> visited_;  // by element: the parts of it that were used
    std::set<std::string> usedTabs_;
    std::set<std::pair<ElementType, ActionType>> repeated_;
    std::set<ElementType> secondShown_;
    std::map<std::string, std::set<ActionType>> hiddenKinds_;  // by the parent of a tab group: the marks it has hidden
    std::set<std::string> saidDifferences_;
    bool failuresDone_ = false;
};

}  // namespace SweepPart

/// `All` runs at most once per ProbeRun; a later call returns at once. Calls highlightsAtPlace() at each place while its
/// elements are in sight, and counts each type and action that it used (ProbeRun::countUse).
inline void sweepOnce(ProbeRun& run, SweepScope scope) {
    if (scope == SweepScope::All && !run.beginFullSweep()) {
        return;
    }
    SweepPart::EditorSweep sweep(run, scope);
    // What ends the sweep does not end the checks behind it.
    run.recorder().runCheck(scope == SweepScope::All ? "state.equals_views" : "highlight.failed",
                            [&sweep] { sweep.walk(); });
    run.stopObserving();
}

}  // namespace Krate::TestSupport::detail
