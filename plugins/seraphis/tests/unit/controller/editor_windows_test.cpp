// ==============================================================================
// Seraphis - what a user does in one editor window, or in two at once
// ==============================================================================
// A host may show two editor windows of one plugin instance. The controller kept one set of view pointers for both:
// the first window's handle and tabs moved the second one's drawer, and closing either window left the other dead.
// The same cases hold for one window: the drawer handle's chevron, the slot bar of a reopened editor, and the number
// of edits the host hears for one mouse move (fixed 2026-12-27).
//
// Every case works on the real controls of the built tree. The preset browser's cases are the shared probe's
// (editor_lifecycle_test.cpp, Seraphis_PresetBrowserPerEditor).
//
// The editor windows probe (specs/krate-demo-phase27) compares whole windows. Its reports go to std::cout and not into
// INFO, because Catch2 wraps the lines of an INFO.
// ==============================================================================

#include "controller/controller.h"
#include "plugin_ids.h"
#include "ui/cloud_view.h"
#include "ui/drawer_container.h"
#include "ui/edit_sub_controller.h"

#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "public.sdk/source/common/pluginview.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/cviewcontainer.h"
#include "vstgui/lib/events.h"
#include "vstgui/plugin-bindings/vst3editor.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <iostream>
#include <memory>
#include <string>
#include <thread>
#include <vector>

// LAST on purpose, as in custom_view_test.cpp: it pulls <windows.h> in on Windows.
#include <editor_lifecycle_harness.h>
#include "editor_windows_hooks.h"

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

using Seraphis::UI::CloudView;
using Seraphis::UI::DrawerContainer;

/// A headless editor; closes when it goes out of scope.
class Window {
public:
    explicit Window(Seraphis::Controller& controller) {
        Krate::TestSupport::ensureVstguiInitialized();
        const std::string uidesc = std::string(SERAPHIS_RESOURCES_DIR) + "/editor.uidesc";
        editor_ = new VSTGUI::VST3Editor(&controller, "editor", uidesc.c_str());
        Steinberg::IPlugView* view = editor_;
        REQUIRE(view->attached(nullptr, Krate::TestSupport::nativePlatformType()) == Steinberg::kResultTrue);
        REQUIRE(editor_->getFrame() != nullptr);
    }
    ~Window() {
        Steinberg::IPlugView* view = editor_;
        view->removed();  // -> willClose
        view->release();
    }
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;
    Window(Window&&) = delete;
    Window& operator=(Window&&) = delete;

    /// The one view of type T for which `matches` holds.
    template <typename T, typename Predicate>
    [[nodiscard]] T& only(Predicate matches) const {
        std::vector<T*> all;
        editor_->getFrame()->getChildViewsOfType<T>(all, true);
        std::erase_if(all, [&matches](const T* view) { return !matches(*view); });
        REQUIRE(all.size() == 1);
        return *all.front();
    }
    [[nodiscard]] VSTGUI::CControl& control(std::int32_t tag) const {
        INFO("the control with tag " << tag);
        return only<VSTGUI::CControl>([tag](const VSTGUI::CControl& candidate) { return candidate.getTag() == tag; });
    }
    [[nodiscard]] DrawerContainer& drawer() const {
        return only<DrawerContainer>([](const DrawerContainer&) { return true; });
    }
    [[nodiscard]] CloudView& cloud() const {
        return only<CloudView>([](const CloudView&) { return true; });
    }

    /// A user's edit of the control, in the order a mouse edit reports it.
    void edit(std::int32_t tag, float normalized) const {
        VSTGUI::CControl& target = control(tag);
        target.beginEdit();
        target.setValueNormalized(normalized);
        target.valueChanged();
        target.endEdit();
    }
    void pressHandle() const {
        const bool down = control(Seraphis::UI::kDrawerHandleTag).getValueNormalized() >= 0.5F;
        edit(Seraphis::UI::kDrawerHandleTag, down ? 0.0F : 1.0F);  // a ToggleButton flips its own value
    }
    void pressTab(int tab) const {
        edit(Seraphis::UI::kTabBarTag, static_cast<float>(tab) / static_cast<float>(Seraphis::UI::kSessionTabCount - 1));
    }
    void pressSlot(int slot) const {
        edit(Seraphis::UI::kSlotBarTag,
             static_cast<float>(slot) / static_cast<float>(Seraphis::UI::kSessionSlotCount - 1));
    }
    [[nodiscard]] bool chevronShowsOpen() const {
        return control(Seraphis::UI::kDrawerHandleTag).getValueNormalized() >= 0.5F;
    }

private:
    VSTGUI::VST3Editor* editor_ = nullptr;
};

