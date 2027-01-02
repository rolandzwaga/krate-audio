// ==============================================================================
// Editor windows probe, part: the session, its instances and events; the actions and two instances
// ==============================================================================
// editor_windows_probe.h includes this file; a caller includes that one.
//
//   ProbeSession   one run: settings, preset folders and zoom store that are not the user's
//   ProbeInstance  one controller with its windows; it takes the events
//   ProbeWindow    one headless editor
//   ProbeEvent     what stateEvents(), deliveryEvents(), pageEvents() and zoomEvents() give
//   checkGroup     moves many parameters at once, and finds the one that makes a difference
//
// UI thread only. No event settles: the caller calls ProbeInstance::settle() before it compares.
// ==============================================================================

// It includes this file again, after its types: so no #pragma once here.
#include "editor_windows_probe.h"  // NOLINT(misc-header-include-cycle) on purpose, see above

#ifndef KRATE_EDITOR_WINDOWS_ACTIONS_H
#define KRATE_EDITOR_WINDOWS_ACTIONS_H

#include "editor_lifecycle_harness.h"
#include "editor_zoom_probe.h"
#include "scoped_settings_dir.h"
#include "temp_preset_dirs.h"

#include "platform/preset_paths.h"
#include "ui/krate_vst3_editor.h"

#include "base/source/updatehandler.h"
#include "pluginterfaces/base/smartpointer.h"
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/uidescription/uicontentprovider.h"
#include "vstgui/uidescription/uidescription.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace Krate::TestSupport::EditorWindowsProbeDetail {

// ------------------------------------------------------------------------------
// The session, its instances and windows
// ------------------------------------------------------------------------------

/// Keeps a run off the user's files and off the network: the settings and preset folders are temporary, the zoom store
/// is in memory, and the update state says "checked just now", so the update checker sends no request. One at a time.
/// It and the hooks outlive the instances.
class ProbeSession {
public:
    explicit ProbeSession(const EditorWindowsHooks& hooks) : hooks_(hooks) {
        REQUIRE_FALSE(hooks.pluginName.empty());
        REQUIRE(hooks.make);
        ensureVstguiInitialized();
        Steinberg::UpdateHandler::instance();  // a parameter takes no dependent before the handler exists

        const std::filesystem::path file = updateStateFile();
        REQUIRE(file.string().starts_with(settings_.root().string()));
        std::filesystem::create_directories(file.parent_path());
        const auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
        seed_ = R"({"last_check_epoch":)" + std::to_string(now) + "}";
        std::ofstream(file, std::ios::binary) << seed_;
        REQUIRE(seedUnchanged());
    }
    ~ProbeSession() { CHECK(seedUnchanged()); }
    ProbeSession(const ProbeSession&) = delete;
    ProbeSession& operator=(const ProbeSession&) = delete;
    ProbeSession(ProbeSession&&) = delete;
    ProbeSession& operator=(ProbeSession&&) = delete;

    [[nodiscard]] const EditorWindowsHooks& hooks() const { return hooks_; }
    [[nodiscard]] const TempPresetDirs& presetDirs() const { return presetDirs_; }

    [[nodiscard]] std::filesystem::path updateStateFile() const {
        return Krate::Plugins::Platform::getAppSettingsDirectory(hooks_.pluginName) / "update_state.json";
    }
    /// The update checker writes its state after a request that was answered, so this is false then.
    [[nodiscard]] bool seedUnchanged() const {
        std::ifstream file(updateStateFile(), std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(file), {}) == seed_;
    }

private:
    const EditorWindowsHooks& hooks_;
    ScopedSettingsDirRedirect settings_;
    TempPresetDirs presetDirs_;
    ScopedInMemoryEditorZoomStore zoom_;
    std::string seed_;
};

