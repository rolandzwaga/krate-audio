// ==============================================================================
// Ruinae - every editor window on its own (specs/krate-demo-phase27)
// ==============================================================================
// The reports go to std::cout and not into INFO: red-run.mjs reads them line by line, and Catch2 wraps the lines of an
// INFO.
// ==============================================================================

#include "editor_windows_hooks.h"

#include "parameters/dropdown_mappings.h"
#include "processor/processor.h"

#include "pluginterfaces/base/funknownimpl.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstmessage.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <cstddef>
#include <cstdint>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using Krate::TestSupport::EditorWindowsProbeDetail::PageContainer;
using Krate::TestSupport::EditorWindowsProbeDetail::ProbeInstance;
using Krate::TestSupport::EditorWindowsProbeDetail::ProbeSession;
using Krate::TestSupport::EditorWindowsProbeDetail::ProbeTree;
using Krate::TestSupport::EditorWindowsProbeDetail::ProbeWindow;

namespace Hooks = RuinaeTest::EditorWindowsHooksDetail;

void requireNoFindings(const Krate::TestSupport::EditorWindowsReport& report) {
    std::cout << report.text() << std::flush;
    REQUIRE(report.findings.empty());
}

/// Shows a page of the main tab in every window.
void showTabEverywhere(ProbeInstance& instance, Hooks::Tab tab) {
    instance.setParameter(Ruinae::kMainTabTag, Hooks::tabValue(tab));
    instance.settle();
}

// Each order has a case. This one, in which no window closes, has the actions.
TEST_CASE("Ruinae_EditorWindows", "[ruinae][controller][ui][editor-windows]") {
    requireNoFindings(Krate::TestSupport::checkEditorWindows(editorWindowsHooks(),
                                                             Krate::TestSupport::EditorWindowsOrder::None));
}

TEST_CASE("Ruinae_EditorWindows_FirstCloses", "[ruinae][controller][ui][editor-windows]") {
    requireNoFindings(Krate::TestSupport::checkEditorWindows(editorWindowsHooks(),
                                                             Krate::TestSupport::EditorWindowsOrder::FirstCloses));
}

TEST_CASE("Ruinae_EditorWindows_SecondCloses", "[ruinae][controller][ui][editor-windows]") {
    requireNoFindings(Krate::TestSupport::checkEditorWindows(editorWindowsHooks(),
                                                             Krate::TestSupport::EditorWindowsOrder::SecondCloses));
}

TEST_CASE("Ruinae_EditorWindowsShort", "[ruinae][controller][ui][editor-windows][lifecycle]") {
    requireNoFindings(Krate::TestSupport::checkEditorWindowsShort(editorWindowsHooks()));
}

TEST_CASE("Ruinae_TwoInstances", "[ruinae][controller][ui][editor-windows]") {
    requireNoFindings(Krate::TestSupport::checkTwoInstances(editorWindowsHooks()));
}

// ------------------------------------------------------------------------------
// The processor is told of the first window and of the last one
// ------------------------------------------------------------------------------

/// The processor's side of the connection: keeps the "open" value of every EditorState message.
struct EditorStatePeer : Steinberg::U::Implements<Steinberg::U::Directly<Steinberg::Vst::IConnectionPoint>> {
    std::vector<Steinberg::int64> states;

    Steinberg::tresult PLUGIN_API connect(Steinberg::Vst::IConnectionPoint* /*other*/) override {
        return Steinberg::kResultOk;
    }
    Steinberg::tresult PLUGIN_API disconnect(Steinberg::Vst::IConnectionPoint* /*other*/) override {
        return Steinberg::kResultOk;
    }
    Steinberg::tresult PLUGIN_API notify(Steinberg::Vst::IMessage* message) override {
        if (message == nullptr || std::string(message->getMessageID()) != "EditorState")
            return Steinberg::kResultFalse;
        Steinberg::int64 open = -1;
        REQUIRE(message->getAttributes()->getInt("open", open) == Steinberg::kResultOk);
        states.push_back(open);
        return Steinberg::kResultOk;
    }
};

