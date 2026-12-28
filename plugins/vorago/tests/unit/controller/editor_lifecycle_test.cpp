// ==============================================================================
// Vorago - editor lifecycle tests (Phase 11 SC-012, Phase 13 SC-016 a)
// ==============================================================================
// The [lifecycle] tag is REQUIRED: valgrind-nightly.yml selects cases by it.
//
// SECTION "PresetConfigIsLive" (SC-012.3, FR-050, FR-052): the preset config
// drives a LIVE PresetManager scan. Both directory overrides point at SEPARATE
// temp directories (P-4): scanPresets() scans user AND factory
// (preset_manager.cpp:41-49), so one shared directory double-counts, and an
// unset user override would read the machine's real user preset folder.
// Phase 13 (plan D-4): the browser tab labels are "All" + the subcategories.
//
// SECTION "HarnessCycles" (SC-016 a, FR-055): ten headless open/close cycles
// through the shared harness (tests/test_helpers/editor_lifecycle_harness.h:102)
// - every cycle builds and drops the EcosystemView, the page sub-controller and
// the PresetBrowserView overlay - then the controller's preset manager is non-null.
//
// SECTION "EditorBindsSurface" (SC-016 a, FR-041, FR-042, FR-071): the BUILT
// view tree carries exactly the 106 + kNumEcosystemRosterParams bound controls
// (every registered ID except the hidden 4 and 5), exactly one EcosystemView,
// and the preset browser overlay; the controller's frame-owned pointers are
// dropped on close; unknown
// custom-view and sub-controller names return null.
// The getTag() >= 0 filter is load-bearing: CTextLabel IS-A CControl and keeps
// tag -1 when untagged, so an unfiltered walk would also count the labels.
// Session tags (>= Vorago::UI::kSessionTagBase: page strip, preset button) are
// never ParamIDs and are excluded. The walk never descends into the didOpen
// PresetBrowserView overlay: it holds its own tagged buttons (tags 1-31,
// preset_browser_view.h:34-50) that would collide with ParamIDs 1-5.
//
// NEVER name a kPlatformType* constant here - always
// Krate::TestSupport::nativePlatformType() (lint-platform-type-literals.js).
// ==============================================================================

#include "test_helpers/editor_lifecycle_harness.h"
#include <shared_editor_views_probe.h>
#include <editor_zoom_probe.h>
#include <preset_browser_probe.h>
#include <registered_defaults_probe.h>
#include <terminate_with_editor_open_probe.h>

#include "controller/controller.h"
#include "plugin_ids.h"
#include "preset/preset_manager.h"
#include "preset/vorago_preset_config.h"
#include "ui/ecosystem_view.h"
#include "ui/panel_sub_controller.h"
#include "unit/param_table_expected.h"
#include "update/vorago_update_config.h"
#include "vorago_test_fixture.h"  // VoragoTest::kNumEcosystemRosterParams

#include "ui/preset_browser_view.h"
#include "ui/preset_overlays.h"

#include "pluginterfaces/base/smartpointer.h"
#include "pluginterfaces/gui/iplugview.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/cview.h"
#include "vstgui/lib/cviewcontainer.h"
#include "vstgui/lib/controls/ccontrol.h"
#include "vstgui/plugin-bindings/vst3editor.h"
#include "vstgui/uidescription/uiattributes.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <set>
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

namespace {

/// Per-run counter for unique temp directory names. Seeded from the clock so two
/// concurrent runs of the binary do not share a directory.
unsigned long long nextTempCounter() {
    static unsigned long long counter = static_cast<unsigned long long>(
        std::chrono::steady_clock::now().time_since_epoch().count());
    return ++counter;
}

/// Recursive walk collecting every CControl bound to a parameter
/// (0 <= tag < kSessionTagBase) and counting EcosystemView instances. Never
/// descends into the PresetBrowserView overlay (its own tagged buttons).
void collectBoundControls(VSTGUI::CViewContainer* container,
                          std::vector<VSTGUI::CControl*>& out,
                          std::size_t& ecosystemViewCount) {
    if (container == nullptr) {
        return;
    }
    const std::uint32_t count = container->getNbViews();
    for (std::uint32_t i = 0; i < count; ++i) {
        VSTGUI::CView* view = container->getView(i);
        if (view == nullptr) {
            continue;
        }
        if (dynamic_cast<::Vorago::UI::EcosystemView*>(view) != nullptr) {
            ++ecosystemViewCount;
        }
        if (auto* control = dynamic_cast<VSTGUI::CControl*>(view)) {
            const std::int32_t tag = control->getTag();
            if (tag >= 0 && tag < ::Vorago::UI::kSessionTagBase) {
                out.push_back(control);
            }
        }
        if (dynamic_cast<Krate::Plugins::PresetBrowserView*>(view) != nullptr) {
            continue;
        }
        if (auto* child = dynamic_cast<VSTGUI::CViewContainer*>(view)) {
            collectBoundControls(child, out, ecosystemViewCount);
        }
    }
}

}  // namespace

