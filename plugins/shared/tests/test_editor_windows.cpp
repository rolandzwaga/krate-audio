// ==============================================================================
// EditorWindows (specs/krate-demo-phase27: FR-001, FR-003 to FR-005, FR-007 to FR-013, SC-004, SC-005)
// ==============================================================================
// The windows are real VST3Editors on a made-up controller, opened without a platform window. Every function that the
// controller gives to EditorWindows writes a line into one log, and the cases compare the whole log. The test names a
// window before it opens. Ticks and polls are run by hand, because a bare Linux test has no run loop.
// ==============================================================================

#include "ui/editor_windows.h"

#include "ui/adsr_display.h"
#include "ui/arp_lane_editor.h"
#include "ui/pitch_envelope_display.h"
#include "ui/step_pattern_editor.h"
#include "ui/update_banner_view.h"
#include "ui/xy_morph_pad.h"
#include "update/update_checker.h"

#include "base/source/updatehandler.h"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/controls/icontrollistener.h"
#include "vstgui/lib/cviewcontainer.h"
#include "vstgui/lib/events.h"
#include "vstgui/plugin-bindings/vst3editor.h"
#include "vstgui/uidescription/uiattributes.h"
#include "vstgui/uidescription/uicontentprovider.h"
#include "vstgui/uidescription/uidescription.h"

#include <catch2/catch_test_macros.hpp>

#include <scoped_settings_dir.h>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <random>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

// LAST on purpose: it pulls <windows.h> in on Windows.
#include <editor_lifecycle_harness.h>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using Krate::Plugins::EditorWindows;
using Krate::Plugins::ParameterLogic;
using Krate::Plugins::UpdateBannerView;
using Krate::Plugins::UpdateChecker;
using Krate::Plugins::ViewSlot;
using Krate::Plugins::WindowWatcher;
using Steinberg::Vst::ParamID;
using Log = std::vector<std::string>;

constexpr ParamID kLevelId = 11;
constexpr ParamID kModeId = 22;

constexpr std::string_view kUidesc = R"(<?xml version="1.0" encoding="UTF-8"?>
<vstgui-ui-description version="1">
  <template class="CViewContainer" name="editor" origin="0, 0" size="400, 300">
    <view class="CViewContainer" origin="10, 10" size="200, 100">
      <view custom-view-name="Dial" origin="4, 4" size="20, 20"/>
    </view>
    <view custom-view-name="UpdateBanner" origin="0, 0" size="400, 40"/>
  </template>
</vstgui-ui-description>
)";

class Dial : public VSTGUI::CControl {
public:
    explicit Dial(const VSTGUI::CRect& rect) : CControl(rect) {}
    void draw(VSTGUI::CDrawContext* /*context*/) override {}
    CLASS_METHODS(Dial, CControl)
};

/// Writes a line when the set that holds it is deleted.
struct Epitaph {
    Epitaph() = default;
    ~Epitaph() {
        if (log != nullptr)
            log->push_back("released " + label);
    }
    Epitaph(const Epitaph&) = delete;
    Epitaph& operator=(const Epitaph&) = delete;

    Log* log = nullptr;
    std::string label;
};

struct TestViews {
    ViewSlot<Dial> dial;
    int page = 0;
    Epitaph epitaph;

    [[nodiscard]] const std::string& label() const { return epitaph.label; }
};

using Windows = EditorWindows<TestViews>;
using Window = Windows::Window;

// The views and the parameters hold addresses inside a set.
static_assert(!std::is_copy_constructible_v<Window>);
static_assert(!std::is_move_constructible_v<Window>);
static_assert(!std::is_copy_constructible_v<Windows>);
static_assert(!std::is_move_constructible_v<Windows>);
static_assert(!std::is_copy_constructible_v<Windows::InvalidationGuard>);

class TestController : public Steinberg::Vst::EditController, public VSTGUI::VST3EditorDelegate {
public:
    explicit TestController(std::uint32_t tickIntervalMs = 30) {
        Steinberg::UpdateHandler::instance();  // a parameter takes no dependent before the handler exists
        parameters.addParameter(STR16("Level"), nullptr, 0, 0, Steinberg::Vst::ParameterInfo::kCanAutomate, kLevelId);
        parameters.addParameter(STR16("Mode"), nullptr, 0, 0, Steinberg::Vst::ParameterInfo::kCanAutomate, kModeId);

        Windows::Hooks hooks;
        hooks.created = [this](Window& window) {
            window.views.epitaph.log = &log;
            window.views.epitaph.label = nextLabel;
            window.views.page = lastPage;
            note("created ", window);
            if (onCreated)
                onCreated(window);
        };
        hooks.firstOpen = [this] {
            log.emplace_back("firstOpen");
            if (onFirstOpen)
                onFirstOpen();
        };
        hooks.opened = [this](Window& window) {
            note("opened ", window);
            if (onOpened)
                onOpened(window);
        };
        hooks.closing = [this](Window& window) {
            note("closing ", window);
            if (onClosing)
                onClosing(window);
        };
        hooks.lastClose = [this] { log.emplace_back("lastClose"); };
        hooks.tick = [this] {
            log.emplace_back("tick");
            if (onTick)
                onTick();
        };
        hooks.tickWindow = [this](Window& window) {
            log.push_back("tick " + window.views.label());
            if (onTickWindow)
                onTickWindow(window);
        };
        hooks.tickIntervalMs = tickIntervalMs;
        windows.configure(std::move(hooks));
    }

    VSTGUI::CView* createCustomView(VSTGUI::UTF8StringPtr name, const VSTGUI::UIAttributes& attributes,
                                    const VSTGUI::IUIDescription* /*description*/,
                                    VSTGUI::VST3Editor* editor) override {
        if (std::string_view(name) == "Dial") {
            auto* dial = new Dial(VSTGUI::CRect(0, 0, 20, 20));
            windows.of(editor).views.dial = dial;
            return dial;
        }
        return Krate::Plugins::createSharedEditorView(name, attributes, checker, "1.0.0", windows.banner(editor));
    }
    VSTGUI::CView* verifyView(VSTGUI::CView* view, const VSTGUI::UIAttributes& attributes,
                              const VSTGUI::IUIDescription* /*description*/, VSTGUI::VST3Editor* /*editor*/) override {
        if (failOpen && attributes.getAttributeValue("name") != nullptr) {  // the template's own view, built last
            view->forget();
            return nullptr;
        }
        return view;
    }
    void didOpen(VSTGUI::VST3Editor* editor) override { windows.didOpen(editor); }
    void willClose(VSTGUI::VST3Editor* editor) override { windows.willClose(editor); }