/// A headless editor, set up as a plugin's createView sets it up. It closes on destruction.
class ProbeWindow {
public:
    ProbeWindow(Steinberg::Vst::EditController& controller, const EditorWindowsHooks& hooks)
        : description_(hooks.uidescText.data(), static_cast<std::uint32_t>(hooks.uidescText.size())) {
        if (hooks.uidescText.empty()) {
            editor_ = new Krate::Plugins::KrateVST3Editor(&controller, hooks.templateName, hooks.uidescPath.c_str());
        } else {
            const auto description = VSTGUI::owned(new VSTGUI::UIDescription(&description_));
            editor_ = new Krate::Plugins::KrateVST3Editor(description, &controller, hooks.templateName);
        }
        editor_->enableZoom(hooks.pluginName);
        Steinberg::IPlugView* view = editor_;
        view->setFrame(&host_);
        REQUIRE(view->attached(nullptr, nativePlatformType()) == Steinberg::kResultTrue);
        REQUIRE(editor_->getFrame() != nullptr);
        REQUIRE(editor_->getFrame()->getNbViews() > 0);
    }
    ~ProbeWindow() {
        Steinberg::IPlugView* view = editor_;
        view->removed();  // -> willClose
        view->setFrame(nullptr);
        view->release();
    }
    ProbeWindow(const ProbeWindow&) = delete;
    ProbeWindow& operator=(const ProbeWindow&) = delete;
    ProbeWindow(ProbeWindow&&) = delete;
    ProbeWindow& operator=(ProbeWindow&&) = delete;

    [[nodiscard]] VSTGUI::CFrame& frame() const { return *editor_->getFrame(); }
    [[nodiscard]] Krate::Plugins::KrateVST3Editor& editor() const { return *editor_; }

private:
    VSTGUI::MemoryContentProvider description_;  // read as long as the editor lives
    StubPlugFrame host_;
    Krate::Plugins::KrateVST3Editor* editor_ = nullptr;
};

/// Delivers the queued parameter updates of every instance, as a host's idle timer does.
inline void flushUpdates() { Steinberg::UpdateHandler::instance()->triggerDeferedUpdates(); }

/// How the pages of a window follow their controls (editor_windows_pages.h).
enum class ProbeTree : std::uint8_t { Stepped, Attached };

/// A controller with its open windows. The destructor closes them and terminates the controller.
class ProbeInstance {
public:
    explicit ProbeInstance(const ProbeSession& session, ProbeTree tree = ProbeTree::Stepped)
        : session_(session), tree_(tree), controller_(session.hooks().make(session.presetDirs())) {
        REQUIRE(controller_);
    }
    ~ProbeInstance() {
        while (!windows_.empty())
            close(*windows_.back());
        terminate();
    }
    ProbeInstance(const ProbeInstance&) = delete;
    ProbeInstance& operator=(const ProbeInstance&) = delete;
    ProbeInstance(ProbeInstance&&) = delete;
    ProbeInstance& operator=(ProbeInstance&&) = delete;

    [[nodiscard]] Steinberg::Vst::EditController& controller() const { return *controller_; }
    /// In the order in which they opened.
    [[nodiscard]] const std::vector<std::unique_ptr<ProbeWindow>>& windows() const { return windows_; }

    /// Opens one more window and shows its pages. No tick has run when it returns.
    ProbeWindow& open() {
        ProbeWindow& window = *windows_.emplace_back(std::make_unique<ProbeWindow>(*controller_, session_.hooks()));
        if (tree_ == ProbeTree::Attached)
            attachTree(window.frame());
        flushUpdates();
        followPages();
        return window;
    }
    /// Closes and deletes `window`. What it left in the queue is delivered while the controller lives.
    void close(const ProbeWindow& window) {
        std::erase_if(windows_, [&window](const auto& open) { return open.get() == &window; });
        flushUpdates();
    }
    /// The host ends the instance; windows that are open stay open. A second call does nothing.
    void terminate() {
        if (std::exchange(terminated_, true))
            return;
        controller_->terminate();
        flushUpdates();
    }

    void setParameter(Steinberg::Vst::ParamID id, double normalized) {
        controller_->setParamNormalized(id, normalized);
    }
    /// Loads hooks.componentStates[which] as a host does.
    void loadState(std::size_t which) {
        std::vector<char> bytes = session_.hooks().componentStates.at(which);
        REQUIRE_FALSE(bytes.empty());
        Steinberg::MemoryStream stream(bytes.data(), static_cast<Steinberg::TSize>(bytes.size()));
        REQUIRE(controller_->setComponentState(&stream) == Steinberg::kResultOk);
    }
    /// Delivers the updates, shows the pages, ticks once and delivers what the tick queued.
    void settle() {
        flushUpdates();
        followPages();
        if (session_.hooks().tick)
            session_.hooks().tick(*controller_);
        flushUpdates();
    }

private:
    void followPages() {
        if (tree_ == ProbeTree::Attached)
            return;
        for (const auto& window : windows_)
            followControls(window->frame());
        flushUpdates();  // the controls of a page that was just built get their values through the queue
    }

