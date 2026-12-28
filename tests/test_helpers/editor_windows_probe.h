#pragma once

// ==============================================================================
// Editor windows probe: every editor window shows the whole state and acts on its own (specs/krate-demo-phase27)
// ==============================================================================
// A host may show two editor windows of one plugin instance, and two instances of one plugin. The probe opens the real
// editor headless and compares each window with a reference: another controller that got the same events and only ever
// had one window. A plugin gives EditorWindowsHooks and calls three functions from its tests:
//
//   checkEditorWindows       two windows of one instance: both open, one closed, opened again; then the actions
//   checkEditorWindowsShort  the same with one state, one delivery, one tick and the first page, for the slow runs
//   checkTwoInstances        two instances: nothing of the one reaches the other
//
// They return what they found, so that shared_tests can check that a planted defect gives its own findings. A plugin's
// test prints text() and wants an empty list. REQUIRE is for the setup only (a controller, an editor or a state that
// cannot be made).
//
// Kinds of finding, with the event and the window they carry:
//
//   differs, view_missing, view_extra   the window is not like its reference
//
//   Seen in the reference, so order None, phase BothOpen and window "reference":
//   not_described, page_not_built       event: the first one with a comparison that shows it
//   excluded_view_moved                 event: the one that moved it
//   view_never_moved, exclusion_unused  known only at the end: no event
//
//   About an action, so order None, phase Action, event "action <name>", no path, window: where it was pressed
//   action_wrong_window, action_no_effect  field effect
//   host_edits                             field edits
//
//   About two instances, so order None, phase TwoInstances; window first is instance 1, second is instance 2
//   instance_leak     window: the one that should have stayed as it was. For a popup: event "popup <name>", field open
//   action_no_effect  a popup that does not open at all, with the same event and field
//
// Events: "open", "param <id>", "state <1 or 2>", "delivery <name>", "page <name>", "zoom <step>", "action <name>",
// "popup <name>", "close", "terminate". With restored=yes it is the last event before the parameters went back. A late
// window gets every delivery before one tick, so its event names them all: "delivery <name>, <name>".
//
// The window "late" is the one that opens after another one has closed, in late-open and in reopened.
//
// The parts are editor_windows_{describe,snapshot,pages,actions}.h. A caller includes this file and nothing else. The
// names and signatures are frozen by T070.
// ==============================================================================

#include "temp_preset_dirs.h"

#include "pluginterfaces/base/smartpointer.h"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/cview.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <typeinfo>
#include <unordered_set>
#include <utility>
#include <vector>

