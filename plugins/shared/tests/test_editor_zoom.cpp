// ==============================================================================
// Editor zoom (specs/ui-zoom/plan.md, Phase 0)
// ==============================================================================
// The shared zoom code every plugin uses: the five steps, the design-rectangle helper, the per-plugin store
// (ui_state.json beside update_state.json), the KrateVST3Editor zoom API and the two zoom controls. The last case runs
// the plugin-facing probe (tests/test_helpers/editor_zoom_probe.h) against a small editor that carries one control of
// each kind, so the probe itself is tested before any plugin relies on it.
// ==============================================================================

#include "ui/editor_zoom.h"
#include "ui/krate_vst3_editor.h"
#include "ui/zoom_control_view.h"
#include "platform/preset_paths.h"

#include <editor_lifecycle_harness.h>
#include <editor_zoom_probe.h>
#include <scoped_settings_dir.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include "public.sdk/source/vst/vsteditcontroller.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/controls/coptionmenu.h"
#include "vstgui/lib/controls/csegmentbutton.h"
#include "vstgui/plugin-bindings/vst3editor.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

// Unity build: this file's declarations stay in its own namespace (tools/wrap-test-unity.js).
#ifndef KRATE_UNITY_ID
#define KRATE_UNITY_ID
#endif
namespace { namespace KRATE_UNITY_ID {

using Krate::Plugins::kEditorZoomSteps;
using Krate::TestSupport::ScopedSettingsDirRedirect;

namespace {

constexpr const char* kPluginName = "ZoomTestPlugin";
constexpr double kDesignWidth = 400.0;
constexpr double kDesignHeight = 300.0;

std::filesystem::path uiStatePath() {
    return Krate::Plugins::Platform::getAppSettingsDirectory(kPluginName) / "ui_state.json";
}

void writeText(const std::filesystem::path& file, const std::string& text) {
    std::filesystem::create_directories(file.parent_path());
    std::ofstream(file) << text;
}

nlohmann::json readJson(const std::filesystem::path& file) {
    std::ifstream in(file);
    return nlohmann::json::parse(in);
}

/// A 400 x 300 editor with one zoom control of each kind; the class attributes (text colour, font colour) are there
/// so a case can see that the uidesc styles the shared controls.
std::string writeZoomUidesc() {
    const auto path = std::filesystem::temp_directory_path() / "krate_editor_zoom_test.uidesc";
    std::ofstream(path) << R"(<?xml version="1.0" encoding="UTF-8"?>
<vstgui-ui-description version="1">
  <template class="CViewContainer" name="editor" origin="0, 0" size="400, 300">
    <view class="CViewContainer" origin="10, 10" size="380, 40" transparent="true">
      <view custom-view-name="ZoomSegments" class="CSegmentButton" origin="4, 4" size="190, 20"
            style="horizontal" text-color="~ RedCColor" tooltip="Editor zoom"/>
      <view custom-view-name="ZoomMenu" class="COptionMenu" origin="220, 4" size="54, 18"
            font-color="~ GreenCColor" tooltip="Editor zoom"/>
    </view>
  </template>
</vstgui-ui-description>
)";
    return path.string();
}

/// The delegate a plugin controller is: it creates the zoom controls, and its onZoomChanged hands a zoom set from
/// outside the shared code (Profundum's right-click menu, R8) to the shared editor, as Profundum's will.
class ZoomTestController : public Steinberg::Vst::EditController, public VSTGUI::VST3EditorDelegate {
public:
    VSTGUI::CView* createCustomView(VSTGUI::UTF8StringPtr name, const VSTGUI::UIAttributes& attributes,
                                    const VSTGUI::IUIDescription* /*description*/,
                                    VSTGUI::VST3Editor* editor) override {
        return Krate::Plugins::createZoomControlView(name, attributes, editor);
    }

