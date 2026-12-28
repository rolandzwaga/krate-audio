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

    /// How many of the window's 8 curve editors show.
    const auto curvesShown = [](const ProbeEditor& window) {
        std::vector<::Gradus::SpeedCurveEditor*> curves;
        window.frame().getChildViewsOfType<::Gradus::SpeedCurveEditor>(curves, true);
        REQUIRE(curves.size() == 8);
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
        REQUIRE(curves.size() == 8);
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