    const ProbeSession& session_;
    ProbeTree tree_;
    Steinberg::IPtr<Steinberg::Vst::EditController> controller_;
    std::vector<std::unique_ptr<ProbeWindow>> windows_;
    bool terminated_ = false;
};

// ------------------------------------------------------------------------------
// Events
// ------------------------------------------------------------------------------

/// An event that is no parameter. `apply` gives it to the controller and to each window of an instance. The hooks that
/// it was made from outlive it.
struct ProbeEvent {
    std::string name;
    std::function<void(ProbeInstance&)> apply;
};

/// "state 1" and "state 2".
[[nodiscard]] inline std::vector<ProbeEvent> stateEvents() {
    return {{.name = "state 1", .apply = [](ProbeInstance& instance) { instance.loadState(0); }},
            {.name = "state 2", .apply = [](ProbeInstance& instance) { instance.loadState(1); }}};
}

/// One "delivery <name>" for each kind of processor data.
[[nodiscard]] inline std::vector<ProbeEvent> deliveryEvents(const EditorWindowsHooks& hooks) {
    std::vector<ProbeEvent> events;
    for (const EditorWindowsDelivery& delivery : hooks.deliveries) {
        events.push_back({.name = "delivery " + delivery.name,
                          .apply = [&delivery](ProbeInstance& instance) { delivery.send(instance.controller()); }});
    }
    return events;
}

/// One "page ..." for each page of each container in `window`, then for each page that the plugin shows by itself.
[[nodiscard]] inline std::vector<ProbeEvent> pageEvents(const ProbeWindow& window, const EditorWindowsHooks& hooks) {
    std::vector<ProbeEvent> events;
    for (const PageStep& step : buildAllPages(window.frame())) {
        events.push_back({.name = step.event, .apply = [parameters = step.parameters](ProbeInstance& instance) {
                              for (const PageParameter& parameter : parameters)
                                  instance.setParameter(parameter.id, parameter.value);
                          }});
    }
    for (const EditorWindowsAction& page : hooks.pages) {
        events.push_back({.name = "page " + page.name, .apply = [&page](ProbeInstance& instance) {
                              for (const auto& open : instance.windows())
                                  page.perform(instance.controller(), open->frame());
                          }});
    }
    return events;
}

/// "zoom 1", then "zoom 0", the step that every window starts with. No other event moves the zoom control, and it shows
/// session state, so it is not to be excluded.
[[nodiscard]] inline std::vector<ProbeEvent> zoomEvents() {
    std::vector<ProbeEvent> events;
    for (const int step : {1, 0}) {
        events.push_back({.name = "zoom " + std::to_string(step), .apply = [step](ProbeInstance& instance) {
                              for (const auto& open : instance.windows())
                                  open->editor().setZoomStep(step);
                          }});
    }
    return events;
}

/// A parameter with its value now and the one it is moved to.
struct ProbeParameter {
    Steinberg::Vst::ParamID id = 0;
    double first = 0.0;
    double moved = 0.0;
};

/// A list goes to its next entry, from the last one to the first; a toggle to its other value; a continuous parameter to
/// 0.85 from below 0.5, else to 0.15.
[[nodiscard]] inline double movedValue(Steinberg::int32 stepCount, double now) {
    if (stepCount <= 0)
        return now < 0.5 ? 0.85 : 0.15;
    const auto entry = std::min(stepCount, static_cast<Steinberg::int32>(now * (stepCount + 1)));
    return entry == stepCount ? 0.0 : static_cast<double>(entry + 1) / stepCount;
}

/// Every registered parameter, in groups to move at once. One of `pageParameters`, which rule a page, is a group alone.
[[nodiscard]] inline std::vector<std::vector<ProbeParameter>> parameterGroups(
    Steinberg::Vst::EditController& controller, const std::set<Steinberg::Vst::ParamID>& pageParameters) {
    constexpr std::size_t kGroupSize = 32;
    std::vector<std::vector<ProbeParameter>> groups;
    std::vector<ProbeParameter> group;
    for (Steinberg::int32 i = 0; i < controller.getParameterCount(); ++i) {
        Steinberg::Vst::ParameterInfo info{};
        REQUIRE(controller.getParameterInfo(i, info) == Steinberg::kResultOk);
        const double now = controller.getParamNormalized(info.id);
        const ProbeParameter parameter{.id = info.id, .first = now, .moved = movedValue(info.stepCount, now)};
        if (pageParameters.contains(info.id)) {
            groups.push_back({parameter});
            continue;
        }
        group.push_back(parameter);
        if (group.size() == kGroupSize)
            groups.push_back(std::exchange(group, {}));
    }
    if (!group.empty())
        groups.push_back(std::move(group));
    return groups;
}