TEST_CASE("Ruinae_EditorStateMessages", "[ruinae][controller][ui][editor-windows]") {
    using Steinberg::Vst::EditController;

    // A controller makes its messages with the host's factory, so this one needs a host.
    Steinberg::Vst::HostApplication host;
    Krate::TestSupport::EditorWindowsHooks hooks = editorWindowsHooks();
    hooks.make = [&host](const Krate::TestSupport::TempPresetDirs& presets) {
        auto controller = Steinberg::owned(new Ruinae::Controller());
        REQUIRE(controller->initialize(&host) == Steinberg::kResultOk);
        controller->replacePresetManagerForTest(presets.user(), presets.factory());
        return Steinberg::IPtr<EditController>(controller);
    };
    const ProbeSession session(hooks);

    for (const bool firstCloses : {true, false}) {
        INFO((firstCloses ? "the first window closes first" : "the second window closes first"));
        EditorStatePeer processor;  // outlives the instance
        ProbeInstance instance(session);
        REQUIRE(instance.controller().connect(&processor) == Steinberg::kResultOk);
        const ProbeWindow& first = instance.open();
        CHECK(processor.states == std::vector<Steinberg::int64>{1});
        const ProbeWindow& second = instance.open();
        instance.settle();

        instance.close(firstCloses ? first : second);
        CHECK(processor.states == std::vector<Steinberg::int64>{1});
        instance.close(*instance.windows().front());
        CHECK(processor.states == std::vector<Steinberg::int64>{1, 0});
    }
}

// ------------------------------------------------------------------------------
// A drag in the modulation grid
// ------------------------------------------------------------------------------

/// Keeps every edit that reaches the host, in order.
struct RecordingHandler : Steinberg::U::Implements<Steinberg::U::Directly<Steinberg::Vst::IComponentHandler>> {
    enum class Call : std::uint8_t { Begin, Perform, End };
    struct Edit {
        Call call = Call::Begin;
        Steinberg::Vst::ParamID id = 0;
        double value = 0.0;
    };
    std::vector<Edit> edits;

    Steinberg::tresult PLUGIN_API beginEdit(Steinberg::Vst::ParamID id) override {
        edits.push_back({.call = Call::Begin, .id = id});
        return Steinberg::kResultOk;
    }
    Steinberg::tresult PLUGIN_API performEdit(Steinberg::Vst::ParamID id, Steinberg::Vst::ParamValue value) override {
        edits.push_back({.call = Call::Perform, .id = id, .value = value});
        return Steinberg::kResultOk;
    }
    Steinberg::tresult PLUGIN_API endEdit(Steinberg::Vst::ParamID id) override {
        edits.push_back({.call = Call::End, .id = id});
        return Steinberg::kResultOk;
    }
    Steinberg::tresult PLUGIN_API restartComponent(Steinberg::int32 /*flags*/) override {
        return Steinberg::kResultOk;
    }

    [[nodiscard]] int count(Call call) const {
        int calls = 0;
        for (const Edit& edit : edits)
            calls += edit.call == call ? 1 : 0;
        return calls;
    }
};

[[nodiscard]] Krate::Plugins::ModMatrixGrid& gridIn(const ProbeWindow& window) {
    return Hooks::onlyIn<Krate::Plugins::ModMatrixGrid>(window.frame());
}

/// The amount of the first route, dragged by the mouse in one grid.
class AmountDrag {
public:
    explicit AmountDrag(Krate::Plugins::ModMatrixGrid& grid) : grid_(&grid) {
        // Inside the slider of the first row: the tab bar is 24 high, with 2 below it.
        const VSTGUI::CRect size = grid.getViewSize();
        where_ = VSTGUI::CPoint(size.left + 178.0, size.top + 24.0 + 2.0 + 14.0);
        (void)grid_->onMouseDown(where_, VSTGUI::CButtonState(VSTGUI::kLButton));
    }
    void step() {
        where_.x += 4.0;
        (void)grid_->onMouseMoved(where_, VSTGUI::CButtonState(VSTGUI::kLButton));
    }
    void release() { (void)grid_->onMouseUp(where_, VSTGUI::CButtonState(VSTGUI::kLButton)); }

private:
    Krate::Plugins::ModMatrixGrid* grid_;
    VSTGUI::CPoint where_;
};

