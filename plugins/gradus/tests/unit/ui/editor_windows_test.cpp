// ==============================================================================
// Gradus - every editor window on its own (specs/krate-demo-phase27)
// ==============================================================================
// The reports go to std::cout and not into INFO: red-run.mjs reads them line by line, and Catch2 wraps the lines of an
// INFO.
// ==============================================================================

#include "controller/controller.h"
#include "controller/source_mode_disable_list.h"
#include "parameters/arpeggiator_params.h"
#include "plugin_ids.h"
#include "ui/detail_strip.h"
#include "ui/lane_tab_bar.h"
#include "ui/markov_matrix_editor.h"
#include "ui/midi_delay_lane_editor.h"
#include "ui/piano_roll_view.h"
#include "ui/pin_flag_strip.h"

#include "base/source/updatehandler.h"
#include "public.sdk/source/vst/vstparameters.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/cview.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <set>
#include <string>
#include <vector>

// LAST on purpose: it pulls <windows.h> in on Windows.
#include "editor_windows_hooks.h"

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace Hooks = GradusTest::EditorWindowsHooksDetail;
namespace Probe = Krate::TestSupport::EditorWindowsProbeDetail;
using Catch::Approx;
using Krate::Plugins::ClipboardLaneType;
using Steinberg::Vst::ParamID;

void requireNoFindings(const Krate::TestSupport::EditorWindowsReport& report) {
    std::cout << report.text() << std::flush;
    REQUIRE(report.findings.empty());
}

/// The one control with this tag.
[[nodiscard]] VSTGUI::CControl& controlIn(const Probe::ProbeWindow& window, ParamID id) {
    std::vector<VSTGUI::CControl*> found;
    Krate::TestSupport::collectViews<VSTGUI::CControl>(&window.frame(), found);
    std::erase_if(found, [id](const VSTGUI::CControl* control) {
        return control->getTag() != static_cast<std::int32_t>(id);
    });
    INFO("the control with tag " << id);
    REQUIRE(found.size() == 1);
    return *found.front();
}

/// Paste is enabled in this many of the eight lanes that have it.
[[nodiscard]] int lanesWithPasteEnabled(const Probe::ProbeWindow& window) {
    int enabled = 0;
    for (int type = 0; type < 8; ++type)
        enabled += Hooks::headerIn(window.frame(), static_cast<ClipboardLaneType>(type)).isPasteEnabled() ? 1 : 0;
    return enabled;
}

struct PasteTarget {
    ClipboardLaneType lane = ClipboardLaneType::kVelocity;
    ParamID firstStep = 0;
    ParamID length = 0;
};

/// Chooses Paste in the menu of a lane of `window`, and checks that the copied values reach the parameters and the lane
/// in every open window.
void checkPaste(Probe::ProbeInstance& instance, const Probe::ProbeWindow& window, const PasteTarget& target,
                const std::vector<float>& copied) {
    INFO("paste into the lane of type " << static_cast<int>(target.lane));
    for (const auto& open : instance.windows())
        REQUIRE(Hooks::stepsOf(Hooks::laneIn(open->frame(), target.lane)) != copied);
    REQUIRE(instance.controller().getParamNormalized(target.firstStep) != Approx(copied.front()).margin(1e-4));

    const Krate::Plugins::ArpLaneHeader& header = Hooks::headerIn(window.frame(), target.lane);
    CHECK(header.isPasteEnabled());
    if (header.isPasteEnabled() && header.pasteCallbackForTest())  // a disabled entry cannot be chosen
        header.pasteCallbackForTest()();
    instance.settle();

    CHECK(instance.controller().getParamNormalized(target.length) ==
          Approx(static_cast<double>(copied.size() - 1) / 31.0).margin(1e-6));
    for (std::size_t step = 0; step < copied.size(); ++step) {
        INFO("step " << step);
        CHECK(instance.controller().getParamNormalized(target.firstStep + static_cast<ParamID>(step)) ==
              Approx(copied[step]).margin(1e-6));
    }
    for (std::size_t i = 0; i < instance.windows().size(); ++i) {
        INFO("window " << i + 1);
        const std::vector<float> shown =
            Hooks::stepsOf(Hooks::laneIn(instance.windows()[i]->frame(), target.lane));
        CHECK(shown.size() == copied.size());
        for (std::size_t step = 0; step < shown.size() && step < copied.size(); ++step) {
            INFO("step " << step);
            CHECK(shown[step] == Approx(copied[step]).margin(1e-6));
        }
    }
}

