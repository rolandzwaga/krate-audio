// ==============================================================================
// The editor-windows probe on a made-up controller (specs/krate-demo-phase27: FR-040 to FR-045, FR-048, SC-003)
// ==============================================================================

#include "editor_windows_probe_controller.h"

// Each part can be the first one that a file includes.
#include <editor_windows_actions.h>
#include <editor_windows_describe.h>
#include <editor_windows_pages.h>
#include <editor_windows_probe.h>
#include <editor_windows_snapshot.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using namespace Krate::TestSupport;
using namespace Krate::TestSupport::EditorWindowsProbeDetail;
using namespace Krate::TestSupport::EditorWindowsProbeTest;
using Steinberg::Vst::ParamID;

// ------------------------------------------------------------------------------
// The session
// ------------------------------------------------------------------------------

TEST_CASE("Shared_EditorWindowsProbe_Session", "[editor-windows]") {
    const EditorWindowsHooks hooks = madeUpHooks();
    std::filesystem::path settingsFile;
    {
        const ProbeSession session(hooks);
        settingsFile = session.updateStateFile();
        {
            ProbeInstance instance(session);
            const auto& controller = dynamic_cast<MadeUpController&>(instance.controller());
            const ProbeWindow& first = instance.open();
            const ProbeWindow& second = instance.open();
            CHECK(&first.frame() != &second.frame());
            CHECK(first.editor().zoomEnabled());
            CHECK(controller.openWindows() == 2);

            // Each open asked for a check, and the seed held it back. A request would run on a thread of its own.
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            CHECK(controller.updateRequests() == 0);

            instance.settle();
            instance.close(first);
            CHECK(controller.openWindows() == 1);
            REQUIRE(instance.windows().size() == 1);
            CHECK(instance.windows().front().get() == &second);
            instance.close(second);
            CHECK(controller.openWindows() == 0);
            CHECK(instance.windows().empty());
        }
        CHECK(session.seedUnchanged());

        // What a request would leave behind is seen.
        std::string seed;
        std::getline(std::ifstream(settingsFile), seed);
        std::ofstream(settingsFile) << "{}";
        CHECK_FALSE(session.seedUnchanged());
        std::ofstream(settingsFile, std::ios::binary) << seed;
    }
    CHECK_FALSE(std::filesystem::exists(settingsFile));
}

TEST_CASE("Shared_EditorWindowsProbe_TerminateWithAWindowOpen", "[editor-windows]") {
    const EditorWindowsHooks hooks = madeUpHooks();
    const ProbeSession session(hooks);
    ProbeInstance instance(session);
    const auto& controller = dynamic_cast<MadeUpController&>(instance.controller());
    instance.open();
    instance.terminate();
    CHECK(controller.openWindows() == 0);
    CHECK(instance.windows().size() == 1);  // the host closes it later, here with the instance
}

// ------------------------------------------------------------------------------
// The report
// ------------------------------------------------------------------------------

// red-run.test.mjs parses the same first line.
TEST_CASE("Shared_EditorWindowsProbe_ReportFormat", "[editor-windows]") {
    EditorWindowsReport report;
    report.findings.push_back({.kind = "differs",
                               .order = EditorWindowsOrder::SecondCloses,
                               .phase = EditorWindowsPhase::AfterClose,
                               .window = "first",
                               .event = "state 2",
                               .restored = true,
                               .path = "0:CViewContainer/12:ArcKnob#410",
                               .field = "text",
                               .expected = "a \"quoted\" name",
                               .found = "back\\slash\nsecond line"});
    report.findings.push_back({.kind = "view_never_moved", .window = "reference", .path = "0:CView"});
    report.checked = {"0:CViewContainer/12:ArcKnob#410"};
    report.excluded = {"0:CView: shows only the logo"};
    const std::string expected =
        R"(finding kind=differs order=second-closes phase=after-close window=first event="state 2" restored=yes )"
        R"(path="0:CViewContainer/12:ArcKnob#410" field=text expected="a \"quoted\" name" )"
        R"(found="back\\slash\nsecond line")"
        "\n"
        R"(finding kind=view_never_moved order=none phase=both-open window=reference event="" restored=no )"
        R"(path="0:CView" field=- expected="" found="")"
        "\n"
        R"(checked "0:CViewContainer/12:ArcKnob#410")"
        "\n"
        R"(excluded "0:CView: shows only the logo")"
        "\n";
    CHECK(report.text() == expected);
}