/// Two windows on the modulation page, with one route at amount 0. The other fields keep their defaults, which the grid
/// gives back exactly.
void openWithRoute(ProbeInstance& instance) {
    instance.setParameter(Ruinae::kModMatrixSlot0SourceId, 1.0 / (Ruinae::kModSourceCount - 1));
    instance.setParameter(Ruinae::kModMatrixSlot0AmountId, 0.5);
    instance.open();
    instance.open();
    showTabEverywhere(instance, Hooks::Tab::Mod);
    for (const auto& window : instance.windows()) {
        const Krate::Plugins::ModRoute route = gridIn(*window).getGlobalRoute(0);
        REQUIRE(route.active);
        REQUIRE(route.amount == Catch::Approx(0.0).margin(1e-6));
    }
}

TEST_CASE("Ruinae_GridDragIsOneGesture", "[ruinae][controller][ui][editor-windows]") {
    using Call = RecordingHandler::Call;

    const Krate::TestSupport::EditorWindowsHooks hooks = editorWindowsHooks();
    const ProbeSession session(hooks);
    RecordingHandler host;  // outlives the instance
    ProbeInstance instance(session);
    openWithRoute(instance);
    const ProbeWindow& first = *instance.windows().front();
    const ProbeWindow& second = *instance.windows().back();
    instance.controller().setComponentHandler(&host);

    AmountDrag drag(gridIn(first));

    SECTION("released") {
        constexpr int kSteps = 5;
        for (int step = 0; step < kSteps; ++step) {
            drag.step();
            instance.settle();
        }
        drag.release();
        instance.settle();

        REQUIRE(host.edits.size() == static_cast<std::size_t>(kSteps + 2));
        CHECK(host.edits.front().call == Call::Begin);
        CHECK(host.edits.back().call == Call::End);
        CHECK(host.count(Call::Perform) == kSteps);
        for (const RecordingHandler::Edit& edit : host.edits)
            CHECK(edit.id == Ruinae::kModMatrixSlot0AmountId);

        const double last = 2.0 * host.edits[static_cast<std::size_t>(kSteps)].value - 1.0;
        REQUIRE(last > 0.1);
        CHECK(gridIn(first).getGlobalRoute(0).amount == Catch::Approx(last).margin(1e-6));
        CHECK(gridIn(second).getGlobalRoute(0).amount == Catch::Approx(last).margin(1e-6));
    }

    SECTION("the window closes in the middle") {
        drag.step();
        drag.step();
        instance.settle();
        REQUIRE(host.count(Call::End) == 0);
        instance.close(first);
        CHECK(host.count(Call::Begin) == 1);
        CHECK(host.count(Call::End) == 1);
    }
}

// ------------------------------------------------------------------------------
// A route removed in the modulation grid
// ------------------------------------------------------------------------------

/// Gives the processor one voice route, as the controller's message does.
void sendVoiceRoute(Ruinae::Processor& processor, int slot, int source, double amount) {
    Steinberg::Vst::HostMessage message;
    message.setMessageID("VoiceModRouteUpdate");
    auto* attributes = message.getAttributes();
    attributes->setInt("slotIndex", slot);
    attributes->setInt("source", source);
    attributes->setInt("destination", 0);
    attributes->setFloat("amount", amount);
    attributes->setInt("curve", 0);
    attributes->setFloat("smoothMs", 0.0);
    attributes->setInt("scale", 2);
    attributes->setInt("bypass", 0);
    attributes->setInt("active", 1);
    REQUIRE(processor.notify(&message) == Steinberg::kResultOk);
}

