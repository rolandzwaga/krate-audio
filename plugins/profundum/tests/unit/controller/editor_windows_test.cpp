// ==============================================================================
// Profundum - two editor windows at once, and the segment a strip draws
// ==============================================================================
// A host may show two editor windows of one plugin instance. The controller kept one set of view pointers for both, so
// only the newest window's rings, envelope, readouts and names followed a change, and closing either window froze the
// other one. The Compare strips showed the reported mode as their value but still drew the segment they started on
// (both fixed 2026-12-27).
//
// Every case works on the real controls of the built tree. The preset browser's cases are the shared probe's
// (editor_lifecycle_test.cpp, Profundum_PresetBrowserPerEditor).
//
// The editor windows probe (specs/krate-demo-phase27) compares whole windows. Its reports go to std::cout and not into
// INFO, because Catch2 wraps the lines of an INFO.
// ==============================================================================

#include "profundum_test_fixture.h"
#include "ui_tree_helpers.h"

#include "controller/controller.h"
#include "parameters/morph_params.h"
#include "plugin_ids.h"
#include "processor/spectrum_frame.h"
#include "ui/adsr_display.h"  // plugins/shared/src/ui
#include "ui/morph_indicator_slider.h"
#include "ui/offset_ring_knob.h"
#include "ui/panel_sub_controller.h"

#include "base/source/updatehandler.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/csegmentbutton.h"
#include "vstgui/lib/controls/ctextlabel.h"
#include "vstgui/lib/events.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <memory>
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

using namespace ProfundumPluginTest;

namespace {

namespace P = ::Profundum;

/// The controls of the window with `tag`, session tags included.
template <class T>
[[nodiscard]] std::vector<T*> controlsWithTag(const HeadlessEditor& window, std::int32_t tag) {
    std::vector<T*> found = collectViewsOfType<T>(window.frame());
    std::erase_if(found, [tag](const T* control) { return control->getTag() != tag; });
    return found;
}

[[nodiscard]] VSTGUI::CSegmentButton& strip(const HeadlessEditor& window, std::int32_t tag) {
    INFO("the strip with tag " << tag);
    const auto found = controlsWithTag<VSTGUI::CSegmentButton>(window, tag);
    REQUIRE(found.size() == 1);
    return *found.front();
}

/// The segments a strip draws as selected.
[[nodiscard]] std::vector<std::size_t> drawnSelected(const VSTGUI::CSegmentButton& button) {
    std::vector<std::size_t> marked;
    const auto& segments = button.getSegments();
    for (std::size_t i = 0; i < segments.size(); ++i) {
        if (segments[i].selected) {
            marked.push_back(i);
        }
    }
    return marked;
}

void checkCompareShown(const HeadlessEditor& window, P::CompareMode mode) {
    const auto wanted = static_cast<std::size_t>(P::UI::segmentOfCompareMode(mode));
    for (const std::int32_t tag : {P::UI::kCompareMainTag, P::UI::kCompareAdvancedTag}) {
        const VSTGUI::CSegmentButton& button = strip(window, tag);
        CAPTURE(tag, wanted);
        CHECK(button.getSelectedSegment() == wanted);
        CHECK(drawnSelected(button) == std::vector<std::size_t>{wanted});
    }
}

/// The processor's report of the compare mode.
void reportCompareMode(P::Controller& controller, P::CompareMode mode) {
    auto message = Steinberg::owned(new Steinberg::Vst::HostMessage());
    message->setMessageID(P::kMsgCompareMode);
    REQUIRE(message->getAttributes() != nullptr);
    REQUIRE(message->getAttributes()->setInt("mode", static_cast<Steinberg::int64>(mode)) == Steinberg::kResultOk);
    REQUIRE(controller.notify(message) == Steinberg::kResultOk);
}

/// One spectrum frame of the processor, with this resolved morph position.
void deliverMorphPosition(P::Controller& controller, std::uint32_t sequence, float position) {
    P::ProfundumSpectrumFrame frame = P::Controller::silenceFrame();
    frame.sequence = sequence;
    frame.morphPosition = position;
    Steinberg::Vst::DataExchangeBlock block{};
    block.data = &frame;
    block.size = static_cast<Steinberg::uint32>(sizeof(frame));
    controller.onDataExchangeBlocksReceived(P::kProfundumFrameUserContextId, 1u, &block, 0);
}

/// Everything of a window that the controller, not VSTGUI, keeps up to date.
void checkFollows(P::Controller& controller, const HeadlessEditor& window, std::uint32_t round) {
    // The macro rings of a target's knobs, with a macro that differs per round.
    const double tightLoose = 0.6 + (0.05 * static_cast<double>(round % 7u));
    REQUIRE(controller.setParamNormalized(P::kMacroTightLooseId, tightLoose) == Steinberg::kResultTrue);
    const auto rings = controlsWithTag<P::OffsetRingKnob>(window, static_cast<std::int32_t>(P::kFoldAmountId));
    REQUIRE_FALSE(rings.empty());
    for (const auto* ring : collectViewsOfType<P::OffsetRingKnob>(window.frame())) {
        CAPTURE(ring->getTag());
        CHECK(ring->getOffset() == controller.macroRingRange(static_cast<Steinberg::Vst::ParamID>(ring->getTag())));
    }

    // The amp envelope's display.
    const auto displays = collectViewsOfType<Krate::Plugins::ADSRDisplay>(window.frame());
    REQUIRE(displays.size() == 1);
    const float attackBefore = displays.front()->getAttackMs();
    const double attack = (round % 2u) == 0u ? 0.8 : 0.4;
    REQUIRE(controller.setParamNormalized(P::kAmpAttackId, attack) == Steinberg::kResultTrue);
    CHECK(displays.front()->getAttackMs() != attackBefore);

    // The compare strips, on Main and in the morph section.
    const P::CompareMode mode = (round % 2u) == 0u ? P::CompareMode::B : P::CompareMode::A;
    reportCompareMode(controller, mode);
    checkCompareShown(window, mode);

    // The endpoint captions.
    const std::string name = "Round " + std::to_string(round);
    controller.setEndpointName(Krate::DSP::BassMorphEngine::Endpoint::A, name);
    const auto captions = controlsWithTag<VSTGUI::CTextLabel>(window, P::UI::kCaptionATag);
    REQUIRE_FALSE(captions.empty());
    for (const auto* caption : captions) {
        CHECK(caption->getText().getString().find(name) != std::string::npos);
    }

    // The marker on the Morph Position slider.
    const float position = 0.1F + (0.05F * static_cast<float>(round % 7u));
    deliverMorphPosition(controller, round + 1u, position);
    const auto sliders = collectViewsOfType<P::MorphIndicatorSlider>(window.frame());
    REQUIRE(sliders.size() == 1);
    CHECK(sliders.front()->indicatorPosition() == Catch::Approx(position).margin(1e-6));
}

}  // namespace