TEST_CASE("Shared_EditorWindowsProbe_FindingLog", "[editor-windows]") {
    const FindingPlace place{.order = EditorWindowsOrder::FirstCloses,
                             .phase = EditorWindowsPhase::AfterClose,
                             .window = "second",
                             .event = "param 11"};
    FindingPlace later = place;
    later.event = "param 22";
    FindingPlace restored = later;
    restored.restored = true;
    FindingPlace otherWindow = later;
    otherWindow.window = "first";
    const EditorWindowsFinding label{.kind = "differs", .path = "0:A/1:B", .field = "text"};
    FindingLog log;

    SECTION("a finding is kept once, with the place that showed it first") {
        CHECK(log.anyNew(place, {label}));
        log.add(place, {label});
        CHECK_FALSE(log.anyNew(later, {label}));
        log.add(later, {label});
        REQUIRE(log.report.findings.size() == 1);
        const EditorWindowsFinding& kept = log.report.findings.front();
        CHECK(kept.order == EditorWindowsOrder::FirstCloses);
        CHECK(kept.phase == EditorWindowsPhase::AfterClose);
        CHECK(kept.window == "second");
        CHECK(kept.event == "param 11");

        CHECK(log.isNew(restored, label));
        CHECK(log.isNew(otherWindow, label));
        CHECK(log.isNew(later, {.kind = "differs", .path = "0:A/1:B", .field = "visible"}));
    }
    SECTION("without a path, the event tells two findings apart") {
        const EditorWindowsFinding action{.kind = "action_wrong_window", .field = "effect"};
        log.add(place, {action});
        CHECK_FALSE(log.isNew(place, action));
        CHECK(log.isNew(later, action));
    }
    SECTION("nothing more is said about a missing view and what is below it") {
        log.add(place, {{.kind = "view_missing", .path = "0:A"}});
        CHECK_FALSE(log.isNew(later, label));
        CHECK_FALSE(log.isNew(restored, {.kind = "view_missing", .path = "0:A"}));
        CHECK(log.isNew(otherWindow, label));
        CHECK(log.isNew(later, {.kind = "differs", .path = "0:AB/1:B", .field = "text"}));
    }
}

TEST_CASE("Shared_EditorWindowsProbe_ViewKey", "[editor-windows]") {
    CHECK(viewKey("0:CViewContainer/12:ArcKnob#410") == "0:CViewContainer/12:ArcKnob");
    CHECK(viewKey("1:UIViewSwitchContainer[2]/0:Tab#-5/3:Knob#7") == "1:UIViewSwitchContainer[2]/0:Tab/3:Knob");
}

