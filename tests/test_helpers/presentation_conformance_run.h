#pragma once

// ==============================================================================
// Presentation conformance probe: types, hooks, client and the shared run (Krate Demo Phase 17, FR-019 to FR-021, FR-037)
// ==============================================================================
// What the parts of the probe have in common. A caller includes presentation_conformance_probe.h and nothing else.
//
//   PresentationConformanceHooks  everything the probe knows of a plugin, besides the schema that the plugin returns
//   kConformanceChecks            every check by name, with its group and when a schema calls for it
//   detail::CheckRecorder         counts each comparison and keeps what failed, as values
//   detail::ConformanceClient     the plugin as a host sees it: requests, waits, events
//   detail::ProbeRun              one run: all of the above, and the clean-up on every path
//
// This header includes no header of a plugin, of the shared presentation helper or of the fixture, and names no element
// of any of them.
//
// A check does not assert. `expect` notes a finding and goes on; `require` and `stopCheck` end the check, which
// CheckRecorder::runCheck catches, so that the group goes on with its next check. Code inside a plugin callback or on
// another thread never throws and never uses the recorder or the client: it calls askTransport() and stores what it saw.
//
// The names and signatures are frozen by T090. A part puts its helpers into a namespace of its own.
// ==============================================================================

#include "presentation_frame_walker.h"

#include "presentation/presentation_contract.h"
#include "presentation/presentation_wire_codec.h"
#include "presentation/vst3/presentation_response_stream.h"
#include "presentation/vst3/presentation_transport.h"

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/base/smartpointer.h"
#include "vstgui/lib/crect.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <format>
#include <functional>
#include <map>
#include <optional>
#include <regex>
#include <set>
#include <stop_token>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace Krate::TestSupport {

namespace Presentation = Krate::Plugins::Presentation;

// ==============================================================================
// The hooks (FR-020)
// ==============================================================================

/// The same rectangle in design units and in window pixels. Stays inside the test process.
struct ShownRect {
    VSTGUI::CRect design, window;
};

struct DrawnTooltip {
    std::string text;
};

/// "This plugin has no zoom": a statement, not an empty hook.
struct NoZoom {};

struct ZoomHooks {
    std::function<void(int percent)> setZoom;
    std::function<void(double)> setContentScale;
};

struct ThreadCounters {
    std::uint64_t audioLocks = 0, uiViolations = 0;
};

/// FR-034 to FR-036.
struct AudioHooks {
    /// processBlock: notes and automation inside. stopProcessing ends the notes before it stops the processing.
    std::function<void()> startProcessing, processBlock, stopProcessing;
    std::function<std::vector<std::pair<std::uint32_t, double>>()> parameterValues;
    std::function<std::vector<std::uint8_t>()> componentState;
    std::function<std::size_t()> hostEdits;
    std::function<std::vector<std::pair<std::uint32_t, double>>()> automatedValues;  // what the host set last
};