TEST_CASE("Vorago_EditorLifecycle", "[vorago][controller][ui][lifecycle]") {
    SECTION("PresetConfigIsLive") {
        const auto cfg = ::Vorago::makeVoragoPresetConfig();
        REQUIRE(cfg.pluginName == "Vorago");
        REQUIRE(cfg.pluginCategoryDesc == "Synth");
        REQUIRE(cfg.subcategoryNames == std::vector<std::string>{"Init", "Drones", "Abyss", "Caverns",
                                                              "Organisms", "Machines", "Textures",
                                                              "Ghosts"});  // spec FR-001 / Q6 + Init
        REQUIRE(::Vorago::makeVoragoPresetTabLabels() ==
                std::vector<std::string>{"All", "Init", "Drones", "Abyss", "Caverns", "Organisms",
                                         "Machines", "Textures", "Ghosts"});  // plan D-4 (T012)
        const bool processorUidMatches = (cfg.processorUID == ::Vorago::kProcessorUID);
        REQUIRE(processorUidMatches);

        namespace fs = std::filesystem;
        const auto n = std::to_string(nextTempCounter());
        const fs::path tempRoot = fs::temp_directory_path();
        const fs::path userDir = tempRoot / ("vorago_sc012_user_" + n);
        const fs::path factoryDir = tempRoot / ("vorago_sc012_factory_" + n);

        std::error_code ec;
        fs::remove_all(userDir, ec);
        fs::remove_all(factoryDir, ec);
        REQUIRE(fs::create_directories(userDir));
        REQUIRE(fs::create_directories(factoryDir / "Drones"));
        {
            // Zero-byte probe: the scan keys on the .vstpreset extension and the
            // parent directory name only (preset_manager.cpp:63, :95-101).
            std::ofstream probe(factoryDir / "Drones" / "Probe.vstpreset",
                                std::ios::binary);
            REQUIRE(probe.good());
        }

        std::size_t presetCount = 0;
        std::string firstSubcategory;
        {
            Krate::Plugins::PresetManager pm(cfg, userDir, factoryDir);
            const auto presets = pm.scanPresets();
            presetCount = presets.size();
            if (!presets.empty()) {
                firstSubcategory = presets[0].subcategory;
            }
        }

        // Remove the temp tree BEFORE asserting so a failure does not leak it.
        fs::remove_all(userDir, ec);
        fs::remove_all(factoryDir, ec);

        REQUIRE(presetCount == 1);
        REQUIRE(firstSubcategory == "Drones");

        // FR-051: the filesystem half agrees with the config list.
        REQUIRE(fs::is_directory(VORAGO_RESOURCES_DIR "/presets/Drones"));

        const auto u = ::Vorago::makeVoragoUpdateConfig();
        REQUIRE(u.endpointUrl == "https://rolandzwaga.github.io/krate-audio/versions.json");
        REQUIRE(u.pluginName == "Vorago");
    }

    SECTION("HarnessCycles") {  // SC-016 a
        auto controller = Steinberg::owned(new ::Vorago::Controller());
        REQUIRE(controller->initialize(nullptr) == Steinberg::kResultOk);

        Krate::TestSupport::exerciseEditorLifecycle(
            *controller, "editor", std::string(VORAGO_RESOURCES_DIR) + "/editor.uidesc",
            /*cycles=*/10);

        REQUIRE(controller->presetManagerForTest() != nullptr);
        REQUIRE(controller->terminate() == Steinberg::kResultOk);
    }

    SECTION("EditorBindsSurface") {  // SC-016 a, FR-041, FR-042, FR-071
        auto controller = Steinberg::owned(new ::Vorago::Controller());
        REQUIRE(controller->initialize(nullptr) == Steinberg::kResultOk);

        // Resolved exactly as the harness does: absolute path to the source file.
        Krate::TestSupport::ensureVstguiInitialized();
        const std::string uidescPath = std::string(VORAGO_RESOURCES_DIR) + "/editor.uidesc";
        auto* editor = new VSTGUI::VST3Editor(controller.get(), "editor", uidescPath.c_str());
        Steinberg::IPlugView* view = editor;
        REQUIRE(view->attached(nullptr, Krate::TestSupport::nativePlatformType()) ==
                Steinberg::kResultTrue);
        REQUIRE(editor->getFrame() != nullptr);

        std::vector<VSTGUI::CControl*> controls;
        std::size_t ecosystemViewCount = 0;
        collectBoundControls(editor->getFrame(), controls, ecosystemViewCount);

        std::set<std::int32_t> tags;
        for (auto* control : controls) {
            tags.insert(control->getTag());
        }

        // Every registered ID except the hidden 4 (SustainPedal) and 5
        // (ChannelPressure). Explicit casts, not brace-narrowing: ParamID is uint32.
        std::set<std::int32_t> expected;
        for (const auto& row : VoragoTest::kExpectedParams) {
            if (row.id != 4u && row.id != 5u) {
                expected.insert(static_cast<std::int32_t>(row.id));
            }
        }
        REQUIRE(expected.size() == 106u + VoragoTest::kNumEcosystemRosterParams);

        const std::size_t controlCount = controls.size();
        const bool tagsMatch = (tags == expected);
        const bool ecosystemViewWhileOpen = (controller->ecosystemViewForTest() != nullptr);
        const bool browserWhileOpen = (controller->presetBrowserViewForTest() != nullptr);

        // FR-071: the header button's open path reaches the overlay.
        ::Vorago::Controller::openPresetBrowser(editor);
        const auto* browser = controller->presetBrowserViewForTest();
        const bool browserOpened = (browser != nullptr) && browser->isOpen();

        // Unknown names fall through to null (FR-042, FR-043).
        VSTGUI::UIAttributes noAttributes;
        VSTGUI::CView* unknownView =
            controller->createCustomView("Nope", noAttributes, nullptr, editor);
        VSTGUI::IController* unknownSub = controller->createSubController("Nope", nullptr, editor);
        const bool unknownViewNull = (unknownView == nullptr);
        const bool unknownSubNull = (unknownSub == nullptr);

        view->removed();
        const bool ecosystemViewAfterClose = (controller->ecosystemViewForTest() != nullptr);
        const bool browserAfterClose = (controller->presetBrowserViewForTest() != nullptr);
        view->release();
        REQUIRE(controller->terminate() == Steinberg::kResultOk);

        REQUIRE(controlCount == 106u + VoragoTest::kNumEcosystemRosterParams);
        REQUIRE(tagsMatch);
        REQUIRE(ecosystemViewCount == 1u);
        REQUIRE(ecosystemViewWhileOpen);
        REQUIRE(browserWhileOpen);  // R-2: no save-dialog accessor to assert
        REQUIRE(browserOpened);
        REQUIRE(unknownViewNull);
        REQUIRE(unknownSubNull);
        REQUIRE_FALSE(ecosystemViewAfterClose);
        REQUIRE_FALSE(browserAfterClose);
    }

    SECTION("CreateViewNames") {  // FR-055
        auto controller = Steinberg::owned(new ::Vorago::Controller());
        REQUIRE(controller->initialize(nullptr) == Steinberg::kResultOk);
        Krate::TestSupport::ensureVstguiInitialized();

        REQUIRE(controller->createView("nonsense") == nullptr);

        Steinberg::IPlugView* editorView = controller->createView(Steinberg::Vst::ViewType::kEditor);
        REQUIRE(editorView != nullptr);
        const bool isVst3Editor = dynamic_cast<VSTGUI::VST3Editor*>(editorView) != nullptr;
        editorView->release();
        REQUIRE(isVst3Editor);

        REQUIRE(controller->terminate() == Steinberg::kResultOk);
    }
}