struct GroupCheck {
    /// Moves the parameters in every instance, or puts them back to `first`; then settles.
    std::function<void(std::span<const ProbeParameter> group, bool moved)> move;
    std::function<bool()> differs;                         ///< something is wrong now that was not reported yet
    std::function<void(const std::string& event)> report;  ///< reports it
};

/// Moves the group and leaves it moved. When that makes a difference, it goes back and its halves move one after the
/// other, so that each report names one parameter, "param 12": the one whose move makes the difference, those before it
/// being moved.
inline void checkGroup(std::span<const ProbeParameter> group, const GroupCheck& check) {
    check.move(group, true);
    if (!check.differs())
        return;
    if (group.size() == 1) {
        check.report("param " + std::to_string(group.front().id));
        return;
    }
    check.move(group, false);
    const std::size_t half = group.size() / 2;
    checkGroup(group.first(half), check);
    checkGroup(group.subspan(half), check);
}

// ------------------------------------------------------------------------------
// The actions
// ------------------------------------------------------------------------------

/// Counts the gestures that reach the host.
struct GestureCountingHandler : CountingComponentHandler {
    int gestures = 0;
    Steinberg::tresult PLUGIN_API beginEdit(Steinberg::Vst::ParamID id) override {
        ++gestures;
        return CountingComponentHandler::beginEdit(id);
    }
};

/// Performs `action` in one of two open windows, on a new instance: an overlay that is open already, or a value that is
/// chosen already, would hide where the next press acts. The instance has "state 2" from before its windows open, so
/// that a reset has something to reset.
inline void runActionIn(const ProbeSession& session, const EditorWindowsAction& action, bool pressFirst,
                        FindingLog& log) {
    REQUIRE(action.perform);
    REQUIRE(action.effect);
    GestureCountingHandler host;  // outlives the instance
    ProbeInstance instance(session);
    instance.controller().setComponentHandler(&host);
    instance.loadState(1);
    const ProbeWindow& first = instance.open();
    const ProbeWindow& second = instance.open();
    instance.settle();
    VSTGUI::CFrame& pressed = pressFirst ? first.frame() : second.frame();
    VSTGUI::CFrame& other = pressFirst ? second.frame() : first.frame();

    const std::string pressedBefore = action.effect(pressed);
    const std::string otherBefore = action.effect(other);
    host.gestures = 0;
    action.perform(instance.controller(), pressed);
    instance.settle();
    const std::string pressedAfter = action.effect(pressed);
    const std::string otherAfter = action.effect(other);

    const bool pressedChanged = pressedAfter != pressedBefore;
    const bool otherChanged = otherAfter != otherBefore;
    std::vector<EditorWindowsFinding> findings;
    if (!pressedChanged || otherChanged != action.changesOtherWindow) {
        const bool nothingChanged = !pressedChanged && !otherChanged;
        findings.push_back(
            {.kind = nothingChanged ? "action_no_effect" : "action_wrong_window",
             .field = "effect",
             .expected = action.changesOtherWindow ? "both windows change" : "only the pressed window changes",
             .found = "pressed: " + pressedBefore + " -> " + pressedAfter + "; other: " + otherBefore + " -> " +
                      otherAfter});
    }
    if (host.gestures != action.hostEdits) {
        findings.push_back({.kind = "host_edits",
                            .field = "edits",
                            .expected = std::to_string(action.hostEdits),
                            .found = std::to_string(host.gestures)});
    }
    log.add({.phase = EditorWindowsPhase::Action,
             .window = pressFirst ? "first" : "second",
             .event = "action " + action.name},
            findings);
}

/// hooks.actions, each pressed in the first window with the second one open and the other way round. Not on an instance
/// of the comparisons, because a pick changes the value chosen last, which a window that opens later starts with.
inline void runActions(const ProbeSession& session, FindingLog& log) {
    for (const EditorWindowsAction& action : session.hooks().actions) {
        for (const bool pressFirst : {true, false})
            runActionIn(session, action, pressFirst, log);
    }
}