// A path in a hook or an exclusion is written once for all systems, so each compiler's spelling has to give one name.
// The second spelling is that of GCC and Clang, after __cxa_demangle.
TEST_CASE("Shared_EditorWindowsProbe_ClassNames", "[editor-windows]") {
    struct Spelling {
        std::string msvc;
        std::string demangled;
        std::string name;
        bool fromVstgui;
    };
    const std::vector<Spelling> spellings = {
        {"class VSTGUI::CViewContainer", "VSTGUI::CViewContainer", "CViewContainer", true},
        {"class Krate::Plugins::ArcKnob", "Krate::Plugins::ArcKnob", "ArcKnob", false},
        {"struct Krate::Plugins::ArcKnob", "Krate::Plugins::ArcKnob", "ArcKnob", false},
        {"class PlainView", "PlainView", "PlainView", false},
        {"class `anonymous namespace'::FixedOptionMenu", "(anonymous namespace)::FixedOptionMenu",
         "FixedOptionMenu", false},
        {"class `class VSTGUI::CView * __cdecl make(class VSTGUI::CRect const & __ptr64)'::`2'::LocalView",
         "make(VSTGUI::CRect const&)::LocalView", "LocalView", false},
        {"class Krate::Bound<class VSTGUI::CSlider,struct Krate::Pair<int,float> >",
         "Krate::Bound<VSTGUI::CSlider, Krate::Pair<int, float> >", "Bound", false},
        {"class Krate::Bound<class VSTGUI::CSlider>::Handle", "Krate::Bound<VSTGUI::CSlider>::Handle", "Handle", false},
    };
    for (const Spelling& spelling : spellings) {
        for (const std::string& typeName : {spelling.msvc, spelling.demangled}) {
            INFO(typeName);
            const SnapshotDetail::ViewClass viewClass = SnapshotDetail::classFromTypeName(typeName);
            CHECK(viewClass.name == spelling.name);
            CHECK(viewClass.fromVstgui == spelling.fromVstgui);
        }
    }

    // What this compiler writes.
    const auto level = VSTGUI::owned(new LevelView(VSTGUI::CRect(0, 0, 10, 10)));
    CHECK(SnapshotDetail::classOf(*level).name == "LevelView");
    CHECK_FALSE(SnapshotDetail::classOf(*level).fromVstgui);
    const auto container = VSTGUI::owned(new VSTGUI::CViewContainer(VSTGUI::CRect(0, 0, 10, 10)));
    CHECK(SnapshotDetail::classOf(*container).name == "CViewContainer");
    CHECK(SnapshotDetail::classOf(*container).fromVstgui);
}

// Some rate knobs get the tag of another parameter from their Sync button.
TEST_CASE("Shared_EditorWindowsProbe_RetaggedControl", "[editor-windows]") {
    const std::string before = "0:CViewContainer/7:CCheckBox#33";
    const std::string after = "0:CViewContainer/7:CCheckBox#11";
    const EditorWindowsHooks hooks = madeUpHooks();
    const ProbeSession session(hooks);
    ProbeInstance instance(session);
    VSTGUI::CFrame& frame = instance.open().frame();
    std::vector<VSTGUI::CCheckBox*> boxes;
    frame.getChildViewsOfType<VSTGUI::CCheckBox>(boxes, true);
    REQUIRE(boxes.size() == 1);
    REQUIRE(viewPath(frame, *boxes.front()) == before);

    ReferenceViews views(hooks);
    const WindowSnapshot first = takeSnapshot(frame, hooks);
    CHECK(views.look(first, frame, false).empty());
    boxes.front()->setTag(static_cast<std::int32_t>(kLevelId));
    REQUIRE(viewPath(frame, *boxes.front()) == after);
    instance.setParameter(kLevelId, 0.85);
    instance.settle();
    const WindowSnapshot second = takeSnapshot(frame, hooks);
    CHECK(views.look(second, frame, true).empty());

    // It is the same view: not missing or extra, watched once under its first path, and it has moved.
    const std::vector<EditorWindowsFinding> findings = compareSnapshots(first, second);
    CHECK(std::all_of(findings.begin(), findings.end(),
                      [](const EditorWindowsFinding& finding) { return finding.kind == "differs"; }));
    CHECK(std::any_of(findings.begin(), findings.end(), [&](const EditorWindowsFinding& finding) {
        return finding.path == before && finding.field == "value";
    }));
    FindingLog log;
    views.finish(log);
    const std::vector<std::string>& checked = log.report.checked;
    CHECK(std::count(checked.begin(), checked.end(), before) == 1);
    CHECK(std::count(checked.begin(), checked.end(), after) == 0);
    CHECK(std::none_of(log.report.findings.begin(), log.report.findings.end(),
                       [&](const EditorWindowsFinding& finding) { return finding.path == before; }));
}