void checkSlotShown(const Window& window, int slot) {
    CHECK(window.cloud().selectedSlot() == slot);
    CHECK(window.control(Seraphis::UI::kSlotBarTag).getValueNormalized() ==
          Catch::Approx(static_cast<float>(slot) / 3.0F).margin(1e-6));
}

/// The host's component handler: every edit call, in order.
struct HostRecorder final : Steinberg::Vst::IComponentHandler {
    struct Call {
        char kind;  // 'b', 'p', 'e'
        Steinberg::Vst::ParamID id;
        Steinberg::Vst::ParamValue value;
    };
    std::vector<Call> calls;

    Steinberg::tresult PLUGIN_API beginEdit(Steinberg::Vst::ParamID id) override {
        calls.push_back({.kind = 'b', .id = id, .value = 0.0});
        return Steinberg::kResultOk;
    }
    Steinberg::tresult PLUGIN_API performEdit(Steinberg::Vst::ParamID id, Steinberg::Vst::ParamValue value) override {
        calls.push_back({.kind = 'p', .id = id, .value = value});
        return Steinberg::kResultOk;
    }
    Steinberg::tresult PLUGIN_API endEdit(Steinberg::Vst::ParamID id) override {
        calls.push_back({.kind = 'e', .id = id, .value = 0.0});
        return Steinberg::kResultOk;
    }
    Steinberg::tresult PLUGIN_API restartComponent(Steinberg::int32 /*flags*/) override { return Steinberg::kResultOk; }
    Steinberg::tresult PLUGIN_API queryInterface(const Steinberg::TUID /*iid*/, void** obj) override {
        *obj = nullptr;
        return Steinberg::kNoInterface;
    }
    // On the stack for the whole case.
    Steinberg::uint32 PLUGIN_API addRef() override { return 1; }
    Steinberg::uint32 PLUGIN_API release() override { return 1; }
};

}  // namespace

TEST_CASE("Seraphis_DrawerHandleShowsWhereTheDrawerIs", "[seraphis][controller][ui]") {
    Seraphis::Controller controller;
    REQUIRE(controller.initialize(nullptr) == Steinberg::kResultOk);
    {
        const Window window(controller);
        REQUIRE_FALSE(window.drawer().isOpen());
        CHECK_FALSE(window.chevronShowsOpen());

        // A tab opens the collapsed drawer, so the handle turns too. It used to stay as it was, and the next press
        // of the handle then closed the drawer while the chevron turned to "open".
        window.pressTab(2);
        CHECK(window.drawer().isOpen());
        CHECK(window.chevronShowsOpen());

        window.pressHandle();
        CHECK_FALSE(window.drawer().isOpen());
        CHECK_FALSE(window.chevronShowsOpen());

        window.pressHandle();
        CHECK(window.drawer().isOpen());
        CHECK(window.chevronShowsOpen());
    }
    controller.terminate();
}

TEST_CASE("Seraphis_SlotBarShowsTheSelectedSlot", "[seraphis][controller][ui]") {
    Seraphis::Controller controller;
    REQUIRE(controller.initialize(nullptr) == Steinberg::kResultOk);
    {
        const Window window(controller);
        checkSlotShown(window, 0);
        window.pressSlot(2);
        REQUIRE(controller.selectedSlot() == 2);
        checkSlotShown(window, 2);
    }
    {
        INFO("the editor opens again: edits still go to slot C, so it shows slot C");
        const Window reopened(controller);
        REQUIRE(controller.selectedSlot() == 2);
        checkSlotShown(reopened, 2);

        INFO("a slot picked in one window shows in that window, and in one that opens later");
        const Window second(controller);
        checkSlotShown(second, 2);
        const std::size_t sent = controller.editMessageSendCountForTest();
        reopened.pressSlot(1);
        CHECK(controller.editMessageSendCountForTest() == sent + 1);  // one message for one pick
        checkSlotShown(reopened, 1);
        checkSlotShown(second, 2);
        const Window third(controller);
        checkSlotShown(third, 1);
        checkSlotShown(second, 2);
    }
    controller.terminate();
}