/// Everything that Source = Sequencer makes inert: the controls of the list, the pin row and the Markov matrix.
[[nodiscard]] std::vector<VSTGUI::CView*> sourceRuledViews(const Probe::ProbeWindow& window) {
    std::vector<VSTGUI::CControl*> controls;
    Krate::TestSupport::collectViews<VSTGUI::CControl>(&window.frame(), controls);
    std::vector<VSTGUI::CView*> ruled;
    for (VSTGUI::CControl* const control : controls) {
        if (control->getTag() >= 0 &&
            ::Gradus::isSourceSequencerDisabledParam(static_cast<std::uint32_t>(control->getTag())))
            ruled.push_back(control);
    }
    // Each parameter of the fixed list has a control, and so has Range Mode, which is a rule of its own.
    REQUIRE(ruled.size() >= ::Gradus::kSourceSequencerDisabledParamIds.size() + 1);
    ruled.push_back(&Hooks::only<::Gradus::PinFlagStrip>(window.frame()));
    ruled.push_back(&Hooks::only<::Gradus::MarkovMatrixEditor>(window.frame()));
    return ruled;
}

[[nodiscard]] std::size_t dependentsOf(Steinberg::Vst::EditController& controller, ParamID id) {
    Steinberg::Vst::Parameter* const parameter = controller.getParameterObject(id);
    REQUIRE(parameter != nullptr);
    return Steinberg::UpdateHandler::instance()->countDependencies(parameter->unknownCast());
}

/// The piano roll of a window that shows it. The snapshot attaches it, as it does in the probe.
[[nodiscard]] ::Gradus::PianoRollView& attachedRollIn(const Probe::ProbeWindow& window,
                                                      const Krate::TestSupport::EditorWindowsHooks& hooks) {
    (void)Probe::takeSnapshot(window.frame(), hooks);
    auto& roll = Hooks::only<::Gradus::PianoRollView>(window.frame());
    REQUIRE(roll.isAttached());
    return roll;
}

// ------------------------------------------------------------------------------
// The probe
// ------------------------------------------------------------------------------

// The three orders take 8 s together, so each has a case (SC-016). This one, in which no window closes, has the actions.
TEST_CASE("Gradus_EditorWindows", "[gradus][controller][ui][editor-windows]") {
    requireNoFindings(Krate::TestSupport::checkEditorWindows(editorWindowsHooks(),
                                                             Krate::TestSupport::EditorWindowsOrder::None));
}

TEST_CASE("Gradus_EditorWindows_FirstCloses", "[gradus][controller][ui][editor-windows]") {
    requireNoFindings(Krate::TestSupport::checkEditorWindows(editorWindowsHooks(),
                                                             Krate::TestSupport::EditorWindowsOrder::FirstCloses));
}

TEST_CASE("Gradus_EditorWindows_SecondCloses", "[gradus][controller][ui][editor-windows]") {
    requireNoFindings(Krate::TestSupport::checkEditorWindows(editorWindowsHooks(),
                                                             Krate::TestSupport::EditorWindowsOrder::SecondCloses));
}

TEST_CASE("Gradus_EditorWindowsShort", "[gradus][controller][ui][editor-windows][lifecycle]") {
    requireNoFindings(Krate::TestSupport::checkEditorWindowsShort(editorWindowsHooks()));
}

TEST_CASE("Gradus_TwoInstances", "[gradus][controller][ui][editor-windows]") {
    requireNoFindings(Krate::TestSupport::checkTwoInstances(editorWindowsHooks()));
}

// ------------------------------------------------------------------------------
// Named cases
// ------------------------------------------------------------------------------

