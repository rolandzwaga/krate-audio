// ==============================================================================
// Gradus Editor Lifecycle Test
// ==============================================================================
// Regression guard for the editor-close use-after-free fixed in willClose():
// the speed-curve container was removed (destroying its child controls) before
// those child pointers were dynamic_cast'd to unregister listeners, crashing in
// __dynamic_cast on freed memory when the host closed the editor window.
//
// Exercises the full open -> close lifecycle headlessly via the shared harness.
// Run gradus_tests under AddressSanitizer (ENABLE_ASAN) to catch UAF regressions
// here as hard failures.

#include <editor_lifecycle_harness.h>
#include <editor_zoom_probe.h>
#include <preset_browser_probe.h>
#include <shared_editor_views_probe.h>
#include <registered_defaults_probe.h>
#include <terminate_with_editor_open_probe.h>

#include "controller/controller.h"
#include "plugin_ids.h"
#include "ui/arp_lane.h"
#include "ui/arp_lane_header.h"
#include "ui/detail_strip.h"
#include "ui/lane_tab_bar.h"
#include "ui/pin_flag_strip.h"
#include "ui/preset_overlays.h"
#include "ui/speed_curve_editor.h"
#include "ui/toggle_button.h"

#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/lib/controls/coptionmenu.h"
#include "vstgui/lib/controls/ctextlabel.h"
#include "vstgui/lib/cviewcontainer.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

#ifdef _WIN32
#include <process.h>  // _getpid: the temp preset directory names
#else
#include <unistd.h>  // getpid
#endif

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

TEST_CASE("Gradus editor open/close cycle is UAF- and leak-free",
          "[gradus][controller][ui][lifecycle]")
{
    Gradus::Controller controller;
    REQUIRE(controller.initialize(nullptr) == Steinberg::kResultOk);

    Krate::TestSupport::exerciseEditorLifecycle(
        controller, "editor",
        std::string(GRADUS_RESOURCES_DIR) + "/editor.uidesc",
        /*cycles=*/3);

    controller.terminate();
}

// Every Krate editor carries the shared views createSharedEditorView builds: one
// update banner, one Check for Updates button and one VersionLabel (VERSION_STR),
// and no hand-filled tag-9999 version label. tools/lint-plugin-editor-baseline.js
// requires this case in every plugin.
TEST_CASE("Gradus editor carries the shared update and version views",
          "[gradus][controller][ui][version]")
{
    ::Gradus::Controller controller;
    REQUIRE(controller.initialize(nullptr) == Steinberg::kResultOk);

    const auto count = Krate::TestSupport::openEditorAndCountSharedViews(
        controller, "editor", std::string(GRADUS_RESOURCES_DIR) + "/editor.uidesc");
    CHECK(count.banners == 1);
    CHECK(count.checkButtons == 1);
    CHECK(count.versionLabels == 1);
    CHECK(count.legacyTagged == 0);

    controller.terminate();
}

// Editor zoom (specs/ui-zoom/plan.md section 7.1): one "Zoom" dropdown, the first control of the Pattern row, drives
// the five steps; it is reachable at 200 %, remembered per computer, and never a parameter.
// tools/lint-plugin-editor-baseline.js requires this case once Gradus is in ZOOM_PLUGINS.
TEST_CASE("Gradus_EditorZoom", "[gradus][controller][ui][zoom]")
{
    ::Gradus::Controller controller;
    REQUIRE(controller.initialize(nullptr) == Steinberg::kResultOk);

    Krate::TestSupport::exerciseEditorZoom(controller, std::string(GRADUS_RESOURCES_DIR) + "/editor.uidesc",
                                           {.pluginName = "Gradus", .templateName = "editor", .controls = 1});

    controller.terminate();
}

// A fresh instance starts every parameter at its registered default, so a
// host's "reset to default" returns to the value the plugin opened with.
TEST_CASE("Gradus parameters start at their registered defaults",
          "[gradus][controller][defaults]")
{
    ::Gradus::Controller controller;
    REQUIRE(controller.initialize(nullptr) == Steinberg::kResultOk);

    const auto mismatches = Krate::TestSupport::parametersStartingOffTheirDefault(controller);
    for (const auto& m : mismatches)
        UNSCOPED_INFO(m);
    CHECK(mismatches.empty());

    controller.terminate();
}