// Of two routes the first is removed, in either window: the second takes its place, in the plugin and in both grids.
// The routes of the other window, which has not shifted them, must not be sent.
TEST_CASE("Ruinae_RemovedRouteIsTheOneInItsWindow", "[ruinae][controller][ui][editor-windows]") {
    // The voice routes go to the processor in messages, which the host's factory makes.
    Steinberg::Vst::HostApplication host;
    Krate::TestSupport::EditorWindowsHooks hooks = editorWindowsHooks();
    hooks.make = [&host](const Krate::TestSupport::TempPresetDirs& presets) {
        auto controller = Steinberg::owned(new Ruinae::Controller());
        REQUIRE(controller->initialize(&host) == Steinberg::kResultOk);
        controller->replacePresetManagerForTest(presets.user(), presets.factory());
        return Steinberg::IPtr<Steinberg::Vst::EditController>(controller);
    };
    const ProbeSession session(hooks);

    const bool inFirst = GENERATE(true, false);
    INFO((inFirst ? "removed in the first window" : "removed in the second window"));
    const auto processor = std::make_unique<Ruinae::Processor>();  // outlives the instance
    REQUIRE(processor->initialize(&host) == Steinberg::kResultOk);
    {
        ProbeInstance instance(session);
        openWithRoute(instance);
        const ProbeWindow& pressed = inFirst ? *instance.windows().front() : *instance.windows().back();
        auto& controller = instance.controller();

        SECTION("global") {
            const auto secondSource = static_cast<Steinberg::Vst::ParamID>(Krate::Plugins::modSlotSourceId(1));
            instance.setParameter(secondSource, 2.0 / (Ruinae::kModSourceCount - 1));
            instance.settle();
            gridIn(pressed).removeRoute(0);
            instance.settle();

            CHECK(controller.getParamNormalized(Ruinae::kModMatrixSlot0SourceId) ==
                  Catch::Approx(2.0 / (Ruinae::kModSourceCount - 1)).margin(1e-6));
            CHECK(controller.getParamNormalized(secondSource) == 0.0);
            for (const auto& window : instance.windows()) {
                CHECK(gridIn(*window).getActiveRouteCount(0) == 1);
                CHECK(gridIn(*window).getGlobalRoute(0).source == 1);
            }
        }

        SECTION("voice") {
            REQUIRE(controller.connect(processor.get()) == Steinberg::kResultOk);
            REQUIRE(processor->connect(&controller) == Steinberg::kResultOk);
            sendVoiceRoute(*processor, 0, 1, 0.25);
            sendVoiceRoute(*processor, 1, 2, 0.75);
            for (const auto& window : instance.windows())
                REQUIRE(gridIn(*window).getActiveRouteCount(1) == 2);

            gridIn(pressed).setActiveTab(1);
            gridIn(pressed).removeRoute(0);

            // What the processor has comes back in its answer, which the controller keeps.
            const auto& kept = Hooks::asRuinae(controller).cachedVoiceRouteForTest(0);
            CHECK(kept.active);
            CHECK(kept.amount == Catch::Approx(0.75).margin(1e-6));
            CHECK_FALSE(Hooks::asRuinae(controller).cachedVoiceRouteForTest(1).active);
            for (const auto& window : instance.windows()) {
                CHECK(gridIn(*window).getActiveRouteCount(1) == 1);
                CHECK(gridIn(*window).getVoiceRoute(0).amount == Catch::Approx(0.75).margin(1e-6));
            }
            processor->disconnect(&controller);
            controller.disconnect(processor.get());
        }
    }
    processor->terminate();
}

// ------------------------------------------------------------------------------
// Copy and paste of a lane
// ------------------------------------------------------------------------------

