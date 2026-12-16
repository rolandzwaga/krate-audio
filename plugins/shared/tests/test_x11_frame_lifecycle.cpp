// ==============================================================================
// X11 frame lifecycle tests (Linux, real X display)
// ==============================================================================
// GitHub #313, second report: in Carla the editor crashed on a later open, opened black until the window was moved,
// or drew without text. Two VSTGUI X11 defects, both worked around in KrateVST3Editor (x11_frame_lifecycle.h):
//   1. VSTGUI closes its X connection when the last editor closes without finishing cairo's device for it, so a
//      later connection at the same address inherits stale cairo state (upstream VSTGUI #376 / #377).
//   2. VSTGUI reads X events only when the host reports the socket readable, but its own round trips move pending
//      events into xcb's queue, where they wait for unrelated socket traffic (the window stayed unmapped).
// Each case opens a real KrateVST3Editor into an X window, with the host loop offered only on the IPlugFrame, as
// Carla does. They need an X server (CI runs them under xvfb-run); without DISPLAY they skip, or fail when
// KRATE_REQUIRE_X11 is set.
//
// Also here, because it needs the same real frame: an option menu's list in a zoomed editor (user report 2026-12-14,
// Bitwig on Linux, Gradus at 150 %). VSTGUI's GenericOptionMenu, the only menu Linux has, placed the list at
// zoom x the menu's position; cmake/KrateVstguiPatch.cmake patches it at build time.
//
// And a step's menu in the arp lanes whose steps hold one of a list of values (Condition, Chord, Inversion): with
// Shift held on the step or on the pick, one pick sets every step (user request 2026-12-14). Only here does a test click through a real
// menu: a headless frame has none, and Windows and macOS show a native one.
// ==============================================================================

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "test_helpers/editor_lifecycle_harness.h"
#include "ui/arp_chord_lane.h"
#include "ui/arp_condition_lane.h"
#include "ui/arp_inversion_lane.h"
#include "ui/krate_vst3_editor.h"

#include "pluginterfaces/base/funknownimpl.h"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include "vstgui/lib/cdatabrowser.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/coptionmenu.h"
#include "vstgui/lib/cviewcontainer.h"
#include "vstgui/lib/events.h"
#include "vstgui/lib/platform/iplatformframecallback.h"
#include "vstgui/lib/platform/linux/x11platform.h"
#include "vstgui/lib/platform/platform_x11.h"

#include <cairo/cairo-xcb.h>
#include <poll.h>
#include <xcb/xcb.h>
#include <xcb/xcb_aux.h>

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