// ------------------------------------------------------------------------------
// The events
// ------------------------------------------------------------------------------

TEST_CASE("Shared_EditorWindowsProbe_Parameters", "[editor-windows]") {
    using Catch::Approx;
    CHECK(movedValue(0, 0.49) == Approx(0.85));
    CHECK(movedValue(0, 0.5) == Approx(0.15));
    CHECK(movedValue(1, 0.0) == Approx(1.0));
    CHECK(movedValue(1, 1.0) == Approx(0.0).margin(1e-12));
    CHECK(movedValue(4, 0.25) == Approx(0.5));
    CHECK(movedValue(4, 1.0) == Approx(0.0).margin(1e-12));

    // Every parameter is in one group, and one that rules a page is alone.
    Steinberg::Vst::EditController controller;
    REQUIRE(controller.initialize(nullptr) == Steinberg::kResultOk);
    MadeUpController madeUp;
    REQUIRE(madeUp.initialize(nullptr) == Steinberg::kResultOk);
    CHECK(parameterGroups(controller, {}).empty());
    const auto together = parameterGroups(madeUp, {});
    REQUIRE(together.size() == 1);
    REQUIRE(together.front().size() == 3);
    CHECK(together.front()[1].id == kModeId);
    CHECK(together.front()[1].moved == Approx(1.0));
    const auto apart = parameterGroups(madeUp, {kModeId});
    REQUIRE(apart.size() == 2);
    CHECK(apart[0].size() == 1);
    CHECK(apart[0].front().id == kModeId);
    CHECK(apart[1].size() == 2);
    CHECK(madeUp.terminate() == Steinberg::kResultOk);
    CHECK(controller.terminate() == Steinberg::kResultOk);
}

TEST_CASE("Shared_EditorWindowsProbe_CheckGroupNamesTheParameter", "[editor-windows]") {
    std::vector<ProbeParameter> group;
    for (ParamID id = 1; id <= 7; ++id)
        group.push_back({.id = id, .first = 0.0, .moved = 1.0});

    std::set<ParamID> moved;
    std::vector<std::set<ParamID>> wrongTogether;  // it differs while all of one of these are moved
    std::set<std::size_t> reported;
    std::vector<std::string> events;
    const auto unreported = [&] {
        std::set<std::size_t> now;
        for (std::size_t i = 0; i < wrongTogether.size(); ++i) {
            const bool all = std::includes(moved.begin(), moved.end(), wrongTogether[i].begin(), wrongTogether[i].end());
            if (all && !reported.contains(i))
                now.insert(i);
        }
        return now;
    };
    const GroupCheck check{.move =
                               [&](std::span<const ProbeParameter> parameters, bool forward) {
                                   for (const ProbeParameter& parameter : parameters) {
                                       if (forward)
                                           moved.insert(parameter.id);
                                       else
                                           moved.erase(parameter.id);
                                   }
                               },
                           .differs = [&] { return !unreported().empty(); },
                           .report =
                               [&](const std::string& event) {
                                   events.push_back(event);
                                   reported.merge(unreported());
                               }};

    std::vector<std::string> expected;
    SECTION("no difference") {}
    SECTION("one parameter") {
        wrongTogether = {{5}};
        expected = {"param 5"};
    }
    SECTION("two parameters, each on its own") {
        wrongTogether = {{7}, {2}};
        expected = {"param 2", "param 7"};
    }
    SECTION("two parameters, only together: the second one makes the difference") {
        wrongTogether = {{4, 5}};
        expected = {"param 5"};
    }
    checkGroup(group, check);
    CHECK(events == expected);
    CHECK(moved.size() == group.size());
}