TEST_CASE("Ruinae_ClipboardAcrossWindows", "[ruinae][controller][ui][editor-windows]") {
    const Krate::TestSupport::EditorWindowsHooks hooks = editorWindowsHooks();
    const ProbeSession session(hooks);
    ProbeInstance instance(session);
    instance.loadState(1);  // the two lanes differ in it, also in their lengths
    const ProbeWindow& first = instance.open();
    const ProbeWindow& second = instance.open();
    showTabEverywhere(instance, Hooks::Tab::Seq);
    REQUIRE_FALSE(Hooks::pasteIsOffered(first.frame()));
    REQUIRE_FALSE(Hooks::pasteIsOffered(second.frame()));
    const std::vector<float> copied = Hooks::laneValues(Hooks::barLaneIn(first.frame(), Hooks::kVelocityLane));
    REQUIRE(Hooks::laneValues(Hooks::barLaneIn(second.frame(), Hooks::kGateLane)).size() != copied.size());

    REQUIRE(static_cast<bool>(Hooks::laneHeaderIn(first.frame(), Hooks::kVelocityLane).copyCallbackForTest()));
    Hooks::copyLane(first.frame());
    instance.settle();
    CHECK(Hooks::pasteIsOffered(first.frame()));
    CHECK(Hooks::pasteIsOffered(second.frame()));

    Hooks::pasteLane(second.frame());
    instance.settle();
    for (const ProbeWindow* window : {&first, &second}) {
        INFO((window == &first ? "the first window" : "the second window"));
        const std::vector<float> pasted = Hooks::laneValues(Hooks::barLaneIn(window->frame(), Hooks::kGateLane));
        CHECK(pasted.size() == copied.size());
        for (std::size_t step = 0; step < pasted.size() && step < copied.size(); ++step) {
            INFO("step " << step);
            CHECK(pasted[step] == Catch::Approx(copied[step]).margin(1e-4));
        }
    }

    // The window that opened last goes, so the one that a controller with one set of views would hold.
    instance.close(second);
    instance.settle();
    CHECK(Hooks::pasteIsOffered(first.frame()));
    const ProbeWindow& later = instance.open();
    instance.settle();
    CHECK(Hooks::pasteIsOffered(later.frame()));

    while (!instance.windows().empty())
        instance.close(*instance.windows().back());
    const ProbeWindow& afterLastClose = instance.open();
    instance.settle();
    CHECK_FALSE(Hooks::pasteIsOffered(afterLastClose.frame()));
}

// X-RU-3. A right click on the header of a lane opens no menu, so nothing can be copied or pasted: the lanes keep the
// callbacks to themselves, and a header without them opens none (ArpLaneHeader::handleRightClick).
TEST_CASE("Ruinae_LaneHeadersOfferCopyAndPaste", "[ruinae][controller][ui][editor-windows]") {
    const Krate::TestSupport::EditorWindowsHooks hooks = editorWindowsHooks();
    const ProbeSession session(hooks);
    ProbeInstance instance(session);
    const ProbeWindow& window = instance.open();
    showTabEverywhere(instance, Hooks::Tab::Seq);
    for (std::size_t lane = 0; lane < Hooks::kLanes; ++lane) {
        INFO("lane " << lane);
        const Krate::Plugins::ArpLaneHeader& header = Hooks::laneHeaderIn(window.frame(), lane);
        REQUIRE_FALSE(header.isPasteEnabled());
        CHECK(static_cast<bool>(header.copyCallbackForTest()));
        CHECK(static_cast<bool>(header.pasteCallbackForTest()));
    }

    REQUIRE(static_cast<bool>(Hooks::laneHeaderIn(window.frame(), Hooks::kVelocityLane).copyCallbackForTest()));
    Hooks::copyLane(window.frame());
    instance.settle();
    for (std::size_t lane = 0; lane < Hooks::kLanes; ++lane) {
        INFO("lane " << lane);
        CHECK(Hooks::laneHeaderIn(window.frame(), lane).isPasteEnabled());
    }
}

// ------------------------------------------------------------------------------
// The settings drawer
// ------------------------------------------------------------------------------