namespace Krate::TestSupport {

// A caller names only the members it needs. Each has an initializer, because Clang warns about one that a designated
// initializer leaves out.

/// One step of processor data.
struct EditorWindowsDelivery {
    std::string name{};
    std::function<void(Steinberg::Vst::EditController&)> send{};
};

/// Something a user does in one window.
struct EditorWindowsAction {
    std::string name{};
    std::function<void(Steinberg::Vst::EditController&, VSTGUI::CFrame& window)> perform{};
    std::function<std::string(VSTGUI::CFrame& window)> effect{};  ///< what it changes, as text
    bool changesOtherWindow = false;                              ///< a parameter or common data
    int hostEdits = 0;                                            ///< how many beginEdit it must send
};

/// A popup, overlay or browser that opens without a platform window.
struct EditorWindowsPopup {
    std::string name{};
    std::function<void(Steinberg::Vst::EditController&, VSTGUI::CFrame& window)> open{};  ///< shows its page first
    std::function<bool(VSTGUI::CFrame& window)> isOpen{};
};

/// A view that no event moves, because it shows only a logo, a version or a fixed face.
struct EditorWindowsExclusion {
    std::string path{};  ///< as viewPath() writes it
    std::string showsOnly{};
};

struct EditorWindowsHooks {
    std::string pluginName{};  ///< the folder of its settings, as in its UpdateCheckerConfig
    const char* templateName = "editor";
    std::string uidescPath{};
    std::string uidescText{};  ///< the description itself; used instead of uidescPath when it is not empty
    /// Makes an initialized controller whose preset folders are these. The probe terminates it.
    std::function<Steinberg::IPtr<Steinberg::Vst::EditController>(const TempPresetDirs&)> make{};
    std::array<std::vector<char>, 2> componentStates{};  ///< two that differ
    std::vector<EditorWindowsDelivery> deliveries{};
    std::function<void(Steinberg::Vst::EditController&)> tick{};  ///< empty: no tick
    std::function<std::optional<std::string>(VSTGUI::CView&)> describe{};
    std::function<bool(VSTGUI::CView&)> showsProcessorData{};
    std::vector<EditorWindowsAction> pages{};  ///< pages that a plugin shows by itself
    std::vector<EditorWindowsAction> actions{};
    std::vector<EditorWindowsPopup> popups{};
    std::vector<std::string> namedViews{};  ///< paths of the untagged views that have to move too
    std::vector<EditorWindowsExclusion> exclusions{};
};

enum class EditorWindowsOrder : std::uint8_t { None, FirstCloses, SecondCloses };
enum class EditorWindowsPhase : std::uint8_t { BothOpen, AfterClose, LateOpen, Reopened, Action, TwoInstances };

struct EditorWindowsFinding {
    std::string kind{};
    EditorWindowsOrder order = EditorWindowsOrder::None;
    EditorWindowsPhase phase = EditorWindowsPhase::BothOpen;
    std::string window{};  ///< first, second, late or reference
    std::string event{};
    bool restored = false;  ///< seen after the parameters went back to their first values
    std::string path{};
    /// One word: class, rectangle, visible, alpha, mouse-enabled, value, minimum, maximum, text, menu, tooltip,
    /// describe; effect, edits, open. Empty for a finding about a whole view.
    std::string field{};
    std::string expected{};
    std::string found{};
};

struct EditorWindowsReport {
    std::vector<EditorWindowsFinding> findings{};
    std::vector<std::string> checked{};   ///< the paths of the views that had to move
    std::vector<std::string> excluded{};  ///< "<path>: shows only <what>"

    /// One line per finding, then one per checked and per excluded view; never cut. red-run.mjs reads the lines:
    ///   finding kind=differs order=first-closes phase=after-close window=second event="param 1030" restored=no
    ///   path="0:CViewContainer/12:ArcKnob#410" field=visible expected="yes" found="no"      (all on one line)
    ///   checked "<path>"
    ///   excluded "<path>: shows only <what>"
    /// In quotes, a quote and a backslash have a backslash before them, and a line break is \n (a return is \r). A word
    /// without quotes that would be empty is "-".
    [[nodiscard]] std::string text() const;
};

/// Two windows of one instance. `only` runs one order, for a plugin whose case is split because it is too slow. The
/// actions run with the order None.
[[nodiscard]] EditorWindowsReport checkEditorWindows(const EditorWindowsHooks& hooks,
                                                     std::optional<EditorWindowsOrder> only = {});
[[nodiscard]] EditorWindowsReport checkEditorWindowsShort(const EditorWindowsHooks& hooks);
[[nodiscard]] EditorWindowsReport checkTwoInstances(const EditorWindowsHooks& hooks);

namespace EditorWindowsProbeDetail {

/// dynamic_cast, which remembers the classes that are no View. A snapshot asks every view for some forty classes, and
/// each cast that fails compares the names of all bases: that was half of the time of a run. UI thread only.
template <typename View>
[[nodiscard]] const View* viewAs(const VSTGUI::CView& view) {
    static std::unordered_set<const std::type_info*> others;
    const std::type_info* const type = &typeid(view);
    if (others.contains(type))
        return nullptr;
    const auto* const result = dynamic_cast<const View*>(&view);
    if (result == nullptr)
        others.insert(type);
    return result;
}
template <typename View>
[[nodiscard]] View* viewAs(VSTGUI::CView& view) {
    return const_cast<View*>(viewAs<View>(std::as_const(view)));
}

/// Where and when a comparison was made: what compareSnapshots() cannot know of its findings.
struct FindingPlace {
    EditorWindowsOrder order = EditorWindowsOrder::None;
    EditorWindowsPhase phase = EditorWindowsPhase::BothOpen;
    std::string window{};
    std::string event{};
    bool restored = false;
};

/// Keeps each finding once, at the first comparison that shows it: per kind, order, phase, window, path, field and
/// `restored`; without a path also per event. Once a view is missing or extra in a window, nothing more is said about
/// it and what is below it in that order and phase.
class FindingLog {
public:
    /// Whether add() would keep it.
    [[nodiscard]] bool isNew(const FindingPlace& place, const EditorWindowsFinding& finding) const {
        return !isInLostView(place, finding.path) && !keys_.contains(keyOf(place, finding));
    }
    [[nodiscard]] bool anyNew(const FindingPlace& place, const std::vector<EditorWindowsFinding>& findings) const {
        return std::any_of(findings.begin(), findings.end(),
                           [&](const EditorWindowsFinding& finding) { return isNew(place, finding); });
    }