// SC-005. The clipboard belongs to the instance: a copy in one window can be pasted in another one, also after the
// window of the copy has closed, and after every window has.
TEST_CASE("Gradus_ClipboardAcrossWindows", "[gradus][controller][ui][editor-windows]") {
    const Krate::TestSupport::EditorWindowsHooks hooks = editorWindowsHooks();
    const Probe::ProbeSession session(hooks);
    Probe::ProbeInstance instance(session);
    instance.loadState(1);
    const Probe::ProbeWindow& first = instance.open();
    const Probe::ProbeWindow& second = instance.open();
    instance.settle();
    REQUIRE(lanesWithPasteEnabled(first) == 0);
    REQUIRE(lanesWithPasteEnabled(second) == 0);
    const std::vector<float> copied = Hooks::stepsOf(Hooks::laneIn(first.frame(), ClipboardLaneType::kVelocity));
    REQUIRE(copied.size() == static_cast<std::size_t>(Hooks::kCopiedSteps));

    const Krate::Plugins::ArpLaneHeader& velocity = Hooks::headerIn(first.frame(), ClipboardLaneType::kVelocity);
    REQUIRE(velocity.copyCallbackForTest());
    velocity.copyCallbackForTest()();
    instance.settle();
    CHECK(lanesWithPasteEnabled(first) == 8);
    CHECK(lanesWithPasteEnabled(second) == 8);
    checkPaste(instance, second,
               {.lane = ClipboardLaneType::kGate,
                .firstStep = ::Gradus::kArpGateLaneStep0Id,
                .length = ::Gradus::kArpGateLaneLengthId},
               copied);

    instance.close(first);
    instance.settle();
    CHECK(lanesWithPasteEnabled(second) == 8);
    checkPaste(instance, second,
               {.lane = ClipboardLaneType::kPitch,
                .firstStep = ::Gradus::kArpPitchLaneStep0Id,
                .length = ::Gradus::kArpPitchLaneLengthId},
               copied);

    instance.close(second);
    const Probe::ProbeWindow& late = instance.open();
    instance.settle();
    CHECK(lanesWithPasteEnabled(late) == 8);
    checkPaste(instance, late,
               {.lane = ClipboardLaneType::kRatchet,
                .firstStep = ::Gradus::kArpRatchetLaneStep0Id,
                .length = ::Gradus::kArpRatchetLaneLengthId},
               copied);
}

// SC-005. The chosen lane belongs to the window: no other window follows it, and a new one starts on the first lane.
TEST_CASE("Gradus_NewWindowStartsAnew", "[gradus][controller][ui][editor-windows]") {
    constexpr int kPitch = 2;
    const Krate::TestSupport::EditorWindowsHooks hooks = editorWindowsHooks();
    const Probe::ProbeSession session(hooks);

    for (const bool pressFirst : {true, false}) {
        INFO("the tab is pressed in the " << (pressFirst ? "first" : "second") << " window");
        Probe::ProbeInstance instance(session);
        const Probe::ProbeWindow& first = instance.open();
        const Probe::ProbeWindow& second = instance.open();
        instance.settle();
        const Probe::ProbeWindow& pressed = pressFirst ? first : second;
        const Probe::ProbeWindow& other = pressFirst ? second : first;
        const std::string onFirstLane = Hooks::laneChoiceText(other.frame());
        REQUIRE(Hooks::laneChoiceText(pressed.frame()) == onFirstLane);
        REQUIRE(Hooks::only<::Gradus::DetailStrip>(pressed.frame()).selectedLane() == 0);
        REQUIRE(controlIn(pressed, ::Gradus::kArpVelocityCurveAmountId).isVisible());
        REQUIRE_FALSE(controlIn(pressed, ::Gradus::kArpTransposeId).isVisible());

        Hooks::pressLaneTab(pressed.frame(), kPitch);
        instance.settle();
        CHECK(Hooks::only<::Gradus::DetailStrip>(pressed.frame()).selectedLane() == kPitch);
        CHECK(Hooks::only<::Gradus::LaneTabBar>(pressed.frame()).selectedTab() == kPitch);
        CHECK_FALSE(controlIn(pressed, ::Gradus::kArpVelocityCurveAmountId).isVisible());
        CHECK(controlIn(pressed, ::Gradus::kArpTransposeId).isVisible());
        CHECK(Hooks::laneChoiceText(other.frame()) == onFirstLane);

        const std::string onPitch = Hooks::laneChoiceText(pressed.frame());
        const Probe::ProbeWindow& late = instance.open();
        instance.settle();
        CHECK(Hooks::laneChoiceText(late.frame()) == onFirstLane);
        CHECK(Hooks::laneChoiceText(pressed.frame()) == onPitch);
        CHECK(Hooks::laneChoiceText(other.frame()) == onFirstLane);
    }
}