// ------------------------------------------------------------------------------
// Two instances
// ------------------------------------------------------------------------------

/// The instances of runTwoInstances(), one window each, and the comparison of the window of instance 2: with itself
/// before the events on instance 1, or with a reference that gets the events of instance 2.
class TwoInstancesRun {
public:
    TwoInstancesRun(const ProbeSession& session, FindingLog& log)
        : hooks_(session.hooks()), log_(log), first_(std::make_unique<ProbeInstance>(session)), second_(session),
          reference_(session) {
        const ProbeWindow& window = first_->open();
        second_.open();
        reference_.open();
        for (const PageStep& step : buildAllPages(window.frame())) {
            for (const PageParameter& parameter : step.parameters)
                pageParameters_.insert(parameter.id);
        }
        pages_ = pageEvents(window, hooks_);
        settle();
    }

    void runEventsOnFirst() {
        onFirst_ = true;
        acting_ = {first_.get()};
        rememberSecond();
        runEvents();
        onFirst_ = false;
    }
    void runEventsOnSecond() {
        acting_ = {&second_, &reference_};
        runEvents();
    }
    void closeFirst() {
        first_->close(*first_->windows().front());
        settle();
        check("close");
    }
    /// Terminates instance 1 and deletes it, so that AddressSanitizer sees a pointer that it left behind.
    void terminateFirst() {
        first_.reset();
        settle();
        check("terminate");
    }

private:
    /// Every event on the pages that a new window shows; then each page, with the parameters and the deliveries on it.
    void runEvents() {
        std::vector<ProbeParameter> all;
        std::vector<ProbeParameter> onPage;  // without those that would leave the page
        const auto groups = parameterGroups(acting_.front()->controller(), pageParameters_);
        for (const auto& group : groups) {
            for (const ProbeParameter& parameter : group) {
                all.push_back(parameter);
                if (!pageParameters_.contains(parameter.id))
                    onPage.push_back(parameter);
            }
        }
        const std::vector<ProbeEvent> deliveries = deliveryEvents(hooks_);

        for (const auto& group : groups)
            moveGroup(group);
        applyAll(stateEvents());
        applyAll(deliveries);
        applyAll(zoomEvents());
        restore(all);

        for (const ProbeEvent& page : pages_) {
            apply(page);
            if (onFirst_)
                showInOthers(page);
            moveGroup(onPage);
            applyAll(deliveries);
            restore(onPage);
        }
        restore(all);
        if (onFirst_) {  // back from the last page
            setParameters(second_, all, false);
            setParameters(reference_, all, false);
            settle();
        }
    }

    void applyAll(const std::vector<ProbeEvent>& events) {
        for (const ProbeEvent& event : events)
            apply(event);
    }
    void apply(const ProbeEvent& event) {
        for (ProbeInstance* instance : acting_)
            event.apply(*instance);
        settle();
        check(event.name);
    }
    void moveGroup(std::span<const ProbeParameter> group) {
        if (group.empty())
            return;
        std::vector<EditorWindowsFinding> leaks;
        const GroupCheck groupCheck{.move =
                                        [this](std::span<const ProbeParameter> parameters, bool moved) {
                                            setAndSettle(parameters, moved);
                                        },
                                    .differs =
                                        [this, &leaks] {
                                            leaks = findLeaks();
                                            return log_.anyNew(place_, leaks);
                                        },
                                    .report =
                                        [this, &leaks](const std::string& event) {
                                            place_.event = event;
                                            log_.add(place_, leaks);
                                        }};
        checkGroup(group, groupCheck);
    }
    /// Puts the parameters back to their first values. A finding names the event before.
    void restore(std::span<const ProbeParameter> parameters) {
        setAndSettle(parameters, false);
        place_.restored = true;
        log_.add(place_, findLeaks());
        place_.restored = false;
    }
    /// Shows in instance 2 the page that instance 1 shows, so that a leak into a view of that page is seen.
    void showInOthers(const ProbeEvent& page) {
        page.apply(second_);
        page.apply(reference_);
        settle();
        rememberSecond();
    }