// A host may terminate the controller before it removes the editor view. The update banner polls the update
// checker every 500 ms until the editor closes, so the checker must outlive terminate().
// Teeth under AddressSanitizer (Windows): a poll of a freed checker is a heap-use-after-free.
TEST_CASE("Gradus: terminating the controller before the editor closes leaves the update views safe",
          "[gradus][controller][ui][lifecycle][editor-uaf]")
{
    ::Gradus::Controller controller;
    REQUIRE(controller.initialize(nullptr) == Steinberg::kResultOk);
    Krate::TestSupport::terminateControllerWithEditorOpen(
        controller, "editor", std::string(GRADUS_RESOURCES_DIR) + "/editor.uidesc");
}

namespace {

[[nodiscard]] long gradusTestPid() {
#ifdef _WIN32
    return static_cast<long>(_getpid());
#else
    return static_cast<long>(getpid());
#endif
}

/// A user and a factory preset directory under the system temp directory, unique to this process and this call,
/// removed in the destructor so a failing REQUIRE cannot leak them.
class TempPresetDirs {
public:
    TempPresetDirs() {
        static int counter = 0;
        const std::string tag = std::to_string(gradusTestPid()) + "_" + std::to_string(++counter);
        const std::filesystem::path root = std::filesystem::temp_directory_path();
        user_ = root / ("gradus_terminate_probe_user_" + tag);
        factory_ = root / ("gradus_terminate_probe_factory_" + tag);
        std::error_code ec;
        std::filesystem::remove_all(user_, ec);
        std::filesystem::remove_all(factory_, ec);
        std::filesystem::create_directories(user_, ec);
        std::filesystem::create_directories(factory_, ec);
    }
    ~TempPresetDirs() {
        std::error_code ec;
        std::filesystem::remove_all(user_, ec);
        std::filesystem::remove_all(factory_, ec);
    }
    TempPresetDirs(const TempPresetDirs&) = delete;
    TempPresetDirs& operator=(const TempPresetDirs&) = delete;
    TempPresetDirs(TempPresetDirs&&) = delete;
    TempPresetDirs& operator=(TempPresetDirs&&) = delete;

    [[nodiscard]] const std::filesystem::path& user() const noexcept { return user_; }
    [[nodiscard]] const std::filesystem::path& factory() const noexcept { return factory_; }

private:
    std::filesystem::path user_;
    std::filesystem::path factory_;
};

}  // namespace

// The preset browser the editor built in didOpen keeps a raw PresetManager*, and its Presets button still opens it
// after terminate(): open() rescans the presets through that pointer, so the manager must outlive terminate().
// The controller's manager is rebuilt over empty temp user and factory directories, so the scan never creates or
// reads the real preset trees; the dirs are removed by their guard, declared before the controller so it outlives it.
// Teeth under AddressSanitizer: a scan through a freed manager is a heap-use-after-free in PresetManager::scanPresets.
TEST_CASE("Gradus: opening the preset browser after the controller terminates with the editor open is safe",
          "[gradus][controller][ui][lifecycle][editor-uaf]")
{
    const TempPresetDirs dirs;
    REQUIRE(std::filesystem::is_directory(dirs.user()));
    REQUIRE(std::filesystem::is_directory(dirs.factory()));

    ::Gradus::Controller controller;
    REQUIRE(controller.initialize(nullptr) == Steinberg::kResultOk);
    controller.replacePresetManagerForTest(dirs.user(), dirs.factory());
    Krate::Plugins::PresetManager* manager = controller.getPresetManager();
    REQUIRE(manager != nullptr);
    REQUIRE(manager->getUserPresetDirectory() == dirs.user());
    REQUIRE(manager->getFactoryPresetDirectory() == dirs.factory());

    Krate::TestSupport::terminateControllerWithEditorOpen(
        controller, "editor", std::string(GRADUS_RESOURCES_DIR) + "/editor.uidesc", {},
        [&controller](VSTGUI::VST3Editor* editor) {
            Krate::Plugins::openPresetBrowserIn(editor->getFrame());  // the Presets button's action
            CHECK(controller.getPresetManager() != nullptr);
        });
}

