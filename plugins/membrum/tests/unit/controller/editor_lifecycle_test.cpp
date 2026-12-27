// ==============================================================================
// Membrum Editor Lifecycle Test
// ==============================================================================
// Exercises the full editor open -> close lifecycle headlessly via the shared
// harness, guarding against use-after-free / dangling-pointer crashes in the
// VST3EditorDelegate teardown path (verifyView/didOpen/willClose). Run under
// AddressSanitizer or valgrind to catch UAF regressions as hard failures.

#include <editor_lifecycle_harness.h>
#include <shared_editor_views_probe.h>
#include <editor_zoom_probe.h>
#include <preset_browser_probe.h>

#include "controller/controller.h"
#include "plugin_ids.h"
// The shared controls the uidesc names register their ViewCreators when their header is included (entry.cpp is not
// in membrum_tests), so the tree built here matches the plugin's.
#include "ui/arc_knob.h"
#include "ui/fieldset_container.h"
#include "ui/outline_button.h"
#include "ui/toggle_button.h"

#include <editor_screenshot.h>

#include <base/source/updatehandler.h>
#include <vstgui/lib/cframe.h>
#include <vstgui/plugin-bindings/vst3editor.h>
#include <vstgui/uidescription/uiviewswitchcontainer.h>

#include <string>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

TEST_CASE("Membrum editor open/close cycle is UAF- and leak-free",
          "[membrum][controller][ui][lifecycle]")
{
    Membrum::Controller controller;
    REQUIRE(controller.initialize(nullptr) == Steinberg::kResultOk);

    Krate::TestSupport::exerciseEditorLifecycle(
        controller, "EditorDefault",
        std::string(MEMBRUM_RESOURCES_DIR) + "/editor.uidesc",
        /*cycles=*/3);

    controller.terminate();
}

// Every Krate editor carries the shared views createSharedEditorView builds: one
// update banner, one Check for Updates button and one VersionLabel (VERSION_STR),
// and no hand-filled tag-9999 version label. tools/lint-plugin-editor-baseline.js
// requires this case in every plugin.
TEST_CASE("Membrum editor carries the shared update and version views",
          "[membrum][controller][ui][version]")
{
    ::Membrum::Controller controller;
    REQUIRE(controller.initialize(nullptr) == Steinberg::kResultOk);

    const auto count = Krate::TestSupport::openEditorAndCountSharedViews(
        controller, "EditorDefault", std::string(MEMBRUM_RESOURCES_DIR) + "/editor.uidesc");
    CHECK(count.banners == 1);
    CHECK(count.checkButtons == 1);
    CHECK(count.versionLabels == 1);
    CHECK(count.legacyTagged == 0);

    controller.terminate();
}

// Editor zoom (specs/ui-zoom/plan.md): one ZoomSegments control in the reachable 900 x 450 area (the selected-pad
// panel shows one of its two templates, each carrying the control), every step resizes the frame and is remembered,
// a refused resize reverts, and no zoom pick reaches the host as a parameter edit.
TEST_CASE("Membrum_EditorZoom", "[membrum][controller][ui][zoom]")
{
    ::Membrum::Controller controller;
    REQUIRE(controller.initialize(nullptr) == Steinberg::kResultOk);

    Krate::TestSupport::exerciseEditorZoom(controller, std::string(MEMBRUM_RESOURCES_DIR) + "/editor.uidesc",
                                           {.pluginName = "Membrum", .templateName = "EditorDefault", .controls = 1});

    controller.terminate();
}