    /// Keeps the new ones among `findings`, each with this place.
    void add(const FindingPlace& place, const std::vector<EditorWindowsFinding>& findings) {
        for (const EditorWindowsFinding& finding : findings) {
            if (!isNew(place, finding))
                continue;
            keys_.insert(keyOf(place, finding));
            if (finding.kind == "view_missing" || finding.kind == "view_extra")
                lostViews_.insert(windowOf(place) + finding.path);
            EditorWindowsFinding& kept = report.findings.emplace_back(finding);
            kept.order = place.order;
            kept.phase = place.phase;
            kept.window = place.window;
            kept.event = place.event;
            kept.restored = place.restored;
        }
    }

    EditorWindowsReport report;

private:
    [[nodiscard]] static std::string windowOf(const FindingPlace& place) {
        return std::to_string(static_cast<int>(place.order)) + '|' + std::to_string(static_cast<int>(place.phase)) +
               '|' + place.window + '|';
    }
    [[nodiscard]] static std::string keyOf(const FindingPlace& place, const EditorWindowsFinding& finding) {
        return windowOf(place) + (place.restored ? "restored|" : "|") + finding.kind + '|' + finding.field + '|' +
               (finding.path.empty() ? place.event : finding.path);
    }
    /// The view of `path`, or one above it, is known as missing or extra.
    [[nodiscard]] bool isInLostView(const FindingPlace& place, const std::string& path) const {
        if (lostViews_.empty() || path.empty())
            return false;
        const std::string window = windowOf(place);
        for (std::size_t end = path.find('/'); end != std::string::npos; end = path.find('/', end + 1)) {
            if (lostViews_.contains(window + path.substr(0, end)))
                return true;
        }
        return lostViews_.contains(window + path);
    }

    std::set<std::string> keys_;
    std::set<std::string> lostViews_;
};

} // namespace EditorWindowsProbeDetail
} // namespace Krate::TestSupport

// The parts need the types above, and the functions below need the parts. Each part includes this file first, so that a
// file may include any of them alone.
#include "editor_windows_describe.h"
#include "editor_windows_snapshot.h"
#include "editor_windows_pages.h"
#include "editor_windows_actions.h"