// X-GR-1. Source = Sequencer dims what it makes inert. A window that opened after the change did not: the tick acts on
// a change only, and the one of Source was used up by then.
TEST_CASE("Gradus_SourceDimmingAtOpen", "[gradus][controller][ui][editor-windows]") {
    const Krate::TestSupport::EditorWindowsHooks hooks = editorWindowsHooks();
    const Probe::ProbeSession session(hooks);
    Probe::ProbeInstance instance(session);
    const Probe::ProbeWindow& live = instance.open();
    instance.settle();
    for (const VSTGUI::CView* const view : sourceRuledViews(live)) {
        INFO(Probe::viewPath(live.frame(), *view));
        REQUIRE(view->getMouseEnabled());
        REQUIRE(view->getAlphaValue() == Approx(1.0F));
    }

    instance.setParameter(::Gradus::kArpSourceModeId, 1.0);
    instance.settle();
    REQUIRE(Hooks::asGradus(instance.controller()).takePendingViewDirtyFlags() == 0);  // or the tick would dim it
    instance.close(live);
    const Probe::ProbeWindow& late = instance.open();
    instance.settle();
    for (const VSTGUI::CView* const view : sourceRuledViews(late)) {
        INFO(Probe::viewPath(late.frame(), *view));
        CHECK_FALSE(view->getMouseEnabled());
        CHECK(view->getAlphaValue() == Approx(0.4F).margin(1e-4));
    }

    // VSTGUI enables the mouse of a control with every value that it delivers to it.
    const VSTGUI::CControl& hits = controlIn(late, ::Gradus::kArpEuclideanHitsId);
    const float before = hits.getValueNormalized();
    instance.setParameter(::Gradus::kArpEuclideanHitsId, before > 0.5F ? 0.0 : 1.0);
    instance.settle();
    REQUIRE(hits.getValueNormalized() != Approx(before).margin(0.1));
    CHECK_FALSE(hits.getMouseEnabled());
}

// X-GR-2. The depth knobs of the speed curves are made in code, so no description binds them to their parameters.
TEST_CASE("Gradus_SpeedCurveDepthKnobs", "[gradus][controller][ui][editor-windows]") {
    const Krate::TestSupport::EditorWindowsHooks hooks = editorWindowsHooks();
    const Probe::ProbeSession session(hooks);
    Probe::GestureCountingHandler host;  // outlives the instance
    Probe::ProbeInstance instance(session);
    instance.controller().setComponentHandler(&host);
    instance.loadState(0);  // the curves are on
    const Probe::ProbeWindow& window = instance.open();
    instance.settle();

    const auto turn = [&](VSTGUI::CControl& knob, float value) {
        host.gestures = 0;
        host.edits = 0;
        knob.beginEdit();
        knob.setValueNormalized(value);
        knob.valueChanged();
        knob.endEdit();
        instance.settle();
    };
    // A knob that the description binds: begin, end and two performs, because VSTGUI has the control report the value
    // that it gets back, and performs that report too.
    turn(controlIn(window, ::Gradus::kArpHumanizeId), 0.4F);
    const int editsOfABoundKnob = host.edits;
    REQUIRE(host.gestures == 1);
    REQUIRE(editsOfABoundKnob >= 3);

    std::vector<ParamID> depthIds{::Gradus::kArpMidiDelayLaneSpeedCurveDepthId};
    for (ParamID id = ::Gradus::kArpVelocityLaneSpeedCurveDepthId; id <= ::Gradus::kArpInversionLaneSpeedCurveDepthId; ++id)
        depthIds.push_back(id);
    for (const ParamID id : depthIds) {
        INFO("parameter " << id);
        VSTGUI::CControl& knob = controlIn(window, id);

        constexpr double kFromHost = 0.8;
        REQUIRE(instance.controller().getParamNormalized(id) != Approx(kFromHost).margin(0.1));
        REQUIRE(knob.getValueNormalized() != Approx(kFromHost).margin(0.1));
        instance.setParameter(id, kFromHost);
        instance.settle();
        CHECK(knob.getValueNormalized() == Approx(kFromHost).margin(1e-4));

        constexpr float kFromUser = 0.4F;
        turn(knob, kFromUser);
        CHECK(instance.controller().getParamNormalized(id) == Approx(kFromUser).margin(1e-4));
        CHECK(knob.getValueNormalized() == Approx(kFromUser).margin(1e-4));
        CHECK(host.gestures == 1);
        CHECK(host.edits == editsOfABoundKnob);
    }
}