TEST_CASE("Shared_EditorWindowsProbe_Events", "[editor-windows]") {
    std::vector<std::string> sent;
    EditorWindowsHooks hooks = madeUpHooks();
    hooks.deliveries = {{.name = "meter", .send = [&sent](Steinberg::Vst::EditController&) { sent.emplace_back("meter"); }}};
    hooks.pages = {{.name = "two",
                    .perform = [&sent](Steinberg::Vst::EditController&, VSTGUI::CFrame&) { sent.emplace_back("two"); }}};
    hooks.tick = [&sent](Steinberg::Vst::EditController&) { sent.emplace_back("tick"); };

    const ProbeSession session(hooks);
    ProbeInstance instance(session);
    const ProbeWindow& first = instance.open();
    instance.open();
    CHECK(sent.empty());  // no tick at open

    std::vector<ProbeEvent> events = deliveryEvents(hooks);
    for (ProbeEvent& page : pageEvents(first, hooks))
        events.push_back(std::move(page));
    REQUIRE(events.size() == 4);
    CHECK(events[0].name == "delivery meter");
    CHECK(events[1].name == "page 0:CViewContainer/8:UIViewSwitchContainer 0");
    CHECK(events[2].name == "page 0:CViewContainer/8:UIViewSwitchContainer 1");
    CHECK(events[3].name == "page two");
    for (const ProbeEvent& event : events)
        event.apply(instance);
    instance.settle();
    CHECK(sent == std::vector<std::string>{"meter", "two", "two", "tick"});  // a page in each window

    const std::vector<ProbeEvent> zoom = zoomEvents();
    REQUIRE(zoom.size() == 2);
    CHECK(zoom[0].name == "zoom 1");
    zoom[0].apply(instance);
    for (const auto& window : instance.windows())
        CHECK(window->editor().zoomStep() == 1);
    zoom[1].apply(instance);
    for (const auto& window : instance.windows())
        CHECK(window->editor().zoomStep() == 0);

    CHECK(stateEvents().front().name == "state 1");
    CHECK(stateEvents().back().name == "state 2");
}

// ------------------------------------------------------------------------------
// The planted defects
// ------------------------------------------------------------------------------
// Each case compares every finding. The later phases follow from the controller: a late window opens beside the staying
// one, and in the phase `reopened` one window opens alone, which no defect harms. "zoom 0" is the last event before the
// comparison at the first values.

constexpr std::string_view kLevelPath = "0:CViewContainer/0:LevelView";
constexpr std::string_view kGroupPath = "0:CViewContainer/1:CViewContainer";
constexpr std::string_view kMeterPath = "0:CViewContainer/2:MeterView";
constexpr std::string_view kPagesPath = "0:CViewContainer/8:UIViewSwitchContainer";
constexpr std::string_view kOverlayPath = "1:CViewContainer";
constexpr std::string_view kNoPath{};

using Lines = std::vector<std::string>;

/// "<kind> <order> <phase> <window> [<event>] <path>", and " restored" where the parameters had gone back.
std::string line(std::string_view what, std::string_view path, bool restored = false) {
    return std::string(what) + ' ' + std::string(path) + (restored ? " restored" : "");
}

/// Exactly `expected`, in any order.
void checkFindings(const EditorWindowsReport& report, Lines expected) {
    INFO(report.text());
    Lines found;
    for (const EditorWindowsFinding& finding : report.findings) {
        found.push_back(line(finding.kind + ' ' + nameOf(finding.order) + ' ' + nameOf(finding.phase) + ' ' +
                                 finding.window + " [" + finding.event + ']',
                             finding.path, finding.restored));
    }
    std::sort(found.begin(), found.end());
    std::sort(expected.begin(), expected.end());
    CHECK(found == expected);
}