TEST_CASE("Seraphis_TwoEditorWindowsAreIndependent", "[seraphis][controller][ui][lifecycle]") {
    Seraphis::Controller controller;
    REQUIRE(controller.initialize(nullptr) == Steinberg::kResultOk);

    for (const bool firstClosesFirst : {true, false}) {
        INFO((firstClosesFirst ? "the first window closes first" : "the second window closes first"));
        auto first = std::make_unique<Window>(controller);
        auto second = std::make_unique<Window>(controller);

        first->pressTab(3);
        CHECK(first->drawer().isOpen());
        CHECK(first->drawer().activeTab() == 3);
        CHECK_FALSE(second->drawer().isOpen());
        CHECK(second->drawer().activeTab() == 0);

        second->pressHandle();
        CHECK(second->drawer().isOpen());
        first->pressHandle();
        CHECK_FALSE(first->drawer().isOpen());
        CHECK(second->drawer().isOpen());

        first->edit(Seraphis::UI::kModeToggleTag, 1.0F);
        CHECK(first->cloud().mode() == CloudView::Mode::Edit);
        CHECK(second->cloud().mode() == CloudView::Mode::Observe);

        (firstClosesFirst ? first : second).reset();
        const Window& staying = firstClosesFirst ? *second : *first;
        const bool wasOpen = staying.drawer().isOpen();
        staying.pressHandle();
        CHECK(staying.drawer().isOpen() == !wasOpen);
        staying.pressTab(5);
        CHECK(staying.drawer().isOpen());
        CHECK(staying.drawer().activeTab() == 5);
        staying.edit(Seraphis::UI::kModeToggleTag, 1.0F);
        CHECK(staying.cloud().mode() == CloudView::Mode::Edit);
        staying.pressSlot(firstClosesFirst ? 3 : 1);
        checkSlotShown(staying, firstClosesFirst ? 3 : 1);
    }
    CHECK(controller.drawerForTest() == nullptr);
    CHECK(controller.subControllerInstanceCountForTest() == 0);
    controller.terminate();
}

TEST_CASE("Seraphis_OneMouseEditReachesTheHostOnce", "[seraphis][controller][ui]") {
    HostRecorder host;
    Seraphis::Controller controller;
    REQUIRE(controller.initialize(nullptr) == Steinberg::kResultOk);
    REQUIRE(controller.setComponentHandler(&host) == Steinberg::kResultTrue);
    {
        const Window window(controller);
        window.edit(static_cast<std::int32_t>(Seraphis::kMacroDreamId), 0.3F);
        REQUIRE(host.calls.size() == 3);
        CHECK(host.calls[0].kind == 'b');
        CHECK(host.calls[1].kind == 'p');
        CHECK(host.calls[1].value == Catch::Approx(0.3).margin(1e-6));
        CHECK(host.calls[2].kind == 'e');
        for (const HostRecorder::Call& call : host.calls) {
            CHECK(call.id == Seraphis::kMacroDreamId);
        }
        CHECK(controller.getParamNormalized(Seraphis::kMacroDreamId) == Catch::Approx(0.3).margin(1e-6));
    }
    controller.setComponentHandler(nullptr);
    controller.terminate();
}

// ------------------------------------------------------------------------------
// Every editor window on its own (specs/krate-demo-phase27)
// ------------------------------------------------------------------------------