    [[nodiscard]] Steinberg::Vst::Parameter* parameter(ParamID id) { return parameters.getParameter(id); }
    [[nodiscard]] std::size_t dependentsOf(ParamID id) {
        return Steinberg::UpdateHandler::instance()->countDependencies(parameter(id));
    }
    /// The log so far; the next one starts empty.
    [[nodiscard]] Log takeLog() { return std::exchange(log, {}); }

    Log log;
    std::string nextLabel = "?";
    int lastPage = 0;  // the page that was chosen last in any window
    bool failOpen = false;
    UpdateChecker* checker = nullptr;
    std::function<void(Window&)> onCreated;
    std::function<void()> onFirstOpen;
    std::function<void(Window&)> onOpened;
    std::function<void(Window&)> onClosing;
    std::function<void()> onTick;
    std::function<void(Window&)> onTickWindow;
    Windows windows;  // last: its sets write into the log when they go

private:
    void note(const std::string& what, const Window& window) {
        log.push_back(what + window.views.label() + (window.views.dial.get() != nullptr ? " with views" : ""));
    }
};

/// One editor. It opens and closes as a host opens and closes it, at the latest on destruction.
class TestEditor {
public:
    explicit TestEditor(TestController& controller)
        : provider_(kUidesc.data(), static_cast<std::uint32_t>(kUidesc.size())), controller_(controller) {
        Krate::TestSupport::ensureVstguiInitialized();
        const auto description = VSTGUI::owned(new VSTGUI::UIDescription(&provider_));
        editor_ = new VSTGUI::VST3Editor(description, &controller, "editor");
    }
    TestEditor(TestController& controller, const std::string& label) : TestEditor(controller) {
        open(label);
        REQUIRE(frame() != nullptr);
    }
    ~TestEditor() {
        close();
        static_cast<Steinberg::IPlugView*>(editor_)->release();
    }
    TestEditor(const TestEditor&) = delete;
    TestEditor& operator=(const TestEditor&) = delete;
    TestEditor(TestEditor&&) = delete;
    TestEditor& operator=(TestEditor&&) = delete;

    void open(const std::string& label) {
        controller_.nextLabel = label;
        Steinberg::IPlugView* view = editor_;
        REQUIRE(view->attached(nullptr, Krate::TestSupport::nativePlatformType()) == Steinberg::kResultTrue);
        attached_ = true;
    }
    void close() {
        if (std::exchange(attached_, false))
            static_cast<Steinberg::IPlugView*>(editor_)->removed();  // -> willClose
    }

    [[nodiscard]] VSTGUI::VST3Editor* get() const { return editor_; }
    [[nodiscard]] VSTGUI::CFrame* frame() const { return editor_->getFrame(); }
    [[nodiscard]] Window& window() const { return controller_.windows.of(editor_); }
    [[nodiscard]] Dial& dial() const {
        Dial* const dial = window().views.dial;
        REQUIRE(dial != nullptr);
        return *dial;
    }

private:
    VSTGUI::MemoryContentProvider provider_;
    TestController& controller_;
    VSTGUI::VST3Editor* editor_ = nullptr;
    bool attached_ = false;
};

void press(VSTGUI::CControl& control, float value) {
    control.setValue(value);
    control.valueChanged();
}

/// The timer object exists exactly while a window is open. A bare Linux test has no run loop, so it is not asked there.
void checkTimer([[maybe_unused]] const TestController& controller) {
#if SMTG_OS_WINDOWS || SMTG_OS_MACOS
    CHECK(controller.windows.hasTimerForTest() == controller.windows.anyOpen());
#endif
}

// ------------------------------------------------------------------------------
// FR-001, FR-013
// ------------------------------------------------------------------------------

TEST_CASE("Shared_EditorWindows_SetExistsBeforeOpen", "[editor-windows]") {
    TestController controller;
    Windows& windows = controller.windows;

    // The set is made at the first call that names the editor, and the views and didOpen get the same one.
    const TestEditor a(controller, "A");
    CHECK(controller.takeLog() == Log{"created A", "firstOpen", "opened A with views"});
    Window& first = windows.of(a.get());
    CHECK(first.editor() == a.get());
    CHECK(first.frame() == a.frame());
    CHECK(first.isOpen());
    CHECK(first->dial.get() == first.views.dial.get());
    CHECK(windows.banner(a.get()).get() != nullptr);

    const TestEditor b(controller, "B");
    TestEditor c(controller, "C");
    Window& second = windows.of(b.get());
    CHECK(&second != &first);
    CHECK(second.views.dial.get() != first.views.dial.get());
    CHECK(&windows.of(a.get()) == &first);  // the reference stays valid while other windows come and go
    c.close();
    CHECK(&windows.of(a.get()) == &first);
    CHECK(first.views.label() == "A");
    CHECK(second.views.label() == "B");
    CHECK(windows.openCount() == 2);

    // A headless test may work with the null editor and never open it.
    Window& none = windows.of(nullptr);
    CHECK(&windows.of(nullptr) == &none);
    CHECK(none.editor() == nullptr);
    CHECK(none.frame() == nullptr);
    CHECK_FALSE(none.isOpen());
    CHECK(windows.openCount() == 2);
}

TEST_CASE("Shared_EditorWindows_StartSelection", "[editor-windows]") {
    TestController controller;
    TestEditor a(controller, "A");
    CHECK(a.window().views.page == 0);
    a.window().views.page = 3;  // a pick in window A
    controller.lastPage = 3;

    const TestEditor b(controller, "B");
    CHECK(b.window().views.page == 3);
    b.window().views.page = 5;  // a pick in window B moves no other window
    controller.lastPage = 5;
    CHECK(a.window().views.page == 3);

    a.close();
    a.open("A2");
    CHECK(a.window().views.page == 5);
    CHECK(controller.takeLog() == Log{"created A", "firstOpen", "opened A with views",  //
                                      "created B", "opened B with views",               //
                                      "closing A with views", "released A",             //
                                      "created A2", "opened A2 with views"});
}

// ------------------------------------------------------------------------------
// FR-003, FR-004
// ------------------------------------------------------------------------------

