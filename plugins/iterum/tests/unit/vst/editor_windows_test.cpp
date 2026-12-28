// ==============================================================================
// Iterum - every editor window on its own (specs/krate-demo-phase27)
// ==============================================================================

#include "delay_mode.h"
#include "plugin_ids.h"

#include "base/source/updatehandler.h"
#include "public.sdk/source/vst/vstparameters.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/cview.h"
#include "vstgui/lib/cviewcontainer.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

// LAST on purpose: it pulls <windows.h> in on Windows.
#include "editor_windows_hooks.h"

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace Hooks = IterumTest::EditorWindowsHooksDetail;
namespace Probe = Krate::TestSupport::EditorWindowsProbeDetail;
using ::Iterum::DelayMode;
using Steinberg::Vst::ParamID;

/// The report goes to stdout, not through INFO, which wraps its lines (specs/krate-demo-phase27/evidence/red-run.mjs).
void requireNoFindings(const Krate::TestSupport::EditorWindowsReport& report) {
    std::cout << report.text() << std::flush;
    REQUIRE(report.findings.empty());
}

/// Every parameter that something in an open window watches, besides the control bound to it: the visibility rules and
/// the tap editor.
[[nodiscard]] std::vector<ParamID> watchedParameters() {
    std::vector<ParamID> ids = {::Iterum::kDigitalEraId,           ::Iterum::kFreezePatternTypeId,
                                ::Iterum::kMultiTapTimingPatternId, ::Iterum::kMultiTapSpatialPatternId,
                                ::Iterum::kMultiTapTapCountId,      ::Iterum::kMultiTapNoteValueId,
                                ::Iterum::kMultiTapNoteModifierId,  ::Iterum::kMultiTapSnapDivisionId,
                                ::Iterum::kMultiTapCustomLengthId,  ::Iterum::kMultiTapTempoId};
    for (ParamID tap = 0; tap < static_cast<ParamID>(::Iterum::kMaxPatternTaps); ++tap) {
        ids.push_back(::Iterum::kMultiTapCustomTime0Id + tap);
        ids.push_back(::Iterum::kMultiTapCustomLevel0Id + tap);
    }
    return ids;
}

[[nodiscard]] std::size_t dependentsOf(Steinberg::Vst::EditController& controller, ParamID id) {
    Steinberg::Vst::Parameter* const parameter = controller.getParameterObject(id);
    REQUIRE(parameter != nullptr);
    return Steinberg::UpdateHandler::instance()->countDependencies(parameter->unknownCast());
}

/// The controls with this tag in the template. The overlays beside it use low tags again.
[[nodiscard]] std::vector<VSTGUI::CControl*> controlsWithTag(const VSTGUI::CFrame& window, std::int32_t tag) {
    const VSTGUI::CView* const root = window.getView(0);
    REQUIRE(root != nullptr);
    REQUIRE(root->asViewContainer() != nullptr);
    std::vector<VSTGUI::CControl*> found;
    root->asViewContainer()->getChildViewsOfType<VSTGUI::CControl>(found, true);
    std::erase_if(found, [tag](const VSTGUI::CControl* control) { return control->getTag() != tag; });
    return found;
}

/// Shows the page of `mode` as a click on the mode strip does. The tree of the window is attached, so the page follows.
void showMode(Probe::ProbeInstance& instance, const VSTGUI::CFrame& window, DelayMode mode) {
    const std::vector<VSTGUI::CControl*> strip = controlsWithTag(window, ::Iterum::kModeId);
    REQUIRE(strip.size() == 1);
    strip.front()->setValueNormalized(static_cast<float>(Hooks::modeValue(mode)));
    strip.front()->valueChanged();
    instance.settle();
}

/// "shown", "hidden" or "mixed" for the controls with this tag, and "absent" when the page does not have one. A control
/// in a hidden group is hidden.
[[nodiscard]] std::string lookOf(const VSTGUI::CFrame& window, std::int32_t tag) {
    const std::vector<VSTGUI::CControl*> controls = controlsWithTag(window, tag);
    if (controls.empty())
        return "absent";
    const VSTGUI::CView* const root = window.getView(0);
    const auto shown = std::count_if(controls.begin(), controls.end(), [root](const VSTGUI::CControl* control) {
        for (const VSTGUI::CView* view = control; view != nullptr && view != root; view = view->getParentView()) {
            if (!view->isVisible())
                return false;
        }
        return true;
    });
    if (shown == 0)
        return "hidden";
    return std::cmp_equal(shown, controls.size()) ? "shown" : "mixed";
}

/// One visibility rule: a parameter with a value that shows the controls and one that hides them.
struct VisibilityRule {
    DelayMode mode = DelayMode::Digital;
    ParamID parameter = 0;
    double shows = 0.0;
    double hides = 0.0;
    std::vector<std::int32_t> tags{};
};