TEST_CASE("Shared_EditorWindowsProbe_FindsPlantedDefects", "[editor-windows]") {
    SECTION("no defect") {
        const EditorWindowsHooks hooks = madeUpHooks();
        const EditorWindowsReport report = checkEditorWindows(hooks);
        checkFindings(report, {});
        CHECK(report.checked ==
              Lines{"0:CViewContainer/0:LevelView", "0:CViewContainer/1:CViewContainer", "0:CViewContainer/2:MeterView",
                    "0:CViewContainer/7:CCheckBox#33",
                    "0:CViewContainer/8:UIViewSwitchContainer[1]/0:CViewContainer/0:CParamDisplay#11"});
        CHECK(report.excluded.empty());
        checkFindings(checkEditorWindowsShort(hooks), {});
        checkFindings(checkTwoInstances(hooks), {});
    }
    SECTION("1: a single view pointer") {
        checkFindings(checkEditorWindows(madeUpHooks(PlantedDefect::SingleViewPointer)),
                      {line("differs none both-open first [param 11]", kLevelPath),
                       line("differs first-closes both-open first [param 11]", kLevelPath),
                       line("differs second-closes both-open first [param 11]", kLevelPath),
                       line("differs second-closes after-close first [param 11]", kLevelPath)});
    }
    SECTION("2: a watcher replaced by the second window") {
        const EditorWindowsReport report = checkEditorWindows(madeUpHooks(PlantedDefect::WatcherReplaced));
        checkFindings(report, {line("differs none both-open first [param 22]", kGroupPath),
                               line("differs first-closes both-open first [param 22]", kGroupPath),
                               line("differs second-closes both-open first [param 22]", kGroupPath),
                               line("differs second-closes after-close first [param 22]", kGroupPath)});
        for (const EditorWindowsFinding& finding : report.findings) {
            CHECK(finding.field == "visible");
            CHECK(finding.expected == "yes");
            CHECK(finding.found == "no");
        }
    }
    SECTION("3: a timer stopped by any close") {
        // A late window is the second one, so its open does not start the timer again.
        checkFindings(checkEditorWindows(madeUpHooks(PlantedDefect::TimerStoppedByAnyClose)),
                      {line("differs first-closes after-close second [delivery meter]", kMeterPath),
                       line("differs first-closes after-close second [zoom 0]", kMeterPath, true),
                       line("differs first-closes late-open late [delivery meter]", kMeterPath),
                       line("differs second-closes after-close first [delivery meter]", kMeterPath),
                       line("differs second-closes after-close first [zoom 0]", kMeterPath, true),
                       line("differs second-closes late-open late [delivery meter]", kMeterPath)});
    }
    SECTION("4: data given to the window that asks first") {
        checkFindings(checkEditorWindows(madeUpHooks(PlantedDefect::DataToOneWindow)),
                      {line("differs none both-open second [delivery meter]", kMeterPath),
                       line("differs none both-open second [zoom 0]", kMeterPath, true),
                       line("differs first-closes both-open second [delivery meter]", kMeterPath),
                       line("differs first-closes both-open second [zoom 0]", kMeterPath, true),
                       line("differs first-closes late-open late [delivery meter]", kMeterPath),
                       line("differs second-closes both-open second [delivery meter]", kMeterPath),
                       line("differs second-closes both-open second [zoom 0]", kMeterPath, true),
                       line("differs second-closes late-open late [delivery meter]", kMeterPath)});
    }
    SECTION("5: an overlay made only when none exists") {
        // The overlay goes with the first window, so the late window gets one in that order only.
        checkFindings(checkEditorWindows(madeUpHooks(PlantedDefect::OverlayMadeOnce)),
                      {line("view_missing none both-open second [open]", kOverlayPath),
                       line("view_missing first-closes both-open second [open]", kOverlayPath),
                       line("view_missing first-closes after-close second [close]", kOverlayPath),
                       line("view_missing second-closes both-open second [open]", kOverlayPath),
                       line("view_missing second-closes late-open late [open]", kOverlayPath),
                       line("action_wrong_window none action second [action expand]", kNoPath)});
    }
    SECTION("6: a click acts on the newest window") {
        checkFindings(checkEditorWindows(madeUpHooks(PlantedDefect::ClickOnNewestWindow)),
                      {line("action_wrong_window none action first [action select]", kNoPath)});
    }
    SECTION("7: a static value shared by two instances") {
        const EditorWindowsHooks hooks = madeUpHooks(PlantedDefect::StaticLevel);
        checkFindings(checkTwoInstances(hooks),
                      {line("instance_leak none two-instances second [param 11]", kLevelPath)});
        checkFindings(checkEditorWindows(hooks), {});
    }
    SECTION("7: a static open picker shared by two instances") {
        const EditorWindowsHooks hooks = madeUpHooks(PlantedDefect::StaticPicker);
        checkFindings(checkTwoInstances(hooks),
                      {line("instance_leak none two-instances first [popup picker]", kNoPath),
                       line("instance_leak none two-instances second [popup picker]", kNoPath)});
        checkFindings(checkEditorWindows(hooks), {});
    }
    SECTION("8: a view that never moves") {
        checkFindings(checkEditorWindows(madeUpHooks(PlantedDefect::ViewNeverMoves)),
                      {line("view_never_moved none both-open reference []", kLevelPath)});
    }
    SECTION("9: a view of the second window that keeps its opening value") {
        checkFindings(checkEditorWindows(madeUpHooks(PlantedDefect::SecondWindowKeepsOpening)),
                      {line("differs none both-open second [param 11]", kLevelPath),
                       line("differs first-closes both-open second [param 11]", kLevelPath),
                       line("differs second-closes both-open second [param 11]", kLevelPath)});
    }
    SECTION("10: a page container that stays empty") {
        checkFindings(checkEditorWindows(madeUpHooks(PlantedDefect::EmptyPageContainer)),
                      {line("page_not_built none both-open reference [open]", kPagesPath)});
    }
}