TEST_CASE("Shared_EditorWindows_OpenCloseOrder", "[editor-windows]") {
    TestController controller;
    Windows& windows = controller.windows;
    controller.onFirstOpen = [&] {
        CHECK(windows.openCount() == 1);
        CHECK_FALSE(windows.hasTimerForTest());
    };
    controller.onOpened = [&](Window& window) {
        CHECK(window.isOpen());
        checkTimer(controller);
        CHECK_FALSE(windows.banner(window.editor())->isPollingForTest());
    };
    controller.onClosing = [&](Window& window) {
        CHECK_FALSE(window.isOpen());
        CHECK(window.frame() != nullptr);
        CHECK(windows.banner(window.editor())->isPollingForTest());
    };

    std::array<std::unique_ptr<TestEditor>, 3> editors;
    const std::array<std::string, 3> names{"A", "B", "C"};
    const auto open = [&](std::size_t i) {
        editors[i] = std::make_unique<TestEditor>(controller, names[i]);
        CHECK(windows.banner(editors[i]->get())->isPollingForTest());
    };
    const auto close = [&](std::size_t i) {
        editors[i].reset();
        checkTimer(controller);
    };

    Log expected;
    SECTION("one window, twice") {
        for (int round = 0; round < 2; ++round) {
            open(0);
            close(0);
        }
        expected = {"created A", "firstOpen",            "opened A with views",  //
                    "closing A with views", "released A", "lastClose",            //
                    "created A", "firstOpen",            "opened A with views",  //
                    "closing A with views", "released A", "lastClose"};
    }
    SECTION("two windows, the first closes first") {
        open(0);
        open(1);
        close(0);
        close(1);
        expected = {"created A",            "firstOpen", "opened A with views",  //
                    "created B",            "opened B with views",               //
                    "closing A with views", "released A",                        //
                    "closing B with views", "released B", "lastClose"};
    }
    SECTION("two windows, the second closes first") {
        open(0);
        open(1);
        close(1);
        close(0);
        expected = {"created A",            "firstOpen", "opened A with views",  //
                    "created B",            "opened B with views",               //
                    "closing B with views", "released B",                        //
                    "closing A with views", "released A", "lastClose"};
    }
    SECTION("three windows, the middle one closes first") {
        open(0);
        open(1);
        open(2);
        close(1);
        CHECK(windows.openCount() == 2);
        close(0);
        close(2);
        expected = {"created A",            "firstOpen", "opened A with views",  //
                    "created B",            "opened B with views",               //
                    "created C",            "opened C with views",               //
                    "closing B with views", "released B",                        //
                    "closing A with views", "released A",                        //
                    "closing C with views", "released C", "lastClose"};
    }
    SECTION("three windows, the last one closes first") {
        open(0);
        open(1);
        open(2);
        close(2);
        close(1);
        close(0);
        expected = {"created A",            "firstOpen", "opened A with views",  //
                    "created B",            "opened B with views",               //
                    "created C",            "opened C with views",               //
                    "closing C with views", "released C",                        //
                    "closing B with views", "released B",                        //
                    "closing A with views", "released A", "lastClose"};
    }
    CHECK(controller.takeLog() == expected);
    CHECK_FALSE(windows.anyOpen());
    CHECK(windows.openCount() == 0);
}

TEST_CASE("Shared_EditorWindows_UnpairedCalls", "[editor-windows]") {
    TestController controller;
    Windows& windows = controller.windows;

    SECTION("a close of an unknown editor, and a second open or close") {
        TestEditor a(controller, "A");
        const TestEditor neverOpened(controller);
        (void)controller.takeLog();
        windows.willClose(neverOpened.get());
        windows.willClose(nullptr);
        windows.didOpen(a.get());
        CHECK(controller.takeLog().empty());
        CHECK(windows.openCount() == 1);

        windows.willClose(a.get());
        windows.willClose(a.get());
        CHECK(controller.takeLog() == Log{"closing A with views", "released A", "lastClose"});
        CHECK(windows.openCount() == 0);
        a.close();  // the host's own close, now the third
        CHECK(controller.takeLog().empty());
        CHECK(windows.openCount() == 0);
    }
    SECTION("a set that is never opened") {
        const TestEditor a(controller, "A");
        controller.nextLabel = "none";
        (void)windows.of(nullptr);
        (void)controller.takeLog();
        windows.willClose(nullptr);
        CHECK(controller.takeLog() == Log{"released none"});
        CHECK(windows.openCount() == 1);
    }
    SECTION("the null editor is a key like any other") {
        Krate::TestSupport::ensureVstguiInitialized();
        controller.nextLabel = "none";
        windows.didOpen(nullptr);
        CHECK(windows.openCount() == 1);
        windows.tickForTest();
        windows.willClose(nullptr);
        CHECK(controller.takeLog() == Log{"created none", "firstOpen", "opened none", "tick", "tick none",  //
                                          "closing none", "released none", "lastClose"});
        CHECK(windows.openCount() == 0);
    }
    SECTION("terminate with two windows open") {
        TestEditor a(controller, "A");
        TestEditor b(controller, "B");
        controller.nextLabel = "none";
        (void)windows.of(nullptr);
        (void)controller.takeLog();
        windows.terminate();
        CHECK(controller.takeLog() == Log{"closing A with views", "released A",               //
                                          "closing B with views", "released B", "lastClose",  //
                                          "released none"});
        CHECK(windows.openCount() == 0);
        CHECK_FALSE(windows.hasTimerForTest());
        CHECK(windows.newest() == nullptr);

        a.close();
        b.close();
        windows.terminate();
        CHECK(controller.takeLog().empty());
        CHECK(windows.openCount() == 0);
    }
    SECTION("a failed open") {
        const TestEditor other(controller, "other");
        TestEditor editor(controller);
        int calls = 0;
        controller.onCreated = [&](Window& window) {
            window.watch({controller.parameter(kLevelId)}, [&calls](Window&, ParamID) { ++calls; }, false);
        };
        controller.failOpen = true;
        controller.lastPage = 1;
        editor.open("failed");
        controller.failOpen = false;
        REQUIRE(editor.frame() == nullptr);

        // Its set is no window: nothing visits it, and its watcher does not act.
        CHECK(windows.openCount() == 1);
        CHECK(windows.newest()->label() == "other");
        CHECK(windows.newestEditor() == other.get());
        Log visited;
        windows.forEach([&](Window& window) { visited.push_back(window.views.label()); });
        CHECK(visited == Log{"other"});
        controller.setParamNormalized(kLevelId, 0.5);
        CHECK(calls == 0);
        (void)controller.takeLog();

        SECTION("then an editor at the same address gets a fresh set") {
            controller.lastPage = 7;
            editor.open("fresh");
            CHECK(controller.takeLog() == Log{"released failed", "created fresh", "opened fresh with views"});
            CHECK(editor.window().views.page == 7);
            CHECK(editor.window().frame() == editor.frame());
            CHECK(windows.openCount() == 2);
            CHECK(controller.dependentsOf(kLevelId) == 1);
            controller.setParamNormalized(kLevelId, 0.75);
            CHECK(calls == 1);
        }
        SECTION("then the host removes the view") {  // willClose without didOpen, and no frame any more
            editor.close();
            CHECK(controller.takeLog() == Log{"released failed"});
            CHECK(windows.openCount() == 1);
            CHECK(controller.dependentsOf(kLevelId) == 0);
        }
    }
}