namespace {

/// The container directly holding the control tagged @p tag under @p container, or nullptr.
VSTGUI::CViewContainer* containerOfTag(VSTGUI::CViewContainer* container, std::int32_t tag) {
    VSTGUI::CViewContainer* found = nullptr;
    container->forEachChild([&](VSTGUI::CView* child) {
        if (found != nullptr) return;
        if (auto* control = dynamic_cast<VSTGUI::CControl*>(child);
            control != nullptr && control->getTag() == tag && dynamic_cast<VSTGUI::CTextLabel*>(child) == nullptr) {
            found = container;
        } else if (auto* sub = child->asViewContainer()) {
            found = containerOfTag(sub, tag);
        }
    });
    return found;
}

}  // namespace

// Regression (found in the zoom review images, specs/ui-zoom/plan.md section 10): the footer's "Vol", "Wave" and
// "Decay" captions (y 2-12) were drawn over their knobs and menu (which started at y 3 and y 9), so the arcs cut
// through the text. Ruled 2026-11-29: each caption sits to the LEFT of its control, on its centre line, and the
// knobs and the menu keep their size.
TEST_CASE("Gradus footer captions sit clear of their audition controls", "[gradus][ui]")
{
    Gradus::Controller controller;
    REQUIRE(controller.initialize(nullptr) == Steinberg::kResultOk);
    Krate::TestSupport::ensureVstguiInitialized();
    {
        const std::string uidesc = std::string(GRADUS_RESOURCES_DIR) + "/editor.uidesc";
        auto* editor = new VSTGUI::VST3Editor(&controller, "editor", uidesc.c_str());
        Steinberg::IPlugView* view = editor;
        REQUIRE(view->attached(nullptr, Krate::TestSupport::nativePlatformType()) == Steinberg::kResultTrue);
        REQUIRE(editor->getFrame() != nullptr);

        struct Captioned {
            const char* caption;
            std::int32_t tag;
        };
        for (const Captioned item : {Captioned{"Vol", Gradus::kAuditionVolumeId},
                                     Captioned{"Wave", Gradus::kAuditionWaveformId},
                                     Captioned{"Decay", Gradus::kAuditionDecayId}}) {
            CAPTURE(item.caption);
            VSTGUI::CViewContainer* footer = containerOfTag(editor->getFrame(), item.tag);
            REQUIRE(footer != nullptr);
            const VSTGUI::CView* control = nullptr;
            const VSTGUI::CView* caption = nullptr;
            footer->forEachChild([&](VSTGUI::CView* child) {
                if (auto* label = dynamic_cast<VSTGUI::CTextLabel*>(child)) {
                    if (label->getText() == item.caption) caption = child;
                } else if (auto* c = dynamic_cast<VSTGUI::CControl*>(child); c != nullptr && c->getTag() == item.tag) {
                    control = child;
                }
            });
            REQUIRE(control != nullptr);
            REQUIRE(caption != nullptr);
            const VSTGUI::CRect c = control->getViewSize();
            const VSTGUI::CRect t = caption->getViewSize();
            CAPTURE(t.left, t.top, t.right, t.bottom, c.left, c.top, c.right, c.bottom);
            CHECK(t.right <= c.left);  // the caption sits left of its control, not on it
            CHECK(std::abs(t.getCenter().y - c.getCenter().y) <= 1.0);  // on the control's centre line
            CHECK(c.top >= 0.0);
            CHECK(c.bottom <= footer->getViewSize().getHeight());  // and the control still fits the footer
            if (item.tag != Gradus::kAuditionWaveformId) {
                CHECK(c.getWidth() == 28.0);  // the knobs keep their size
            }
        }

        view->removed();
        view->release();
    }
    controller.terminate();
}