/// The sixteen rows of FR-020, in their order. A hook that a due check needs and that is empty is a finding
/// `hook.missing`. Every hook is called on the UI thread but audio.processBlock, which runs on the audio thread.
struct PresentationConformanceHooks {
    /// openEditor: false when the editor refuses. closeEditor and terminateController do nothing when there is nothing to
    /// close or to terminate. tick: one tick of the plugin's presentation timer; needs an open editor.
    std::function<bool()> openEditor;
    std::function<void()> closeEditor, tick;
    std::function<Presentation::IPresentationTransport*()> transport;
    std::function<std::vector<std::string>()> takeEvents;  // the raw documents received since the last call
    /// Calls the observer with each raw document while the plugin still delivers it. An empty observer removes it.
    std::function<void(std::function<void(const std::string&)>)> observeEvents;
    std::function<Presentation::PresentationState()> readViews;
    std::function<FrameWalk()> walkEditor;
    std::function<std::optional<ShownRect>(const std::string& elementId)> shownRect;
    /// The element's rectangle of each highlight that shows, also when its look draws more: a frame that is still outside
    /// the element, a halo, or the darkness around it.
    std::function<std::vector<ShownRect>()> drawnHighlights;
    std::function<std::vector<DrawnTooltip>()> drawnTooltips;
    std::function<std::string(const std::string& elementId)> tooltipTextOf;
    std::variant<std::monostate, NoZoom, ZoomHooks> zoom;
    std::function<void(const std::string& tabId)> selectTabAsUser;
    std::function<void(std::chrono::milliseconds)> advanceClock;
    std::function<void(const std::string& elementId)> failApplyOn;
    std::function<void()> stopFailing;
    std::function<void()> terminateController, reinitializeController;
    std::function<std::uint32_t()> referenceCount;
    AudioHooks audio;
    std::function<ThreadCounters()> counters;
    std::function<void(std::thread::id)> setAudioThread;
    std::function<void()> violateAudioLock, violateUiThread;
    /// Names that no document may hold, and names that only the schema may hold. An entry of digits alone is searched for
    /// as a whole number.
    std::vector<std::string> forbiddenNames, forbiddenOutsideSchema;
    std::chrono::milliseconds hangGuard{10'000};  // for one wait; the one wall-clock value (FR-037)
};

// ==============================================================================
// The report and the checks (FR-021)
// ==============================================================================

struct ConformanceReport {
    std::string pluginId;
    std::vector<std::string> groups;
    std::map<std::string, std::size_t> checks;  // check name -> comparisons made
    std::map<std::string, std::size_t> types, actions;
    std::vector<ConformanceFinding> findings;
};

/// What the plugin offers, by which a check is due or not.
struct Offered {
    const Presentation::PresentationSchema& schema;
    const Presentation::PresentationCapabilities& capabilities;
    bool hasComposite;  // from walkEditor
};

struct ConformanceCheck {
    std::string_view name, group;
    bool (*isDue)(const Offered&);
};

namespace detail {

[[nodiscard]] inline bool offers(const Presentation::ElementDefinition& element, Presentation::ActionType type) {
    return std::find(element.actions.begin(), element.actions.end(), type) != element.actions.end();
}

template <Presentation::ActionType type>
[[nodiscard]] bool dueWithAction(const Offered& offered) {
    return std::any_of(offered.schema.elements.begin(), offered.schema.elements.end(),
                       [](const auto& element) { return offers(element, type); });
}

[[nodiscard]] inline bool dueAlways(const Offered& /*offered*/) { return true; }

/// Two tabs of one group, so that one can hide the other's content.
[[nodiscard]] inline bool dueWithTabGroup(const Offered& offered) {
    std::set<std::string> parents;
    return std::any_of(offered.schema.elements.begin(), offered.schema.elements.end(), [&parents](const auto& element) {
        return offers(element, Presentation::ActionType::Select) && !parents.insert(element.parent.value_or("")).second;
    });
}

/// A panel can offer `open` too, so the action alone does not say it.
[[nodiscard]] inline bool dueWithPopup(const Offered& offered) {
    return std::any_of(offered.schema.elements.begin(), offered.schema.elements.end(), [](const auto& element) {
        return element.type == Presentation::ElementType::Popup && offers(element, Presentation::ActionType::Open);
    });
}

/// The maximum can be passed only with more elements than it allows.
[[nodiscard]] inline bool dueWithTooManyToHighlight(const Offered& offered) {
    const auto highlightable =
        std::count_if(offered.schema.elements.begin(), offered.schema.elements.end(),
                      [](const auto& element) { return offers(element, Presentation::ActionType::Highlight); });
    return highlightable > offered.capabilities.maxHighlights;
}

[[nodiscard]] inline bool dueWithRestoration(const Offered& offered) {
    return offered.capabilities.capabilities.hasCapability(Presentation::Capability::StateRestoration);
}

[[nodiscard]] inline bool dueWithComposite(const Offered& offered) { return offered.hasComposite; }

[[nodiscard]] inline bool dueWithRelatedParameter(const Offered& offered) {
    return std::any_of(offered.schema.elements.begin(), offered.schema.elements.end(),
                       [](const auto& element) { return !element.relatedParameters.empty(); });
}

}  // namespace detail

inline constexpr std::string_view kInterfaceGroup = "interface";
inline constexpr std::string_view kBehaviourGroup = "behaviour";
inline constexpr std::string_view kSchemaGroup = "schema";
inline constexpr std::string_view kLifecycleGroup = "lifecycle";
inline constexpr std::string_view kThreadingGroup = "threading";
/// Counted in every group. Only the complete function asks for them.
inline constexpr std::string_view kAnyGroup = "any";

/// Every check, in the order of plan section 3.14. Fixed words: the guide and the seeded negatives use them.
inline constexpr std::array kConformanceChecks{
    ConformanceCheck{.name = "discovery.version", .group = kInterfaceGroup, .isDue = detail::dueAlways},
    ConformanceCheck{.name = "schema.equal", .group = kInterfaceGroup, .isDue = detail::dueAlways},
    ConformanceCheck{.name = "schema.valid", .group = kInterfaceGroup, .isDue = detail::dueAlways},
    ConformanceCheck{.name = "errors.code", .group = kInterfaceGroup, .isDue = detail::dueAlways},
    ConformanceCheck{.name = "errors.lowest_step", .group = kInterfaceGroup, .isDue = detail::dueAlways},
    ConformanceCheck{.name = "errors.state_unchanged", .group = kInterfaceGroup, .isDue = detail::dueAlways},
    ConformanceCheck{.name = "errors.guard_values", .group = kInterfaceGroup, .isDue = detail::dueAlways},
    ConformanceCheck{.name = "queries.at_once", .group = kInterfaceGroup, .isDue = detail::dueAlways},
    ConformanceCheck{.name = "bounds.limit", .group = kInterfaceGroup, .isDue = detail::dueAlways},
    ConformanceCheck{.name = "bounds.forbidden_text", .group = kInterfaceGroup, .isDue = detail::dueAlways},
    ConformanceCheck{.name = "bounds.unknown_operation", .group = kInterfaceGroup, .isDue = detail::dueAlways},

    ConformanceCheck{.name = "tabs.selected",
                     .group = kBehaviourGroup,
                     .isDue = detail::dueWithAction<Presentation::ActionType::Select>},
    ConformanceCheck{.name = "tabs.hidden_subtree", .group = kBehaviourGroup, .isDue = detail::dueWithTabGroup},
    ConformanceCheck{.name = "popups.one_open", .group = kBehaviourGroup, .isDue = detail::dueWithPopup},
    ConformanceCheck{.name = "tooltip.text",
                     .group = kBehaviourGroup,
                     .isDue = detail::dueWithAction<Presentation::ActionType::ShowTooltip>},
    ConformanceCheck{.name = "tooltip.one_visible",
                     .group = kBehaviourGroup,
                     .isDue = detail::dueWithAction<Presentation::ActionType::ShowTooltip>},
    ConformanceCheck{.name = "panels.moved",
                     .group = kBehaviourGroup,
                     .isDue = detail::dueWithAction<Presentation::ActionType::Expand>},
    ConformanceCheck{.name = "scroll.in_view",
                     .group = kBehaviourGroup,
                     .isDue = detail::dueWithAction<Presentation::ActionType::ScrollTo>},
    ConformanceCheck{.name = "highlight.rect",
                     .group = kBehaviourGroup,
                     .isDue = detail::dueWithAction<Presentation::ActionType::Highlight>},
    ConformanceCheck{.name = "highlight.failed",
                     .group = kBehaviourGroup,
                     .isDue = detail::dueWithAction<Presentation::ActionType::Highlight>},
    ConformanceCheck{.name = "highlight.default_style",
                     .group = kBehaviourGroup,
                     .isDue = detail::dueWithAction<Presentation::ActionType::Highlight>},
    ConformanceCheck{.name = "highlight.style",
                     .group = kBehaviourGroup,
                     .isDue = detail::dueWithAction<Presentation::ActionType::Highlight>},
    ConformanceCheck{.name = "highlight.replaced",
                     .group = kBehaviourGroup,
                     .isDue = detail::dueWithAction<Presentation::ActionType::Highlight>},
    ConformanceCheck{.name = "highlight.expired",
                     .group = kBehaviourGroup,
                     .isDue = detail::dueWithAction<Presentation::ActionType::Highlight>},
    ConformanceCheck{.name = "highlight.cleared",
                     .group = kBehaviourGroup,
                     .isDue = detail::dueWithAction<Presentation::ActionType::Highlight>},
    ConformanceCheck{
        .name = "highlight.maximum", .group = kBehaviourGroup, .isDue = detail::dueWithTooManyToHighlight},
    ConformanceCheck{.name = "state.equals_views", .group = kBehaviourGroup, .isDue = detail::dueAlways},
    ConformanceCheck{.name = "state.complete", .group = kBehaviourGroup, .isDue = detail::dueAlways},
    ConformanceCheck{.name = "events.order", .group = kBehaviourGroup, .isDue = detail::dueAlways},
    ConformanceCheck{.name = "events.one_terminal", .group = kBehaviourGroup, .isDue = detail::dueAlways},
    ConformanceCheck{.name = "events.no_op", .group = kBehaviourGroup, .isDue = detail::dueAlways},
    ConformanceCheck{.name = "events.failure", .group = kBehaviourGroup, .isDue = detail::dueAlways},
    ConformanceCheck{.name = "events.after_views", .group = kBehaviourGroup, .isDue = detail::dueAlways},
    ConformanceCheck{.name = "changes.atomic", .group = kBehaviourGroup, .isDue = detail::dueAlways},
    ConformanceCheck{.name = "reset.defaults", .group = kBehaviourGroup, .isDue = detail::dueAlways},
    ConformanceCheck{.name = "restore.state", .group = kBehaviourGroup, .isDue = detail::dueWithRestoration},
    ConformanceCheck{.name = "operations.timeout", .group = kBehaviourGroup, .isDue = detail::dueAlways},
    ConformanceCheck{.name = "operations.cancel", .group = kBehaviourGroup, .isDue = detail::dueAlways},
    ConformanceCheck{.name = "operations.open_limit", .group = kBehaviourGroup, .isDue = detail::dueAlways},
    ConformanceCheck{.name = "operations.kept", .group = kBehaviourGroup, .isDue = detail::dueAlways},
    ConformanceCheck{.name = "operations.identifiers", .group = kBehaviourGroup, .isDue = detail::dueAlways},

    ConformanceCheck{.name = "schema.element_shown", .group = kSchemaGroup, .isDue = detail::dueAlways},
    ConformanceCheck{.name = "schema.composite", .group = kSchemaGroup, .isDue = detail::dueWithComposite},
    ConformanceCheck{.name = "schema.view_without_element", .group = kSchemaGroup, .isDue = detail::dueAlways},
    ConformanceCheck{
        .name = "schema.related_parameter", .group = kSchemaGroup, .isDue = detail::dueWithRelatedParameter},
    ConformanceCheck{.name = "walk.view_without_entry", .group = kSchemaGroup, .isDue = detail::dueAlways},
    ConformanceCheck{.name = "walk.entry_without_view", .group = kSchemaGroup, .isDue = detail::dueAlways},
    ConformanceCheck{.name = "walk.entry_with_two_views", .group = kSchemaGroup, .isDue = detail::dueAlways},

    ConformanceCheck{.name = "lifecycle.status", .group = kLifecycleGroup, .isDue = detail::dueAlways},
    ConformanceCheck{.name = "lifecycle.no_editor", .group = kLifecycleGroup, .isDue = detail::dueAlways},
    ConformanceCheck{.name = "lifecycle.editor_closed", .group = kLifecycleGroup, .isDue = detail::dueAlways},
    ConformanceCheck{.name = "lifecycle.new_editor", .group = kLifecycleGroup, .isDue = detail::dueAlways},
    ConformanceCheck{.name = "lifecycle.concurrent", .group = kLifecycleGroup, .isDue = detail::dueAlways},
    ConformanceCheck{.name = "lifecycle.after_shutdown", .group = kLifecycleGroup, .isDue = detail::dueAlways},
    ConformanceCheck{.name = "lifecycle.references", .group = kLifecycleGroup, .isDue = detail::dueAlways},

    ConformanceCheck{.name = "audio.lock", .group = kThreadingGroup, .isDue = detail::dueAlways},
    ConformanceCheck{.name = "audio.ui_thread", .group = kThreadingGroup, .isDue = detail::dueAlways},
    ConformanceCheck{.name = "audio.counter_blind", .group = kThreadingGroup, .isDue = detail::dueAlways},
    ConformanceCheck{.name = "audio.parameters", .group = kThreadingGroup, .isDue = detail::dueAlways},
    ConformanceCheck{.name = "audio.component_state", .group = kThreadingGroup, .isDue = detail::dueAlways},
    ConformanceCheck{.name = "audio.host_edit", .group = kThreadingGroup, .isDue = detail::dueAlways},
    ConformanceCheck{.name = "audio.automation", .group = kThreadingGroup, .isDue = detail::dueAlways},

    ConformanceCheck{.name = "hook.missing", .group = kAnyGroup, .isDue = detail::dueAlways},
    ConformanceCheck{.name = "wait.guard", .group = kAnyGroup, .isDue = detail::dueAlways},
    ConformanceCheck{.name = "checks.not_run", .group = kAnyGroup, .isDue = detail::dueAlways},
};

/// The due checks of `group` that made no comparison.
[[nodiscard]] inline std::vector<std::string> checksNotRun(const ConformanceReport& report, const Offered& offered,
                                                           std::string_view group) {
    std::vector<std::string> names;
    for (const ConformanceCheck& check : kConformanceChecks) {
        if (check.group != group || !check.isDue(offered)) {
            continue;
        }
        const std::string name(check.name);
        const auto made = report.checks.find(name);
        if (made == report.checks.end() || made->second == 0) {
            names.push_back(name);
        }
    }
    return names;
}

namespace detail {

namespace Wire = Presentation::Wire;

using Presentation::ActionType;
using Presentation::ElementDefinition;
using Presentation::ElementState;
using Presentation::ElementType;
using Presentation::OperationId;
using Presentation::OperationOptions;
using Presentation::OperationRecord;
using Presentation::OperationStatus;
using Presentation::PresentationError;
using Presentation::PresentationEvent;
using Presentation::PresentationOperation;
using Presentation::PresentationSchema;
using Presentation::PresentationState;
using Presentation::StateQuery;

// ==============================================================================
// Findings
// ==============================================================================

/// Ends one check. Caught by CheckRecorder::runCheck and nowhere else.
struct CheckStopped : std::exception {
    CheckStopped() = default;
    explicit CheckStopped(ConformanceFinding found) : finding(std::move(found)) {}