void checkDrawer(const ProbeWindow& window, bool open) {
    CHECK(Hooks::drawerIsOpen(window.frame()) == open);
    CHECK(Hooks::gearIsOn(window.frame()) == open);
}

TEST_CASE("Ruinae_NewWindowStartsAnew", "[ruinae][controller][ui][editor-windows]") {
    const Krate::TestSupport::EditorWindowsHooks hooks = editorWindowsHooks();
    const ProbeSession session(hooks);
    ProbeInstance instance(session);
    const ProbeWindow& first = instance.open();
    instance.settle();
    REQUIRE_FALSE(Hooks::drawerIsOpen(first.frame()));
    REQUIRE_FALSE(Hooks::gearIsOn(first.frame()));

    Hooks::pressGear(first.frame());
    instance.settle();
    REQUIRE(Hooks::drawerIsOpen(first.frame()));
    REQUIRE(Hooks::gearIsOn(first.frame()));

    const ProbeWindow& second = instance.open();
    checkDrawer(second, false);
    checkDrawer(first, true);
    instance.settle();
    checkDrawer(second, false);
    checkDrawer(first, true);

    // It starts closed for its own gear too: the first press opens.
    Hooks::pressGear(second.frame());
    instance.settle();
    checkDrawer(second, true);
    checkDrawer(first, true);
}

// ------------------------------------------------------------------------------
// The tabs that are parameters
// ------------------------------------------------------------------------------

/// The container that the control with this tag rules.
[[nodiscard]] PageContainer containerOf(const ProbeWindow& window, std::int32_t tag) {
    std::vector<PageContainer> found = Krate::TestSupport::EditorWindowsProbeDetail::findPages(window.frame());
    std::erase_if(found, [tag](const PageContainer& container) { return container.controlTag != tag; });
    INFO("the page container of tag " << tag);
    REQUIRE(found.size() == 1);
    return found.front();
}

/// Presses the next segment of the control in `pressed`. Both windows show the old page before and the new one after.
/// The containers follow by themselves: nothing here sets an index.
void pressNextAndCheck(const ProbeWindow& pressed, const ProbeWindow& other, std::int32_t tag) {
    INFO("tag " << tag);
    const PageContainer before = containerOf(pressed, tag);
    REQUIRE(before.pages >= 2);
    const std::int32_t oldPage = before.container->getCurrentViewIndex();
    const std::int32_t newPage = (oldPage + 1) % before.pages;
    const float oldValue = static_cast<float>(oldPage) / static_cast<float>(before.pages - 1);
    const float newValue = static_cast<float>(newPage) / static_cast<float>(before.pages - 1);
    for (const ProbeWindow* window : {&pressed, &other}) {
        REQUIRE(containerOf(*window, tag).container->getCurrentViewIndex() == oldPage);
        REQUIRE(Hooks::controlIn<VSTGUI::CControl>(window->frame(), tag).getValueNormalized() ==
                Catch::Approx(oldValue).margin(1e-6));
    }

    auto& control = Hooks::controlIn<VSTGUI::CControl>(pressed.frame(), tag);
    control.beginEdit();
    control.setValueNormalized(newValue);
    control.valueChanged();
    control.endEdit();
    Krate::TestSupport::EditorWindowsProbeDetail::flushUpdates();

    for (const ProbeWindow* window : {&pressed, &other}) {
        INFO((window == &pressed ? "the pressed window" : "the other window"));
        CHECK(containerOf(*window, tag).container->getCurrentViewIndex() == newPage);
        CHECK(Hooks::controlIn<VSTGUI::CControl>(window->frame(), tag).getValueNormalized() ==
              Catch::Approx(newValue).margin(1e-6));
    }
}