// Two editor windows on one instance: the Speed Curve switch of either shows and hides the curve in both, also after the
// other window has closed. Opening the second window used to free the listener of the first one's switch.
TEST_CASE("Gradus_SpeedCurveInEveryEditorWindow", "[gradus][controller][ui][lifecycle]")
{
    using Krate::TestSupport::PresetBrowserProbeDetail::ProbeEditor;
    Krate::TestSupport::ensureVstguiInitialized();
    ::Gradus::Controller controller;
    REQUIRE(controller.initialize(nullptr) == Steinberg::kResultOk);
    const std::string uidesc = std::string(GRADUS_RESOURCES_DIR) + "/editor.uidesc";

    /// How many of the window's 9 curve editors show: one per lane of the strip.
    const auto curvesShown = [](const ProbeEditor& window) {
        std::vector<::Gradus::SpeedCurveEditor*> curves;
        window.frame().getChildViewsOfType<::Gradus::SpeedCurveEditor>(curves, true);
        REQUIRE(curves.size() == 9);
        return std::ranges::count_if(curves, [](const auto* curve) { return curve->isVisible(); });
    };
    /// The switch of the window's Speed Curve bar: the bar lies directly in the frame.
    const auto turn = [](const ProbeEditor& window, bool on) {
        std::vector<Krate::Plugins::ToggleButton*> switches;
        window.frame().forEachChild([&switches](VSTGUI::CView* child) {
            std::vector<VSTGUI::COptionMenu*> presets;
            if (auto* bar = child->asViewContainer(); bar != nullptr && bar->getChildViewsOfType<VSTGUI::COptionMenu>(presets) == 1)
                bar->getChildViewsOfType<Krate::Plugins::ToggleButton>(switches);
        });
        REQUIRE(switches.size() == 1);
        switches.front()->setValueNormalized(on ? 1.0F : 0.0F);
        switches.front()->valueChanged();
    };

    for (const bool firstClosesFirst : {false, true}) {
        INFO((firstClosesFirst ? "the first window closes first" : "the second window closes first"));
        ProbeEditor first(controller, "editor", uidesc);
        ProbeEditor second(controller, "editor", uidesc);
        turn(first, true);
        CHECK(curvesShown(first) == 1);
        CHECK(curvesShown(second) == 1);
        turn(second, false);
        CHECK(curvesShown(first) == 0);
        CHECK(curvesShown(second) == 0);

        ProbeEditor& closing = firstClosesFirst ? first : second;
        ProbeEditor& staying = firstClosesFirst ? second : first;
        closing.close();
        turn(staying, true);
        CHECK(curvesShown(staying) == 1);
        turn(staying, false);
        CHECK(curvesShown(staying) == 0);
        staying.close();
    }
    controller.terminate();
}

// A curve drawn in the editor is still there when the editor is closed and opened again. The new window used to show the
// curve of the last load, and its next edit sent that one to the processor.
TEST_CASE("Gradus_EditedSpeedCurveSurvivesReopening", "[gradus][controller][ui][lifecycle]")
{
    using Krate::TestSupport::PresetBrowserProbeDetail::ProbeEditor;
    Krate::TestSupport::ensureVstguiInitialized();
    ::Gradus::Controller controller;
    REQUIRE(controller.initialize(nullptr) == Steinberg::kResultOk);
    const std::string uidesc = std::string(GRADUS_RESOURCES_DIR) + "/editor.uidesc";
    const auto curvesOf = [](const ProbeEditor& window) {
        std::vector<::Gradus::SpeedCurveEditor*> curves;
        window.frame().getChildViewsOfType<::Gradus::SpeedCurveEditor>(curves, true);
        REQUIRE(curves.size() == 9);
        return curves;
    };
    constexpr auto kPreset = ::Gradus::SpeedCurvePreset::Triangle;
    {
        ProbeEditor window(controller, "editor", uidesc);
        REQUIRE(curvesOf(window)[4]->curveData().presetIndex != static_cast<int>(kPreset));
        curvesOf(window)[4]->applyPreset(kPreset);
    }
    ProbeEditor window(controller, "editor", uidesc);
    CHECK(curvesOf(window)[4]->curveData().presetIndex == static_cast<int>(kPreset));
    CHECK(curvesOf(window)[3]->curveData().presetIndex != static_cast<int>(kPreset));
    window.close();
    controller.terminate();
}