namespace {

namespace Hooks = SeraphisTest::EditorWindowsHooksDetail;
namespace Probe = Krate::TestSupport::EditorWindowsProbeDetail;
using Krate::DSP::SpectralState;

void requireNoFindings(const Krate::TestSupport::EditorWindowsReport& report) {
    std::cout << report.text() << std::flush;
    REQUIRE(report.findings.empty());
}

[[nodiscard]] bool sameState(const SpectralState& a, const SpectralState& b) {
    return a.numPartials == b.numPartials && a.ratios == b.ratios && a.amplitudes == b.amplitudes &&
           a.tiltDbPerOct == b.tiltDbPerOct && a.inharmonicity == b.inharmonicity;
}

void checkSlotShown(const Probe::ProbeWindow& window, int slot) {
    CHECK(Hooks::only<CloudView>(window.frame()).selectedSlot() == slot);
    CHECK(Hooks::sessionControl(window.frame(), Seraphis::UI::kSlotBarTag).getValueNormalized() ==
          Catch::Approx(static_cast<float>(slot) / 3.0F).margin(1e-6));
}

/// The last message is of this kind and for this slot.
void checkLastMessage(const Seraphis::Controller& controller, int kind, int slot) {
    INFO("a message of kind " << kind << " for slot " << slot);
    const int sentKind = controller.lastSentEditMessageForTest().kind;
    const int sentSlot = controller.lastSentEditMessageForTest().slot;
    CHECK(sentKind == kind);
    CHECK(sentSlot == slot);
}

void turn(VSTGUI::CControl& control, float normalized) {
    control.setValueNormalized(normalized);
    control.valueChanged();
}

/// A Tilt gesture in the window: each of its messages is for `slot`.
void tiltIn(const Probe::ProbeWindow& window, const Seraphis::Controller& controller, float normalized, int slot) {
    VSTGUI::CControl& tilt = Hooks::sessionControl(window.frame(), Seraphis::UI::kTiltTag);
    const std::size_t sent = controller.editMessageSendCountForTest();
    tilt.beginEdit();
    turn(tilt, normalized);
    REQUIRE(controller.editMessageSendCountForTest() == sent + 1);
    checkLastMessage(controller, 5, slot);
    tilt.endEdit();
    REQUIRE(controller.editMessageSendCountForTest() == sent + 2);
    checkLastMessage(controller, 5, slot);
}

/// A Blend gesture in the window: each of its messages is for `slot`, and blends toward `toward`.
void blendIn(const Probe::ProbeWindow& window, const Seraphis::Controller& controller, float normalized, int slot,
             int toward) {
    VSTGUI::CControl& blend = Hooks::sessionControl(window.frame(), Seraphis::UI::kBlendTag);
    const auto checkMessage = [&controller, slot, toward](int kind) {
        checkLastMessage(controller, kind, slot);
        CHECK(controller.lastSentEditMessageForTest().b == static_cast<float>(toward));
    };
    const std::size_t sent = controller.editMessageSendCountForTest();
    blend.beginEdit();
    REQUIRE(controller.editMessageSendCountForTest() == sent + 1);
    checkMessage(7);
    turn(blend, normalized);
    REQUIRE(controller.editMessageSendCountForTest() == sent + 2);
    checkMessage(4);
    blend.endEdit();
    REQUIRE(controller.editMessageSendCountForTest() == sent + 3);
    checkMessage(4);
}

}  // namespace

TEST_CASE("Seraphis_EditorWindows", "[seraphis][controller][ui][editor-windows]") {
    requireNoFindings(Krate::TestSupport::checkEditorWindows(editorWindowsHooks()));
}

TEST_CASE("Seraphis_EditorWindowsShort", "[seraphis][controller][ui][editor-windows][lifecycle]") {
    requireNoFindings(Krate::TestSupport::checkEditorWindowsShort(editorWindowsHooks()));
}

TEST_CASE("Seraphis_TwoInstances", "[seraphis][controller][ui][editor-windows]") {
    requireNoFindings(Krate::TestSupport::checkTwoInstances(editorWindowsHooks()));
}

// The processor sends cloud frames while a window is open: it hears of the first open and of the last close only.
TEST_CASE("Seraphis_GateMessages", "[seraphis][controller][ui][editor-windows]") {
    const Krate::TestSupport::EditorWindowsHooks hooks = editorWindowsHooks();
    const Probe::ProbeSession session(hooks);

    for (const bool firstCloses : {true, false}) {
        INFO("the " << (firstCloses ? "first" : "second") << " window closes first");
        Probe::ProbeInstance instance(session);
        const Seraphis::Controller& controller = Hooks::asSeraphis(instance.controller());
        const std::size_t before = controller.editMessageSendCountForTest();

        const Probe::ProbeWindow& first = instance.open();
        instance.settle();
        REQUIRE(controller.editMessageSendCountForTest() == before + 1);
        checkLastMessage(controller, 0, 0);
        CHECK(controller.lastSentEditMessageForTest().a == 1.0F);

        const Probe::ProbeWindow& second = instance.open();
        instance.settle();
        CHECK(controller.editMessageSendCountForTest() == before + 1);

        instance.close(firstCloses ? first : second);
        CHECK(controller.editMessageSendCountForTest() == before + 1);
        CHECK(controller.lastSentEditMessageForTest().a == 1.0F);

        instance.close(firstCloses ? second : first);
        REQUIRE(controller.editMessageSendCountForTest() == before + 2);
        checkLastMessage(controller, 0, 0);
        CHECK(controller.lastSentEditMessageForTest().a == 0.0F);
    }
}