    void onZoomChanged(VSTGUI::VST3Editor* editor, double newZoom) override {
        if (auto* krate = dynamic_cast<Krate::Plugins::KrateVST3Editor*>(editor))
            krate->setZoomStep(Krate::Plugins::nearestEditorZoomStep(newZoom));
    }
};

/// One KrateVST3Editor opened headlessly on the test uidesc, with a stub host frame.
struct OpenZoomEditor {
    Krate::Plugins::KrateVST3Editor* editor = nullptr;
    Krate::TestSupport::StubPlugFrame host;
    bool attached = false;

    OpenZoomEditor(ZoomTestController& controller, const std::string& uidesc, bool enableZoom = true,
                   bool refuseResize = false)
        : editor(makeEditor(controller, uidesc)) {
        if (enableZoom)
            editor->enableZoom(kPluginName);
        Steinberg::IPlugView* view = editor;
        view->setFrame(&host);
        attached = view->attached(nullptr, Krate::TestSupport::nativePlatformType()) == Steinberg::kResultTrue;
        REQUIRE(attached);
        REQUIRE(editor->getFrame() != nullptr);
        // A host accepts the open and may refuse a later resize. (A frame whose first size was refused stays 0 x 0,
        // and zooming a 0 x 0 frame needs no resize, so refusing from the start tests nothing.)
        host.refuseResize = refuseResize;
    }
    ~OpenZoomEditor() {
        Steinberg::IPlugView* view = editor;
        if (attached)
            view->removed();
        view->setFrame(nullptr);
        view->release();
    }
    OpenZoomEditor(const OpenZoomEditor&) = delete;
    OpenZoomEditor& operator=(const OpenZoomEditor&) = delete;
    OpenZoomEditor(OpenZoomEditor&&) = delete;
    OpenZoomEditor& operator=(OpenZoomEditor&&) = delete;

