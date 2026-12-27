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
#include "vstgui/plugin-bindings/vst3editor.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

// LAST on purpose, as in custom_view_test.cpp: it pulls <windows.h> in on Windows.
#include <editor_lifecycle_harness.h>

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
struct HostRecorder : Steinberg::Vst::IComponentHandler {
    struct Call {
        char kind;  // 'b', 'p', 'e'
        Steinberg::Vst::ParamID id;
        Steinberg::Vst::ParamValue value;
    };
    std::vector<Call> calls;

    Steinberg::tresult PLUGIN_API beginEdit(Steinberg::Vst::ParamID id) override {
        calls.push_back({'b', id, 0.0});
        return Steinberg::kResultOk;
    }
    Steinberg::tresult PLUGIN_API performEdit(Steinberg::Vst::ParamID id, Steinberg::Vst::ParamValue value) override {
        calls.push_back({'p', id, value});
        return Steinberg::kResultOk;
    }
    Steinberg::tresult PLUGIN_API endEdit(Steinberg::Vst::ParamID id) override {
        calls.push_back({'e', id, 0.0});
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

        INFO("a slot picked in one window shows in both");
        const Window second(controller);
        checkSlotShown(second, 2);
        const std::size_t sent = controller.editMessageSendCountForTest();
        reopened.pressSlot(1);
        CHECK(controller.editMessageSendCountForTest() == sent + 1);  // showing it elsewhere selects nothing again
        checkSlotShown(reopened, 1);
        checkSlotShown(second, 1);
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
    CHECK(controller.drawer() == nullptr);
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

}}  // namespace KRATE_UNITY_ID