// Every Krate editor carries the shared views createSharedEditorView builds: one
// update banner, one Check for Updates button and one VersionLabel (VERSION_STR),
// and no hand-filled tag-9999 version label. tools/lint-plugin-editor-baseline.js
// requires this case in every plugin.
TEST_CASE("Vorago editor carries the shared update and version views",
          "[vorago][controller][ui][version]")
{
    ::Vorago::Controller controller;
    REQUIRE(controller.initialize(nullptr) == Steinberg::kResultOk);

    const auto count = Krate::TestSupport::openEditorAndCountSharedViews(
        controller, "editor", std::string(VORAGO_RESOURCES_DIR) + "/editor.uidesc");
    CHECK(count.banners == 1);
    CHECK(count.checkButtons == 1);
    CHECK(count.versionLabels == 1);
    CHECK(count.legacyTagged == 0);

    controller.terminate();
}

// Editor zoom (specs/ui-zoom/plan.md section 7.3): one "Zoom" dropdown in the header, after PRESETS, drives the
// five steps; it is reachable at 200 %, remembered per computer, and never a parameter.
// tools/lint-plugin-editor-baseline.js requires this case once Vorago is in ZOOM_PLUGINS.
TEST_CASE("Vorago_EditorZoom", "[vorago][controller][ui][zoom]")
{
    ::Vorago::Controller controller;
    REQUIRE(controller.initialize(nullptr) == Steinberg::kResultOk);

    Krate::TestSupport::exerciseEditorZoom(controller, std::string(VORAGO_RESOURCES_DIR) + "/editor.uidesc",
                                           {.pluginName = "Vorago", .templateName = "editor", .controls = 1});

    controller.terminate();
}