namespace {

/// The Speed Curve bar of the window: the container of the label that says so.
VSTGUI::CViewContainer* speedCurveBarIn(VSTGUI::CViewContainer& container) {
    VSTGUI::CViewContainer* found = nullptr;
    container.forEachChild([&](VSTGUI::CView* child) {
        if (found != nullptr) return;
        if (const auto* label = dynamic_cast<VSTGUI::CTextLabel*>(child); label != nullptr && label->getText() == "Speed Curve")
            found = &container;
        else if (auto* sub = child->asViewContainer())
            found = speedCurveBarIn(*sub);
    });
    return found;
}

/// Where the view lies in the frame. CView::translateToGlobal adds nothing in a test: this frame is never attached.
VSTGUI::CRect frameRect(VSTGUI::CFrame& frame, const VSTGUI::CView* view) {
    VSTGUI::CRect rect;
    REQUIRE(Krate::TestSupport::detail::frameRectOf(&frame, view, {0, 0}, rect));
    return rect;
}

/// The visible controls and the lane tabs that `area` (frame coordinates) lies over. `origin` is where the container's
/// children start in the frame. `bar` itself is left out, and so are the curve editors, which lie over the lane on
/// purpose. Of a lane editor only what is below its header row counts.
void collectControlsUnder(VSTGUI::CViewContainer& container, const VSTGUI::CViewContainer* bar,
                          const VSTGUI::CPoint& origin, const VSTGUI::CRect& area, std::vector<std::string>& out) {
    container.forEachChild([&](VSTGUI::CView* child) {
        if (child == bar || !child->isVisible() || dynamic_cast<::Gradus::SpeedCurveEditor*>(child) != nullptr) return;
        VSTGUI::CRect rect = child->getViewSize();
        rect.offset(origin.x, origin.y);
        auto* const control = dynamic_cast<VSTGUI::CControl*>(child);
        if (control == nullptr && dynamic_cast<::Gradus::LaneTabBar*>(child) == nullptr) {
            if (auto* sub = child->asViewContainer()) collectControlsUnder(*sub, bar, rect.getTopLeft(), area, out);
            return;
        }
        if (dynamic_cast<Krate::Plugins::IArpLane*>(child) != nullptr) rect.top += Krate::Plugins::ArpLaneHeader::kHeight;
        rect.bound(area);
        if (rect.isEmpty()) return;
        if (const auto* label = dynamic_cast<VSTGUI::CTextLabel*>(child))
            out.push_back("label " + std::string(label->getText().data()));
        else
            out.push_back(control != nullptr ? "control " + std::to_string(control->getTag()) : "lane tabs");
    });
}

}  // namespace