[[nodiscard]] std::vector<VisibilityRule> visibilityRules() {
    constexpr std::int32_t kDigitalAgeLabelTag = 9902;  // DigitalAgeLabel in editor.uidesc
    const double preset = Hooks::timingPattern(2);
    const double mathematical = Hooks::timingPattern(18);
    const double custom = Hooks::timingPattern(19);
    return {{.mode = DelayMode::Digital,
             .parameter = ::Iterum::kDigitalEraId,
             .shows = 0.5,
             .hides = 0.0,
             .tags = {::Iterum::kDigitalAgeId, kDigitalAgeLabelTag}},
            {.mode = DelayMode::MultiTap,
             .parameter = ::Iterum::kMultiTapTimingPatternId,
             .shows = mathematical,
             .hides = custom,
             .tags = {::Iterum::kMultiTapNoteValueId}},
            {.mode = DelayMode::MultiTap,
             .parameter = ::Iterum::kMultiTapTimingPatternId,
             .shows = custom,
             .hides = preset,
             .tags = {::Iterum::kMultiTapSnapDivisionId, ::Iterum::kMultiTapCustomLengthId,
                      ::Iterum::kMultiTapPatternEditorLabelTagId, ::Iterum::kMultiTapResetPatternButtonTagId}},
            {.mode = DelayMode::MultiTap,
             .parameter = ::Iterum::kMultiTapTimingPatternId,
             .shows = preset,
             .hides = custom,
             .tags = {::Iterum::kMultiTapCopyPatternButtonTagId}},
            {.mode = DelayMode::Freeze,
             .parameter = ::Iterum::kFreezePatternTypeId,
             .shows = Hooks::freezePattern(0),
             .hides = Hooks::freezePattern(3),
             .tags = {::Iterum::kFreezeEuclideanStepsId}},
            {.mode = DelayMode::Freeze,
             .parameter = ::Iterum::kFreezePatternTypeId,
             .shows = Hooks::freezePattern(1),
             .hides = Hooks::freezePattern(0),
             .tags = {::Iterum::kFreezeGranularDensityId}},
            {.mode = DelayMode::Freeze,
             .parameter = ::Iterum::kFreezePatternTypeId,
             .shows = Hooks::freezePattern(2),
             .hides = Hooks::freezePattern(0),
             .tags = {::Iterum::kFreezeDroneVoiceCountId}},
            {.mode = DelayMode::Freeze,
             .parameter = ::Iterum::kFreezePatternTypeId,
             .shows = Hooks::freezePattern(3),
             .hides = Hooks::freezePattern(0),
             .tags = {::Iterum::kFreezeNoiseColorId}}};
}

// ------------------------------------------------------------------------------
// The probe
// ------------------------------------------------------------------------------

TEST_CASE("Iterum_EditorWindows", "[iterum][controller][ui][editor-windows]") {
    requireNoFindings(Krate::TestSupport::checkEditorWindows(editorWindowsHooks()));
}

TEST_CASE("Iterum_EditorWindowsShort", "[iterum][controller][ui][editor-windows][lifecycle]") {
    requireNoFindings(Krate::TestSupport::checkEditorWindowsShort(editorWindowsHooks()));
}

TEST_CASE("Iterum_TwoInstances", "[iterum][controller][ui][editor-windows]") {
    requireNoFindings(Krate::TestSupport::checkTwoInstances(editorWindowsHooks()));
}

// ------------------------------------------------------------------------------
// What the picture does not show
// ------------------------------------------------------------------------------

// IT-4: the watchers of the first window stayed dependents of their parameters when a second one opened.
TEST_CASE("Iterum_ClosedWindowsLeaveNoWatcher", "[iterum][controller][ui][editor-windows]") {
    const Krate::TestSupport::EditorWindowsHooks hooks = editorWindowsHooks();
    const Probe::ProbeSession session(hooks);
    Probe::ProbeInstance instance(session);
    const std::vector<ParamID> ids = watchedParameters();

    std::vector<std::size_t> before;
    before.reserve(ids.size());
    for (const ParamID id : ids)
        before.push_back(dependentsOf(instance.controller(), id));

    constexpr int kRounds = 10;
    for (int round = 0; round < kRounds; ++round) {
        instance.open();
        instance.open();
        for (std::size_t i = 0; i < ids.size(); ++i) {
            INFO("round " << round << ", both windows open, parameter " << ids[i]);
            REQUIRE(dependentsOf(instance.controller(), ids[i]) > before[i]);  // or there is nothing to leave behind
        }
        // Each order in turn.
        instance.close(round % 2 == 0 ? *instance.windows().front() : *instance.windows().back());
        instance.close(*instance.windows().front());
    }

    for (std::size_t i = 0; i < ids.size(); ++i) {
        INFO("after " << kRounds << " rounds, parameter " << ids[i]);
        CHECK(dependentsOf(instance.controller(), ids[i]) == before[i]);
    }
}