namespace Krate::TestSupport {

namespace EditorWindowsProbeDetail {

[[nodiscard]] inline const char* nameOf(EditorWindowsOrder order) {
    switch (order) {
        case EditorWindowsOrder::None: return "none";
        case EditorWindowsOrder::FirstCloses: return "first-closes";
        case EditorWindowsOrder::SecondCloses: return "second-closes";
    }
    return "-";
}

[[nodiscard]] inline const char* nameOf(EditorWindowsPhase phase) {
    switch (phase) {
        case EditorWindowsPhase::BothOpen: return "both-open";
        case EditorWindowsPhase::AfterClose: return "after-close";
        case EditorWindowsPhase::LateOpen: return "late-open";
        case EditorWindowsPhase::Reopened: return "reopened";
        case EditorWindowsPhase::Action: return "action";
        case EditorWindowsPhase::TwoInstances: return "two-instances";
    }
    return "-";
}

[[nodiscard]] inline std::string inQuotes(std::string_view text) {
    std::string out = "\"";
    for (const char c : text) {
        if (c == '\n') {
            out += "\\n";
        } else if (c == '\r') {
            out += "\\r";
        } else {
            if (c == '"' || c == '\\')
                out += '\\';
            out += c;
        }
    }
    return out + '"';
}

[[nodiscard]] inline std::string wordOf(const std::string& word) { return word.empty() ? "-" : word; }

} // namespace EditorWindowsProbeDetail

inline std::string EditorWindowsReport::text() const {
    using namespace EditorWindowsProbeDetail;
    std::string out;
    for (const EditorWindowsFinding& finding : findings) {
        out += "finding kind=" + wordOf(finding.kind) + " order=" + nameOf(finding.order) +
               " phase=" + nameOf(finding.phase) + " window=" + wordOf(finding.window) +
               " event=" + inQuotes(finding.event) + " restored=" + (finding.restored ? "yes" : "no") +
               " path=" + inQuotes(finding.path) + " field=" + wordOf(finding.field) +
               " expected=" + inQuotes(finding.expected) + " found=" + inQuotes(finding.found) + '\n';
    }
    for (const std::string& path : checked)
        out += "checked " + inQuotes(path) + '\n';
    for (const std::string& entry : excluded)
        out += "excluded " + inQuotes(entry) + '\n';
    return out;
}

namespace EditorWindowsProbeDetail {

/// What the runs of case 1 have in common.
struct CasePlan {
    bool isShort = false;           ///< one state, one delivery, one tick, the first page
    std::vector<ProbeEvent> pages;  ///< empty in the short case
    std::set<Steinberg::Vst::ParamID> pageParameters;
};

/// The plan of the full case. Finding the pages builds them, so this has an editor of its own.
[[nodiscard]] inline CasePlan makeCasePlan(const ProbeSession& session) {
    ProbeInstance instance(session);
    const ProbeWindow& window = instance.open();
    CasePlan plan;
    plan.pages = pageEvents(window, session.hooks());
    for (const PageStep& step : buildAllPages(window.frame())) {
        for (const PageParameter& parameter : step.parameters)
            plan.pageParameters.insert(parameter.id);
    }
    return plan;
}

/// Follows each view of the reference through all runs, so that no view passes that never showed anything new.
class ReferenceViews {
public:
    explicit ReferenceViews(const EditorWindowsHooks& hooks) : hooks_(hooks) {
        for (const EditorWindowsExclusion& exclusion : hooks.exclusions)
            exclusionKeys_.push_back(viewKey(exclusion.path));
    }

    /// not_described, page_not_built and excluded_view_moved, as long as they hold; the log keeps each once. A view
    /// has moved when it is not as in the last comparison without a moved value, or as it was first seen.
    [[nodiscard]] std::vector<EditorWindowsFinding> look(const WindowSnapshot& now, VSTGUI::CFrame& frame,
                                                         bool valuesMoved) {
        if (!isKnownTree(now)) {
            learnTree(now);
            emptyPages_ = findEmptyPages(frame);
        }
        std::vector<EditorWindowsFinding> findings = findUndescribedViews(now);
        findings.insert(findings.end(), emptyPages_.begin(), emptyPages_.end());
        for (std::size_t i = 0; i < now.views.size(); ++i) {
            if (watchedOf_[i] == kNoRecord)
                continue;
            WatchedView& view = watched_[watchedOf_[i]];
            const ViewRecord& record = now.views[i];
            if (view.exclusion != nullptr) {
                if (showsOther(view.before, record))
                    findings.push_back({.kind = "excluded_view_moved", .path = view.path});
            } else if (!view.moved) {
                if (valuesMoved)
                    view.moved = showsOther(view.before, record);
                else
                    view.before = record;
            }
        }
        return findings;
    }