// A fresh instance starts every parameter at its registered default, so a
// host's "reset to default" returns to the value the plugin opened with.
TEST_CASE("Vorago parameters start at their registered defaults",
          "[vorago][controller][defaults]")
{
    ::Vorago::Controller controller;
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
TEST_CASE("Vorago: terminating the controller before the editor closes leaves the update views safe",
          "[vorago][controller][ui][lifecycle][editor-uaf]")
{
    ::Vorago::Controller controller;
    REQUIRE(controller.initialize(nullptr) == Steinberg::kResultOk);
    Krate::TestSupport::terminateControllerWithEditorOpen(
        controller, "editor", std::string(VORAGO_RESOURCES_DIR) + "/editor.uidesc");
}

namespace {

[[nodiscard]] long voragoTestPid() {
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
        const std::string tag = std::to_string(voragoTestPid()) + "_" + std::to_string(++counter);
        const std::filesystem::path root = std::filesystem::temp_directory_path();
        user_ = root / ("vorago_terminate_probe_user_" + tag);
        factory_ = root / ("vorago_terminate_probe_factory_" + tag);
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
// reads the real preset trees (the browser opens whatever the scan finds); the dirs are removed by their guard,
// declared before the controller so it outlives it.
// Teeth under AddressSanitizer: a scan through a freed manager is a heap-use-after-free in PresetManager::scanPresets.
TEST_CASE("Vorago: opening the preset browser after the controller terminates with the editor open is safe",
          "[vorago][controller][ui][lifecycle][editor-uaf]")
{
    const TempPresetDirs dirs;
    REQUIRE(std::filesystem::is_directory(dirs.user()));
    REQUIRE(std::filesystem::is_directory(dirs.factory()));

    ::Vorago::Controller controller;
    REQUIRE(controller.initialize(nullptr) == Steinberg::kResultOk);
    controller.replacePresetManagerForTest(dirs.user(), dirs.factory());
    Krate::Plugins::PresetManager* manager = controller.presetManagerForTest();
    REQUIRE(manager != nullptr);
    REQUIRE(manager->getUserPresetDirectory() == dirs.user());
    REQUIRE(manager->getFactoryPresetDirectory() == dirs.factory());

    Krate::TestSupport::terminateControllerWithEditorOpen(
        controller, "editor", std::string(VORAGO_RESOURCES_DIR) + "/editor.uidesc", {},
        [&controller](VSTGUI::VST3Editor* editor) {
            const Krate::Plugins::PresetBrowserView* browser =
                Krate::Plugins::presetBrowserIn(Krate::Plugins::frameOf(editor));
            REQUIRE(browser != nullptr);
            ::Vorago::Controller::openPresetBrowser(editor);  // the Presets button's action
            CHECK(browser->isOpen());
            CHECK(controller.presetManagerForTest() != nullptr);
        });
}

// Two editor windows on one instance: each window's Presets button opens the overlay in that window, after one
// press, and keeps working when the other window closes. tools/lint-plugin-editor-baseline.js requires this call.
TEST_CASE("Vorago_PresetBrowserPerEditor", "[vorago][controller][ui][preset-browser]")
{
    ::Vorago::Controller controller;
    REQUIRE(controller.initialize(nullptr) == Steinberg::kResultOk);

    Krate::TestSupport::checkPresetBrowserPerEditor(
        controller, std::string(VORAGO_RESOURCES_DIR) + "/editor.uidesc",
        {.presetsTitle = "PRESETS",
         .usePresetDirs = [&controller](const std::filesystem::path& user, const std::filesystem::path& factory) {
             controller.replacePresetManagerForTest(user, factory);
         }});

    controller.terminate();
}

}} // namespace KRATE_UNITY_ID