TEST_CASE("Ruinae_ParameterTabsInBothWindows", "[ruinae][controller][ui][editor-windows]") {
    const Krate::TestSupport::EditorWindowsHooks hooks = editorWindowsHooks();
    const ProbeSession session(hooks);
    ProbeInstance instance(session, ProbeTree::Attached);
    const ProbeWindow& first = instance.open();
    const ProbeWindow& second = instance.open();

    // The Sound page is the first one, and the Mod page the next.
    for (const std::int32_t tag : {static_cast<std::int32_t>(Ruinae::kFilterViewModeTag),
                                   static_cast<std::int32_t>(Ruinae::kDistortionViewModeTag)}) {
        pressNextAndCheck(first, second, tag);
        pressNextAndCheck(second, first, tag);
    }
    pressNextAndCheck(first, second, Ruinae::kMainTabTag);
    pressNextAndCheck(first, second, Ruinae::kModSourceViewModeTag);
    pressNextAndCheck(second, first, Ruinae::kModSourceViewModeTag);
    pressNextAndCheck(second, first, Ruinae::kMainTabTag);
}

// ------------------------------------------------------------------------------
// A page that is built after its parameter moved. One window shows it too, so the comparison of two windows cannot.
// ------------------------------------------------------------------------------

/// The rows of voices 2 to 4 are dimmed. They are the children 17 to 19 of the fieldset.
[[nodiscard]] std::vector<float> optionalVoiceRowAlphas(const ProbeWindow& window) {
    const auto& harmonizer = Hooks::fieldsetIn(window.frame(), "HARMONIZER");
    std::vector<float> alphas;
    for (const std::uint32_t row : {17U, 18U, 19U}) {
        const VSTGUI::CView* const view = harmonizer.getView(row);
        REQUIRE(view != nullptr);
        alphas.push_back(view->getAlphaValue());
    }
    return alphas;
}

TEST_CASE("Ruinae_HarmonizerRowsDimmedAtOpen", "[ruinae][controller][ui][editor-windows]") {
    const std::vector<float> allDimmed = {0.3F, 0.3F, 0.3F};
    const Krate::TestSupport::EditorWindowsHooks hooks = editorWindowsHooks();
    const ProbeSession session(hooks);
    ProbeInstance instance(session);
    const ProbeWindow& window = instance.open();
    instance.setParameter(Ruinae::kHarmonizerNumVoicesId, 1.0);
    showTabEverywhere(instance, Hooks::Tab::Fx);
    REQUIRE(optionalVoiceRowAlphas(window) == std::vector<float>{1.0F, 1.0F, 1.0F});
    instance.setParameter(Ruinae::kHarmonizerNumVoicesId, 0.0);
    instance.settle();
    REQUIRE(optionalVoiceRowAlphas(window) == allDimmed);

    showTabEverywhere(instance, Hooks::Tab::Sound);
    showTabEverywhere(instance, Hooks::Tab::Fx);
    CHECK(optionalVoiceRowAlphas(window) == allDimmed);
}

TEST_CASE("Ruinae_EuclideanOverlayAtOpen", "[ruinae][controller][ui][editor-windows]") {
    const Krate::TestSupport::EditorWindowsHooks hooks = editorWindowsHooks();
    const ProbeSession session(hooks);
    ProbeInstance instance(session);
    const ProbeWindow& window = instance.open();
    instance.setParameter(Ruinae::kArpEuclideanEnabledId, 0.0);
    showTabEverywhere(instance, Hooks::Tab::Seq);
    REQUIRE_FALSE(Hooks::barLaneIn(window.frame(), Hooks::kVelocityLane).isEuclideanEnabled());
    instance.setParameter(Ruinae::kArpEuclideanEnabledId, 1.0);
    instance.settle();
    REQUIRE(Hooks::barLaneIn(window.frame(), Hooks::kVelocityLane).isEuclideanEnabled());

    showTabEverywhere(instance, Hooks::Tab::Sound);
    showTabEverywhere(instance, Hooks::Tab::Seq);
    CHECK(Hooks::barLaneIn(window.frame(), Hooks::kVelocityLane).isEuclideanEnabled());
}

}} // namespace KRATE_UNITY_ID