// The selected-pad panel is a UIViewSwitchContainer: every Simple/Advanced toggle (kUiModeId, from the host, from
// automation or from the template's own mode button) destroys one template and builds the other, and
// Controller::viewWillDelete must null every cached raw pointer into the destroyed one. Nothing else in the gated
// suite swaps the template while an editor frame exists (the only other live swap is the hidden screenshot case).
// The pass condition is that nothing crashes; ASan / valgrind give it teeth.
TEST_CASE("Membrum editor survives Simple/Advanced toggles while open",
          "[membrum][controller][ui][lifecycle]")
{
    namespace Shots = ::Krate::TestSupport::Screenshots;

    REQUIRE(Shots::initPlatformForShots());
    auto controller = Steinberg::owned(new Membrum::Controller());
    REQUIRE(controller->initialize(nullptr) == Steinberg::kResultOk);
    Krate::TestSupport::ensureVstguiInitialized();

    const std::string uidesc = std::string(MEMBRUM_RESOURCES_DIR) + "/editor.uidesc";
    auto* editor = new VSTGUI::VST3Editor(controller.get(), "EditorDefault", uidesc.c_str());
    Steinberg::IPlugView* view = editor;
    REQUIRE(view->attached(nullptr, Krate::TestSupport::nativePlatformType()) == Steinberg::kResultTrue);
    VSTGUI::CFrame* cframe = editor->getFrame();
    REQUIRE(cframe != nullptr);
    VSTGUI::CViewContainer* root =
        cframe->getView(0) != nullptr ? cframe->getView(0)->asViewContainer() : nullptr;
    REQUIRE(root != nullptr);
    // A headless frame has no window, so CFrame::open never attaches the tree.
    if (!root->isAttached()) {
        root->attached(cframe);
    }
    Steinberg::UpdateHandler::instance()->triggerDeferedUpdates();
    auto* panel = Shots::findFirst<VSTGUI::UIViewSwitchContainer>(root);
    REQUIRE(panel != nullptr);

    const auto modeIndex = [&controller] {
        return controller->getParamNormalized(Membrum::kUiModeId) >= 0.5 ? 1 : 0;
    };

    // Writes every registered parameter except the mode, so each cached view (pad-selection proxies, per-pad IDs,
    // morph, pitch-envelope and filter-envelope views) is asked to update after the swap.
    const auto pushParameters = [&controller](int i) {
        const Steinberg::int32 count = controller->getParameterCount();
        for (Steinberg::int32 k = 0; k < count; ++k) {
            Steinberg::Vst::ParameterInfo info{};
            if (controller->getParameterInfo(k, info) != Steinberg::kResultOk ||
                info.id == Membrum::kUiModeId) {
                continue;
            }
            controller->setParamNormalized(info.id, (i % 2) != 0 ? 0.25 : 0.75);
        }
        Steinberg::UpdateHandler::instance()->triggerDeferedUpdates();
    };

    const auto toggle = [&](int i, bool allowClick) {
        if (allowClick && (i % 2) != 0) {
            // The user's click on the template's own mode button.
            auto* btn = Shots::findFirst<Krate::Plugins::OutlineActionButton>(
                panel, [](Krate::Plugins::OutlineActionButton* b) {
                    return b->getViewSize() == VSTGUI::CRect(312, 4, 392, 24);
                });
            REQUIRE(btn != nullptr);
            VSTGUI::CPoint where(352, 14);
            btn->onMouseDown(where, VSTGUI::CButtonState(VSTGUI::kLButton));
        } else {
            // A host or automation write.
            controller->setParamNormalized(Membrum::kUiModeId, modeIndex() == 1 ? 0.0 : 1.0);
        }
        Steinberg::UpdateHandler::instance()->triggerDeferedUpdates();
    };

    SECTION("synchronous swaps")
    {
        panel->setAnimationTime(0);
        for (int i = 0; i < 20; ++i) {
            INFO("iteration " << i);
            toggle(i, true);
            REQUIRE(panel->getCurrentViewIndex() == modeIndex());
            pushParameters(i);
        }
    }

    SECTION("swaps left mid-fade at close")
    {
        // The uidesc's 120 ms fade stays: no timer runs, so fades are still pending when the editor closes.
        for (int i = 0; i < 20; ++i) {
            INFO("iteration " << i);
            toggle(i, false);
            pushParameters(i);
        }
    }

    // The tree was attached by hand above (a headless frame never does), so detach it the same way before the
    // frame destroys it.
    if (root->isAttached()) {
        root->removed(cframe);
    }
    view->removed();
    view->release();
    REQUIRE(controller->terminate() == Steinberg::kResultOk);
}

// Two editor windows on one instance: each window's Presets button opens the overlay in that window, after one
// press, and keeps working when the other window closes. tools/lint-plugin-editor-baseline.js requires this call.
TEST_CASE("Membrum_PresetBrowserPerEditor", "[membrum][controller][ui][preset-browser]")
{
    ::Membrum::Controller controller;
    REQUIRE(controller.initialize(nullptr) == Steinberg::kResultOk);

    Krate::TestSupport::checkPresetBrowserPerEditor(
        controller, std::string(MEMBRUM_RESOURCES_DIR) + "/editor.uidesc",
        {.templateName = "EditorDefault", .presetsTitle = "Browse", .presetsButtons = 2,
         .usePresetDirs = [&controller](const std::filesystem::path& user, const std::filesystem::path& factory) {
             controller.kitPresetManagerForTest(user, factory);
             controller.padPresetManagerForTest(user, factory);
         }});

    controller.terminate();
}

}} // namespace KRATE_UNITY_ID