// One instance has one gesture. It belongs to the window in which it began: the close of another window leaves it
// alone, and the close of its own window ends it.
TEST_CASE("Seraphis_GestureOutlivesTheOtherWindow", "[seraphis][controller][ui][editor-windows]") {
    const Krate::TestSupport::EditorWindowsHooks hooks = editorWindowsHooks();
    const Probe::ProbeSession session(hooks);

    for (const bool inFirst : {true, false}) {
        INFO("the gesture is in the " << (inFirst ? "first" : "second") << " window");
        Probe::ProbeInstance instance(session);
        const Seraphis::Controller& controller = Hooks::asSeraphis(instance.controller());
        const Probe::ProbeWindow& first = instance.open();
        const Probe::ProbeWindow& second = instance.open();
        instance.settle();
        const Probe::ProbeWindow& leading = inFirst ? first : second;
        VSTGUI::CControl& tilt = Hooks::sessionControl(leading.frame(), Seraphis::UI::kTiltTag);

        tilt.beginEdit();
        turn(tilt, 0.6F);
        REQUIRE(controller.editGestureActiveForTest());
        const std::size_t sent = controller.editMessageSendCountForTest();
        const float firstValue = controller.lastSentEditMessageForTest().a;

        instance.close(inFirst ? second : first);
        CHECK(controller.editMessageSendCountForTest() == sent);
        REQUIRE(controller.editGestureActiveForTest());

        std::this_thread::sleep_for(Seraphis::kEditThrottleInterval);  // so that the next value is not held back
        turn(tilt, 0.7F);
        REQUIRE(controller.editMessageSendCountForTest() == sent + 1);
        checkLastMessage(controller, 5, 0);
        CHECK(controller.lastSentEditMessageForTest().a > firstValue);

        tilt.endEdit();
        CHECK(controller.editMessageSendCountForTest() == sent + 2);
        CHECK_FALSE(controller.editGestureActiveForTest());
        CHECK(controller.slotMirror(0).tiltDbPerOct == Catch::Approx(4.8F).margin(1e-3));  // -12 + 0.7 * 24
    }

    for (const bool inFirst : {true, false}) {
        INFO("the " << (inFirst ? "first" : "second") << " window closes in the middle of its own gesture");
        Probe::ProbeInstance instance(session);
        const Seraphis::Controller& controller = Hooks::asSeraphis(instance.controller());
        const Probe::ProbeWindow& first = instance.open();
        const Probe::ProbeWindow& second = instance.open();
        instance.settle();
        const Probe::ProbeWindow& leading = inFirst ? first : second;

        VSTGUI::CControl& tilt = Hooks::sessionControl(leading.frame(), Seraphis::UI::kTiltTag);
        tilt.beginEdit();
        turn(tilt, 0.6F);
        REQUIRE(controller.editGestureActiveForTest());
        instance.close(leading);
        CHECK_FALSE(controller.editGestureActiveForTest());
    }
}

// A pick of a slot changes the window in which it was made. A window that opens later starts on the last pick.
TEST_CASE("Seraphis_LastChosenSelection", "[seraphis][controller][ui][editor-windows]") {
    const Krate::TestSupport::EditorWindowsHooks hooks = editorWindowsHooks();
    const Probe::ProbeSession session(hooks);
    Probe::ProbeInstance instance(session);
    const Seraphis::Controller& controller = Hooks::asSeraphis(instance.controller());
    const Probe::ProbeWindow& first = instance.open();
    const Probe::ProbeWindow& second = instance.open();
    instance.settle();
    checkSlotShown(first, 0);
    checkSlotShown(second, 0);

    Hooks::pickSlot(first.frame(), 3);
    checkLastMessage(controller, 6, 3);
    CHECK(controller.selectedSlot() == 3);
    checkSlotShown(first, 3);
    checkSlotShown(second, 0);

    const Probe::ProbeWindow& third = instance.open();
    checkSlotShown(third, 3);
    checkSlotShown(first, 3);
    checkSlotShown(second, 0);

    // The pick made last counts, not the window that opened last.
    Hooks::pickSlot(second.frame(), 1);
    checkLastMessage(controller, 6, 1);
    checkSlotShown(second, 1);
    checkSlotShown(first, 3);
    checkSlotShown(third, 3);
    checkSlotShown(instance.open(), 1);

    while (!instance.windows().empty())
        instance.close(*instance.windows().back());
    checkSlotShown(instance.open(), 1);
}