    [[nodiscard]] const char* what() const noexcept override {
        return finding.has_value() ? finding->text.c_str() : "a conformance check stopped";
    }

    std::optional<ConformanceFinding> finding;  // empty: the finding is in the report already
};

/// Ends the check with this finding. Without a check name it gets the name of the check that runs.
[[noreturn]] inline void stopCheck(ConformanceFinding finding) { throw CheckStopped(std::move(finding)); }

/// Writes into a report. UI thread only.
class CheckRecorder {
public:
    explicit CheckRecorder(ConformanceReport& report) : report_(&report) {}

    /// Every comparison of the probe: counts it, then keeps a finding when it did not pass. Returns `passed`. `text` is a
    /// text or a function that makes one; the function is called only for a finding.
    template <class Text>
    bool expect(std::string_view check, std::string_view elementId, bool passed, const Text& text) {
        return compare(check, elementId, passed, text, false);
    }

    /// The same, but a finding ends the check.
    template <class Text>
    void require(std::string_view check, std::string_view elementId, bool passed, const Text& text) {
        compare(check, elementId, passed, text, true);
    }

    /// The border of a check: runs `body` and keeps the finding that ended it. A finding without a name gets `check`.
    /// False when the check was ended. Can be nested, so that one step of a check can end alone.
    template <class Body>
    bool runCheck(std::string_view check, const Body& body) {
        failOnUnknownName(check);
        try {
            body();
            return true;
        } catch (const CheckStopped& stopped) {
            if (stopped.finding.has_value()) {
                ConformanceFinding finding = *stopped.finding;
                if (finding.check.empty()) {
                    finding.check = std::string(check);
                }
                report_->findings.push_back(std::move(finding));
            }
            return false;
        }
    }

    /// The caller's hook. An empty one is a finding `hook.missing` and ends the check. `name` is the member of
    /// PresentationConformanceHooks, with "audio." or "zoom." in front for theirs.
    template <class Signature>
    [[nodiscard]] const std::function<Signature>& hook(std::string_view name,
                                                       const std::function<Signature>& function) {
        if (!hasHook(name, static_cast<bool>(function))) {
            throw CheckStopped();
        }
        return function;
    }

    /// The finding of hook(), once per name and report, without ending the check. Returns `present`.
    bool hasHook(std::string_view name, bool present) {
        const std::string text = std::format("{}: the caller gave no such hook", name);
        const bool known =
            !present && std::any_of(report_->findings.begin(), report_->findings.end(), [&text](const auto& finding) {
                return finding.check == "hook.missing" && finding.text == text;
            });
        expect("hook.missing", {}, present || known, text);
        return present;
    }

private:
    template <class Text>
    bool compare(std::string_view check, std::string_view elementId, bool passed, const Text& text, bool endsCheck) {
        failOnUnknownName(check);
        ++report_->checks[std::string(check)];
        if (passed) {
            return true;
        }
        ConformanceFinding finding{.check = std::string(check), .elementId = std::string(elementId), .text = {}};
        if constexpr (std::is_invocable_v<const Text&>) {
            finding.text = text();
        } else {
            finding.text = std::string(text);
        }
        if (endsCheck) {
            stopCheck(std::move(finding));
        }
        report_->findings.push_back(std::move(finding));
        return false;
    }

    /// A mistake in the probe and not in the plugin, so it fails the case at once.
    static void failOnUnknownName(std::string_view check) {
        const bool known = std::any_of(kConformanceChecks.begin(), kConformanceChecks.end(),
                                       [check](const ConformanceCheck& entry) { return entry.name == check; });
        if (!known) {
            FAIL("kConformanceChecks has no check \"" << check << "\"");
        }
    }