// ------------------------------------------------------------------------------
// FR-005
// ------------------------------------------------------------------------------

TEST_CASE("Shared_EditorWindows_Tick", "[editor-windows]") {
    TestController controller;
    Windows& windows = controller.windows;

    SECTION("nothing without a window") {
        windows.tickForTest();
        CHECK(controller.takeLog().empty());
        CHECK_FALSE(windows.wantsTick());
        TestEditor(controller, "A").close();
        (void)controller.takeLog();
        windows.tickForTest();
        CHECK(controller.takeLog().empty());
        CHECK_FALSE(windows.wantsTick());
    }
    SECTION("nothing without an interval") {
        TestController still(0);
        const TestEditor a(still, "A");
        CHECK(still.windows.anyOpen());
        CHECK_FALSE(still.windows.wantsTick());
        CHECK_FALSE(still.windows.hasTimerForTest());
        (void)still.takeLog();
        still.windows.tickForTest();
        CHECK(still.takeLog().empty());
    }
    SECTION("the controller once, then each window; a set that is not open is left out") {
        const TestEditor a(controller, "A");
        const TestEditor b(controller, "B");
        (void)windows.of(nullptr);
        (void)controller.takeLog();
        CHECK(windows.wantsTick());
        windows.tickForTest();
        CHECK(controller.takeLog() == Log{"tick", "tick A", "tick B"});
    }
    SECTION("a window that closes itself finishes its own call") {
        TestEditor a(controller, "A");
        const TestEditor b(controller, "B");
        controller.onTickWindow = [&](Window& window) {
            if (window.views.label() != "A")
                return;
            const auto ref = window.ref();
            a.close();
            CHECK(ref.get() == nullptr);
            CHECK_FALSE(window.isOpen());
            CHECK(window.views.dial.get() == nullptr);  // the editor has deleted its views
            controller.log.push_back("finished " + window.views.label());
        };
        (void)controller.takeLog();
        windows.tickForTest();
        CHECK(controller.takeLog() ==
              Log{"tick", "tick A", "closing A with views", "finished A", "tick B", "released A"});
        CHECK(windows.openCount() == 1);
        windows.tickForTest();
        CHECK(controller.takeLog() == Log{"tick", "tick B"});
    }
    SECTION("the only window closes itself") {
        TestEditor a(controller, "A");
        controller.onTickWindow = [&](Window&) {
            a.close();
            controller.log.emplace_back("finished");
        };
        (void)controller.takeLog();
        windows.tickForTest();
        CHECK(controller.takeLog() ==
              Log{"tick", "tick A", "closing A with views", "lastClose", "finished", "released A"});
        checkTimer(controller);
    }
    SECTION("a window that closes the next one") {
        const TestEditor a(controller, "A");
        TestEditor b(controller, "B");
        const TestEditor c(controller, "C");
        controller.onTickWindow = [&](Window& window) {
            if (window.views.label() == "A")
                b.close();
        };
        (void)controller.takeLog();
        windows.tickForTest();
        CHECK(controller.takeLog() == Log{"tick", "tick A", "closing B with views", "tick C", "released B"});
    }
    SECTION("a window that opens one, whose first tick is the next") {
        const TestEditor a(controller, "A");
        TestEditor b(controller);
        controller.onTickWindow = [&](Window&) {
            if (b.frame() == nullptr)
                b.open("B");
        };
        (void)controller.takeLog();
        windows.tickForTest();
        CHECK(controller.takeLog() == Log{"tick", "tick A", "created B", "opened B with views"});
        windows.tickForTest();
        CHECK(controller.takeLog() == Log{"tick", "tick A", "tick B"});
    }
    SECTION("the controller's part closes the only window") {
        TestEditor a(controller, "A");
        controller.onTick = [&] { a.close(); };
        (void)controller.takeLog();
        windows.tickForTest();
        CHECK(controller.takeLog() == Log{"tick", "closing A with views", "lastClose", "released A"});
        checkTimer(controller);
    }
}

// ------------------------------------------------------------------------------
// FR-006 as a window uses it, FR-007, and what is kept while a window is open
// ------------------------------------------------------------------------------

TEST_CASE("Shared_EditorWindows_Watch", "[editor-windows]") {
    TestController controller;
    const int livingBefore = WindowWatcher::liveCountForTest();
    Log calls;
    const auto note = [&calls](Window& window, ParamID id) {
        calls.push_back(window.views.label() + " " + std::to_string(id));
    };
    bool atOnce = true;
    controller.onOpened = [&](Window& window) {
        window.watch({nullptr, controller.parameter(kLevelId), controller.parameter(kModeId)}, note, atOnce);
    };

    SECTION("each window, from its opening to its close") {
        TestEditor a(controller, "A");
        CHECK(calls == Log{"A 11"});  // the start value, with the first parameter there is
        atOnce = false;
        TestEditor b(controller, "B");
        CHECK(calls == Log{"A 11"});
        calls.clear();
        controller.setParamNormalized(kModeId, 0.5);
        CHECK(calls == Log{"A 22", "B 22"});
        calls.clear();

        a.close();
        CHECK(controller.dependentsOf(kLevelId) == 1);
        controller.setParamNormalized(kLevelId, 0.5);
        CHECK(calls == Log{"B 11"});
        calls.clear();
        b.close();
        controller.setParamNormalized(kLevelId, 0.75);
        CHECK(calls.empty());
    }
    SECTION("a function that closes its own window finishes") {
        TestEditor a(controller, "A");
        a.window().watch(
            {controller.parameter(kLevelId)},
            [&](Window& window, ParamID) {
                a.close();
                calls.push_back("finished " + window.views.label());
            },
            false);
        calls.clear();
        (void)controller.takeLog();
        controller.setParamNormalized(kLevelId, 0.5);
        CHECK(calls == Log{"A 11", "finished A"});
        CHECK(controller.takeLog() == Log{"closing A with views", "lastClose", "released A"});
    }
    SECTION("a window that has closed takes no watcher") {
        TestEditor a(controller, "A");
        calls.clear();
        controller.onTickWindow = [&](Window& window) {
            a.close();
            window.watch({controller.parameter(kLevelId)}, note);
            CHECK(controller.dependentsOf(kLevelId) == 0);
        };
        controller.windows.tickForTest();
        CHECK(calls.empty());
    }
    CHECK(controller.dependentsOf(kLevelId) == 0);
    CHECK(controller.dependentsOf(kModeId) == 0);
    CHECK(WindowWatcher::liveCountForTest() == livingBefore);
}