namespace {

using Steinberg::Linux::FileDescriptor;
using Steinberg::Linux::TimerInterval;

// One X connection held open for the whole process. xvfb-run's server resets when its last client disconnects, and
// a connect during that reset fails, so a case that connected right after another had let go found no server
// (HostWindow's id stayed 0 in every second run of the zoom case's sections). The first connect retries for the same
// reason: another test process may have just exited.
void holdDisplayOpen() {
    static xcb_connection_t* const held = [] {
        xcb_connection_t* connection = xcb_connect(nullptr, nullptr);
        for (int attempt = 0; attempt < 100 && xcb_connection_has_error(connection) != 0; ++attempt) {
            xcb_disconnect(connection);
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            connection = xcb_connect(nullptr, nullptr);
        }
        return connection;
    }();
    (void)held;
}

void requireDisplay() {
    const char* display = std::getenv("DISPLAY");
    if (display != nullptr && *display != '\0') {
        holdDisplayOpen();
        return;
    }
    if (std::getenv("KRATE_REQUIRE_X11") != nullptr)
        FAIL("KRATE_REQUIRE_X11 is set but there is no X display (run under xvfb-run)");
    SKIP("no X display");
}

// The host side, as Carla offers it: the run loop only on the editor's IPlugFrame.
struct FakeX11PlugFrame
    : Steinberg::U::Implements<Steinberg::U::Directly<Steinberg::IPlugFrame, Steinberg::Linux::IRunLoop>> {
    std::vector<std::pair<Steinberg::Linux::IEventHandler*, FileDescriptor>> events;
    std::vector<std::pair<Steinberg::Linux::ITimerHandler*, TimerInterval>> timers;

    Steinberg::tresult PLUGIN_API resizeView(Steinberg::IPlugView*, Steinberg::ViewRect*) override {
        return Steinberg::kResultTrue;
    }
    Steinberg::tresult PLUGIN_API registerEventHandler(Steinberg::Linux::IEventHandler* handler,
                                                       FileDescriptor fd) override {
        events.emplace_back(handler, fd);
        return Steinberg::kResultTrue;
    }
    Steinberg::tresult PLUGIN_API unregisterEventHandler(Steinberg::Linux::IEventHandler* handler) override {
        return std::erase_if(events, [handler](const auto& e) { return e.first == handler; }) != 0
                   ? Steinberg::kResultTrue
                   : Steinberg::kResultFalse;
    }
    Steinberg::tresult PLUGIN_API registerTimer(Steinberg::Linux::ITimerHandler* handler,
                                                TimerInterval milliseconds) override {
        timers.emplace_back(handler, milliseconds);
        return Steinberg::kResultTrue;
    }
    Steinberg::tresult PLUGIN_API unregisterTimer(Steinberg::Linux::ITimerHandler* handler) override {
        return std::erase_if(timers, [handler](const auto& t) { return t.first == handler; }) != 0
                   ? Steinberg::kResultTrue
                   : Steinberg::kResultFalse;
    }

    // A readiness-based host (JUCE in Carla, glib in Ardour) calls the event handlers only when the socket is
    // readable; the timers run regardless. Copies: a callback may (un)register.
    void fireReadyEvents() const {
        auto copy = events;
        for (const auto& [handler, fd] : copy) {
            pollfd p{.fd = fd, .events = POLLIN, .revents = 0};
            if (poll(&p, 1, 0) > 0)
                handler->onFDIsSet(fd);
        }
    }
    void fireTimers() const {
        auto copy = timers;
        for (const auto& [handler, interval] : copy)
            handler->onTimer();
    }
    void pump(std::chrono::milliseconds duration) const {
        const auto end = std::chrono::steady_clock::now() + duration;
        while (std::chrono::steady_clock::now() < end) {
            fireReadyEvents();
            fireTimers();
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
};

struct X11TestController : Steinberg::Vst::EditController {};

// A parent window on the test's own X connection, standing in for the host's editor window.
struct HostWindow {
    xcb_connection_t* connection = xcb_connect(nullptr, nullptr);
    xcb_window_t id = 0;

    HostWindow() {
        if (xcb_connection_has_error(connection) != 0)
            return;
        xcb_screen_t* const screen = xcb_setup_roots_iterator(xcb_get_setup(connection)).data;
        id = xcb_generate_id(connection);
        xcb_create_window(connection, XCB_COPY_FROM_PARENT, id, screen->root, 0, 0, 400, 300, 0,
                          XCB_WINDOW_CLASS_INPUT_OUTPUT, screen->root_visual, 0, nullptr);
        xcb_map_window(connection, id);
        xcb_aux_sync(connection);
    }
    ~HostWindow() {
        if (id != 0)
            xcb_destroy_window(connection, id);
        xcb_disconnect(connection);
    }
    HostWindow(const HostWindow&) = delete;
    HostWindow& operator=(const HostWindow&) = delete;
    HostWindow(HostWindow&&) = delete;
    HostWindow& operator=(HostWindow&&) = delete;
};

// An empty editor of the given size. Each size has its own file: the cases may run in separate processes at once.
std::string writeUidesc(const char* fileName = "krate_x11_frame_lifecycle.uidesc", const char* size = "200, 120") {
    const auto path = std::filesystem::temp_directory_path() / fileName;
    std::ofstream(path) << R"(<?xml version="1.0" encoding="UTF-8"?>
<vstgui-ui-description version="1">
  <template class="CViewContainer" name="editor" origin="0, 0" size=")"
                        << size << R"("/>
</vstgui-ui-description>
)";
    return path.string();
}

// One editor opened into `parent` through the IPlugView calls a host makes.
struct OpenEditor {
    Krate::Plugins::KrateVST3Editor* editor;

    OpenEditor(X11TestController& controller, FakeX11PlugFrame& plugFrame, xcb_window_t parent,
               const std::string& uidesc)
        : editor(new Krate::Plugins::KrateVST3Editor(&controller, "editor", uidesc.c_str())) {
        Steinberg::IPlugView* view = editor;
        view->setFrame(&plugFrame);
        // IPlugView takes an X11EmbedWindowID parent as the window id in a void*.
        void* const parentHandle =
            reinterpret_cast<void*>(static_cast<std::uintptr_t>(parent)); // NOLINT(performance-no-int-to-ptr)
        REQUIRE(view->attached(parentHandle, Krate::TestSupport::nativePlatformType()) == Steinberg::kResultTrue);
        REQUIRE(editor->getFrame() != nullptr);
        REQUIRE(editor->getFrame()->getPlatformFrame() != nullptr);
    }
    ~OpenEditor() { close(); }
    OpenEditor(const OpenEditor&) = delete;
    OpenEditor& operator=(const OpenEditor&) = delete;
    OpenEditor(OpenEditor&&) = delete;
    OpenEditor& operator=(OpenEditor&&) = delete;

    void close() {
        if (editor == nullptr)
            return;
        Steinberg::IPlugView* view = editor;
        view->removed();
        view->setFrame(nullptr);
        view->release();
        editor = nullptr;
    }
    [[nodiscard]] xcb_window_t window() const {
        const auto* x11 = dynamic_cast<const VSTGUI::X11::IX11Frame*>(editor->getFrame()->getPlatformFrame());
        REQUIRE(x11 != nullptr);
        return x11->getX11WindowID();
    }
};

[[nodiscard]] cairo_device_t* referenceCairoDevice(xcb_connection_t* connection) {
    xcb_screen_t* const screen = xcb_setup_roots_iterator(xcb_get_setup(connection)).data;
    xcb_visualtype_t* const visual = xcb_aux_find_visual_by_id(screen, screen->root_visual);
    cairo_surface_t* const probe = cairo_xcb_surface_create(connection, screen->root, visual, 1, 1);
    cairo_device_t* const device = cairo_device_reference(cairo_surface_get_device(probe));
    cairo_surface_destroy(probe);
    return device;
}

} // namespace

TEST_CASE("Closing the last X11 editor finishes cairo's device for VSTGUI's X connection",
          "[x11][editor][linux]") {
    requireDisplay();
    Krate::TestSupport::ensureVstguiInitialized();
    const std::string uidesc = writeUidesc();
    HostWindow host;
    REQUIRE(host.id != 0);
    X11TestController controller;
    REQUIRE(controller.initialize(nullptr) == Steinberg::kResultOk);
    FakeX11PlugFrame plugFrame;

    cairo_device_t* device = nullptr;
    {
        OpenEditor open(controller, plugFrame, host.id, uidesc);
        plugFrame.pump(std::chrono::milliseconds(100));
        device = referenceCairoDevice(VSTGUI::X11::RunLoop::instance().getXcbConnection());
        REQUIRE(cairo_device_status(device) == CAIRO_STATUS_SUCCESS);
    }

    // Unfinished, cairo would keep this state keyed by a closed connection's address and hand it to the next one.
    // A finished device reports itself only when acquired (its status stays SUCCESS until then).
    const cairo_status_t acquired = cairo_device_acquire(device);
    CHECK(acquired == CAIRO_STATUS_DEVICE_FINISHED);
    if (acquired == CAIRO_STATUS_SUCCESS)
        cairo_device_release(device);
    cairo_device_destroy(device);

    // The next editor gets fresh state and opens cleanly, repeatedly.
    for (int i = 0; i < 5; ++i) {
        OpenEditor reopen(controller, plugFrame, host.id, uidesc);
        plugFrame.pump(std::chrono::milliseconds(20));
    }
    controller.terminate();
}

TEST_CASE("X events already in xcb's queue reach VSTGUI without new socket data", "[x11][editor][linux]") {
    requireDisplay();
    Krate::TestSupport::ensureVstguiInitialized();
    const std::string uidesc = writeUidesc();
    HostWindow host;
    REQUIRE(host.id != 0);
    X11TestController controller;
    REQUIRE(controller.initialize(nullptr) == Steinberg::kResultOk);
    FakeX11PlugFrame plugFrame;
    {
        OpenEditor open(controller, plugFrame, host.id, uidesc);
        plugFrame.pump(std::chrono::milliseconds(200));

        xcb_connection_t* const connection = VSTGUI::X11::RunLoop::instance().getXcbConnection();
        pollfd socket{.fd = xcb_get_file_descriptor(connection), .events = POLLIN, .revents = 0};

        // A PropertyNotify for VSTGUI's window, then a round trip on VSTGUI's own connection, as its sync calls do:
        // the event is now in xcb's queue and the socket has nothing left to read.
        const char value = 'x';
        xcb_change_property(connection, XCB_PROP_MODE_REPLACE, open.window(), XCB_ATOM_WM_NAME, XCB_ATOM_STRING, 8,
                            1, &value);
        xcb_aux_sync(connection);
        REQUIRE(poll(&socket, 1, 0) == 0);

        // Only the host's timers run; a readiness-based host would otherwise never call VSTGUI's handler again.
        plugFrame.fireTimers();
        CHECK(poll(&socket, 1, 1000) == 1);
    }
    controller.terminate();
}

namespace {

// The list of the open option menu, in the frame's design coordinates. GenericOptionMenu runs a modal session whose
// view covers the editor; that view's one child is the list (its border view).
[[nodiscard]] VSTGUI::CRect openMenuListRect(VSTGUI::CFrame* frame) {
    VSTGUI::CView* const modal = frame->getModalView();
    REQUIRE(modal != nullptr);
    VSTGUI::CViewContainer* const cover = modal->asViewContainer();
    REQUIRE(cover != nullptr);
    REQUIRE(cover->getNbViews() == 1);
    return cover->getView(0)->getViewSize();
}

// Closes the open menu as a click beside the list does, then runs the host loop until its fade-out has ended the
// modal session.
void dismissOpenMenu(VSTGUI::CFrame* frame, const FakeX11PlugFrame& plugFrame) {
    VSTGUI::MouseDownEvent down(VSTGUI::CPoint(1, 1), VSTGUI::MouseButton::Left);
    frame->getModalView()->dispatchEvent(down);
    for (int i = 0; i < 100 && frame->getModalView() != nullptr; ++i)
        plugFrame.pump(std::chrono::milliseconds(20));
    REQUIRE(frame->getModalView() == nullptr);
}

} // namespace

// At 150 % the unpatched GenericOptionMenu opened the dropdown's list at (74, 72) instead of (60, 48), and the
// code-popped menu's at (105, 45) instead of (70, 30): the position in window pixels, used as design coordinates.
TEST_CASE("An option menu's list opens at the menu in a zoomed X11 editor", "[x11][editor][linux][zoom]") {
    requireDisplay();
    Krate::TestSupport::ensureVstguiInitialized();
    const double zoom = GENERATE(1.0, 1.5);
    CAPTURE(zoom);
    const std::string uidesc = writeUidesc();  // a 200 x 120 editor
    HostWindow host;
    REQUIRE(host.id != 0);
    X11TestController controller;
    REQUIRE(controller.initialize(nullptr) == Steinberg::kResultOk);
    FakeX11PlugFrame plugFrame;
    {
        OpenEditor open(controller, plugFrame, host.id, uidesc);
        VSTGUI::CFrame* const frame = open.editor->getFrame();

        // A dropdown inside a panel, as a .uidesc places one: at (60, 30) to (140, 48) in the editor.
        auto* panel = new VSTGUI::CViewContainer(VSTGUI::CRect(40, 20, 190, 60));
        auto* dropdown = new VSTGUI::COptionMenu(VSTGUI::CRect(20, 10, 100, 28), nullptr, -1);
        dropdown->addEntry("One");
        dropdown->addEntry("Two");
        panel->addView(dropdown);
        frame->addView(panel);

        open.editor->setZoomFactor(zoom);
        REQUIRE(frame->getTransform().m11 == Catch::Approx(zoom));
        plugFrame.pump(std::chrono::milliseconds(100));

        SECTION("a dropdown control: the list opens under it") {
            REQUIRE(dropdown->popup());
            const VSTGUI::CRect list = openMenuListRect(frame);
            CAPTURE(list.left, list.top, list.right, list.bottom);
            CHECK(list.left == Catch::Approx(60.0).margin(1.0));
            CHECK(list.top == Catch::Approx(48.0).margin(1.0));
            dismissOpenMenu(frame, plugFrame);
        }

        SECTION("a menu popped up from code: the list opens at the given point") {
            // As the arp lanes open a step's menu (plugins/shared/src/ui/arp_condition_lane.h).
            auto menu = VSTGUI::makeOwned<VSTGUI::COptionMenu>(VSTGUI::CRect(0, 0, 1, 1), nullptr, -1);
            menu->addEntry("One");
            menu->addEntry("Two");
            bool closed = false;
            REQUIRE(menu->popup(frame, VSTGUI::CPoint(70, 30), [&closed](VSTGUI::COptionMenu*) { closed = true; }));
            const VSTGUI::CRect list = openMenuListRect(frame);
            CAPTURE(list.left, list.top, list.right, list.bottom);
            CHECK(list.left == Catch::Approx(70.0).margin(1.0));
            CHECK(list.top == Catch::Approx(30.0).margin(1.0));
            dismissOpenMenu(frame, plugFrame);
            CHECK(closed);
        }
    }
    controller.terminate();
}

namespace {

// The open menu popped up from code: a child of the frame while open.
[[nodiscard]] VSTGUI::COptionMenu* poppedMenu(VSTGUI::CFrame* frame) {
    VSTGUI::COptionMenu* menu = nullptr;
    for (uint32_t i = 0; i < frame->getNbViews() && menu == nullptr; ++i)
        menu = dynamic_cast<VSTGUI::COptionMenu*>(frame->getView(i));
    REQUIRE(menu != nullptr);
    return menu;
}

// The row of the menu's entry with this title.
[[nodiscard]] int32_t rowOf(VSTGUI::COptionMenu* menu, const std::string& title) {
    for (int32_t row = 0; row < menu->getNbEntries(); ++row) {
        if (menu->getEntry(row)->getTitle().getString() == title)
            return row;
    }
    FAIL("the open menu has no entry '" << title << "'");
    return -1;
}

// Clicks one row of the open menu's list, Shift held if asked, then runs the host loop until the fade-out has
// delivered the pick. The click enters at the frame, as the X11 frame passes a real one on: the frame's mouse
// observers see it before the menu does.
void clickOpenMenuRow(VSTGUI::CFrame* frame, const FakeX11PlugFrame& plugFrame, int32_t row, bool shift = false) {
    // The list ignores a mouse-up in its first moments (the release of the click that opened it).
    plugFrame.pump(std::chrono::milliseconds(50));
    VSTGUI::CViewContainer* const cover = frame->getModalView()->asViewContainer();
    REQUIRE(cover != nullptr);
    VSTGUI::CViewContainer* const border = cover->getView(0)->asViewContainer();
    REQUIRE(border != nullptr);
    auto* const list = dynamic_cast<VSTGUI::CDataBrowser*>(border->getView(0));
    REQUIRE(list != nullptr);
    const VSTGUI::CRect cell = list->getCellBounds(VSTGUI::CDataBrowser::Cell(row, 0));
    REQUIRE(cell.bottom <= list->getViewSize().getHeight());  // on screen without scrolling

    VSTGUI::CPoint at = cell.getCenter();
    at.offset(border->getViewSize().left + list->getViewSize().left,
              border->getViewSize().top + list->getViewSize().top);
    at.offset(cover->getViewSize().left, cover->getViewSize().top);  // the editor is not zoomed here
    auto* const fromPlatform = static_cast<VSTGUI::IPlatformFrameCallback*>(frame);
    VSTGUI::MouseDownEvent down(at, VSTGUI::MouseButton::Left);
    VSTGUI::MouseUpEvent up(at, VSTGUI::MouseButton::Left);
    if (shift) {
        down.modifiers.add(VSTGUI::ModifierKey::Shift);
        up.modifiers.add(VSTGUI::ModifierKey::Shift);
    }
    fromPlatform->platformOnEvent(down);
    fromPlatform->platformOnEvent(up);
    for (int i = 0; i < 100 && frame->getModalView() != nullptr; ++i)
        plugFrame.pump(std::chrono::milliseconds(20));
    REQUIRE(frame->getModalView() == nullptr);
}

// The third value of each lane's list: its name in the step menu, the first value's name, and the size of the list.
template <typename Lane>
struct ThirdValue;
template <>
struct ThirdValue<Krate::Plugins::ArpConditionLane> {
    static constexpr const char* name = Krate::Plugins::ArpConditionLane::kConditionFullNames[2];
    static constexpr const char* first = Krate::Plugins::ArpConditionLane::kConditionFullNames[0];
    static constexpr int count = Krate::Plugins::ArpConditionLane::kConditionCount;
};
template <>
struct ThirdValue<Krate::Plugins::ArpChordLane> {
    static constexpr const char* name = Krate::Plugins::ChordLaneTraits::kFullNames[2];
    static constexpr const char* first = Krate::Plugins::ChordLaneTraits::kFullNames[0];
    static constexpr int count = Krate::Plugins::ChordLaneTraits::kValueCount;
};
template <>
struct ThirdValue<Krate::Plugins::ArpInversionLane> {
    static constexpr const char* name = Krate::Plugins::InversionLaneTraits::kFullNames[2];
    static constexpr const char* first = Krate::Plugins::InversionLaneTraits::kFullNames[0];
    static constexpr int count = Krate::Plugins::InversionLaneTraits::kValueCount;
};

// One lane's step menu, plain and with Shift held, in a freshly opened editor.
template <typename Lane>
void checkStepMenu(const std::string& uidesc) {
    HostWindow host;
    REQUIRE(host.id != 0);
    X11TestController controller;
    REQUIRE(controller.initialize(nullptr) == Steinberg::kResultOk);
    FakeX11PlugFrame plugFrame;
    {
        OpenEditor open(controller, plugFrame, host.id, uidesc);
        VSTGUI::CFrame* const frame = open.editor->getFrame();

        constexpr int kSteps = 8;
        constexpr uint32_t kStepBaseId = 1000;
        auto* lane = new Lane(VSTGUI::CRect(0, 0, 540, 63), nullptr, -1);
        lane->setNumSteps(kSteps);
        lane->setStepBaseId(kStepBaseId);
        std::vector<std::pair<uint32_t, float>> edits;
        lane->setParameterCallback([&edits](uint32_t id, float value) { edits.emplace_back(id, value); });
        frame->addView(lane);
        plugFrame.pump(std::chrono::milliseconds(100));

        // The third of the eight steps: cells start 40 px in and are (540 - 40) / 8 wide, under the header.
        VSTGUI::CPoint onThirdStep(40.0 + 2.5 * 62.5, Krate::Plugins::ArpLaneHeader::kHeight + 10.0);
        const float picked = 2.0f / static_cast<float>(ThirdValue<Lane>::count - 1);

        const auto checkEveryStepPicked = [&] {
            for (int step = 0; step < kSteps; ++step) {
                CAPTURE(step);
                CHECK(lane->getNormalizedStepValue(step) == Catch::Approx(picked).margin(1e-6));
            }
            CHECK(lane->getNormalizedStepValue(kSteps) == 0.0f);  // beyond the lane's length: untouched
            REQUIRE(edits.size() == static_cast<size_t>(kSteps));
            for (int step = 0; step < kSteps; ++step) {
                CAPTURE(step);
                CHECK(edits.at(static_cast<size_t>(step)).first == kStepBaseId + static_cast<uint32_t>(step));
                CHECK(edits.at(static_cast<size_t>(step)).second == Catch::Approx(picked).margin(1e-6));
            }
        };

        SECTION("with Shift held on the step: the pick goes to every step of the lane's length") {
            lane->onMouseDown(onThirdStep, VSTGUI::CButtonState(VSTGUI::kLButton | VSTGUI::kShift));
            VSTGUI::COptionMenu* const menu = poppedMenu(frame);
            // A greyed title first says what the pick does; no hint line.
            CHECK(menu->getEntry(0)->getTitle() == Krate::Plugins::kArpStepMenuSetAllTitle);
            CHECK_FALSE(menu->getEntry(0)->isEnabled());
            CHECK(menu->getNbEntries() == ThirdValue<Lane>::count + 1);
            clickOpenMenuRow(frame, plugFrame, rowOf(menu, ThirdValue<Lane>::name));
            checkEveryStepPicked();
        }

        // The user's way (2026-12-14): open the plain menu, then hold Shift to pick. Before, only the clicked step
        // changed.
        SECTION("with Shift held on the pick in the plain menu: the pick goes to every step") {
            lane->onMouseDown(onThirdStep, VSTGUI::CButtonState(VSTGUI::kLButton));
            VSTGUI::COptionMenu* const menu = poppedMenu(frame);
            clickOpenMenuRow(frame, plugFrame, rowOf(menu, ThirdValue<Lane>::name), /*shift*/ true);
            checkEveryStepPicked();
        }

        SECTION("without Shift: the pick goes to the clicked step alone") {
            lane->onMouseDown(onThirdStep, VSTGUI::CButtonState(VSTGUI::kLButton));
            VSTGUI::COptionMenu* const menu = poppedMenu(frame);
            // The values first, then a greyed last line naming the Shift gesture (Linux shows no tooltips).
            CHECK(menu->getEntry(0)->getTitle() == ThirdValue<Lane>::first);
            const int32_t last = menu->getNbEntries() - 1;
            CHECK(menu->getEntry(last)->getTitle() == Krate::Plugins::kArpStepMenuSetAllHint);
            CHECK_FALSE(menu->getEntry(last)->isEnabled());
            CHECK(menu->getEntry(last - 1)->isSeparator());
            clickOpenMenuRow(frame, plugFrame, rowOf(menu, ThirdValue<Lane>::name));

            for (int step = 0; step < kSteps; ++step) {
                CAPTURE(step);
                CHECK(lane->getNormalizedStepValue(step) == Catch::Approx(step == 2 ? picked : 0.0f).margin(1e-6));
            }
            REQUIRE(edits.size() == 1);
            CHECK(edits.at(0).first == kStepBaseId + 2);
            CHECK(edits.at(0).second == Catch::Approx(picked).margin(1e-6));
        }
    }
    controller.terminate();
}

} // namespace

// Before the Shift gesture existed, a Shift+click opened the same menu as a plain click and the pick went to the
// clicked step alone.
TEST_CASE("Shift+click on an arp lane step sets every step from one menu pick", "[x11][editor][linux][arp-lane]") {
    requireDisplay();
    Krate::TestSupport::ensureVstguiInitialized();
    // Tall enough for the longest list (18 conditions and two more lines) without scrolling.
    const std::string uidesc = writeUidesc("krate_x11_arp_lane_menu.uidesc", "600, 500");
    SECTION("Condition lane") { checkStepMenu<Krate::Plugins::ArpConditionLane>(uidesc); }
    SECTION("Chord lane") { checkStepMenu<Krate::Plugins::ArpChordLane>(uidesc); }
    SECTION("Inversion lane") { checkStepMenu<Krate::Plugins::ArpInversionLane>(uidesc); }
}

}} // namespace KRATE_UNITY_ID