    ConformanceReport* report_;
};

/// The answer of checksNotRun as findings `checks.not_run`, one for each name. With a prefix, only the checks whose name
/// begins with it.
inline void reportChecksNotRun(ConformanceReport& report, const Offered& offered, std::string_view group,
                               std::string_view prefix = {}) {
    std::vector<std::string> names = checksNotRun(report, offered, group);
    std::erase_if(names, [prefix](const std::string& name) { return !name.starts_with(prefix); });
    CheckRecorder recorder(report);
    if (names.empty()) {
        recorder.expect("checks.not_run", {}, true, "");
    }
    for (const std::string& name : names) {
        recorder.expect("checks.not_run", {}, false, name + ": the check is due and made no comparison");
    }
}

// ==============================================================================
// Text of errors and states
// ==============================================================================

/// "no error", or the code with its reason.
[[nodiscard]] inline std::string errorText(const std::optional<PresentationError>& error) {
    if (!error.has_value()) {
        return "no error";
    }
    std::string text(Presentation::toWireName(error->code));
    if (error->reason.has_value()) {
        text += " (" + *error->reason + ")";
    }
    return text;
}

[[nodiscard]] inline bool isTerminal(OperationStatus status) {
    return status == OperationStatus::Completed || status == OperationStatus::Failed ||
           status == OperationStatus::Cancelled;
}

/// Every property of an element's state as text, in the codec's fixed order.
[[nodiscard]] inline std::string describe(const ElementState& state) {
    PresentationEvent carrier;
    carrier.state = state;
    return Wire::encodePresentationEvent(carrier);
}

[[nodiscard]] inline std::map<std::string, std::string> describeAll(const PresentationState& state) {
    std::map<std::string, std::string> described;
    for (const Presentation::ElementStateEntry& entry : state.elements) {
        described[entry.elementId] = describe(entry.state);
    }
    return described;
}

/// The elements of `after` whose state is not the one in `before`, with the state they have now.
[[nodiscard]] inline std::map<std::string, std::string> changedElements(const PresentationState& before,
                                                                        const PresentationState& after) {
    const std::map<std::string, std::string> old = describeAll(before);
    std::map<std::string, std::string> changed = describeAll(after);
    std::erase_if(changed, [&old](const auto& entry) {
        const auto was = old.find(entry.first);
        return was != old.end() && was->second == entry.second;
    });
    return changed;
}

struct StateDifference {
    std::string elementId;  // empty: a difference that belongs to no single element
    std::string text;
};

/// What the plugin reports against what its views show: every element and every property. Empty when they are equal.
[[nodiscard]] inline std::vector<StateDifference> stateDifferences(const PresentationState& reported,
                                                                   const PresentationState& shown) {
    std::vector<StateDifference> differences;
    const std::map<std::string, std::string> all = describeAll(shown);
    for (const auto& [elementId, text] : changedElements(shown, reported)) {
        const auto entry = all.find(elementId);
        differences.push_back({.elementId = elementId,
                               .text = std::format("reported {}, shown {}", text,
                                                   entry == all.end() ? "nothing" : entry->second)});
    }
    const std::map<std::string, std::string> allReported = describeAll(reported);
    for (const auto& [elementId, text] : all) {
        if (!allReported.contains(elementId)) {
            differences.push_back({.elementId = elementId, .text = std::format("not reported, shown {}", text)});
        }
    }
    if (reported.elements.size() != allReported.size()) {
        differences.push_back({.elementId = {}, .text = "an element is reported twice"});
    }
    if (reported.selectedTab != shown.selectedTab) {
        differences.push_back({.elementId = {},
                               .text = std::format("selectedTab reported {}, shown {}",
                                                   reported.selectedTab.value_or("none"),
                                                   shown.selectedTab.value_or("none"))});
    }
    if (reported.presentationMode != shown.presentationMode) {
        differences.push_back({.elementId = {}, .text = "presentationMode is reported and shown differently"});
    }
    return differences;
}

// ==============================================================================
// Elements, picked out of the schema and the state
// ==============================================================================

[[nodiscard]] inline ElementState stateOf(const PresentationState& state, std::string_view elementId) {
    const auto found = std::find_if(state.elements.begin(), state.elements.end(),
                                    [elementId](const auto& entry) { return entry.elementId == elementId; });
    if (found == state.elements.end()) {
        stopCheck({.check = {}, .elementId = std::string(elementId), .text = "the state does not hold the element"});
    }
    return found->state;
}

[[nodiscard]] inline bool isAvailable(const PresentationState& state, const ElementDefinition& element) {
    return stateOf(state, element.elementId).available.value_or(false);
}

/// nullptr when no element matches.
template <class Predicate>
[[nodiscard]] const ElementDefinition* findElement(const PresentationSchema& schema, const Predicate& matches) {
    const auto found = std::find_if(schema.elements.begin(), schema.elements.end(), matches);
    return found == schema.elements.end() ? nullptr : &*found;
}

/// The first element that matches; without one the check ends with a finding. `what` completes "the check needs ...".
template <class Predicate>
[[nodiscard]] const ElementDefinition& requireElement(const PresentationSchema& schema, std::string_view what,
                                                      const Predicate& matches) {
    const ElementDefinition* const found = findElement(schema, matches);
    if (found == nullptr) {
        stopCheck({.check = {}, .elementId = {}, .text = std::format("the check needs {}", what)});
    }
    return *found;
}

/// Available, and in no collapsed panel or section. The contract calls an element inside a collapsed one `visible`, but
/// an action that needs it on the screen may fail there. What an expanded panel covers cannot be told from the schema.
[[nodiscard]] inline bool isInSight(const PresentationSchema& schema, const PresentationState& state,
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

[[nodiscard]] inline const ElementDefinition& requireHighlightable(const PresentationSchema& schema,
                                                                   const PresentationState& state) {
    return requireElement(schema, "an element in sight that can be highlighted", [&](const auto& element) {
        return offers(element, ActionType::Highlight) && offers(element, ActionType::ClearHighlight) &&
               isInSight(schema, state, element);
    });
}

/// Every element below this one: its children, their children and so on.
[[nodiscard]] inline std::set<std::string> elementsBelow(const PresentationSchema& schema,
                                                         const std::string& elementId) {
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

/// Where a state is not the schema's declared default, or shows something that a request would have to show.
[[nodiscard]] inline std::vector<StateDifference> differencesFromDefault(const PresentationSchema& schema,
                                                                         const PresentationState& state) {
    std::vector<StateDifference> differences;
    for (const ElementDefinition& element : schema.elements) {
        const ElementState reported = stateOf(state, element.elementId);
        const Presentation::ElementDefault defaults = element.defaultState.value_or(Presentation::ElementDefault{});
        const bool selectionDiffers = element.type == ElementType::Tab &&
                                      reported.selected.value_or(false) != defaults.selected.value_or(false);
        const bool expansionDiffers =
            defaults.expanded.has_value() && reported.expanded.value_or(!*defaults.expanded) != *defaults.expanded;
        if (selectionDiffers || expansionDiffers || reported.open.value_or(false) ||
            reported.tooltipVisible.value_or(false) || reported.highlighted.has_value()) {
            differences.push_back(
                {.elementId = element.elementId, .text = "not the default state: " + describe(reported)});
        }
    }
    return differences;
}

// ==============================================================================
// Requests
// ==============================================================================

[[nodiscard]] inline Presentation::ActionRequest actionRequest(std::string_view elementId, ActionType type) {
    Presentation::ActionRequest request;
    request.elementId = std::string(elementId);
    request.action = type;
    return request;
}

[[nodiscard]] inline Presentation::ActionRequest highlightRequest(std::string_view elementId,
                                                                  const Presentation::HighlightArguments& arguments) {
    Presentation::ActionRequest request = actionRequest(elementId, ActionType::Highlight);
    request.arguments = arguments;
    return request;
}

/// `count` times "highlight this element"; every one but the first changes nothing.
[[nodiscard]] inline Presentation::StateChangeRequest highlightChanges(std::string_view elementId, std::size_t count) {
    Presentation::StateChangeRequest request;
    request.changes.assign(count,
                           Presentation::StateChange{.elementId = std::string(elementId),
                                                     .property = Presentation::StateProperty::Highlighted,
                                                     .value = true});
    return request;
}

struct EditorRequest {
    PresentationOperation operation;
    std::string request;
};

/// The five operations that need an editor, each with a request that an open editor in its default state completes.
[[nodiscard]] inline std::vector<EditorRequest> editorRequests(std::string_view highlightable) {
    return {
        {.operation = PresentationOperation::GetPresentationState,
         .request = Wire::encodePresentationRequest(StateQuery{})},
        {.operation = PresentationOperation::PerformPresentationAction,
         .request = Wire::encodePresentationRequest(actionRequest(highlightable, ActionType::Highlight))},
        {.operation = PresentationOperation::SetPresentationState,
         .request = Wire::encodePresentationRequest(highlightChanges(highlightable, 1))},
        {.operation = PresentationOperation::ClearAllHighlights,
         .request = Wire::encodePresentationRequest(OperationOptions{})},
        {.operation = PresentationOperation::ResetPresentationState,
         .request = Wire::encodePresentationRequest(OperationOptions{})},
    };
}

struct RawAnswer {
    Steinberg::tresult result = Steinberg::kResultFalse;
    std::string document;
};

/// The request as it is. Ends no check and notes nothing, so it is the one call for a plugin callback or another thread.
[[nodiscard]] inline RawAnswer askTransport(Presentation::IPresentationTransport& transport,
                                            std::string_view operationName, const std::string& request) {
    const std::string name(operationName);  // the transport takes a NUL-terminated name
    const auto stream = Steinberg::owned(new Presentation::PresentationResponseStream());
    const Steinberg::tresult result = transport.invokePresentationOperation(
        name.c_str(), request.data(), static_cast<Steinberg::int32>(request.size()), stream.get());
    return {.result = result, .document = stream->bytes()};
}

// ==============================================================================
// Text that no document may hold (FR-025)
// ==============================================================================

/// Searches for a name anywhere in a document, for a number only as a whole number, and for addresses.
class ForbiddenText {
public:
    explicit ForbiddenText(const std::vector<std::string>& entries) {
        for (std::size_t i = 0; i < entries.size(); ++i) {
            if (entries[i].empty()) {
                continue;
            }
            if (entries[i].find_first_not_of(kDigits) == std::string::npos) {
                numbers_.emplace(entries[i], i + 1);
            } else {
                names_.emplace_back(entries[i], i + 1);
            }
        }
    }

    /// True when a name holds a quote, and so can lie across two texts of a document.
    [[nodiscard]] bool hasQuote() const {
        return std::any_of(names_.begin(), names_.end(),
                           [](const auto& entry) { return entry.first.find('"') != std::string::npos; });
    }

    /// Says what the document holds, by its place in the list and never in its own words. Empty when it holds nothing.
    [[nodiscard]] std::string firstHit(std::string_view document) const {
        for (const auto& [name, place] : names_) {
            if (document.find(name) != std::string_view::npos) {
                return entryText(place);
            }
        }
        std::size_t first = 0;
        while (first < document.size()) {
            std::size_t last = first;
            while (last < document.size() && isWordCharacter(document[last])) {
                ++last;
            }
            const std::string_view word = document.substr(first, last - first);
            if (isAddress(word)) {
                return "an address";
            }
            if (const std::size_t place = forbiddenNumberIn(word); place != 0) {
                return entryText(place);
            }
            first = last + 1;
        }
        return {};
    }

private:
    static constexpr std::string_view kDigits = "0123456789";

    [[nodiscard]] static bool isHexDigit(char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
    }

    [[nodiscard]] static bool isWordCharacter(char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
    }

    /// "0x7ff6a1", or a bare run of 12 or more hexadecimal digits, which is what "%p" prints with MSVC.
    [[nodiscard]] static bool isAddress(std::string_view word) {
        const bool prefixed = word.size() > 2 && (word.starts_with("0x") || word.starts_with("0X"));
        const std::string_view digits = prefixed ? word.substr(2) : word;
        return (prefixed || digits.size() >= 12) && std::all_of(digits.begin(), digits.end(), isHexDigit);
    }

    [[nodiscard]] static std::string entryText(std::size_t place) {
        return std::format("entry {} of the caller's list of forbidden names", place);
    }

    /// The place of the number in the list, 0 when the word holds none.
    [[nodiscard]] std::size_t forbiddenNumberIn(std::string_view word) const {
        std::size_t first = word.find_first_of(kDigits);
        while (first != std::string_view::npos) {
            const std::size_t last = std::min(word.find_first_not_of(kDigits, first), word.size());
            if (const auto found = numbers_.find(word.substr(first, last - first)); found != numbers_.end()) {
                return found->second;
            }
            first = word.find_first_of(kDigits, last);
        }
        return 0;
    }

    std::vector<std::pair<std::string, std::size_t>> names_;  // with the place in the caller's list, from 1
    std::map<std::string, std::size_t, std::less<>> numbers_;
};

/// Searches the documents of one run for the caller's names, for addresses, for coordinates and for the tags of the live
/// views. The documents repeat the same texts all the time, so a piece between two quotes is searched once.
///
/// A tag counts only inside a text, from three digits on, and not as an amount. Outside a text a number is a counter or a
/// fraction of the contract, "Macro 1" is a name, and "from 100 to 200 %" is what a description says of a value.
class DocumentSearch {
public:
    DocumentSearch(const std::vector<std::string>& forbidden, const std::vector<std::string>& outsideSchema)
        : forbidden_(forbidden),
          outsideSchema_(outsideSchema),
          inOnePiece_(forbidden_.hasQuote() || outsideSchema_.hasQuote()) {}

    /// Says what the document holds, never in its own words. Empty when it holds nothing.
    [[nodiscard]] std::string firstHit(std::string_view document, bool isSchema) {
        std::string hit = inOnePiece_ ? nameIn(document, isSchema) : std::string();
        bool isInside = false;  // of a text or a field name
        for (std::size_t first = 0; hit.empty() && first <= document.size(); isInside = !isInside) {
            const std::size_t last = nextQuote(document, first);
            const std::string_view piece = document.substr(first, last - first);
            if (isInside) {
                const std::size_t next = document.find_first_not_of(" \t\r\n", last + 1);
                const bool isField = next != std::string_view::npos && document[next] == ':';
                hit = isField ? fieldProblem(piece) : textProblem(piece);
            }
            if (hit.empty() && !inOnePiece_) {
                hit = nameInPiece(piece, isSchema);
            }
            first = last + 1;
        }
        return hit;
    }

    /// The tag of a live view. True when a text that was searched before holds it.
    [[nodiscard]] bool learnViewTag(std::int32_t tag) {
        return viewTags_.insert(tag).second && numbersInTexts_.contains(tag);
    }

private:
    /// The next quote that no backslash escapes, or the end.
    [[nodiscard]] static std::size_t nextQuote(std::string_view document, std::size_t first) {
        for (std::size_t i = first; i < document.size(); ++i) {
            if (document[i] == '\\') {
                ++i;
            } else if (document[i] == '"') {
                return i;
            }
        }
        return document.size();
    }

    [[nodiscard]] std::string nameIn(std::string_view text, bool isSchema) const {
        std::string hit = forbidden_.firstHit(text);
        if (hit.empty() && !isSchema) {
            hit = outsideSchema_.firstHit(text);
        }
        return hit;
    }

    [[nodiscard]] std::string nameInPiece(std::string_view piece, bool isSchema) {
        std::set<std::string, std::less<>>& clean = isSchema ? cleanInSchema_ : cleanElsewhere_;
        if (clean.contains(piece)) {
            return {};
        }
        std::string hit = nameIn(piece, isSchema);
        if (hit.empty()) {
            clean.emplace(piece);
        }
        return hit;
    }

    /// The names that presentation-api.md ("Nothing internal is exposed") keeps out of every structure.
    [[nodiscard]] static std::string fieldProblem(std::string_view field) {
        constexpr std::array<std::string_view, 17> kPositionFields{
            "x",      "y",      "width", "height",   "left",  "top",         "right",  "bottom", "rect",
            "bounds", "origin", "size",  "position", "point", "coordinates", "pixels", "handle"};
        const bool isPosition =
            std::find(kPositionFields.begin(), kPositionFields.end(), field) != kPositionFields.end();
        return isPosition ? "a field that is named after a position" : "";
    }

    [[nodiscard]] std::string textProblem(std::string_view text) {
        if (cleanTexts_.contains(text)) {
            return {};
        }
        if (holdsCoordinate(text)) {
            return "a coordinate";
        }
        bool holdsTag = false;
        for (const std::int32_t number : numbersIn(text)) {
            numbersInTexts_.insert(number);
            holdsTag = holdsTag || viewTags_.contains(number);
        }
        if (holdsTag) {
            return "the tag of a live view";
        }
        cleanTexts_.emplace(text);
        return {};
    }

    /// "(120, 45)", "at 120, 45", "640x480", "x = 120", "120 px".
    [[nodiscard]] static bool holdsCoordinate(std::string_view text) {
        static const std::regex coordinate(
            R"([(\[{<]\s?-?\d{1,7}(\.\d{1,7})?\s?[,;]\s?-?\d)"
            R"(|\bat\s-?\d{1,7}(\.\d{1,7})?\s?[,;]\s?-?\d)"
            R"(|\b\d{2,5}\s?x\s?\d{2,5}\b)"
            R"(|\b(x|y|left|top|right|bottom|width|height)\s?[=:]\s?-?\d)"
            R"(|\d\s?(px|pixels?)\b)",
            std::regex::ECMAScript | std::regex::icase | std::regex::optimize);
        return std::regex_search(text.begin(), text.end(), coordinate);
    }

    [[nodiscard]] static bool isLetter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '%'; }
    [[nodiscard]] static bool isDigit(char c) { return c >= '0' && c <= '9'; }

    /// "9100 Hz", "0 to 9100", "at most 9100", and the parts of "0.9100" and "10 000": what a text says of a value.
    [[nodiscard]] static bool isAmount(std::string_view before, std::string_view after) {
        constexpr std::array<std::string_view, 15> kUnits{"%",  "Hz", "kHz",  "s",       "ms",        "seconds", "dB", "st",
                                                          "ct", "BPM", "bpm", "cents", "semitones", "samples", "to"};
        constexpr std::array<std::string_view, 10> kLimits{"to",    "from", "between", "most", "least",
                                                           "above", "below", "over",   "under", "than"};
        if (after.size() > 1 && (after[0] == '.' || after[0] == ' ') && isDigit(after[1])) {
            return true;
        }
        after.remove_prefix(after.starts_with(' ') ? 1 : 0);
        const auto unitEnd = std::find_if_not(after.begin(), after.end(), isLetter);
        const std::string_view unit = after.substr(0, static_cast<std::size_t>(unitEnd - after.begin()));

        if (before.ends_with('+') || before.ends_with('-') || before.ends_with('.')) {
            before.remove_suffix(1);
        }
        before.remove_suffix(before.ends_with(' ') ? 1 : 0);
        if (!before.empty() && isDigit(before.back())) {
            return true;
        }
        const auto limitBegin = std::find_if_not(before.rbegin(), before.rend(), isLetter);
        const std::string_view limit = before.substr(static_cast<std::size_t>(before.rend() - limitBegin));
        return std::find(kUnits.begin(), kUnits.end(), unit) != kUnits.end() ||
               std::find(kLimits.begin(), kLimits.end(), limit) != kLimits.end();
    }

    /// The whole numbers from three to nine digits that are no amounts.
    [[nodiscard]] static std::vector<std::int32_t> numbersIn(std::string_view text) {
        constexpr std::string_view kDigits = "0123456789";
        std::vector<std::int32_t> numbers;
        std::size_t first = text.find_first_of(kDigits);
        while (first != std::string_view::npos) {
            const std::size_t last = std::min(text.find_first_not_of(kDigits, first), text.size());
            if (last - first >= 3 && last - first <= 9 && !isAmount(text.substr(0, first), text.substr(last))) {
                std::int32_t number = 0;
                for (const char digit : text.substr(first, last - first)) {
                    number = number * 10 + (digit - '0');
                }
                numbers.push_back(number);
            }
            first = text.find_first_of(kDigits, last);
        }
        return numbers;
    }

    ForbiddenText forbidden_;
    ForbiddenText outsideSchema_;
    bool inOnePiece_;
    std::set<std::string, std::less<>> cleanInSchema_, cleanElsewhere_;  // pieces without a name
    std::set<std::string, std::less<>> cleanTexts_;
    std::set<std::int32_t> viewTags_, numbersInTexts_;
};

// ==============================================================================
// The client
// ==============================================================================

/// What a request was answered with. The final outcome of an operation is in its record.
struct Answer {
    std::string document;
    OperationId operationId = 0;  // 0: the answer names no operation
    OperationStatus status = OperationStatus::Failed;
    std::optional<PresentationError> error;
};

/// One operation from its request to its end.
struct OperationOutcome {
    Answer answer;
    std::optional<OperationRecord> record;  // empty: the answer itself refused the request

    /// Empty when the operation completed, else how it ended, with the code and the reason.
    [[nodiscard]] std::string failureText() const {
        if (!record.has_value()) {
            return "refused with " + errorText(answer.error);
        }
        if (record->status == OperationStatus::Completed && !record->error.has_value()) {
            return {};
        }
        return std::format("{} with {}", Presentation::toWireName(record->status), errorText(record->error));
    }
};

struct ReportedState {
    std::string document;
    PresentationState state;
};

struct ReceivedEvent {
    std::string document;
    PresentationEvent event;
};

/// The decoded value; a document that does not decode ends the check.
template <class Value>
[[nodiscard]] Value decodedValue(Wire::Decoded<Value> decoded, std::string_view what) {
    if (!decoded.value.has_value()) {
        stopCheck({.check = {},
                   .elementId = {},
                   .text = std::format("{}: the document does not decode, {}", what, errorText(decoded.error))});
    }
    return std::move(*decoded.value);
}

/// The result of a query; an error in its place ends the check.
template <class Payload>
[[nodiscard]] Payload queryResult(Wire::Decoded<Presentation::QueryResult<Payload>> decoded, std::string_view what) {
    Presentation::QueryResult<Payload> response = decodedValue(std::move(decoded), what);
    if (!response.result.has_value()) {
        stopCheck({.check = {},
                   .elementId = {},
                   .text = std::format("{}: answered with {}", what, errorText(response.error))});
    }
    return std::move(*response.result);
}

/// The plugin as a host sees it. UI thread only. Searches each document that it receives for forbidden text, once per
/// text. An answer that a typed call cannot use ends the check.
class ConformanceClient {
public:
    ConformanceClient(CheckRecorder& recorder, const PresentationConformanceHooks& hooks)
        : recorder_(&recorder), hooks_(&hooks), documents_(hooks.forbiddenNames, hooks.forbiddenOutsideSchema) {}

    // ---- The editor ----

    void openEditor() {
        if (!recorder_->hook("openEditor", hooks_->openEditor)()) {
            stopCheck({.check = {}, .elementId = {}, .text = "the editor does not open"});
        }
    }

    void closeEditor() { recorder_->hook("closeEditor", hooks_->closeEditor)(); }

    /// A new editor in its default state, with nothing left to send.
    void startFreshEditor() {
        closeEditor();
        openEditor();
        tick();
        static_cast<void>(takeEvents());
    }

    void tick() { recorder_->hook("tick", hooks_->tick)(); }

    /// Ticks until `done` says so. Counts as `wait.guard`, which ends the check when the hang guard runs out. Needs an
    /// open editor. `what` completes "waited for ...".
    void waitUntil(std::string_view what, const std::function<bool()>& done, std::string_view elementId = {}) {
        const auto deadline = std::chrono::steady_clock::now() + hooks_->hangGuard;
        bool reached = done();
        while (!reached && std::chrono::steady_clock::now() < deadline) {
            tick();
            reached = done();
        }
        recorder_->require("wait.guard", elementId, reached, [what] {
            return std::format("waited for {} until the hang guard ended", what);
        });
    }

    // ---- Requests ----

    [[nodiscard]] Presentation::IPresentationTransport& transport() {
        Presentation::IPresentationTransport* const found = recorder_->hook("transport", hooks_->transport)();
        if (found == nullptr) {
            stopCheck({.check = {}, .elementId = {}, .text = "the plugin gives no transport"});
        }
        return *found;
    }

    /// The transport's own answer, neither judged nor searched.
    [[nodiscard]] RawAnswer callRaw(std::string_view operationName, const std::string& request) {
        return askTransport(transport(), operationName, request);
    }

    /// The response document; it may hold a contract error.
    [[nodiscard]] std::string call(PresentationOperation operation, const std::string& request) {
        const std::string_view name = Presentation::toWireName(operation);
        RawAnswer answer = callRaw(name, request);
        if (answer.result != Steinberg::kResultOk) {
            stopCheck({.check = {}, .elementId = {}, .text = std::format("{}: the transport refuses the call", name)});
        }
        search(answer.document, name, operation == PresentationOperation::GetPresentationSchema);
        return std::move(answer.document);
    }

    /// Any operation, its answer reduced to what a refusal is judged by.
    [[nodiscard]] Answer ask(PresentationOperation operation, const std::string& request) {
        const std::string_view name = Presentation::toWireName(operation);
        Answer answer;
        answer.document = call(operation, request);

        // The bare error document has one shape for every operation.
        const auto bare = Wire::decodeCancelResponse(answer.document);
        if (bare.value.has_value() && bare.value->error.has_value()) {
            answer.error = bare.value->error;
            return answer;
        }
        switch (operation) {
            case PresentationOperation::SetPresentationState:
                take(answer, decodedValue(Wire::decodeStateChangeResponse(answer.document), name));
                break;
            case PresentationOperation::PerformPresentationAction:
            case PresentationOperation::ClearAllHighlights:
            case PresentationOperation::ResetPresentationState:
                take(answer, decodedValue(Wire::decodeActionResponse(answer.document), name));
                break;
            default:
                if (!queryDecodes(operation, answer.document)) {
                    stopCheck({.check = {},
                               .elementId = {},
                               .text = std::format("{}: the document does not decode", name)});
                }
                break;
        }
        return answer;
    }

    /// An operation up to its end, whatever that is. Needs an open editor.
    [[nodiscard]] OperationOutcome attempt(PresentationOperation operation, const std::string& request) {
        OperationOutcome outcome{.answer = ask(operation, request), .record = std::nullopt};
        if (outcome.answer.error.has_value()) {
            return outcome;
        }
        if (outcome.answer.operationId == 0) {
            stopCheck({.check = {},
                       .elementId = {},
                       .text = std::format("{}: accepted without an operation identifier",
                                           Presentation::toWireName(operation))});
        }
        outcome.record = settle(outcome.answer.operationId);
        return outcome;
    }

    [[nodiscard]] OperationOutcome attempt(const Presentation::ActionRequest& request) {
        return attempt(PresentationOperation::PerformPresentationAction, Wire::encodePresentationRequest(request));
    }

    /// An operation that must succeed; any other end ends the check.
    OperationId complete(PresentationOperation operation, const std::string& request) {
        return completed(attempt(operation, request), std::string(Presentation::toWireName(operation)), {});
    }

    OperationId complete(const Presentation::ActionRequest& request) {
        return completed(attempt(request), std::string(Presentation::toWireName(request.action)), request.elementId);
    }

    void reset() {
        complete(PresentationOperation::ResetPresentationState, Wire::encodePresentationRequest(OperationOptions{}));
    }

    /// Waits until the operation has ended, and ticks once more: its events are out then, and so is anything that wrongly
    /// follows them. Needs an open editor.
    [[nodiscard]] OperationRecord settle(OperationId operationId) {
        OperationRecord current;
        waitUntil("the end of an operation", [this, operationId, &current] {
            current = record(operationId);
            return isTerminal(current.status);
        });
        tick();
        return current;
    }

    /// Every operation identifier that an answer to this client named, in the order of the requests.
    [[nodiscard]] const std::vector<OperationId>& operationIds() const { return operationIds_; }

    // ---- Typed queries; each must be answered with a result ----

    /// May hold an error in place of the version.
    [[nodiscard]] Presentation::NegotiateResponse negotiate(const Presentation::VersionRange& offered) {
        constexpr PresentationOperation kOperation = PresentationOperation::NegotiatePresentationVersion;
        return decodedValue(
            Wire::decodeNegotiateResponse(call(kOperation, Wire::encodePresentationRequest(offered))),
            Presentation::toWireName(kOperation));
    }

    [[nodiscard]] Presentation::PresentationCapabilities capabilities() {
        constexpr PresentationOperation kOperation = PresentationOperation::GetPresentationCapabilities;
        return queryResult(Wire::decodeCapabilitiesResponse(call(kOperation, Wire::encodeEmptyRequest())),
                           Presentation::toWireName(kOperation));
    }

    [[nodiscard]] Presentation::LifecycleStatus lifecycle() {
        constexpr PresentationOperation kOperation = PresentationOperation::GetLifecycleStatus;
        return queryResult(Wire::decodeLifecycleResponse(call(kOperation, Wire::encodeEmptyRequest())),
                           Presentation::toWireName(kOperation));
    }

    [[nodiscard]] PresentationSchema schema() {
        constexpr PresentationOperation kOperation = PresentationOperation::GetPresentationSchema;
        return queryResult(Wire::decodeSchemaResponse(call(kOperation, Wire::encodeEmptyRequest())),
                           Presentation::toWireName(kOperation));
    }

    /// Of every element. Needs an open editor.
    [[nodiscard]] ReportedState state() {
        ReportedState reported;
        reported.document =
            call(PresentationOperation::GetPresentationState, Wire::encodePresentationRequest(StateQuery{}));
        reported.state = stateFrom(reported.document);
        return reported;
    }

    /// The state in an answer that was asked for elsewhere, such as inside an event's delivery.
    [[nodiscard]] PresentationState stateFrom(const std::string& document) {
        const std::string_view name = Presentation::toWireName(PresentationOperation::GetPresentationState);
        search(document, name, false);
        return queryResult(Wire::decodeStateResponse(document), name).state;
    }

    [[nodiscard]] OperationRecord record(OperationId operationId) {
        constexpr PresentationOperation kOperation = PresentationOperation::GetOperationStatus;
        return queryResult(
            Wire::decodeOperationStatusResponse(call(kOperation, Wire::encodeOperationIdRequest(operationId))),
            Presentation::toWireName(kOperation));
    }

    [[nodiscard]] Presentation::CancelResult cancel(OperationId operationId) {
        constexpr PresentationOperation kOperation = PresentationOperation::CancelOperation;
        return queryResult(Wire::decodeCancelResponse(call(kOperation, Wire::encodeOperationIdRequest(operationId))),
                           Presentation::toWireName(kOperation));
    }

    // ---- Events ----

    /// What the plugin sent since the last call, in order.
    [[nodiscard]] std::vector<ReceivedEvent> takeEvents() {
        std::vector<ReceivedEvent> events;
        for (std::string& document : recorder_->hook("takeEvents", hooks_->takeEvents)()) {
            events.push_back(receivedEvent(std::move(document)));
        }
        return events;
    }

    /// The event in a document that an observer has stored.
    [[nodiscard]] ReceivedEvent receivedEvent(std::string document) {
        search(document, "an event", false);
        PresentationEvent event = decodedValue(Wire::decodePresentationEvent(document), "an event");
        return {.document = std::move(document), .event = std::move(event)};
    }

    /// From now on no text may hold the tag of one of these views, and none that came before may have held it.
    void learnViewTags(const FrameWalk& walk) {
        bool isClean = true;
        for (const WalkedView& view : walk.views) {
            if (view.tag.has_value() && documents_.learnViewTag(*view.tag)) {
                isClean = false;
            }
        }
        recorder_->expect("bounds.forbidden_text", {}, isClean, "an earlier document holds the tag of a live view");
    }

private:
    [[nodiscard]] static bool queryDecodes(PresentationOperation operation, std::string_view document) {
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

    /// The parts that ActionResponse and StateChangeResponse share.
    template <class Response>
    void take(Answer& answer, const Response& response) {
        answer.operationId = response.operationId;
        answer.status = response.status;
        answer.error = response.error;
        if (answer.operationId != 0) {
            operationIds_.push_back(answer.operationId);
        }
    }

    [[nodiscard]] static OperationId completed(const OperationOutcome& outcome, const std::string& what,
                                               const std::string& elementId) {
        const std::string failure = outcome.failureText();
        if (!failure.empty()) {
            stopCheck({.check = {}, .elementId = elementId, .text = what + ": " + failure});
        }
        return outcome.answer.operationId;
    }

    void search(const std::string& document, std::string_view source, bool isSchema) {
        if (!searched_.insert(document).second) {
            return;  // the same text was searched before
        }
        const std::string hit = documents_.firstHit(document, isSchema);
        recorder_->expect("bounds.forbidden_text", {}, hit.empty(),
                          [&hit, source] { return std::format("{}: the document holds {}", source, hit); });
    }

    CheckRecorder* recorder_;
    const PresentationConformanceHooks* hooks_;
    DocumentSearch documents_;
    std::set<std::string> searched_;
    std::vector<OperationId> operationIds_;
};

// ==============================================================================
// The run
// ==============================================================================

/// What the first full sweep must leave as it is (FR-035). Each is empty when its hook is.
struct ValuesBeforeSweep {
    std::optional<std::vector<std::pair<std::uint32_t, double>>> parameterValues;
    std::optional<std::vector<std::uint8_t>> componentState;
    std::optional<std::size_t> hostEdits;
};

/// One run of the probe, shared by the checks of one group or of all groups. The constructor asks for the schema and the
/// capabilities. The destructor joins the threads, ends the notes and the processing, removes the event observer, closes
/// the editor and terminates the controller last, also after a finding. The threads go first, because the one that runs
/// process() must not do so while the notes end. The next run initialises the controller again.
class ProbeRun {
public:
    ProbeRun(const PresentationConformanceHooks& hooks, ConformanceReport& report)
        : hooks_(&hooks), report_(&report), recorder_(report), client_(recorder_, hooks) {
        ready_ = recorder_.runCheck("schema.valid", [this] {
            const std::string_view query = Presentation::toWireName(PresentationOperation::GetLifecycleStatus);
            if (client_.callRaw(query, Wire::encodeEmptyRequest()).result == Steinberg::kNotInitialized) {
                recorder_.hook("reinitializeController", hooks_->reinitializeController)();
            }
            capabilities_ = client_.capabilities();
            schema_ = client_.schema();
            report_->pluginId = schema_.pluginId;
        });
    }

    ~ProbeRun() {
        cleanUp([this] { joinThreads(); });
        cleanUp([this] { stopAudio(); });
        cleanUp([this] { stopObserving(); });
        cleanUp(hooks_->closeEditor);
        cleanUp(hooks_->terminateController);
    }

    ProbeRun(const ProbeRun&) = delete;
    ProbeRun& operator=(const ProbeRun&) = delete;
    ProbeRun(ProbeRun&&) = delete;
    ProbeRun& operator=(ProbeRun&&) = delete;

    [[nodiscard]] const PresentationConformanceHooks& hooks() const { return *hooks_; }
    [[nodiscard]] CheckRecorder& recorder() { return recorder_; }
    [[nodiscard]] ConformanceClient& client() { return client_; }
    [[nodiscard]] const PresentationSchema& schema() const { return schema_; }
    [[nodiscard]] const Presentation::PresentationCapabilities& capabilities() const { return capabilities_; }
    /// False when the plugin gave no schema or no capabilities; the finding is in the report.
    [[nodiscard]] bool isReady() const { return ready_; }
    [[nodiscard]] Offered offered() const {
        return {.schema = schema_, .capabilities = capabilities_, .hasComposite = hasComposite_};
    }

    // ---- Groups ----

    /// Runs the parts of one group, then asks which of its due checks made no comparison. Without a schema no part runs,
    /// and the due checks are reported as not run.
    template <class Parts>
    void runGroup(std::string_view group, const Parts& parts) {
        if (ready_) {
            recorder_.runCheck(firstCheckOf(group), [this, &parts] { parts(*this); });
        }
        report_->groups.emplace_back(group);
        reportChecksNotRun(*report_, offered(), group);
    }

    // ---- What the parts pass to each other ----

    /// The caller's walk over the live editor.
    [[nodiscard]] FrameWalk walk() {
        FrameWalk found = recorder_.hook("walkEditor", hooks_->walkEditor)();
        client_.learnViewTags(found);
        hasComposite_ = hasComposite_ ||
                        std::any_of(found.elements.begin(), found.elements.end(),
                                    [](const auto& element) { return element.shownAs == ShownAs::Composite; });
        return found;
    }

    /// nullptr: the caller said NoZoom, or gave nothing, which is a finding `hook.missing`. Both measure at 100 % alone.
    [[nodiscard]] const ZoomHooks* zoomHooks() {
        if (!recorder_.hasHook("zoom", !std::holds_alternative<std::monostate>(hooks_->zoom))) {
            return nullptr;
        }
        const auto* const zoom = std::get_if<ZoomHooks>(&hooks_->zoom);
        if (zoom != nullptr) {
            static_cast<void>(recorder_.hook("zoom.setZoom", zoom->setZoom));
            static_cast<void>(recorder_.hook("zoom.setContentScale", zoom->setContentScale));
        }
        return zoom;
    }

    /// True for the first call, which also keeps the values that the sweep must not change.
    [[nodiscard]] bool beginFullSweep() {
        if (std::exchange(sweepBegun_, true)) {
            return false;
        }
        const AudioHooks& audio = hooks_->audio;
        if (audio.parameterValues) {
            beforeSweep_.parameterValues = audio.parameterValues();
        }
        if (audio.componentState) {
            beforeSweep_.componentState = audio.componentState();
        }
        if (audio.hostEdits) {
            beforeSweep_.hostEdits = audio.hostEdits();
        }
        return true;
    }

    [[nodiscard]] const ValuesBeforeSweep& beforeSweep() const { return beforeSweep_; }

    /// An element whose `highlight` completed during a sweep.
    void noteHighlightWorked(const std::string& elementId) { workingHighlights_.insert(elementId); }
    [[nodiscard]] const std::set<std::string>& workingHighlights() const { return workingHighlights_; }

    void countUse(ElementType type) { ++report_->types[std::string(Presentation::toWireName(type))]; }
    void countUse(ActionType action) { ++report_->actions[std::string(Presentation::toWireName(action))]; }

    // ---- What the destructor undoes ----

    /// `body` never throws and touches no view, no recorder and no client. It ends by itself or when it is asked to stop.
    void startThread(std::function<void(const std::stop_token&)> body) {
        threads_.emplace_back([work = std::move(body)](const std::stop_token& stop) { work(stop); });
    }

    /// Asks every thread to stop and waits for its end.
    void joinThreads() {
        for (std::jthread& thread : threads_) {
            thread.request_stop();
        }
        threads_.clear();  // the destructor of a jthread joins
    }

    void startAudio() {
        static_cast<void>(recorder_.hook("audio.stopProcessing", hooks_->audio.stopProcessing));
        const std::function<void()>& startProcessing =
            recorder_.hook("audio.startProcessing", hooks_->audio.startProcessing);
        audioRuns_ = true;
        startProcessing();
    }

    /// Ends the notes and the processing. No thread may be in processBlock any more: joinThreads() first.
    void stopAudio() {
        if (std::exchange(audioRuns_, false)) {
            hooks_->audio.stopProcessing();
        }
    }

    /// `observer` runs inside the plugin's delivery of an event, so it never throws.
    void observeEvents(std::function<void(const std::string&)> observer) {
        const auto& observe = recorder_.hook("observeEvents", hooks_->observeEvents);
        observes_ = true;
        observe(std::move(observer));
    }

    void stopObserving() {
        if (std::exchange(observes_, false)) {
            hooks_->observeEvents({});
        }
    }

private:
    [[nodiscard]] static std::string_view firstCheckOf(std::string_view group) {
        for (const ConformanceCheck& check : kConformanceChecks) {
            if (check.group == group) {
                return check.name;
            }
        }
        return group;
    }

    /// One step of the destructor. A step that fails makes the case red and does not keep the next one from running.
    static void cleanUp(const std::function<void()>& step) noexcept {
        try {
            if (step) {
                step();
            }
        } catch (const std::exception& error) {
            std::fputs("presentation conformance: a clean-up step failed\n", stderr);
            noteCleanUpFailure(error.what());
        } catch (...) {
            // A failed Catch2 assertion of a hook: Catch2 has it already, so the case is red.
            std::fputs("presentation conformance: a hook failed during the clean-up\n", stderr);
        }
    }

    static void noteCleanUpFailure(const char* what) noexcept {
        try {
            FAIL_CHECK("a clean-up step of the probe failed: " << what);
        } catch (...) {
            std::fputs("presentation conformance: the failure could not be noted\n", stderr);
        }
    }

    const PresentationConformanceHooks* hooks_;
    ConformanceReport* report_;
    CheckRecorder recorder_;
    ConformanceClient client_;
    PresentationSchema schema_;
    Presentation::PresentationCapabilities capabilities_;
    ValuesBeforeSweep beforeSweep_;
    std::set<std::string> workingHighlights_;
    std::vector<std::jthread> threads_;
    bool ready_ = false;
    bool hasComposite_ = false;
    bool sweepBegun_ = false;
    bool audioRuns_ = false;
    bool observes_ = false;
};

}  // namespace detail

}  // namespace Krate::TestSupport