TEST_CASE("Profundum_TwoEditorWindowsBothFollow", "[profundum][controller][ui][lifecycle]") {
    ControllerFixture cf;
    P::Controller& controller = *cf.controller;
    // Creates the UpdateHandler the parameters' dependents register with (morph_component_test.cpp).
    Steinberg::UpdateHandler::instance()->triggerDeferedUpdates();

    std::uint32_t round = 0;
    for (const bool firstClosesFirst : {true, false}) {
        INFO((firstClosesFirst ? "the first window closes first" : "the second window closes first"));
        auto first = std::make_unique<HeadlessEditor>(cf.controller.get());
        REQUIRE(first->frame() != nullptr);
        auto second = std::make_unique<HeadlessEditor>(cf.controller.get());
        REQUIRE(second->frame() != nullptr);
        {
            INFO("the first of two");
            checkFollows(controller, *first, round++);
        }
        {
            INFO("the second of two");
            checkFollows(controller, *second, round++);
        }
        (firstClosesFirst ? first : second).reset();
        CHECK(controller.hasEditorSyncTimerForTest());
        {
            INFO("the window that stays");
            checkFollows(controller, firstClosesFirst ? *second : *first, round++);
        }
        first.reset();
        second.reset();
        CHECK_FALSE(controller.hasEditorSyncTimerForTest());
        CHECK(controller.viewPointersNullForTest());
    }
}