TEST_CASE("Shared_EditorWindows_Listeners", "[editor-windows]") {
    TestController controller;
    Windows& windows = controller.windows;
    Log calls;
    const auto note = [&calls](Window& window, VSTGUI::CControl& control) {
        calls.push_back(window.views.label() + (control.getValue() < 0.75F ? " half" : " full"));
    };
    TestEditor a(controller, "A");
    TestEditor b(controller, "B");
    a.window().listen(&a.dial(), note);
    b.window().listen(&b.dial(), note);
    a.window().listen(nullptr, note);

    SECTION("the function gets its own window") {
        press(a.dial(), 0.5F);
        press(b.dial(), 1.0F);
        CHECK(calls == Log{"A half", "B full"});
    }
    SECTION("the control goes first, and its page is built again") {
        a.frame()->removeAll();
        CHECK(a.window().views.dial.get() == nullptr);
        auto* rebuilt = new Dial(VSTGUI::CRect(0, 0, 20, 20));
        a.frame()->addView(rebuilt);
        a.window().listen(rebuilt, note);
        press(*rebuilt, 0.5F);
        CHECK(calls == Log{"A half"});
    }
    SECTION("the window goes first") {
        const VSTGUI::SharedPointer<Dial> kept(&a.dial());  // outlives its window
        a.close();
        press(*kept, 0.5F);
        CHECK(calls.empty());
        press(b.dial(), 0.5F);
        CHECK(calls == Log{"B half"});
    }
    SECTION("its own function closes the window, and finishes") {
        const VSTGUI::SharedPointer<Dial> kept(&b.dial());
        b.window().listen(kept, [&, added = std::string(" closed")](Window& window, VSTGUI::CControl&) {
            b.close();
            calls.push_back(window.views.label() + added);  // `added` lives in the function object itself
        });
        press(*kept, 0.5F);
        CHECK(calls == Log{"B half", "B closed"});
        press(*kept, 1.0F);
        CHECK(calls.size() == 2);
        CHECK(windows.openCount() == 1);
    }
    SECTION("its own function builds other controls") {
        auto* first = new Dial(VSTGUI::CRect(0, 0, 20, 20));
        auto* second = new Dial(VSTGUI::CRect(20, 0, 40, 20));
        a.frame()->addView(first);
        a.frame()->addView(second);
        a.window().listen(second, note);
        a.window().listen(first, [&, second, added = std::string(" rebuilt")](Window& window, VSTGUI::CControl&) {
            a.frame()->removeView(second);
            auto* third = new Dial(VSTGUI::CRect(20, 0, 40, 20));
            a.frame()->addView(third);
            window.listen(third, note);
            press(*third, 1.0F);
            calls.push_back(window.views.label() + added);
        });
        press(*first, 0.5F);
        CHECK(calls == Log{"A full", "A rebuilt"});
    }
}

TEST_CASE("Shared_EditorWindows_KeptWhileOpen", "[editor-windows]") {
    class Logic final : public ParameterLogic {
    public:
        explicit Logic(Log& log) : log_(log) {}
        ~Logic() override { log_.emplace_back("logic gone"); }
        Logic(const Logic&) = delete;
        Logic& operator=(const Logic&) = delete;
        void deactivate() noexcept override { log_.emplace_back("logic off"); }

    private:
        Log& log_;
    };

    TestController controller;
    controller.onFirstOpen = [&] { controller.windows.keepWhileOpen(Steinberg::owned(new Logic(controller.log))); };
    controller.windows.keepWhileOpen(nullptr);
    TestEditor a(controller, "A");
    TestEditor b(controller, "B");
    (void)controller.takeLog();
    a.close();
    CHECK(controller.takeLog() == Log{"closing A with views", "released A"});
    b.close();
    CHECK(controller.takeLog() == Log{"closing B with views", "released B", "logic off", "logic gone", "lastClose"});
}

// ------------------------------------------------------------------------------
// FR-008, FR-009
// ------------------------------------------------------------------------------

TEST_CASE("Shared_BulkLoadGuardCoversEveryWindow", "[editor-windows]") {
    TestController controller;
    TestEditor a(controller, "A");
    TestEditor b(controller, "B");
    TestEditor late(controller);
    const auto visible = [](const TestEditor& editor) { return editor.frame()->isVisible(); };

    SECTION("both are hidden during the load and visible after it") {
        {
            const auto guard = controller.windows.hideFrames();
            CHECK_FALSE(visible(a));
            CHECK_FALSE(visible(b));
        }
        CHECK(visible(a));
        CHECK(visible(b));
    }
    SECTION("only the outermost guard shows them again") {
        {
            const auto outer = controller.windows.hideFrames();
            {
                const auto inner = controller.windows.hideFrames();
            }
            CHECK_FALSE(visible(a));
            CHECK_FALSE(visible(b));
        }
        CHECK(visible(a));
        CHECK(visible(b));
    }
    SECTION("a window that opens or closes in between") {
        {
            const auto guard = controller.windows.hideFrames();
            a.close();
            late.open("late");
        }
        CHECK(a.frame() == nullptr);
        CHECK(visible(b));
        CHECK(visible(late));
        a.open("A2");
        CHECK(visible(a));
    }
    SECTION("no window at all") {
        a.close();
        b.close();
        const auto guard = controller.windows.hideFrames();
        CHECK_FALSE(controller.windows.anyOpen());
    }
}