TEST_CASE("Shared_EditorWindowsProbe_Exclusions", "[editor-windows]") {
    const std::vector<EditorWindowsExclusion> levelExcluded = {
        {.path = std::string(kLevelPath), .showsOnly = "a fixed scale"}};
    const Lines excludedLevel = {"0:CViewContainer/0:LevelView: shows only a fixed scale"};

    SECTION("a view that never moves may be excluded") {
        EditorWindowsHooks hooks = madeUpHooks(PlantedDefect::ViewNeverMoves);
        hooks.exclusions = levelExcluded;
        const EditorWindowsReport report = checkEditorWindows(hooks);
        checkFindings(report, {});
        CHECK(report.excluded == excludedLevel);
        CHECK(std::find(report.checked.begin(), report.checked.end(), kLevelPath) == report.checked.end());
    }
    SECTION("a view that moves may not") {
        EditorWindowsHooks hooks = madeUpHooks();
        hooks.exclusions = levelExcluded;
        checkFindings(checkEditorWindows(hooks),
                      {line("excluded_view_moved none both-open reference [param 11]", kLevelPath)});
    }
    SECTION("a path that fits no view") {
        EditorWindowsHooks hooks = madeUpHooks();
        hooks.exclusions = {{.path = "0:CViewContainer/99:LevelView", .showsOnly = "a logo"}};
        checkFindings(checkEditorWindows(hooks),
                      {line("exclusion_unused none both-open reference []", "0:CViewContainer/99:LevelView")});
    }
    SECTION("an excluded view is still compared") {
        EditorWindowsHooks hooks = madeUpHooks(PlantedDefect::SingleViewPointer);
        hooks.exclusions = levelExcluded;
        checkFindings(checkEditorWindows(hooks),
                      {line("excluded_view_moved none both-open reference [param 11]", kLevelPath),
                       line("differs none both-open first [param 11]", kLevelPath),
                       line("differs first-closes both-open first [param 11]", kLevelPath),
                       line("differs second-closes both-open first [param 11]", kLevelPath),
                       line("differs second-closes after-close first [param 11]", kLevelPath)});
    }
}

}} // namespace KRATE_UNITY_ID