// X-GR-3. The header of the Delay lane showed the speed that the lane had when the window opened.
TEST_CASE("Gradus_DelayLaneSpeedInHeader", "[gradus][controller][ui][editor-windows]") {
    const Krate::TestSupport::EditorWindowsHooks hooks = editorWindowsHooks();
    const Probe::ProbeSession session(hooks);
    Probe::ProbeInstance instance(session);
    const Probe::ProbeWindow& window = instance.open();
    instance.settle();
    const auto& lane = Hooks::only<::Gradus::MidiDelayLaneEditor>(window.frame());
    REQUIRE(lane.headerForTest().getSpeedMultiplier() == Approx(1.0F));

    instance.setParameter(::Gradus::kArpMidiDelayLaneSpeedId, ::Gradus::speedValueToNormalized(2.0F));
    instance.settle();
    CHECK(lane.headerForTest().getSpeedMultiplier() == Approx(2.0F));
}

// X-GR-4. A right click on the header of a lane opened no menu, so nothing could be copied or pasted: the lanes kept the
// callbacks to themselves, and a header without them opens none (ArpLaneHeader::handleRightClick).
TEST_CASE("Gradus_LaneHeadersOfferCopyAndPaste", "[gradus][controller][ui][editor-windows]") {
    const Krate::TestSupport::EditorWindowsHooks hooks = editorWindowsHooks();
    const Probe::ProbeSession session(hooks);
    Probe::ProbeInstance instance(session);
    const Probe::ProbeWindow& window = instance.open();
    instance.settle();
    REQUIRE(lanesWithPasteEnabled(window) == 0);
    for (int type = 0; type < 8; ++type) {
        INFO("the lane of type " << type);
        const Krate::Plugins::ArpLaneHeader& header =
            Hooks::headerIn(window.frame(), static_cast<ClipboardLaneType>(type));
        CHECK(static_cast<bool>(header.copyCallbackForTest()));
        CHECK(static_cast<bool>(header.pasteCallbackForTest()));
    }
    // Delay has no clipboard type, so headerIn does not find it
    const Krate::Plugins::ArpLaneHeader& delay =
        Hooks::only<::Gradus::MidiDelayLaneEditor>(window.frame()).headerForTest();
    CHECK(static_cast<bool>(delay.copyCallbackForTest()));
    CHECK(static_cast<bool>(delay.pasteCallbackForTest()));

    const Krate::Plugins::ArpLaneHeader& velocity = Hooks::headerIn(window.frame(), ClipboardLaneType::kVelocity);
    REQUIRE(static_cast<bool>(velocity.copyCallbackForTest()));
    velocity.copyCallbackForTest()();
    instance.settle();
    CHECK(lanesWithPasteEnabled(window) == 8);
    CHECK(delay.isPasteEnabled());
}

/// The edits that began at the host and have not ended there.
struct OpenEdits final : Krate::TestSupport::CountingComponentHandler {
    std::multiset<ParamID> open;
    int strayEnds = 0;
    Steinberg::tresult PLUGIN_API beginEdit(ParamID id) override {
        open.insert(id);
        return CountingComponentHandler::beginEdit(id);
    }
    Steinberg::tresult PLUGIN_API endEdit(ParamID id) override {
        if (const auto edit = open.find(id); edit != open.end())
            open.erase(edit);
        else
            ++strayEnds;
        return CountingComponentHandler::endEdit(id);
    }
};