    /// After the last run: view_never_moved, exclusion_unused and both lists of the report.
    void finish(FindingLog& log) const {
        std::vector<EditorWindowsFinding> findings;
        std::set<const EditorWindowsExclusion*> used;
        for (const WatchedView& view : watched_) {
            if (view.exclusion != nullptr) {
                used.insert(view.exclusion);
                log.report.excluded.push_back(view.path + ": shows only " + view.exclusion->showsOnly);
                continue;
            }
            log.report.checked.push_back(view.path);
            if (!view.moved)
                findings.push_back({.kind = "view_never_moved", .path = view.path});
        }
        for (const std::string& path : hooks_.namedViews) {  // one that was never there did not move either
            if (!indexOf_.contains(viewKey(path)))
                findings.push_back({.kind = "view_never_moved", .path = path});
        }
        for (const EditorWindowsExclusion& exclusion : hooks_.exclusions) {
            if (!used.contains(&exclusion))
                findings.push_back({.kind = "exclusion_unused", .path = exclusion.path});
        }
        log.add({.window = "reference"}, findings);
    }

private:
    struct WatchedView {
        std::string path;
        const EditorWindowsExclusion* exclusion = nullptr;
        ViewRecord before;
        bool moved = false;
    };
    /// What the keys of the views depend on, and whether they are watched.
    struct TreeNode {
        std::size_t parent = kNoRecord;
        std::int32_t index = 0;
        std::int32_t page = -1;
        bool mustMove = false;
        std::string className;
    };

    /// The rectangle does not count: the layout around a view moves it too.
    [[nodiscard]] static bool showsOther(const ViewRecord& a, const ViewRecord& b) {
        const auto differ = [](double x, double y) { return std::abs(x - y) > 1e-9; };
        return a.visible != b.visible || a.mouseEnabled != b.mouseEnabled || differ(a.alpha, b.alpha) ||
               differ(a.value, b.value) || differ(a.minimum, b.minimum) || differ(a.maximum, b.maximum) ||
               a.text != b.text || a.menu != b.menu || a.tooltip != b.tooltip || a.description != b.description;
    }

    [[nodiscard]] bool isKnownTree(const WindowSnapshot& now) const {
        return std::equal(tree_.begin(), tree_.end(), now.views.begin(), now.views.end(),
                          [](const TreeNode& node, const ViewRecord& record) {
                              return node.parent == record.parent && node.index == record.index &&
                                     node.page == record.page && node.mustMove == record.mustMove &&
                                     node.className == record.className;
                          });
    }

    /// Paths are built here only, and a tree changes seldom.
    void learnTree(const WindowSnapshot& now) {
        tree_.clear();
        watchedOf_.assign(now.views.size(), kNoRecord);
        std::vector<std::string> above(now.views.size());  // what the keys of the views below each one start with
        for (std::size_t i = 0; i < now.views.size(); ++i) {
            const ViewRecord& record = now.views[i];
            tree_.push_back({.parent = record.parent,
                             .index = record.index,
                             .page = record.page,
                             .mustMove = record.mustMove,
                             .className = record.className});
            const std::string start = record.parent != kNoRecord ? above[record.parent] : std::string();
            const std::string key = start + SnapshotDetail::pathSegment(record.index, record.className, -1, -1);
            above[i] = start + SnapshotDetail::pathSegment(record.index, record.className, record.page, -1) + '/';
            const EditorWindowsExclusion* const exclusion = exclusionOf(key);
            if (!record.mustMove && exclusion == nullptr)
                continue;
            const auto [known, isNew] = indexOf_.try_emplace(key, watched_.size());
            if (isNew)
                watched_.push_back({.path = viewPath(now, i), .exclusion = exclusion, .before = record});
            watchedOf_[i] = known->second;
        }
    }