// The drawer and the mode are no choice that the next window takes over: it starts with the drawer closed, in Observe.
TEST_CASE("Seraphis_NewWindowStartsAnew", "[seraphis][controller][ui][editor-windows]") {
    const Krate::TestSupport::EditorWindowsHooks hooks = editorWindowsHooks();
    const Probe::ProbeSession session(hooks);

    for (const bool inFirst : {true, false}) {
        INFO("the drawer opens in the " << (inFirst ? "first" : "second") << " window");
        Probe::ProbeInstance instance(session);
        const Probe::ProbeWindow& first = instance.open();
        const Probe::ProbeWindow& second = instance.open();
        instance.settle();
        const Probe::ProbeWindow& used = inFirst ? first : second;
        const Probe::ProbeWindow& other = inFirst ? second : first;
        const std::string closed = Hooks::drawerText(other.frame());
        const std::string observing = Hooks::modeText(other.frame());
        REQUIRE_FALSE(Hooks::only<DrawerContainer>(used.frame()).isOpen());
        REQUIRE(Hooks::drawerText(used.frame()) == closed);
        REQUIRE(Hooks::modeText(used.frame()) == observing);

        Hooks::pickTab(used.frame(), 3);
        Hooks::setEditMode(used.frame(), true);
        const std::string opened = Hooks::drawerText(used.frame());
        const std::string editing = Hooks::modeText(used.frame());
        REQUIRE(Hooks::only<DrawerContainer>(used.frame()).isOpen());
        REQUIRE(Hooks::only<DrawerContainer>(used.frame()).activeTab() == 3);
        REQUIRE(editing != observing);

        const Probe::ProbeWindow& late = instance.open();
        instance.settle();
        CHECK(Hooks::drawerText(late.frame()) == closed);
        CHECK(Hooks::modeText(late.frame()) == observing);
        CHECK(Hooks::drawerText(used.frame()) == opened);
        CHECK(Hooks::modeText(used.frame()) == editing);
        CHECK(Hooks::drawerText(other.frame()) == closed);
        CHECK(Hooks::modeText(other.frame()) == observing);
    }
}

// Tilt and Blend edit the slot that their window shows, not the slot chosen last.
TEST_CASE("Seraphis_EditGoesToTheSlotOfItsWindow", "[seraphis][controller][ui][editor-windows]") {
    const Krate::TestSupport::EditorWindowsHooks hooks = editorWindowsHooks();
    const Probe::ProbeSession session(hooks);
    Probe::ProbeInstance instance(session);
    const Seraphis::Controller& controller = Hooks::asSeraphis(instance.controller());
    const Probe::ProbeWindow& a = instance.open();
    const Probe::ProbeWindow& b = instance.open();
    instance.settle();
    Hooks::pickSlot(b.frame(), 2);
    REQUIRE(controller.selectedSlot() == 2);
    checkSlotShown(b, 2);
    checkSlotShown(a, 0);

    SpectralState slot0 = controller.slotMirror(0);
    SpectralState slot2 = controller.slotMirror(2);
    {
        INFO("in window A, on slot 0");
        tiltIn(a, controller, 0.75F, 0);
        CHECK_FALSE(sameState(controller.slotMirror(0), slot0));
        CHECK(sameState(controller.slotMirror(2), slot2));
        slot0 = controller.slotMirror(0);
        blendIn(a, controller, 0.5F, 0, 1);
        CHECK_FALSE(sameState(controller.slotMirror(0), slot0));
        CHECK(sameState(controller.slotMirror(2), slot2));
        slot0 = controller.slotMirror(0);
    }
    {
        INFO("in window B, on slot 2");
        tiltIn(b, controller, 0.25F, 2);
        CHECK_FALSE(sameState(controller.slotMirror(2), slot2));
        CHECK(sameState(controller.slotMirror(0), slot0));
        slot2 = controller.slotMirror(2);
        blendIn(b, controller, 0.5F, 2, 3);
        CHECK_FALSE(sameState(controller.slotMirror(2), slot2));  // slot 3 has no tilt
        CHECK(sameState(controller.slotMirror(0), slot0));
    }
    {
        INFO("in window A again, after window B went to slot 3");
        Hooks::pickSlot(b.frame(), 3);
        REQUIRE(controller.selectedSlot() == 3);
        blendIn(a, controller, 1.0F, 0, 1);  // toward slot 1, not toward slot 0 itself
        CHECK_FALSE(sameState(controller.slotMirror(0), slot0));
    }
}

}}  // namespace KRATE_UNITY_ID