    void setAndSettle(std::span<const ProbeParameter> parameters, bool moved) {
        for (ProbeInstance* instance : acting_)
            setParameters(*instance, parameters, moved);
        settle();
    }
    static void setParameters(ProbeInstance& instance, std::span<const ProbeParameter> parameters, bool moved) {
        for (const ProbeParameter& parameter : parameters)
            instance.setParameter(parameter.id, moved ? parameter.moved : parameter.first);
    }
    /// Every instance with a window, so that instance 2 and the reference have had the same number of ticks.
    void settle() {
        if (first_ != nullptr && !first_->windows().empty())
            first_->settle();
        second_.settle();
        reference_.settle();
    }

    [[nodiscard]] static VSTGUI::CFrame& frameOf(const ProbeInstance& instance) {
        return instance.windows().front()->frame();
    }
    void rememberSecond() { takeSnapshot(frameOf(second_), hooks_, expected_); }
    [[nodiscard]] std::vector<EditorWindowsFinding> findLeaks() {
        if (!onFirst_)
            takeSnapshot(frameOf(reference_), hooks_, expected_);
        takeSnapshot(frameOf(second_), hooks_, found_);
        std::vector<EditorWindowsFinding> leaks = compareSnapshots(expected_, found_);
        for (EditorWindowsFinding& leak : leaks)
            leak.kind = "instance_leak";
        return leaks;
    }
    void check(const std::string& event) {
        place_.event = event;
        log_.add(place_, findLeaks());
    }

    const EditorWindowsHooks& hooks_;
    FindingLog& log_;
    std::unique_ptr<ProbeInstance> first_;  // null after terminateFirst()
    ProbeInstance second_;
    ProbeInstance reference_;
    std::set<Steinberg::Vst::ParamID> pageParameters_;
    std::vector<ProbeEvent> pages_;
    std::vector<ProbeInstance*> acting_;  // the events go to them
    bool onFirst_ = false;                // expected_ is instance 2 before the events, else the reference now
    FindingPlace place_{.phase = EditorWindowsPhase::TwoInstances, .window = "second"};
    WindowSnapshot expected_;
    WindowSnapshot found_;
};

/// Two instances with one window each: every event on instance 1 leaves instance 2 as it was. Then instance 1 loses its
/// window, and later terminates, and each time instance 2 follows its own events like a reference.
inline void runTwoInstances(const ProbeSession& session, FindingLog& log) {
    TwoInstancesRun run(session, log);
    run.runEventsOnFirst();
    run.closeFirst();
    run.runEventsOnSecond();
    run.terminateFirst();
    run.runEventsOnSecond();
}

/// Opens `popup` in one of two new instances, then in the other one: at the end both are open.
inline void runPopupIn(const ProbeSession& session, const EditorWindowsPopup& popup, bool openInFirst,
                       FindingLog& log) {
    REQUIRE(popup.open);
    REQUIRE(popup.isOpen);
    ProbeInstance first(session, ProbeTree::Attached);
    ProbeInstance second(session, ProbeTree::Attached);
    first.open();
    second.open();
    first.settle();
    second.settle();
    ProbeInstance& before = openInFirst ? first : second;
    ProbeInstance& after = openInFirst ? second : first;

    const auto openPopup = [&popup](ProbeInstance& instance) {
        popup.open(instance.controller(), instance.windows().front()->frame());
        instance.settle();
    };
    const auto isPopupOpen = [&popup](const ProbeInstance& instance) {
        return popup.isOpen(instance.windows().front()->frame());
    };
    const auto reportClosed = [&](const ProbeInstance& instance, const char* kind) {
        log.add({.phase = EditorWindowsPhase::TwoInstances,
                 .window = &instance == &first ? "first" : "second",
                 .event = "popup " + popup.name},
                {{.kind = kind, .field = "open", .expected = "yes", .found = "no"}});
    };

    openPopup(before);
    const bool opened = isPopupOpen(before);
    if (!opened)
        reportClosed(before, "action_no_effect");
    openPopup(after);
    if (!isPopupOpen(after))
        reportClosed(after, "action_no_effect");
    if (opened && !isPopupOpen(before))
        reportClosed(before, "instance_leak");
}

/// hooks.popups in two instances with ProbeTree::Attached: a popup that is open stays open when the other instance
/// opens its own. New instances each time, because the popups of the step before would still be open.
inline void runPopups(const ProbeSession& session, FindingLog& log) {
    for (const EditorWindowsPopup& popup : session.hooks().popups) {
        for (const bool openInFirst : {true, false})
            runPopupIn(session, popup, openInFirst, log);
    }
}

} // namespace Krate::TestSupport::EditorWindowsProbeDetail

#endif