/// Finds version 2.0.0 without a network.
class FoundUpdate final : public UpdateChecker {
public:
    FoundUpdate()
        : UpdateChecker({.pluginName = "EditorWindowsTest",
                         .currentVersion = "1.0.0",
                         .endpointUrl = "https://example.invalid/versions.json"}) {}

protected:
    std::string fetchJson(const std::string& /*url*/) override {
        return R"({"schema_version": 1, "plugins": {"EditorWindowsTest":
            {"version": "2.0.0", "download_url": "https://example.invalid", "release_notes": ""}}})";
    }
};

TEST_CASE("Shared_UpdateBannersInEveryWindow", "[editor-windows]") {
    const Krate::TestSupport::ScopedSettingsDirRedirect settings;
    FoundUpdate checker;
    TestController controller;
    controller.checker = &checker;
    const TestEditor a(controller, "A");
    const TestEditor b(controller, "B");
    REQUIRE(controller.windows.banner(a.get()).get() != nullptr);
    REQUIRE(controller.windows.banner(b.get()).get() != nullptr);
    UpdateBannerView& first = *controller.windows.banner(a.get());
    UpdateBannerView& second = *controller.windows.banner(b.get());
    REQUIRE(&first != &second);
    first.pollForTest();
    CHECK_FALSE(first.isVisible());

    checker.checkForUpdate(true);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(20);
    while (!checker.hasResult() && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    REQUIRE(checker.hasResult());

    first.pollForTest();
    CHECK(first.isVisible());
    CHECK_FALSE(second.isVisible());  // it has not polled yet
    second.pollForTest();
    CHECK(first.isVisible());
    CHECK(second.isVisible());

    checker.dismissVersion(checker.getResult().latestVersion);  // what the X of a banner calls
    first.pollForTest();
    CHECK_FALSE(first.isVisible());
    CHECK(second.isVisible());
    second.pollForTest();
    CHECK_FALSE(second.isVisible());

    // The polling ends with the window, also when a host keeps the views of a terminated controller.
    CHECK(first.isPollingForTest());
    controller.windows.willClose(a.get());
    CHECK_FALSE(first.isPollingForTest());
    CHECK(second.isPollingForTest());
    controller.windows.terminate();
    CHECK_FALSE(second.isPollingForTest());
}

// ------------------------------------------------------------------------------
// FR-010, FR-011
// ------------------------------------------------------------------------------

TEST_CASE("Shared_EditorWindows_WindowOfControl", "[editor-windows]") {
    TestController controller;
    TestController otherController;
    Windows& windows = controller.windows;
    TestEditor a(controller, "A");
    const TestEditor b(controller, "B");
    const TestEditor foreign(otherController, "foreign");

    SECTION("views that are not attached") {
        REQUIRE(a.dial().getFrame() == nullptr);
        CHECK(windows.windowOf(&a.dial()) == &a.window());
        CHECK(windows.windowOf(&b.dial()) == &b.window());
        CHECK(windows.windowOf(&foreign.dial()) == nullptr);
    }
    SECTION("views that are attached") {
        const std::array<VSTGUI::CFrame*, 3> frames{a.frame(), b.frame(), foreign.frame()};
        for (auto* frame : frames)
            frame->getView(0)->attached(frame);
        REQUIRE(a.dial().getFrame() == a.frame());
        CHECK(windows.windowOf(&a.dial()) == &a.window());
        CHECK(windows.windowOf(&b.dial()) == &b.window());
        CHECK(windows.windowOf(&foreign.dial()) == nullptr);
        for (auto* frame : frames)
            frame->getView(0)->removed(frame);
    }
    SECTION("a frame, a view in no window, and none") {
        CHECK(windows.windowOf(b.frame()) == &b.window());
        CHECK(windows.windowOf(foreign.frame()) == nullptr);
        const auto alone = VSTGUI::owned(new Dial(VSTGUI::CRect(0, 0, 20, 20)));
        CHECK(windows.windowOf(alone) == nullptr);
        CHECK(windows.windowOf(nullptr) == nullptr);
    }
    SECTION("a reference is null after the close") {
        const auto refA = a.window().ref();
        const auto refB = b.window().ref();
        CHECK(refA.get() == &a.window());
        CHECK(refB.get() == &b.window());
        const VSTGUI::SharedPointer<Dial> kept(&a.dial());
        controller.onClosing = [](Window& window) { CHECK(window.ref().get() == &window); };
        a.close();
        CHECK(refA.get() == nullptr);
        CHECK(windows.windowOf(kept) == nullptr);
        CHECK(refB.get() == &b.window());

        a.open("A2");  // the same editor again is another window
        CHECK(refA.get() == nullptr);
        CHECK(a.window().ref().get() == &a.window());

        windows.terminate();  // the frames still stand
        REQUIRE(b.frame() != nullptr);
        CHECK(refB.get() == nullptr);
        CHECK(Windows::WindowRef{}.get() == nullptr);
    }
    SECTION("every window, from a const seam") {
        const Windows& constWindows = windows;
        Log visited;
        constWindows.forEach([&](const Window& window) { visited.push_back(window.views.label()); });
        CHECK(visited == Log{"A", "B"});
    }
}

TEST_CASE("Shared_EditorWindows_Newest", "[editor-windows]") {
    TestController controller;
    Windows& windows = controller.windows;
    CHECK(windows.newest() == nullptr);
    CHECK(windows.newestEditor() == nullptr);
    TestEditor a(controller, "A");
    TestEditor b(controller, "B");
    TestEditor c(controller, "C");
    const auto newest = [&] { return windows.newest() == nullptr ? std::string() : windows.newest()->label(); };
    CHECK(newest() == "C");
    CHECK(windows.newestEditor() == c.get());

    SECTION("the newest closes first") {
        controller.onClosing = [&](Window& window) { CHECK(windows.newestEditor() == window.editor()); };
        c.close();
        CHECK(newest() == "B");
        b.close();
        CHECK(newest() == "A");
        a.close();
    }
    SECTION("the oldest closes first") {
        a.close();
        CHECK(newest() == "C");
        b.close();
        CHECK(newest() == "C");
        c.close();
    }
    SECTION("the middle one closes first, and opens again") {
        b.close();
        CHECK(newest() == "C");
        b.open("B2");
        CHECK(newest() == "B2");
        CHECK(windows.newestEditor() == b.get());
        c.close();
        a.close();
        CHECK(newest() == "B2");
        b.close();
    }
    CHECK(windows.newest() == nullptr);
    CHECK(windows.newestEditor() == nullptr);
}

// ------------------------------------------------------------------------------
// X-ALL-1: a window that closes in the middle of a drag
// ------------------------------------------------------------------------------

/// Writes a line for each edit that its controls begin and end.
class EditLog final : public VSTGUI::IControlListener {
public:
    explicit EditLog(Log& log) : log_(&log) {}
    void valueChanged(VSTGUI::CControl* /*control*/) override { log_->emplace_back("value"); }
    void controlBeginEdit(VSTGUI::CControl* control) override { note("begin ", *control); }
    void controlEndEdit(VSTGUI::CControl* control) override {
        note("end ", *control);
        if (onEnd)
            std::exchange(onEnd, nullptr)();
    }

    std::function<void()> onEnd;  // for the next end only

private:
    void note(const char* what, const VSTGUI::CControl& control) {
        log_->push_back(what + std::to_string(control.getTag()));
    }

    Log* log_;
};

TEST_CASE("Shared_ClosingWindowEndsItsEdits", "[editor-windows]") {
    TestController controller;
    EditLog edits(controller.log);
    TestEditor a(controller, "A");
    const TestEditor b(controller, "B");
    a.dial().setTag(1);
    b.dial().setTag(2);
    const VSTGUI::SharedPointer<Dial> dialOfA(&a.dial());
    for (const TestEditor* const editor : {&std::as_const(a), &b}) {
        editor->dial().registerControlListener(&edits);
        editor->dial().beginEdit();
    }
    dialOfA->beginEdit();  // a wheel turn inside a drag
    press(*dialOfA, 0.75F);
    REQUIRE(controller.takeLog() == Log{"created A", "firstOpen", "opened A with views",  //
                                        "created B", "opened B with views",               //
                                        "begin 1", "begin 2", "value"});

    SECTION("the window alone") {
        a.close();
        CHECK(controller.takeLog() == Log{"end 1", "closing A with views", "released A"});
        CHECK(b.dial().isEditing());
        b.dial().endEdit();
        CHECK(controller.takeLog() == Log{"end 2"});
    }
    SECTION("the host ends the instance when it hears of it") {
        edits.onEnd = [&controller] { controller.windows.terminate(); };
        a.close();
        CHECK(controller.takeLog() == Log{"end 1", "end 2", "closing B with views", "released B",  //
                                          "closing A with views", "released A", "lastClose"});
        CHECK_FALSE(controller.windows.anyOpen());
    }
    CHECK_FALSE(dialOfA->isEditing());
    CHECK(dialOfA->getValue() == 0.75F);
}

/// What a view sends to the host by itself, not as the edit of a control.
struct SentEdits {
    std::vector<std::uint32_t> begun;
    std::vector<std::uint32_t> ended;
    int values = 0;
};

template <typename View>
void recordEdits(View& view, SentEdits& sent) {
    view.setBeginEditCallback([&sent](std::uint32_t id) { sent.begun.push_back(id); });
    view.setEndEditCallback([&sent](std::uint32_t id) { sent.ended.push_back(id); });
    view.setParameterCallback([&sent](std::uint32_t, float) { ++sent.values; });
}

/// The mouse goes down at `from` and moves to `to`.
struct Drag {
    VSTGUI::CPoint from;
    VSTGUI::CPoint to;
};

/// Holds a drag in a view of each of two windows, then closes the first window. `make` gives a new view that sends to
/// the given record, and the drag that starts something in it. The frames are attached as in a host, so that the close
/// detaches the views.
template <typename View>
void checkDragEndsWithTheWindow(const std::function<std::pair<View*, Drag>(SentEdits&)>& make) {
    const VSTGUI::MouseEventButtonState left(VSTGUI::MouseButton::Left);
    std::array<SentEdits, 2> sent;
    TestController controller;
    TestEditor a(controller, "A");
    const TestEditor b(controller, "B");
    std::array<VSTGUI::SharedPointer<View>, 2> views;
    for (std::size_t i = 0; i < 2; ++i) {
        const auto [view, drag] = make(sent[i]);
        views[i] = view;  // the frame owns the view, this keeps it past the close
        VSTGUI::CFrame* const frame = (i == 0 ? a : b).frame();
        REQUIRE(frame->addView(view));
        REQUIRE(frame->attached(frame));
        VSTGUI::MouseDownEvent down(drag.from, left);
        view->dispatchEvent(down);
        VSTGUI::MouseMoveEvent move(drag.to, left);
        view->dispatchEvent(move);
        REQUIRE_FALSE(sent[i].begun.empty());
        REQUIRE(sent[i].ended.empty());
        REQUIRE(sent[i].values > 0);
    }
    const int values = sent[0].values;

    a.close();
    CHECK(sent[0].ended == sent[0].begun);
    CHECK(sent[0].values == values);  // the value stays
    CHECK(sent[1].ended.empty());

    for (std::size_t i = 0; i < 2; ++i) {
        INFO((i == 0 ? "a late mouse up ends nothing twice" : "the drag in the open window goes on"));
        VSTGUI::MouseUpEvent up(VSTGUI::CPoint(), left);
        views[i]->dispatchEvent(up);
        CHECK(sent[i].ended == sent[i].begun);
    }
}

constexpr std::uint32_t kFirstId = 100;

TEST_CASE("Shared_ClosingWindowEndsTheDrag_AdsrDisplay", "[editor-windows]") {
    using Krate::Plugins::ADSRDisplay;
    checkDragEndsWithTheWindow<ADSRDisplay>([](SentEdits& sent) {
        auto* const view = new ADSRDisplay(VSTGUI::CRect(0, 0, 300, 100), nullptr, -1);
        view->setAdsrBaseParamId(kFirstId);
        view->setPeakLevelParamId(kFirstId + 4);
        recordEdits(*view, sent);
        const VSTGUI::CPoint peak = view->getControlPointPosition(ADSRDisplay::DragTarget::PeakPoint);
        return std::pair(view, Drag{.from = peak, .to = peak + VSTGUI::CPoint(12, 12)});
    });
}

TEST_CASE("Shared_ClosingWindowEndsTheDrag_PitchEnvelope", "[editor-windows]") {
    using Krate::Plugins::PitchEnvelopeDisplay;
    checkDragEndsWithTheWindow<PitchEnvelopeDisplay>([](SentEdits& sent) {
        auto* const view = new PitchEnvelopeDisplay(VSTGUI::CRect(0, 0, 300, 100), nullptr, -1);
        view->setStartParamId(kFirstId);
        recordEdits(*view, sent);
        const VSTGUI::CPoint start = view->getHandleCenter(PitchEnvelopeDisplay::DragTarget::Start);
        return std::pair(view, Drag{.from = start, .to = start + VSTGUI::CPoint(0, 12)});
    });
}

/// From the middle of the first of eight steps to that of the third, and up.
[[nodiscard]] Drag acrossThreeSteps(const Krate::Plugins::StepPatternEditor& view) {
    const VSTGUI::CRect bars = view.getBarArea();
    const VSTGUI::CCoord step = bars.getWidth() / 8;
    const VSTGUI::CPoint from(bars.left + (step * 0.5), bars.getCenter().y);
    return {.from = from, .to = from + VSTGUI::CPoint(step * 2, -20)};
}

TEST_CASE("Shared_ClosingWindowEndsTheDrag_StepPattern", "[editor-windows]") {
    using Krate::Plugins::StepPatternEditor;
    checkDragEndsWithTheWindow<StepPatternEditor>([](SentEdits& sent) {
        auto* const view = new StepPatternEditor(VSTGUI::CRect(0, 0, 380, 200), nullptr, -1);
        view->setNumSteps(8);
        view->setStepLevelBaseParamId(kFirstId);
        recordEdits(*view, sent);
        return std::pair(view, acrossThreeSteps(*view));
    });
}

TEST_CASE("Shared_ClosingWindowEndsTheDrag_ArpLane", "[editor-windows]") {
    using Krate::Plugins::ArpLaneEditor;
    using Krate::Plugins::ArpLaneType;
    for (const ArpLaneType type : {ArpLaneType::kVelocity, ArpLaneType::kPitch, ArpLaneType::kRatchet}) {
        INFO("the lane type " << static_cast<int>(type));
        checkDragEndsWithTheWindow<ArpLaneEditor>([type](SentEdits& sent) {
            auto* const view = new ArpLaneEditor(VSTGUI::CRect(0, 0, 380, 200), nullptr, -1);
            view->setLaneType(type);
            view->setNumSteps(8);
            view->setStepLevelBaseParamId(kFirstId);
            recordEdits(*view, sent);
            return std::pair(view, acrossThreeSteps(*view));
        });
    }
}

/// The pad sends its second axis through the controller.
class PadController final : public Steinberg::Vst::EditControllerEx1 {
public:
    Steinberg::tresult beginEdit(ParamID id) override {
        sent->begun.push_back(id);
        return Steinberg::kResultOk;
    }
    Steinberg::tresult performEdit(ParamID /*id*/, Steinberg::Vst::ParamValue /*value*/) override {
        ++sent->values;
        return Steinberg::kResultOk;
    }
    Steinberg::tresult endEdit(ParamID id) override {
        sent->ended.push_back(id);
        return Steinberg::kResultOk;
    }

    SentEdits* sent = nullptr;
};

TEST_CASE("Shared_ClosingWindowEndsTheDrag_XYMorphPad", "[editor-windows]") {
    using Krate::Plugins::XYMorphPad;
    std::vector<std::unique_ptr<PadController>> controllers;
    checkDragEndsWithTheWindow<XYMorphPad>([&controllers](SentEdits& sent) {
        PadController& controller = *controllers.emplace_back(std::make_unique<PadController>());
        controller.sent = &sent;
        auto* const view = new XYMorphPad(VSTGUI::CRect(0, 0, 200, 200), nullptr, 1);
        view->setController(&controller);
        view->setSecondaryParamId(kFirstId);
        return std::pair(view, Drag{.from = {60, 60}, .to = {80, 80}});
    });
}

// ------------------------------------------------------------------------------
// FR-012
// ------------------------------------------------------------------------------

TEST_CASE("Shared_EditorWindows_RandomOrder", "[editor-windows]") {
    constexpr std::uint32_t kSeed = 20261228;
    constexpr int kRounds = 200;
    std::mt19937 random(kSeed);
    const int livingBefore = WindowWatcher::liveCountForTest();

    TestController controller;
    Windows& windows = controller.windows;
    int calls = 0;
    controller.onOpened = [&](Window& window) {
        window.watch(
            {controller.parameter(kLevelId), controller.parameter(kModeId)},
            [&](Window& changed, ParamID) {
                ++calls;
                CHECK(changed.views.dial.get() != nullptr);
            },
            false);
        window.listen(window.views.dial.get(), [&](Window& pressed, VSTGUI::CControl& control) {
            ++calls;
            CHECK(pressed.views.dial.get() == &control);
        });
    };

    int step = 0;
    for (int round = 1; round <= kRounds; ++round) {
        const std::size_t count = 1 + (random() % 3);
        std::vector<std::unique_ptr<TestEditor>> editors;
        std::size_t opened = 0;
        // Until every window of the round has been open and is closed again.
        while (opened < count || !editors.empty()) {
            ++step;
            INFO("seed " << kSeed << ", round " << round << ", step " << step);
            if (editors.empty() || (opened < count && random() % 2 == 0)) {
                editors.push_back(std::make_unique<TestEditor>(controller, "W" + std::to_string(step)));
                ++opened;
            } else {
                editors.erase(editors.begin() + static_cast<std::ptrdiff_t>(random() % editors.size()));
            }

            const auto open = static_cast<int>(editors.size());
            REQUIRE(windows.openCount() == open);
            CHECK(windows.anyOpen() == (open > 0));
            CHECK(windows.wantsTick() == windows.anyOpen());
            checkTimer(controller);
            CHECK(controller.dependentsOf(kLevelId) == editors.size());
            CHECK(WindowWatcher::liveCountForTest() == livingBefore + open);

            calls = 0;
            controller.setParamNormalized(kLevelId, step % 2);  // another value at every step
            CHECK(calls == open);
            for (const auto& editor : editors)
                press(editor->dial(), 0.5F);
            CHECK(calls == 2 * open);
            controller.log.clear();
            windows.tickForTest();
            CHECK(controller.takeLog().size() == (open == 0 ? 0U : editors.size() + 1U));
        }
    }
    CHECK(controller.dependentsOf(kLevelId) == 0);
    CHECK(controller.dependentsOf(kModeId) == 0);
    CHECK(WindowWatcher::liveCountForTest() == livingBefore);
    CHECK(windows.newest() == nullptr);
}

}} // namespace KRATE_UNITY_ID