// Gradus audit GRA-005: the opaque Speed Curve bar lay over the left end of the pin strip, so the pins of the first steps
// could be neither seen nor clicked (at 16 steps: 1 and part of 2, with the curve on 1 to 7).
TEST_CASE("Gradus: pin strip cells are not covered by the speed curve bar", "[gradus][controller][ui]")
{
    using Krate::TestSupport::PresetBrowserProbeDetail::ProbeEditor;
    constexpr int kPitchLane = 2;
    constexpr int kSpeedCurveLanes = 9;  // every lane of the strip
    Krate::TestSupport::ensureVstguiInitialized();
    ::Gradus::Controller controller;
    REQUIRE(controller.initialize(nullptr) == Steinberg::kResultOk);
    ProbeEditor window(controller, "editor", std::string(GRADUS_RESOURCES_DIR) + "/editor.uidesc");
    VSTGUI::CFrame& frame = window.frame();

    std::vector<::Gradus::DetailStrip*> strips;
    frame.getChildViewsOfType<::Gradus::DetailStrip>(strips, true);
    REQUIRE(strips.size() == 1);
    std::vector<::Gradus::PinFlagStrip*> pinStrips;
    frame.getChildViewsOfType<::Gradus::PinFlagStrip>(pinStrips, true);
    REQUIRE(pinStrips.size() == 1);
    ::Gradus::PinFlagStrip* pins = pinStrips.front();
    VSTGUI::CViewContainer* bar = speedCurveBarIn(frame);
    REQUIRE(bar != nullptr);
    std::vector<Krate::Plugins::ToggleButton*> switches;
    bar->getChildViewsOfType<Krate::Plugins::ToggleButton>(switches);
    REQUIRE(switches.size() == 1);
    const auto turnCurve = [&switches](bool on) {
        switches.front()->setValueNormalized(on ? 1.0F : 0.0F);
        switches.front()->valueChanged();
    };

    for (const bool curveOn : {false, true}) {
        strips.front()->selectLane(kPitchLane);
        turnCurve(curveOn);
        REQUIRE(bar->isVisible());
        REQUIRE(pins->isVisible());
        for (const int steps : {1, 8, 16, 32}) {
            pins->setNumSteps(steps);
            const VSTGUI::CRect area = frameRect(frame, pins);
            std::vector<int> covered;
            for (int step = 0; step < steps; ++step) {
                const VSTGUI::CPoint centre(area.left + (step + 0.5) * area.getWidth() / steps, area.getCenter().y);
                if (frame.getViewAt(centre, VSTGUI::GetViewOptions().deep()) != pins) covered.push_back(step + 1);
            }
            INFO("curve " << (curveOn ? "on" : "off") << ", " << steps << " steps");
            CAPTURE(covered);
            CHECK(covered.empty());
        }
    }

    // And wherever the bar lies, it covers no other control, on no lane.
    std::vector<std::string> underPins;
    collectControlsUnder(frame, bar, {0, 0}, frameRect(frame, pins), underPins);
    REQUIRE(underPins == std::vector<std::string>{"control -1"});  // the search finds a control inside the strip: the pins
    for (int lane = 0; lane < kSpeedCurveLanes; ++lane) {
        strips.front()->selectLane(lane);
        for (const bool curveOn : {false, true}) {
            turnCurve(curveOn);
            REQUIRE(bar->isVisible());
            const VSTGUI::CRect area = frameRect(frame, bar);
            std::vector<std::string> under;
            collectControlsUnder(frame, bar, {0, 0}, area, under);
            INFO("lane " << lane << ", curve " << (curveOn ? "on" : "off"));
            CAPTURE(under);
            CHECK(under.empty());
        }
    }

    window.close();
    controller.terminate();
}