// The second half of IT-3: once any window had closed, Reset did nothing in the one that stayed.
TEST_CASE("Iterum_ResetAfterAnotherWindowClosed", "[iterum][controller][ui][editor-windows]") {
    const Krate::TestSupport::EditorWindowsHooks hooks = editorWindowsHooks();
    const Probe::ProbeSession session(hooks);

    for (const bool firstCloses : {true, false}) {
        INFO((firstCloses ? "the first window closes" : "the second window closes"));
        Probe::GestureCountingHandler host;  // outlives the instance
        Probe::ProbeInstance instance(session);
        instance.controller().setComponentHandler(&host);
        instance.loadState(1);  // four Custom taps, none of them where Reset puts it
        const VSTGUI::CFrame& first = instance.open().frame();
        const VSTGUI::CFrame& second = instance.open().frame();
        instance.settle();
        const std::string before = Hooks::customTapsText(first);
        REQUIRE(Hooks::customTapsText(second) == before);

        instance.close(firstCloses ? *instance.windows().front() : *instance.windows().back());
        instance.settle();
        const VSTGUI::CFrame& staying = instance.windows().front()->frame();
        REQUIRE(Hooks::customTapsText(staying) == before);

        host.gestures = 0;
        Hooks::pressReset(staying);
        instance.settle();
        CHECK(host.gestures == Hooks::kResetEdits);
        CHECK(Hooks::customTapsText(staying) != before);
    }
}

// X-IT-1: a page that is built again, while its window stays open, shows what the present value asks for. One window:
// with two, the first would fail for IT-2. settle() delivers the updates that building the page has queued, as the idle
// timer of a host does; before that, no host shows the page either.
TEST_CASE("Iterum_RebuiltPageKeepsVisibility", "[iterum][controller][ui][editor-windows]") {
    const Krate::TestSupport::EditorWindowsHooks hooks = editorWindowsHooks();
    const Probe::ProbeSession session(hooks);
    Probe::ProbeInstance instance(session, Probe::ProbeTree::Attached);
    const VSTGUI::CFrame& window = instance.open().frame();

    const auto checkLook = [&window](const VisibilityRule& rule, const std::string& expected) {
        for (const std::int32_t tag : rule.tags) {
            INFO("parameter " << rule.parameter << ", the controls with tag " << tag);
            CHECK(lookOf(window, tag) == expected);
        }
    };
    for (const VisibilityRule& rule : visibilityRules()) {
        showMode(instance, window, rule.mode);
        instance.setParameter(rule.parameter, rule.shows);
        instance.settle();
        checkLook(rule, "shown");
        instance.setParameter(rule.parameter, rule.hides);
        instance.settle();
        checkLook(rule, "hidden");

        showMode(instance, window, DelayMode::Granular);
        checkLook(rule, "absent");  // the page is gone, so the next one is new
        showMode(instance, window, rule.mode);
        checkLook(rule, "hidden");
    }
}

// X-IT-2: the sub-controller of a time panel listens to the Sync button beside the editor. It handed every call on to
// the editor, which then heard of one press twice.
TEST_CASE("Iterum_SyncPressIsOneEdit", "[iterum][controller][ui][editor-windows]") {
    struct SyncButton {
        DelayMode mode;
        ParamID parameter;
    };
    constexpr std::array<SyncButton, 8> kButtons = {
        {{.mode = DelayMode::Granular, .parameter = ::Iterum::kGranularTimeModeId},
         {.mode = DelayMode::Spectral, .parameter = ::Iterum::kSpectralTimeModeId},
         {.mode = DelayMode::Shimmer, .parameter = ::Iterum::kShimmerTimeModeId},
         {.mode = DelayMode::Tape, .parameter = ::Iterum::kTapeTimeModeId},
         {.mode = DelayMode::BBD, .parameter = ::Iterum::kBBDTimeModeId},
         {.mode = DelayMode::Digital, .parameter = ::Iterum::kDigitalTimeModeId},
         {.mode = DelayMode::PingPong, .parameter = ::Iterum::kPingPongTimeModeId},
         {.mode = DelayMode::Reverse, .parameter = ::Iterum::kReverseTimeModeId}}};
    const Krate::TestSupport::EditorWindowsHooks hooks = editorWindowsHooks();
    const Probe::ProbeSession session(hooks);
    Probe::GestureCountingHandler host;  // outlives the instance
    Probe::ProbeInstance instance(session, Probe::ProbeTree::Attached);
    instance.controller().setComponentHandler(&host);
    const VSTGUI::CFrame& window = instance.open().frame();

    for (const SyncButton& button : kButtons) {
        instance.setParameter(button.parameter, 0.0);
        showMode(instance, window, button.mode);
        const std::vector<VSTGUI::CControl*> sync =
            controlsWithTag(window, static_cast<std::int32_t>(button.parameter));
        REQUIRE(sync.size() == 1);
        for (const double expected : {1.0, 0.0}) {
            INFO("Sync " << button.parameter << " goes to " << expected);
            host.gestures = 0;
            host.edits = 0;
            Hooks::press(*sync.front());
            instance.settle();
            REQUIRE(instance.controller().getParamNormalized(button.parameter) == expected);
            CHECK(host.gestures == 1);
            CHECK(host.edits == 3);  // beginEdit, performEdit, endEdit
        }
    }
}

}} // namespace KRATE_UNITY_ID