    [[nodiscard]] const EditorWindowsExclusion* exclusionOf(const std::string& key) const {
        const auto found = std::find(exclusionKeys_.begin(), exclusionKeys_.end(), key);
        if (found == exclusionKeys_.end())
            return nullptr;
        return &hooks_.exclusions[static_cast<std::size_t>(found - exclusionKeys_.begin())];
    }

    const EditorWindowsHooks& hooks_;
    std::vector<std::string> exclusionKeys_;
    std::vector<WatchedView> watched_;             // in the order in which they were first seen
    std::map<std::string, std::size_t> indexOf_;   // viewKey() -> watched_
    std::vector<TreeNode> tree_;                   // of the last snapshot
    std::vector<std::size_t> watchedOf_;           // for each of its views: watched_, or kNoRecord
    std::vector<EditorWindowsFinding> emptyPages_;  // in it
};

/// Case 1 in one order. Three controllers get the same events: `tested_` has two windows, `reference_` has one for the
/// whole time, and `reopened_` has one that closes and opens again whenever a late window opens in `tested_`.
class TwoWindowsRun {
public:
    TwoWindowsRun(const ProbeSession& session, const CasePlan& plan, EditorWindowsOrder order, ReferenceViews& views,
                  FindingLog& log)
        : hooks_(session.hooks()), plan_(plan), order_(order), views_(views), log_(log),
          deliveries_(deliveryEvents(hooks_)), tested_(session), reference_(session), reopened_(session) {
        if (plan_.isShort && deliveries_.size() > 1)
            deliveries_.erase(deliveries_.begin() + 1, deliveries_.end());
    }

    void run() {
        followers_ = {&tested_, &reference_, &reopened_};
        tested_.open();
        tested_.open();
        names_ = {"first", "second"};
        reference_.open();
        reopened_.open();
        firstValues_ = parametersNow();
        checkStill("open");
        runEvents(0);

        if (order_ != EditorWindowsOrder::None) {
            phase_ = EditorWindowsPhase::AfterClose;
            closeTested(order_ == EditorWindowsOrder::FirstCloses ? 0 : 1);
            checkStill("close");
            runEvents(1);
        }

        // At the first values, a late window that shows the defaults instead of the present state would look right.
        followers_ = {&tested_, &reopened_};
        if (!plan_.isShort)
            move(parametersNow(), true);

        if (order_ != EditorWindowsOrder::None) {
            phase_ = EditorWindowsPhase::LateOpen;
            openLate();
            // The first open has reset the processor data of the reference, and the late one here has not.
            checkLate(CompareViews::WithoutProcessorData, "open");
            deliverToLate();
        }

        phase_ = EditorWindowsPhase::Reopened;
        while (!tested_.windows().empty())
            closeTested(0);
        openLate();
        checkLate(CompareViews::All, "open");  // both had their first open now
        deliverToLate();
    }

private:
    enum class Values : std::uint8_t { Still, Moved, Restored };

    /// The findings of one window at one comparison. The event is not known yet.
    struct Seen {
        FindingPlace place;
        std::vector<EditorWindowsFinding> findings;
    };

    // --------------------------------------------------------------------------
    // Comparisons
    // --------------------------------------------------------------------------

    [[nodiscard]] Seen compareWindow(const ProbeWindow& window, const std::string& name, CompareViews which,
                                     Values values) {
        takeSnapshot(window.frame(), hooks_, found_);
        return {.place = {.order = order_,
                          .phase = phase_,
                          .window = name,
                          .event = {},
                          .restored = values == Values::Restored},
                .findings = compareSnapshots(expected_, found_, which)};
    }

    /// Every open window with the first reference, and the reference itself.
    [[nodiscard]] std::vector<Seen> compare(Values values) {
        std::vector<Seen> seen;
        VSTGUI::CFrame& frame = reference_.windows().front()->frame();
        takeSnapshot(frame, hooks_, expected_);
        seen.push_back(
            {.place = {.window = "reference"}, .findings = views_.look(expected_, frame, values == Values::Moved)});
        for (std::size_t i = 0; i < names_.size(); ++i)
            seen.push_back(compareWindow(*tested_.windows()[i], names_[i], CompareViews::All, values));
        return seen;
    }