// The strips' value was right all along, so the cases that read it never saw this.
TEST_CASE("Profundum_StripsDrawTheSegmentTheyShow", "[profundum][controller][ui][morph]") {
    ControllerFixture cf;
    P::Controller& controller = *cf.controller;
    Steinberg::UpdateHandler::instance()->triggerDeferedUpdates();
    const HeadlessEditor window(cf.controller.get());
    REQUIRE(window.frame() != nullptr);

    checkCompareShown(window, P::CompareMode::AB);  // the editor opens on the reported mode
    for (const P::CompareMode mode : {P::CompareMode::B, P::CompareMode::A, P::CompareMode::AB}) {
        reportCompareMode(controller, mode);
        checkCompareShown(window, mode);
    }
}

// ------------------------------------------------------------------------------
// Every editor window on its own (specs/krate-demo-phase27)
// ------------------------------------------------------------------------------

namespace {

namespace Hooks = ProfundumPluginTest::EditorWindowsHooksDetail;
namespace Probe = Krate::TestSupport::EditorWindowsProbeDetail;

constexpr int kMain = 0;
constexpr int kAdvanced = 1;
constexpr int kSections = 0;
constexpr int kModulation = 1;
constexpr int kSettings = 2;

void requireNoFindings(const Krate::TestSupport::EditorWindowsReport& report) {
    std::cout << report.text() << std::flush;
    REQUIRE(report.findings.empty());
}

void pickPage(const Probe::ProbeWindow& window, int page) {
    Hooks::pick(window.frame(), P::UI::kPageStripTag, static_cast<std::uint32_t>(page));
}

void pickTab(const Probe::ProbeWindow& window, int tab) {
    Hooks::pick(window.frame(), P::UI::kTabStripTag, static_cast<std::uint32_t>(tab));
}

/// The strip has this segment as its value, and draws it as the only selected one.
void checkSegment(const Probe::ProbeWindow& window, std::int32_t stripTag, int segment) {
    CAPTURE(stripTag);
    const auto& button = Hooks::sessionControl<VSTGUI::CSegmentButton>(window.frame(), stripTag);
    CHECK(std::cmp_equal(button.getSelectedSegment(), segment));
    CHECK(drawnSelected(button) == std::vector<std::size_t>{static_cast<std::size_t>(segment)});
}

/// The window shows this page and this tab of ADVANCED and no other, and both strips say so.
void checkShown(const Probe::ProbeWindow& window, int page, int tab) {
    CAPTURE(page, tab);
    const VSTGUI::CViewContainer& root = Hooks::containerAt(window.frame(), 0);
    CHECK(Hooks::containerAt(root, Hooks::kMainPageIndex).isVisible() == (page == kMain));
    const VSTGUI::CViewContainer& advanced = Hooks::containerAt(root, Hooks::kAdvancedPageIndex);
    CHECK(advanced.isVisible() == (page == kAdvanced));
    for (std::uint32_t i = 0; i < Hooks::kNumTabs; ++i) {
        CAPTURE(i);
        CHECK(Hooks::containerAt(advanced, Hooks::kFirstTabIndex + i).isVisible() == std::cmp_equal(i, tab));
    }
    checkSegment(window, P::UI::kPageStripTag, page);
    checkSegment(window, P::UI::kTabStripTag, tab);
}

/// A window that has just opened shows the page and the tab picked last, in whichever window. In a presentation build
/// every window starts on MAIN / SECTIONS, and that is then the last choice.
void checkNewWindow(const P::Controller& controller, const Probe::ProbeWindow& window, [[maybe_unused]] int page,
                    [[maybe_unused]] int tab) {
#if KRATE_PRESENTATION_API
    checkShown(window, kMain, kSections);
    CHECK(controller.activePage() == kMain);
    CHECK(controller.activeTab() == kSections);
#else
    checkShown(window, page, tab);
    CHECK(controller.activePage() == page);
    CHECK(controller.activeTab() == tab);
#endif
}

}  // namespace

TEST_CASE("Profundum_EditorWindows", "[profundum][controller][ui][editor-windows]") {
    requireNoFindings(Krate::TestSupport::checkEditorWindows(editorWindowsHooks()));
}

TEST_CASE("Profundum_EditorWindowsShort", "[profundum][controller][ui][editor-windows][lifecycle]") {
    requireNoFindings(Krate::TestSupport::checkEditorWindowsShort(editorWindowsHooks()));
}

TEST_CASE("Profundum_TwoInstances", "[profundum][controller][ui][editor-windows]") {
    requireNoFindings(Krate::TestSupport::checkTwoInstances(editorWindowsHooks()));
}