// X-ALL-1. The ring and the Markov matrix send their edits by themselves, so no control ends them.
TEST_CASE("Gradus_WindowClosesDuringADrag", "[gradus][controller][ui][editor-windows]") {
    struct Drag {
        const char* name;
        ParamID parameter;
        void (*press)(VSTGUI::CFrame&);
    };
    constexpr int kMiddle = ::Gradus::MarkovMatrixEditor::kDim / 2;
    constexpr ParamID kMiddleCell = ::Gradus::kArpMarkovCell00Id + (kMiddle * ::Gradus::MarkovMatrixEditor::kDim) + kMiddle;
    constexpr std::array<Drag, 2> kDrags = {
        {{.name = "a step of the ring",
          .parameter = ::Gradus::kArpGateLaneStep0Id,
          .press = [](VSTGUI::CFrame& window) { (void)Hooks::pressGateInRing(window); }},
         {.name = "a cell of the Markov matrix", .parameter = kMiddleCell, .press = [](VSTGUI::CFrame& window) {
              auto& matrix = Hooks::only<::Gradus::MarkovMatrixEditor>(window);
              VSTGUI::CPoint where = matrix.getViewSize().getCenter();
              where.y += ::Gradus::MarkovMatrixEditor::kDropdownStrip / 2;  // the menu above the cells
              (void)matrix.onMouseDown(where, VSTGUI::CButtonState(VSTGUI::kLButton));
          }}}};
    const Krate::TestSupport::EditorWindowsHooks hooks = editorWindowsHooks();
    const Probe::ProbeSession session(hooks);
    for (const Drag& drag : kDrags) {
        INFO("a drag of " << drag.name);
        OpenEdits host;  // outlives the instance
        Probe::ProbeInstance instance(session, Probe::ProbeTree::Attached);
        instance.controller().setComponentHandler(&host);
        instance.setParameter(::Gradus::kArpModeId, 1.0);  // Markov
        const Probe::ProbeWindow& first = instance.open();
        const Probe::ProbeWindow& second = instance.open();
        instance.settle();
        for (const Probe::ProbeWindow* const window : {&first, &second})  // as in a host: the close detaches the views
            REQUIRE(window->frame().attached(&window->frame()));

        drag.press(first.frame());
        REQUIRE(host.open == std::multiset<ParamID>{drag.parameter});
        const double dragged = instance.controller().getParamNormalized(drag.parameter);

        instance.close(first);
        CAPTURE(host.open);
        CHECK(host.open.empty());
        CHECK(host.strayEnds == 0);
        CHECK(instance.controller().getParamNormalized(drag.parameter) == dragged);
    }
}

// Each piano roll follows the parameters by itself and stops when its page or its window goes, whichever window closes
// first. No defect: the fix must keep it so.
TEST_CASE("Gradus_PianoRollClosesCleanly", "[gradus][controller][ui][editor-windows]") {
    constexpr ParamID kFirstPitch = ::Gradus::kArpSequencerNoteLaneStep0Id;
    const Krate::TestSupport::EditorWindowsHooks hooks = editorWindowsHooks();
    const Probe::ProbeSession session(hooks);

    for (const bool firstCloses : {true, false}) {
        INFO((firstCloses ? "the first window closes" : "the second window closes"));
        Probe::ProbeInstance instance(session);
        const std::size_t before = dependentsOf(instance.controller(), kFirstPitch);
        const auto setFirstPitch = [&instance](int pitch) {
            instance.setParameter(kFirstPitch, static_cast<double>(pitch) / 127.0);
            instance.settle();
        };
        instance.setParameter(::Gradus::kArpSourceModeId, 1.0);
        const Probe::ProbeWindow& first = instance.open();
        const Probe::ProbeWindow& second = instance.open();
        instance.settle();
        const auto& firstRoll = attachedRollIn(first, hooks);
        const auto& secondRoll = attachedRollIn(second, hooks);
        REQUIRE(dependentsOf(instance.controller(), kFirstPitch) == before + 2);
        REQUIRE(firstRoll.stepsForTest().front().pitch != 72);
        REQUIRE(secondRoll.stepsForTest().front().pitch != 72);
        setFirstPitch(72);
        CHECK(firstRoll.stepsForTest().front().pitch == 72);
        CHECK(secondRoll.stepsForTest().front().pitch == 72);

        const auto& stayingRoll = firstCloses ? secondRoll : firstRoll;
        instance.close(firstCloses ? first : second);
        CHECK(dependentsOf(instance.controller(), kFirstPitch) == before + 1);
        setFirstPitch(50);
        CHECK(stayingRoll.stepsForTest().front().pitch == 50);

        instance.setParameter(::Gradus::kArpSourceModeId, 0.0);  // the page goes, and the roll with it
        instance.settle();
        CHECK(dependentsOf(instance.controller(), kFirstPitch) == before);
        setFirstPitch(60);

        instance.setParameter(::Gradus::kArpSourceModeId, 1.0);
        instance.settle();
        CHECK(attachedRollIn(*instance.windows().front(), hooks).stepsForTest().front().pitch == 60);
        CHECK(dependentsOf(instance.controller(), kFirstPitch) == before + 1);
        instance.close(*instance.windows().front());
        CHECK(dependentsOf(instance.controller(), kFirstPitch) == before);
        setFirstPitch(40);
    }
}

}} // namespace KRATE_UNITY_ID