    [[nodiscard]] bool anyNew(const std::vector<Seen>& seen) const {
        return std::any_of(seen.begin(), seen.end(),
                           [this](const Seen& window) { return log_.anyNew(window.place, window.findings); });
    }

    void report(std::vector<Seen> seen, const std::string& event) {
        for (Seen& window : seen) {
            window.place.event = event;
            log_.add(window.place, window.findings);
        }
    }

    /// Nothing has moved: at once, and after a tick, so that no event is blamed for what the first tick does.
    void checkStill(const std::string& event) {
        report(compare(Values::Still), event);
        if (plan_.isShort)
            return;
        settle();
        report(compare(Values::Still), event);
    }

    /// The window that opened last, with the window of the second reference.
    void checkLate(CompareViews which, const std::string& event) {
        takeSnapshot(reopened_.windows().front()->frame(), hooks_, expected_);
        report({compareWindow(*tested_.windows().back(), names_.back(), which, Values::Moved)}, event);
    }

    // --------------------------------------------------------------------------
    // Events
    // --------------------------------------------------------------------------

    void settle() {
        for (ProbeInstance* instance : followers_)
            instance->settle();
    }

    void step(const ProbeEvent& event) {
        for (ProbeInstance* instance : followers_)
            event.apply(*instance);
        settle();
        report(compare(Values::Moved), event.name);
    }

    void runEvents(std::size_t shortState) {
        if (plan_.isShort) {
            runShortEvents(shortState);
            return;
        }
        for (const auto& group : parameterGroups(reopened_.controller(), plan_.pageParameters))
            checkParameters(group);
        const std::vector<ProbeEvent> states = stateEvents();
        for (const ProbeEvent& state : states)
            step(state);
        for (const ProbeEvent& delivery : deliveries_)
            step(delivery);

        // The same on every page, the parameters as one event. The state comes last, because it may leave the page.
        for (const ProbeEvent& page : plan_.pages) {
            step(page);
            std::vector<ProbeParameter> onPage = parametersNow();
            std::erase_if(onPage, [this](const ProbeParameter& parameter) {
                return plan_.pageParameters.contains(parameter.id);
            });
            checkParameters(onPage);
            for (const ProbeEvent& delivery : deliveries_)
                step(delivery);
            step(states.front());
        }

        std::string last;
        for (const ProbeEvent& zoom : zoomEvents()) {
            step(zoom);
            last = zoom.name;
        }
        move(firstValues_, false);
        report(compare(Values::Restored), last);
    }

    /// Another state after the close, or a view that froze there would not show it.
    void runShortEvents(std::size_t which) {
        const std::vector<ProbeEvent> states = stateEvents();
        const ProbeEvent& state = states.at(which);
        for (ProbeInstance* instance : followers_) {
            state.apply(*instance);
            for (const ProbeEvent& delivery : deliveries_)
                delivery.apply(*instance);
        }
        settle();
        report(compare(Values::Moved), deliveries_.empty() ? state.name : deliveries_.front().name);
    }

    /// Every registered parameter, with its value now as `first`.
    [[nodiscard]] std::vector<ProbeParameter> parametersNow() const {
        std::vector<ProbeParameter> all;
        for (const auto& group : parameterGroups(reopened_.controller(), {}))
            all.insert(all.end(), group.begin(), group.end());
        return all;
    }

    void move(std::span<const ProbeParameter> parameters, bool moved) {
        for (ProbeInstance* instance : followers_) {
            for (const ProbeParameter& parameter : parameters)
                instance->setParameter(parameter.id, moved ? parameter.moved : parameter.first);
        }
        settle();
    }

