#pragma once

// ==============================================================================
// Presentation conformance probe: the schema against the editor (Krate Demo Phase 17, FR-032)
// ==============================================================================
// Compares the schema with ProbeRun::walk() in both directions, over every place of the editor, and passes the walker's
// own findings on.
//
// The places are the default one, each tab, and each panel expanded and collapsed. An editor may build a view only at
// the place where it shows, so an element counts as shown when its view is there at one place, and an entry of the
// caller's list is without a view only when it is so at every place.
//
// The schema names a parameter by its semantic identifier, a view by its number, and no hook joins the two. The probe
// compares how many there are, and that one name goes with one number in the whole editor. Two names that are swapped
// everywhere are for the plugin's own tests, which know both.
//
// A part of presentation_conformance_probe.h, the only file a caller includes. The signature is frozen by T090; helpers
// go into namespace detail::SchemaPart.
// ==============================================================================

#include "presentation_conformance_run.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace Krate::TestSupport::detail {

namespace SchemaPart {

inline constexpr std::string_view kViewWithoutElement = "schema.view_without_element";
inline constexpr std::string_view kEntryWithoutView = "walk.entry_without_view";
inline constexpr std::string_view kRelatedParameter = "schema.related_parameter";

/// What the walks over all places say of one element.
struct SeenElement {
    std::set<ShownAs> ways;
    std::set<std::string> parents;
    std::size_t mostRecords = 0, mostViews = 0;  // in one walk
    bool viewHasTooltip = false;
    std::set<std::string> onSameView;  // the other elements of its view
    std::set<std::int32_t> parameters;
    std::set<WalkedKind> kinds;  // of its views
};

/// How often one walk had this finding at most, and at how many places it was there.
struct SeenFinding {
    std::size_t most = 0, places = 0;
};

using FindingKey = std::tuple<std::string, std::string, std::string>;  // check, element, text

struct SeenEditor {
    std::size_t places = 0;
    std::map<std::string, SeenElement> elements;
    std::map<FindingKey, SeenFinding> findings;
};

[[nodiscard]] inline const ElementDefinition* elementNamed(const PresentationSchema& schema,
                                                           std::string_view elementId) {
    return findElement(schema, [elementId](const auto& element) { return element.elementId == elementId; });
}

// ---- The places ----

/// Shows the content of `element`: selects or expands what it lies in, from the outside in, and then itself.
inline void goInto(ProbeRun& run, const ElementDefinition& element) {
    const PresentationSchema& schema = run.schema();
    std::vector<const ElementDefinition*> path;
    // Bounded by the number of elements, so that a wrong schema with a cycle of parents cannot hang the check.
    for (const ElementDefinition* current = &element; current != nullptr && path.size() < schema.elements.size();
         current = elementNamed(schema, current->parent.value_or(""))) {
        path.push_back(current);
    }
    for (auto step = path.rbegin(); step != path.rend(); ++step) {
        for (const ActionType action : {ActionType::Select, ActionType::Expand}) {
            if (offers(**step, action)) {
                run.client().complete(actionRequest((*step)->elementId, action));
            }
        }
    }
}

/// Calls `visit` at each place of a new editor. An action that fails on the way ends the check.
inline void visitPlaces(ProbeRun& run, const std::function<void()>& visit) {
    run.client().startFreshEditor();
    visit();
    for (const ElementDefinition& element : run.schema().elements) {
        if (!offers(element, ActionType::Select) && !offers(element, ActionType::Expand)) {
            continue;
        }
        goInto(run, element);
        visit();
        if (offers(element, ActionType::Collapse)) {
            run.client().complete(actionRequest(element.elementId, ActionType::Collapse));
            visit();
        }
    }
    run.client().closeEditor();
}

// ---- What the walks see ----

inline void addElements(SeenEditor& seen, const FrameWalk& walk) {
    std::map<std::string, std::pair<std::size_t, std::size_t>> here;  // records and views in this walk
    for (const WalkedElement& walked : walk.elements) {
        SeenElement& element = seen.elements[walked.elementId];
        element.ways.insert(walked.shownAs);
        element.parents.insert(walked.parent);
        element.viewHasTooltip = element.viewHasTooltip || walked.viewHasTooltip;
        auto& [records, views] = here[walked.elementId];
        ++records;
        views += walked.views;
        element.mostRecords = std::max(element.mostRecords, records);
        element.mostViews = std::max(element.mostViews, views);
    }
    for (const WalkedView& view : walk.views) {
        for (const std::string& elementId : view.elementIds) {
            const auto found = seen.elements.find(elementId);
            if (found == seen.elements.end()) {
                continue;
            }
            SeenElement& element = found->second;
            element.kinds.insert(view.kind);
            element.onSameView.insert(view.elementIds.begin(), view.elementIds.end());
            element.onSameView.erase(elementId);
            // A negative tag is no parameter: the control is bound to nothing.
            std::copy_if(view.parameters.begin(), view.parameters.end(),
                         std::inserter(element.parameters, element.parameters.end()),
                         [](std::int32_t parameter) { return parameter >= 0; });
        }
    }
}

/// From the editor to the schema: each view has an element of the schema or a reason. What failed goes to `findings`.
inline void compareViews(ProbeRun& run, const FrameWalk& walk, std::vector<ConformanceFinding>& findings) {
    const auto compare = [&run, &findings](const std::string& elementId, bool passed, const std::string& text) {
        if (passed) {
            run.recorder().expect(kViewWithoutElement, elementId, true, text);
        } else {
            findings.push_back({.check = std::string(kViewWithoutElement), .elementId = elementId, .text = text});
        }
    };
    std::set<std::string> named;
    for (const WalkedView& view : walk.views) {
        compare({}, !view.elementIds.empty() || !view.reason.empty(),
                "a view of the editor has neither an element nor a reason");
        named.insert(view.elementIds.begin(), view.elementIds.end());
    }
    for (const WalkedElement& walked : walk.elements) {
        named.insert(walked.elementId);
    }
    for (const std::string& elementId : named) {
        compare(elementId, elementNamed(run.schema(), elementId) != nullptr,
                "the editor shows an element that the schema does not name");
    }
}

[[nodiscard]] inline SeenEditor lookAtEveryPlace(ProbeRun& run) {
    SeenEditor seen;
    visitPlaces(run, [&run, &seen] {
        const FrameWalk walk = run.walk();
        ++seen.places;
        addElements(seen, walk);

        std::vector<ConformanceFinding> findings = walk.findings;
        compareViews(run, walk, findings);
        std::map<FindingKey, std::size_t> here;
        for (const ConformanceFinding& finding : findings) {
            ++here[FindingKey(finding.check, finding.elementId, finding.text)];
        }
        for (const auto& [key, count] : here) {
            SeenFinding& known = seen.findings[key];
            known.most = std::max(known.most, count);
            ++known.places;
        }
    });
    return seen;
}

/// Reports each finding once and not once for each place.
inline void reportFindingsOfWalks(ProbeRun& run, const SeenEditor& seen) {
    std::set<std::string_view> failed;
    for (const auto& [key, known] : seen.findings) {
        const auto& [check, elementId, text] = key;
        if (check == kEntryWithoutView && known.places < seen.places) {
            continue;  // the view is there at another place
        }
        failed.insert(check);
        for (std::size_t i = 0; i < known.most; ++i) {
            run.recorder().expect(check, elementId, false, text);
        }
    }
    for (const std::string_view check : {std::string_view("walk.view_without_entry"), kEntryWithoutView,
                                         std::string_view("walk.entry_with_two_views")}) {
        if (!failed.contains(check)) {
            run.recorder().expect(check, {}, true, "");
        }
    }
}

// ---- From the schema to the editor ----

/// Whether an element of this type can be shown by a view of this kind. A view of a class that only the plugin knows can
/// be anything, and a region is any part of the editor.
[[nodiscard]] inline bool kindMatches(ElementType type, WalkedKind kind) {
    if (kind == WalkedKind::Other) {
        return true;
    }
    switch (type) {
        case ElementType::Tab:
            return kind == WalkedKind::Strip || kind == WalkedKind::Control || kind == WalkedKind::Container;
        case ElementType::Popup:
            return kind == WalkedKind::Menu || kind == WalkedKind::Control;
        case ElementType::Panel:
        case ElementType::Section:
            return kind == WalkedKind::Container;
        case ElementType::Control:
            return kind == WalkedKind::Slider || kind == WalkedKind::Strip || kind == WalkedKind::Control;
        case ElementType::ScrollContainer:
            return kind == WalkedKind::ScrollArea;
        case ElementType::Region:
            return true;
        case ElementType::Tooltip:
            return false;  // it has no view of its own
    }
    return false;
}

/// Why `element` is not shown by one view of the matching kind: its own, or the strip's that it shares with its sister
/// tabs. Empty: it is.
[[nodiscard]] inline std::string viewProblem(const PresentationSchema& schema, const SeenEditor& seen,
                                             const ElementDefinition& element, const SeenElement& shown) {
    if (element.type == ElementType::Tooltip) {
        return "a tooltip is shown by a view of its own and not by its parent's";
    }
    if (shown.mostViews == 0) {
        return "no view of the editor shows the element";
    }
    if (shown.mostViews > 1) {
        return "more than one view of the editor shows the element";
    }
    if (!std::all_of(shown.kinds.begin(), shown.kinds.end(),
                     [&element](WalkedKind kind) { return kindMatches(element.type, kind); })) {
        return std::format("the element's view is of another kind than the type {}",
                           Presentation::toWireName(element.type));
    }
    if (!shown.ways.contains(ShownAs::StripSegment)) {
        return {};
    }
    if (element.type != ElementType::Tab) {
        return "only a tab can be a segment of a strip";
    }
    for (const std::string& other : shown.onSameView) {
        const auto sharing = seen.elements.find(other);
        if (sharing == seen.elements.end() || !sharing->second.ways.contains(ShownAs::StripSegment)) {
            continue;  // the strip itself can be an element too
        }
        const ElementDefinition* const sister = elementNamed(schema, other);
        if (sister == nullptr || sister->parent.value_or("") != element.parent.value_or("")) {
            return "the strip also has a segment that is no sister tab";
        }
    }
    return {};
}

/// Why a tooltip is not shown by its parent's view. Empty: it is. The walk notes the parent's view on the tooltip.
[[nodiscard]] inline std::string tooltipProblem(const ElementDefinition& element, const SeenElement& shown) {
    if (element.type != ElementType::Tooltip) {
        return "only a tooltip can be shown by its parent's view";
    }
    if (shown.mostViews != 1) {
        return "the tooltip's parent is not shown by one view";
    }
    if (!shown.viewHasTooltip) {
        return "the parent's view has no tooltip text";
    }
    return {};
}

/// Why the editor does not show `element` in exactly one of the four ways. Empty: it does. What is below a composite is
/// compositeProblem's.
[[nodiscard]] inline std::string shownProblem(const PresentationSchema& schema, const SeenEditor& seen,
                                              const ElementDefinition& element) {
    const auto found = seen.elements.find(element.elementId);
    if (found == seen.elements.end()) {
        return "the editor does not show the element";
    }
    const SeenElement& shown = found->second;
    if (shown.ways.size() != 1 || shown.mostRecords != 1) {
        return "the editor shows the element in more than one way";
    }
    if (shown.parents.size() != 1 || *shown.parents.begin() != element.parent.value_or("")) {
        return "the element has another parent in the editor than in the schema";
    }
    switch (*shown.ways.begin()) {
        case ShownAs::OwnView:
        case ShownAs::StripSegment:
            return viewProblem(schema, seen, element, shown);
        case ShownAs::ParentTooltip:
            return tooltipProblem(element, shown);
        case ShownAs::Composite:
            return shown.mostViews == 0 ? std::string() : std::string("a composite has a view of its own");
    }
    return "the walk names a way that the probe does not know";
}

[[nodiscard]] inline bool isComposite(const SeenEditor& seen, const std::string& elementId) {
    const auto found = seen.elements.find(elementId);
    return found != seen.elements.end() && found->second.ways.contains(ShownAs::Composite);
}

/// Why the rectangle of a composite cannot be told from what is below it. Empty: it can. A composite below it is judged
/// by itself, and a tooltip adds nothing to the rectangle.
[[nodiscard]] inline std::string compositeProblem(const PresentationSchema& schema, const SeenEditor& seen,
                                                  const std::string& elementId) {
    bool hasChildren = false;
    for (const std::string& below : elementsBelow(schema, elementId)) {
        const ElementDefinition* const child = elementNamed(schema, below);
        if (child == nullptr || child->type == ElementType::Tooltip || isComposite(seen, below)) {
            continue;
        }
        hasChildren = true;
        if (!shownProblem(schema, seen, *child).empty()) {
            return std::format("the editor does not show the composite's child {}", below);
        }
    }
    return hasChildren ? std::string() : std::string("the composite has no children");
}

inline void compareElements(ProbeRun& run, const SeenEditor& seen) {
    for (const ElementDefinition& element : run.schema().elements) {
        const std::string problem = shownProblem(run.schema(), seen, element);
        run.recorder().expect("schema.element_shown", element.elementId, problem.empty(), problem);
        if (isComposite(seen, element.elementId)) {
            const std::string childProblem = compositeProblem(run.schema(), seen, element.elementId);
            run.recorder().expect("schema.composite", element.elementId, childProblem.empty(), childProblem);
        }
    }
}

// ---- The related parameters ----

/// An element with as many names in the schema as its view has parameters.
struct NamedParameters {
    std::string elementId;
    std::set<std::string> names;
    std::set<std::int32_t> parameters;
};

/// Which name goes with which parameter, learned from the elements that have one of each.
struct ParameterNames {
    std::map<std::string, std::int32_t> parameterOf;
    std::map<std::int32_t, std::string> nameOf;
};

/// How the names and the parameters of an element contradict what other elements say. Empty: they do not. Names only, a
/// parameter's number stays inside.
[[nodiscard]] inline std::string contradiction(const ParameterNames& known, const NamedParameters& element) {
    for (const std::string& name : element.names) {
        const auto parameter = known.parameterOf.find(name);
        if (parameter != known.parameterOf.end() && !element.parameters.contains(parameter->second)) {
            return std::format("the view is not bound to the related parameter {}", name);
        }
    }
    for (const std::int32_t parameter : element.parameters) {
        const auto name = known.nameOf.find(parameter);
        if (name != known.nameOf.end() && !element.names.contains(name->second)) {
            return std::format("the view is bound to {}, which the element does not name", name->second);
        }
    }
    return {};
}

inline void compareParameters(ProbeRun& run, const SeenEditor& seen) {
    std::vector<NamedParameters> comparable;
    ParameterNames known;
    for (const ElementDefinition& element : run.schema().elements) {
        const auto shown = seen.elements.find(element.elementId);
        // An element that the editor does not show is a finding already, and a tooltip has no view that could be bound.
        if (shown == seen.elements.end() || element.type == ElementType::Tooltip) {
            continue;
        }
        NamedParameters named{.elementId = element.elementId,
                              .names = std::set<std::string>(element.relatedParameters.begin(),
                                                             element.relatedParameters.end()),
                              .parameters = shown->second.parameters};
        const bool sameCount = run.recorder().expect(
            kRelatedParameter, element.elementId, named.names.size() == named.parameters.size(), [&named] {
                return std::format("the element names {} related parameters and its view is bound to {}",
                                   named.names.size(), named.parameters.size());
            });
        if (!sameCount || named.names.empty()) {
            continue;
        }
        if (named.names.size() == 1) {
            known.parameterOf.emplace(*named.names.begin(), *named.parameters.begin());
            known.nameOf.emplace(*named.parameters.begin(), *named.names.begin());
        }
        comparable.push_back(std::move(named));
    }
    for (const NamedParameters& element : comparable) {
        const std::string problem = contradiction(known, element);
        run.recorder().expect(kRelatedParameter, element.elementId, problem.empty(), problem);
    }
}

}  // namespace SchemaPart

/// The four `schema.*` checks of the group and the three `walk.*`. Opens and closes the editor itself.
inline void schemaChecks(ProbeRun& run) {
    const SchemaPart::SeenEditor seen = SchemaPart::lookAtEveryPlace(run);
    SchemaPart::reportFindingsOfWalks(run, seen);
    SchemaPart::compareElements(run, seen);
    SchemaPart::compareParameters(run, seen);
}

}  // namespace Krate::TestSupport::detail