    [[nodiscard]] Krate::Plugins::ZoomSegmentButton* segments() const {
        return Krate::TestSupport::findFirstView<Krate::Plugins::ZoomSegmentButton>(editor->getFrame());
    }
    [[nodiscard]] Krate::Plugins::ZoomOptionMenu* menu() const {
        return Krate::TestSupport::findFirstView<Krate::Plugins::ZoomOptionMenu>(editor->getFrame());
    }
    [[nodiscard]] double frameScale() const { return editor->getFrame()->getTransform().m11; }

private:
    static Krate::Plugins::KrateVST3Editor* makeEditor(ZoomTestController& controller, const std::string& uidesc) {
        Krate::TestSupport::ensureVstguiInitialized();
        return new Krate::Plugins::KrateVST3Editor(&controller, "editor", uidesc.c_str());
    }
};

/// A pick in the dropdown, as COptionMenu's popup callback makes it (coptionmenu.cpp:563-573).
void pickInMenu(VSTGUI::COptionMenu& menu, int index) {
    menu.beginEdit();
    menu.setValue(static_cast<float>(index));
    menu.valueChanged();
    menu.endEdit();
}

}  // namespace

// ------------------------------------------------------------------------------
// Steps and geometry
// ------------------------------------------------------------------------------

TEST_CASE("EditorZoom: the five steps are 100, 125, 150, 175 and 200 percent", "[editor-zoom]") {
    REQUIRE(kEditorZoomSteps.size() == 5u);
    CHECK(kEditorZoomSteps[0] == 1.0);
    CHECK(kEditorZoomSteps[1] == 1.25);
    CHECK(kEditorZoomSteps[2] == 1.5);
    CHECK(kEditorZoomSteps[3] == 1.75);
    CHECK(kEditorZoomSteps[4] == 2.0);
}

TEST_CASE("EditorZoom: nearestEditorZoomStep snaps any factor to a step", "[editor-zoom]") {
    for (std::size_t i = 0; i < kEditorZoomSteps.size(); ++i)
        CHECK(Krate::Plugins::nearestEditorZoomStep(kEditorZoomSteps[i]) == static_cast<int>(i));
    CHECK(Krate::Plugins::nearestEditorZoomStep(0.5) == 0);
    CHECK(Krate::Plugins::nearestEditorZoomStep(1.1) == 0);
    CHECK(Krate::Plugins::nearestEditorZoomStep(1.3) == 1);
    CHECK(Krate::Plugins::nearestEditorZoomStep(1.6) == 2);
    CHECK(Krate::Plugins::nearestEditorZoomStep(1.8) == 3);
    CHECK(Krate::Plugins::nearestEditorZoomStep(9.0) == 4);
}

TEST_CASE("EditorZoom: designRectOf undoes the frame scale", "[editor-zoom]") {
    for (const double factor : kEditorZoomSteps) {
        CAPTURE(factor);
        const VSTGUI::CRect zoomed(0, 0, kDesignWidth * factor, kDesignHeight * factor);
        const VSTGUI::CRect design =
            Krate::Plugins::designRectOf(zoomed, VSTGUI::CGraphicsTransform().scale(factor, factor));
        CHECK(design.left == Catch::Approx(0.0));
        CHECK(design.top == Catch::Approx(0.0));
        CHECK(design.getWidth() == Catch::Approx(kDesignWidth));
        CHECK(design.getHeight() == Catch::Approx(kDesignHeight));
    }
}

// What VST3Editor::requestResize takes: the window, so a design size times the zoom (Disrumpo sizes its own editor).
TEST_CASE("EditorZoom: windowSizeOf applies the frame scale to a design size", "[editor-zoom]") {
    for (const double factor : kEditorZoomSteps) {
        CAPTURE(factor);
        const VSTGUI::CPoint window = Krate::Plugins::windowSizeOf(VSTGUI::CPoint(kDesignWidth, kDesignHeight),
                                                                   VSTGUI::CGraphicsTransform().scale(factor, factor));
        CHECK(window.x == Catch::Approx(kDesignWidth * factor));
        CHECK(window.y == Catch::Approx(kDesignHeight * factor));
    }
}

// ------------------------------------------------------------------------------
// Store: ui_state.json in the plugin's settings directory
// ------------------------------------------------------------------------------

TEST_CASE("EditorZoom store: nothing stored reads as 100 percent", "[editor-zoom]") {
    ScopedSettingsDirRedirect settings;
    CHECK_FALSE(std::filesystem::exists(uiStatePath()));
    CHECK(Krate::Plugins::loadEditorZoomStep(kPluginName) == 0);
}

TEST_CASE("EditorZoom store: a saved step reads back and is written as a percent", "[editor-zoom]") {
    ScopedSettingsDirRedirect settings;
    for (int step = 0; step < Krate::Plugins::kEditorZoomStepCount; ++step) {
        CAPTURE(step);
        Krate::Plugins::saveEditorZoomStep(kPluginName, step);
        CHECK(Krate::Plugins::loadEditorZoomStep(kPluginName) == step);
        CHECK(readJson(uiStatePath())["zoom_percent"].get<int>() ==
              static_cast<int>(kEditorZoomSteps[static_cast<std::size_t>(step)] * 100.0 + 0.5));
    }
}

TEST_CASE("EditorZoom store: each plugin keeps its own value", "[editor-zoom]") {
    ScopedSettingsDirRedirect settings;
    Krate::Plugins::saveEditorZoomStep("ZoomPluginA", 1);
    Krate::Plugins::saveEditorZoomStep("ZoomPluginB", 4);
    CHECK(Krate::Plugins::loadEditorZoomStep("ZoomPluginA") == 1);
    CHECK(Krate::Plugins::loadEditorZoomStep("ZoomPluginB") == 4);
}

TEST_CASE("EditorZoom store: an unreadable or invalid file reads as 100 percent", "[editor-zoom]") {
    ScopedSettingsDirRedirect settings;
    for (const char* text : {"not json at all", R"({"zoom_percent": "150"})", R"({"zoom_percent": 1.5})",
                             R"({"other": 1})", "[150]", ""}) {
        CAPTURE(text);
        writeText(uiStatePath(), text);
        CHECK(Krate::Plugins::loadEditorZoomStep(kPluginName) == 0);
    }
}

TEST_CASE("EditorZoom store: a stored percent snaps to the nearest step", "[editor-zoom]") {
    ScopedSettingsDirRedirect settings;
    const std::vector<std::pair<int, int>> cases{{160, 2}, {180, 3}, {110, 0}, {900, 4}, {-50, 0}, {0, 0}};
    for (const auto& [percent, step] : cases) {
        CAPTURE(percent);
        writeText(uiStatePath(), "{\"zoom_percent\": " + std::to_string(percent) + "}");
        CHECK(Krate::Plugins::loadEditorZoomStep(kPluginName) == step);
    }
}

TEST_CASE("EditorZoom store: saving keeps the other keys of ui_state.json", "[editor-zoom]") {
    ScopedSettingsDirRedirect settings;
    writeText(uiStatePath(), R"({"future_key": "kept", "zoom_percent": 100})");
    Krate::Plugins::saveEditorZoomStep(kPluginName, 2);
    const auto json = readJson(uiStatePath());
    CHECK(json["future_key"] == "kept");
    CHECK(json["zoom_percent"] == 150);
}

TEST_CASE("EditorZoom store: the in-memory test mode touches no file", "[editor-zoom]") {
    ScopedSettingsDirRedirect settings;
    Krate::Plugins::saveEditorZoomStep(kPluginName, 1);  // on disk: 125 %
    {
        Krate::TestSupport::ScopedInMemoryEditorZoomStore memory;
        CHECK(Krate::Plugins::loadEditorZoomStep(kPluginName) == 0);  // a fresh in-memory store
        Krate::Plugins::saveEditorZoomStep(kPluginName, 3);
        CHECK(Krate::Plugins::loadEditorZoomStep(kPluginName) == 3);
    }
    CHECK(Krate::Plugins::loadEditorZoomStep(kPluginName) == 1);  // the file was not written
    CHECK(readJson(uiStatePath())["zoom_percent"] == 125);
}

// ------------------------------------------------------------------------------
// The controls and the KrateVST3Editor zoom API
// ------------------------------------------------------------------------------

TEST_CASE("EditorZoom controls: built from the uidesc with five entries and the uidesc styling", "[editor-zoom]") {
    Krate::TestSupport::ScopedInMemoryEditorZoomStore memory;
    ZoomTestController controller;
    OpenZoomEditor ed(controller, writeZoomUidesc());

    auto* segments = ed.segments();
    REQUIRE(segments != nullptr);
    REQUIRE(segments->getSegments().size() == kEditorZoomSteps.size());
    CHECK(segments->getSegments()[0].name == "100%");
    CHECK(segments->getSegments()[3].name == "175%");
    CHECK(segments->getTextColor() == VSTGUI::kRedCColor);  // the CSegmentButton creator applied the uidesc
    CHECK(segments->getTag() == -1);

    auto* menu = ed.menu();
    REQUIRE(menu != nullptr);
    REQUIRE(menu->getNbEntries() == static_cast<int32_t>(kEditorZoomSteps.size()));
    CHECK(menu->getEntry(4)->getTitle() == "200%");
    CHECK(menu->getFontColor() == VSTGUI::kGreenCColor);
    CHECK(menu->getTag() == -1);
}

TEST_CASE("EditorZoom controls: a pick in either control zooms the editor, both follow, the step is saved",
          "[editor-zoom]") {
    Krate::TestSupport::ScopedInMemoryEditorZoomStore memory;
    ZoomTestController controller;
    OpenZoomEditor ed(controller, writeZoomUidesc());
    auto* segments = ed.segments();
    auto* menu = ed.menu();
    REQUIRE(segments != nullptr);
    REQUIRE(menu != nullptr);
    CHECK(ed.editor->zoomStep() == 0);

    segments->setSelectedSegment(2);
    CHECK(ed.editor->zoomStep() == 2);
    CHECK(ed.frameScale() == Catch::Approx(1.5));
    CHECK(ed.editor->getFrame()->getWidth() == Catch::Approx(kDesignWidth * 1.5));
    CHECK(menu->getCurrentIndex() == 2);
    CHECK(Krate::Plugins::loadEditorZoomStep(kPluginName) == 2);

    pickInMenu(*menu, 4);
    CHECK(ed.editor->zoomStep() == 4);
    CHECK(ed.frameScale() == Catch::Approx(2.0));
    CHECK(segments->getSelectedSegment() == 4u);
    CHECK(Krate::Plugins::loadEditorZoomStep(kPluginName) == 4);
}

TEST_CASE("EditorZoom: a remembered step opens the editor at that size", "[editor-zoom]") {
    Krate::TestSupport::ScopedInMemoryEditorZoomStore memory;
    Krate::Plugins::saveEditorZoomStep(kPluginName, 3);
    ZoomTestController controller;
    OpenZoomEditor ed(controller, writeZoomUidesc());
    CHECK(ed.editor->zoomStep() == 3);
    CHECK(ed.editor->getZoomFactor() == 1.75);
    CHECK(ed.frameScale() == Catch::Approx(1.75));
    CHECK(ed.editor->getFrame()->getWidth() == Catch::Approx(kDesignWidth * 1.75));
    CHECK(ed.segments()->getSelectedSegment() == 3u);
    CHECK(ed.menu()->getCurrentIndex() == 3);
}

TEST_CASE("EditorZoom: a host that refuses the resize leaves step, controls and store unchanged", "[editor-zoom]") {
    Krate::TestSupport::ScopedInMemoryEditorZoomStore memory;
    Krate::Plugins::saveEditorZoomStep(kPluginName, 1);
    ZoomTestController controller;
    OpenZoomEditor ed(controller, writeZoomUidesc(), /*enableZoom*/ true, /*refuseResize*/ true);
    REQUIRE(ed.editor->zoomStep() == 1);

    const int requestsBefore = ed.host.resizeRequests;
    ed.segments()->setSelectedSegment(4);
    CHECK(ed.host.resizeRequests > requestsBefore);  // the editor asked the host
    CHECK(ed.editor->zoomStep() == 1);
    CHECK(ed.editor->getZoomFactor() == 1.25);
    CHECK(ed.frameScale() == Catch::Approx(1.25));
    CHECK(ed.segments()->getSelectedSegment() == 1u);
    CHECK(ed.menu()->getCurrentIndex() == 1);
    CHECK(Krate::Plugins::loadEditorZoomStep(kPluginName) == 1);
}

TEST_CASE("EditorZoom: a zoom set outside the shared code is saved and shown (Profundum's menu, R8)",
          "[editor-zoom]") {
    Krate::TestSupport::ScopedInMemoryEditorZoomStore memory;
    ZoomTestController controller;
    OpenZoomEditor ed(controller, writeZoomUidesc());
    // What VST3Editor's "UI Zoom" command does (vst3editor.cpp:1574-1582); the delegate's onZoomChanged forwards it.
    ed.editor->setZoomFactor(1.75);
    CHECK(ed.editor->zoomStep() == 3);
    CHECK(ed.frameScale() == Catch::Approx(1.75));
    CHECK(ed.segments()->getSelectedSegment() == 3u);
    CHECK(ed.menu()->getCurrentIndex() == 3);
    CHECK(Krate::Plugins::loadEditorZoomStep(kPluginName) == 3);
}

TEST_CASE("EditorZoom: the editor offers no SDK right-click zoom menu by itself", "[editor-zoom]") {
    Krate::TestSupport::ScopedInMemoryEditorZoomStore memory;
    ZoomTestController controller;
    OpenZoomEditor ed(controller, writeZoomUidesc());
    // VST3Editor adds its "UI Zoom" submenu to every right-click when allowed factors are set (vst3editor.cpp:867).
    // Several plugins use right-click for their own gestures, so the shared code never sets them.
    CHECK_FALSE(ed.editor->offersContextZoomMenu());
}

TEST_CASE("EditorZoom controls: without enableZoom they show 100 percent and ignore picks", "[editor-zoom]") {
    Krate::TestSupport::ScopedInMemoryEditorZoomStore memory;
    Krate::Plugins::saveEditorZoomStep(kPluginName, 2);
    ZoomTestController controller;
    OpenZoomEditor ed(controller, writeZoomUidesc(), /*enableZoom*/ false);
    CHECK_FALSE(ed.editor->zoomEnabled());
    REQUIRE(ed.segments() != nullptr);
    CHECK(ed.segments()->getSelectedSegment() == 0u);

    ed.segments()->setSelectedSegment(4);
    pickInMenu(*ed.menu(), 3);
    CHECK(ed.editor->getZoomFactor() == 1.0);
    CHECK(ed.frameScale() == Catch::Approx(1.0));
    CHECK(ed.segments()->getSelectedSegment() == 0u);
    CHECK(ed.menu()->getCurrentIndex() == 0);
    CHECK(Krate::Plugins::loadEditorZoomStep(kPluginName) == 2);
}

TEST_CASE("EditorZoom controls: a plain VST3Editor gets inert controls", "[editor-zoom]") {
    Krate::TestSupport::ScopedInMemoryEditorZoomStore memory;
    Krate::TestSupport::ensureVstguiInitialized();
    ZoomTestController controller;
    const std::string uidesc = writeZoomUidesc();
    auto* editor = new VSTGUI::VST3Editor(&controller, "editor", uidesc.c_str());
    Steinberg::IPlugView* view = editor;
    REQUIRE(view->attached(nullptr, Krate::TestSupport::nativePlatformType()) == Steinberg::kResultTrue);
    auto* segments = Krate::TestSupport::findFirstView<Krate::Plugins::ZoomSegmentButton>(editor->getFrame());
    REQUIRE(segments != nullptr);
    CHECK(segments->getSegments().size() == kEditorZoomSteps.size());
    segments->setSelectedSegment(2);
    CHECK(segments->getSelectedSegment() == 0u);
    CHECK(editor->getZoomFactor() == 1.0);
    CHECK(Krate::Plugins::loadEditorZoomStep(kPluginName) == 0);
    view->removed();
    view->release();
}

TEST_CASE("EditorZoom: createZoomControlView answers only its own two names", "[editor-zoom]") {
    Krate::TestSupport::ensureVstguiInitialized();
    const VSTGUI::UIAttributes attributes;
    CHECK(Krate::Plugins::createZoomControlView("UpdateBanner", attributes, nullptr) == nullptr);
    CHECK(Krate::Plugins::createZoomControlView(nullptr, attributes, nullptr) == nullptr);
    VSTGUI::CView* segments = Krate::Plugins::createZoomControlView("ZoomSegments", attributes, nullptr);
    VSTGUI::CView* menu = Krate::Plugins::createZoomControlView("ZoomMenu", attributes, nullptr);
    CHECK(dynamic_cast<Krate::Plugins::ZoomSegmentButton*>(segments) != nullptr);
    CHECK(dynamic_cast<Krate::Plugins::ZoomOptionMenu*>(menu) != nullptr);
    if (segments != nullptr)
        segments->forget();
    if (menu != nullptr)
        menu->forget();
}

// ------------------------------------------------------------------------------
// The plugin-facing probe, run against the test editor
// ------------------------------------------------------------------------------

TEST_CASE("EditorZoom probe: the whole contract holds for an editor with two zoom controls", "[editor-zoom]") {
    ZoomTestController controller;
    Krate::TestSupport::exerciseEditorZoom(controller, writeZoomUidesc(),
                                           {.pluginName = kPluginName, .templateName = "editor", .controls = 2});
}

}} // namespace KRATE_UNITY_ID