    void checkParameters(std::span<const ProbeParameter> group) {
        if (group.empty())
            return;
        std::vector<Seen> now;
        std::vector<Seen> together;
        checkGroup(group, {.move = [this](std::span<const ProbeParameter> part, bool moved) { move(part, moved); },
                           .differs =
                               [&] {
                                   now = compare(Values::Moved);
                                   const bool isNew = anyNew(now);
                                   if (isNew && together.empty())
                                       together = now;
                                   return isNew;
                               },
                           .report = [&](const std::string& event) { report(now, event); }});
        // What only the whole group showed, and none of its parts, is not lost.
        report(std::move(together), "param " + std::to_string(group.back().id));
    }

    // --------------------------------------------------------------------------
    // Windows
    // --------------------------------------------------------------------------

    void closeTested(std::size_t which) {
        tested_.close(*tested_.windows()[which]);
        names_.erase(names_.begin() + static_cast<std::ptrdiff_t>(which));
    }

    /// One more window here, and the window of the second reference anew. No tick runs.
    void openLate() {
        tested_.open();
        names_.emplace_back("late");
        reopened_.close(*reopened_.windows().front());
        reopened_.open();
    }

    /// All deliveries, then one tick: the reference has lost what came before its open, so one alone would not do.
    void deliverToLate() {
        std::string event;
        for (std::size_t i = 0; i < deliveries_.size(); ++i) {
            for (ProbeInstance* instance : followers_)
                deliveries_[i].apply(*instance);
            event += i == 0 ? deliveries_[i].name : ", " + hooks_.deliveries[i].name;
        }
        settle();
        checkLate(CompareViews::All, event.empty() ? "open" : event);
    }

    const EditorWindowsHooks& hooks_;
    const CasePlan& plan_;
    EditorWindowsOrder order_;
    ReferenceViews& views_;
    FindingLog& log_;
    std::vector<ProbeEvent> deliveries_;

    ProbeInstance tested_;
    ProbeInstance reference_;
    ProbeInstance reopened_;
    std::vector<ProbeInstance*> followers_;  // who gets the events now
    std::vector<std::string> names_;         // of the windows of tested_
    std::vector<ProbeParameter> firstValues_;
    EditorWindowsPhase phase_ = EditorWindowsPhase::BothOpen;

    WindowSnapshot expected_;  // both are reused
    WindowSnapshot found_;
};

} // namespace EditorWindowsProbeDetail

inline EditorWindowsReport checkEditorWindows(const EditorWindowsHooks& hooks,
                                              std::optional<EditorWindowsOrder> only) {
    using namespace EditorWindowsProbeDetail;
    const ProbeSession session(hooks);
    const CasePlan plan = makeCasePlan(session);
    ReferenceViews views(hooks);
    FindingLog log;
    for (const EditorWindowsOrder order :
         {EditorWindowsOrder::None, EditorWindowsOrder::FirstCloses, EditorWindowsOrder::SecondCloses}) {
        if (!only || *only == order)
            TwoWindowsRun(session, plan, order, views, log).run();
    }
    if (!only || *only == EditorWindowsOrder::None)
        runActions(session, log);
    views.finish(log);
    return log.report;
}

/// Too few events for view_never_moved and exclusion_unused: those are for the full case.
inline EditorWindowsReport checkEditorWindowsShort(const EditorWindowsHooks& hooks) {
    using namespace EditorWindowsProbeDetail;
    const ProbeSession session(hooks);
    const CasePlan plan{.isShort = true, .pages = {}, .pageParameters = {}};
    ReferenceViews views(hooks);
    FindingLog log;
    for (const EditorWindowsOrder order : {EditorWindowsOrder::FirstCloses, EditorWindowsOrder::SecondCloses})
        TwoWindowsRun(session, plan, order, views, log).run();
    return log.report;
}

inline EditorWindowsReport checkTwoInstances(const EditorWindowsHooks& hooks) {
    using namespace EditorWindowsProbeDetail;
    const ProbeSession session(hooks);
    FindingLog log;
    runTwoInstances(session, log);
    runPopups(session, log);
    return log.report;
}

} // namespace Krate::TestSupport