// Gradus audit GRA-061: the Modifier lane sets Accent steps, but how much louder they play could only be changed by
// automation. Its knob shows with the Modifier lane, with a caption, and lies over no other control.
TEST_CASE("Gradus: the Modifier lane has a knob for the accent velocity", "[gradus][controller][ui]")
{
    using Krate::TestSupport::PresetBrowserProbeDetail::ProbeEditor;
    constexpr int kModifierLane = 3;
    constexpr int kLanes = 9;
    Krate::TestSupport::ensureVstguiInitialized();
    ::Gradus::Controller controller;
    REQUIRE(controller.initialize(nullptr) == Steinberg::kResultOk);
    ProbeEditor window(controller, "editor", std::string(GRADUS_RESOURCES_DIR) + "/editor.uidesc");
    VSTGUI::CFrame& frame = window.frame();

    std::vector<VSTGUI::CControl*> controls;
    frame.getChildViewsOfType<VSTGUI::CControl>(controls, true);
    REQUIRE(controls.size() > 50);
    std::erase_if(controls, [](const auto* control) {
        return control->getTag() != static_cast<std::int32_t>(::Gradus::kArpAccentVelocityId);
    });
    INFO("controls for the parameter Arp Accent Vel in the editor: " << controls.size());
    REQUIRE(controls.size() == 1);
    VSTGUI::CControl* knob = controls.front();

    // It shows the parameter, which starts at 30, and a turn of it is the user's edit.
    CHECK(std::abs(knob->getValueNormalized() - 30.0F / 127.0F) < 0.001F);
    CHECK(std::abs((knob->getDefaultValue() - knob->getMin()) / (knob->getMax() - knob->getMin()) - 30.0F / 127.0F) < 0.001F);
    knob->beginEdit();
    knob->setValueNormalized(90.0F / 127.0F);
    knob->valueChanged();
    knob->endEdit();
    CHECK(std::abs(controller.getParamNormalized(::Gradus::kArpAccentVelocityId) - 90.0 / 127.0) < 0.001);

    // Its caption: the label that ends where the knob starts, on its centre line.
    const VSTGUI::CRect area = frameRect(frame, knob);
    std::vector<VSTGUI::CTextLabel*> captions;
    frame.getChildViewsOfType<VSTGUI::CTextLabel>(captions, true);
    std::erase_if(captions, [&](const auto* label) {
        return std::string(label->getText().data()).find("Acc") == std::string::npos;
    });
    REQUIRE(captions.size() == 1);
    const VSTGUI::CRect caption = frameRect(frame, captions.front());
    CHECK(caption.right <= area.left);
    CHECK(caption.right >= area.left - 8.0);
    CHECK(std::abs(caption.getCenter().y - area.getCenter().y) <= 2.0);

    std::vector<::Gradus::DetailStrip*> strips;
    frame.getChildViewsOfType<::Gradus::DetailStrip>(strips, true);
    REQUIRE(strips.size() == 1);
    VSTGUI::CViewContainer* bar = speedCurveBarIn(frame);
    REQUIRE(bar != nullptr);
    std::vector<Krate::Plugins::ToggleButton*> switches;
    bar->getChildViewsOfType<Krate::Plugins::ToggleButton>(switches);
    REQUIRE(switches.size() == 1);

    CHECK_FALSE(knob->isVisible());  // a new window shows the Velocity lane
    CHECK_FALSE(captions.front()->isVisible());
    for (const bool curveOn : {false, true}) {
        for (int lane = 0; lane < kLanes; ++lane) {
            strips.front()->selectLane(lane);
            switches.front()->setValueNormalized(curveOn ? 1.0F : 0.0F);
            switches.front()->valueChanged();
            INFO("lane " << lane << ", curve " << (curveOn ? "on" : "off"));
            CHECK(knob->isVisible() == (lane == kModifierLane));
            CHECK(captions.front()->isVisible() == (lane == kModifierLane));
            if (lane != kModifierLane) continue;
            REQUIRE(bar->isVisible());
            VSTGUI::CRect shared = frameRect(frame, bar);
            shared.bound(area);
            CHECK(shared.isEmpty());
            std::vector<std::string> under;
            collectControlsUnder(frame, nullptr, {0, 0}, area, under);
            collectControlsUnder(frame, nullptr, {0, 0}, caption, under);
            CAPTURE(under);
            CHECK(under.size() == 2);  // the knob and its caption
        }
    }

    window.close();
    controller.terminate();
}

// Two editor windows on one instance: each window's Presets and Save buttons open their overlay in that window, after one
// press, and keeps working when the other window closes. tools/lint-plugin-editor-baseline.js requires this call.
TEST_CASE("Gradus_PresetBrowserPerEditor", "[gradus][controller][ui][preset-browser]")
{
    ::Gradus::Controller controller;
    REQUIRE(controller.initialize(nullptr) == Steinberg::kResultOk);

    Krate::TestSupport::checkPresetBrowserPerEditor(
        controller, std::string(GRADUS_RESOURCES_DIR) + "/editor.uidesc",
        {.saveTitle = "Save", .saveButtons = 1,
         .usePresetDirs = [&controller](const std::filesystem::path& user, const std::filesystem::path& factory) {
             controller.replacePresetManagerForTest(user, factory);
         }});

    controller.terminate();
}

}} // namespace KRATE_UNITY_ID