// A pick of a page or a tab changes the window in which it was made. A window that opens later starts on the last pick.
TEST_CASE("Profundum_LastChosenSelection", "[profundum][controller][ui][editor-windows]") {
    const Krate::TestSupport::EditorWindowsHooks hooks = editorWindowsHooks();
    const Probe::ProbeSession session(hooks);
    Probe::ProbeInstance instance(session);
    const P::Controller& controller = Hooks::asProfundum(instance.controller());
    const Probe::ProbeWindow& first = instance.open();
    const Probe::ProbeWindow& second = instance.open();
    instance.settle();
    checkShown(first, kMain, kSections);
    checkShown(second, kMain, kSections);

    pickPage(first, kAdvanced);
    pickTab(first, kModulation);
    CHECK(controller.activePage() == kAdvanced);
    CHECK(controller.activeTab() == kModulation);
    checkShown(first, kAdvanced, kModulation);
    checkShown(second, kMain, kSections);

    const Probe::ProbeWindow& third = instance.open();
    checkNewWindow(controller, third, kAdvanced, kModulation);
    checkShown(first, kAdvanced, kModulation);
    checkShown(second, kMain, kSections);

    {
        INFO("a tab pick keeps the page of its window, whatever page another window picked last");
        pickPage(second, kAdvanced);
        pickPage(first, kMain);
        pickTab(second, kSettings);
        checkShown(second, kAdvanced, kSettings);
        checkShown(first, kMain, kModulation);
    }
    {
        INFO("the pick made last counts, not the window that opened last");
        checkNewWindow(controller, instance.open(), kMain, kSettings);
        checkShown(second, kAdvanced, kSettings);
        checkShown(first, kMain, kModulation);
    }

    pickPage(second, kAdvanced);
    while (!instance.windows().empty())
        instance.close(*instance.windows().back());
    checkNewWindow(controller, instance.open(), kAdvanced, kSettings);
}

// X-ALL-1. VSTGUI ends no edit when a window closes in the middle of a drag, so the host never heard that it was over,
// and the open gesture stopped the sync request for as long as the controller lived.
TEST_CASE("Profundum_WindowClosesDuringADrag", "[profundum][controller][ui][editor-windows]") {
    constexpr Steinberg::Vst::ParamID kKnob = P::kFoldAmountId;
    Steinberg::Vst::HostApplication host;  // allocateMessage() works
    CountingConnectionPoint processor;
    ControllerFixture fixture{&host};
    P::Controller& controller = *fixture.controller;
    REQUIRE(controller.connect(&processor) == Steinberg::kResultOk);
    const auto requestsInOneTick = [&] {
        const int before = processor.notifications;
        controller.editorSyncTickForTest();
        return processor.notifications - before;
    };

    auto first = std::make_unique<HeadlessEditor>(&controller);
    auto second = std::make_unique<HeadlessEditor>(&controller);
    REQUIRE(requestsInOneTick() == 1);
    const auto knobs = controlsWithTag<P::OffsetRingKnob>(*first, static_cast<std::int32_t>(kKnob));
    REQUIRE_FALSE(knobs.empty());
    P::OffsetRingKnob& knob = *knobs.front();
    const double before = controller.getParamNormalized(kKnob);
    const VSTGUI::MouseEventButtonState left(VSTGUI::MouseButton::Left);
    const VSTGUI::CPoint centre = knob.getViewSize().getCenter();
    VSTGUI::MouseDownEvent down(centre, left);
    knob.dispatchEvent(down);
    VSTGUI::MouseMoveEvent move(centre + VSTGUI::CPoint(0, before < 0.5 ? -40 : 40), left);
    knob.dispatchEvent(move);
    const double dragged = controller.getParamNormalized(kKnob);
    REQUIRE(dragged != before);
    REQUIRE(fixture.handler.beginEdits[kKnob] == 1);
    REQUIRE(fixture.handler.endEdits[kKnob] == 0);
    REQUIRE(requestsInOneTick() == 0);  // R-6: none while a gesture is open

    first.reset();
    CHECK(fixture.handler.beginEdits[kKnob] == 1);
    CHECK(fixture.handler.endEdits[kKnob] == 1);
    CHECK(controller.getParamNormalized(kKnob) == dragged);
    CHECK(requestsInOneTick() == 1);

    second.reset();
    static_cast<void>(controller.disconnect(&processor));
}

}}  // namespace KRATE_UNITY_ID
