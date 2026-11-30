#pragma once

// ==============================================================================
// Editor zoom probe (specs/ui-zoom/plan.md section 3.5)
// ==============================================================================
// One call that checks a plugin's zoom integration. A plugin's editor test calls
//
//   Krate::TestSupport::exerciseEditorZoom(controller, uidescAbsolutePath,
//                                          {.pluginName = "Gradus", .templateName = "editor"});
//
// It opens the plugin's editor headlessly as a KrateVST3Editor with zoom enabled (as the plugin's createView does;
// tools/lint-plugin-editor-baseline.js checks that createView calls enableZoom), behind a stub host frame, with the
// zoom store kept in memory so no test reads or writes the user's ui_state.json. It checks:
//   1. the template holds `controls` zoom controls, each with the five steps;
//   2. every step, picked in every control, zooms the frame, moves every control and is stored;
//   3. every control lies inside the reachable design area (R3), so it stays on screen at 200 %;
//   4. a reopened editor starts at the stored step, at that size;
//   5. no parameter is added and no edit reaches the host (zoom is never a parameter, R2);
//   6. a host that refuses the resize leaves the step, the controls and the store unchanged.
// ==============================================================================

#include "editor_lifecycle_harness.h"

#include "ui/editor_zoom.h"
#include "ui/krate_vst3_editor.h"
#include "ui/zoom_control_view.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "base/source/fobject.h"
#include "pluginterfaces/base/funknownimpl.h"
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include "vstgui/lib/cframe.h"
#include "vstgui/lib/cviewcontainer.h"
#include "vstgui/lib/controls/ccontrol.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace Krate::TestSupport {

/// The design area every zoom control must lie in (R3): at 200 % it is 1800 x 900 px, which fits a 1920 x 1080
/// screen with room for the host's window frame. A plugin passes other limits only by a recorded user ruling.
inline constexpr double kZoomReachableDesignWidth = 900.0;
inline constexpr double kZoomReachableDesignHeight = 450.0;

/// Keeps the editor zoom store in memory for its lifetime (a fresh, empty store), then restores the file store.
class ScopedInMemoryEditorZoomStore {
public:
    ScopedInMemoryEditorZoomStore() { Krate::Plugins::useInMemoryEditorZoomStoreForTest(true); }
    ~ScopedInMemoryEditorZoomStore() { Krate::Plugins::useInMemoryEditorZoomStoreForTest(false); }
    ScopedInMemoryEditorZoomStore(const ScopedInMemoryEditorZoomStore&) = delete;
    ScopedInMemoryEditorZoomStore& operator=(const ScopedInMemoryEditorZoomStore&) = delete;
    ScopedInMemoryEditorZoomStore(ScopedInMemoryEditorZoomStore&&) = delete;
    ScopedInMemoryEditorZoomStore& operator=(ScopedInMemoryEditorZoomStore&&) = delete;
};

/// The host side of IPlugView::resizeView: a host that accepts resizes the view (onSize) and says yes; one that
/// refuses says no. Owned by the test, never by the editor (IPlugView::setFrame takes no reference).
struct StubPlugFrame : Steinberg::U::Implements<Steinberg::U::Directly<Steinberg::IPlugFrame>> {
    bool refuseResize = false;
    int resizeRequests = 0;

    Steinberg::tresult PLUGIN_API resizeView(Steinberg::IPlugView* view, Steinberg::ViewRect* newSize) override {
        ++resizeRequests;
        if (refuseResize || view == nullptr || newSize == nullptr)
            return Steinberg::kResultFalse;
        view->onSize(newSize);
        return Steinberg::kResultTrue;
    }
};

/// Counts the edits that reach the host. Zoom must never produce one.
struct CountingComponentHandler : Steinberg::U::Implements<Steinberg::U::Directly<Steinberg::Vst::IComponentHandler>> {
    int edits = 0;
    Steinberg::tresult PLUGIN_API beginEdit(Steinberg::Vst::ParamID) override {
        ++edits;
        return Steinberg::kResultOk;
    }
    Steinberg::tresult PLUGIN_API performEdit(Steinberg::Vst::ParamID, Steinberg::Vst::ParamValue) override {
        ++edits;
        return Steinberg::kResultOk;
    }
    Steinberg::tresult PLUGIN_API endEdit(Steinberg::Vst::ParamID) override {
        ++edits;
        return Steinberg::kResultOk;
    }
    Steinberg::tresult PLUGIN_API restartComponent(Steinberg::int32) override { return Steinberg::kResultOk; }
};

/// The first view of type T under `container`, depth first, or nullptr.
template <typename T>
[[nodiscard]] T* findFirstView(VSTGUI::CViewContainer* container) {
    T* found = nullptr;
    if (container == nullptr)
        return nullptr;
    container->forEachChild([&found](VSTGUI::CView* child) {
        if (found != nullptr)
            return;
        if (auto* typed = dynamic_cast<T*>(child))
            found = typed;
        else if (auto* sub = child->asViewContainer())
            found = findFirstView<T>(sub);
    });
    return found;
}

/// Every view of type T under `container`, depth first.
template <typename T>
void collectViews(VSTGUI::CViewContainer* container, std::vector<T*>& out) {
    if (container == nullptr)
        return;
    container->forEachChild([&out](VSTGUI::CView* child) {
        if (auto* typed = dynamic_cast<T*>(child))
            out.push_back(typed);
        if (auto* sub = child->asViewContainer())
            collectViews<T>(sub, out);
    });
}

struct EditorZoomExpectation {
    const char* pluginName = nullptr;   ///< as the plugin's createView passes it to enableZoom
    const char* templateName = nullptr; ///< the root template, e.g. "editor"
    int controls = 1;                   ///< zoom controls in the template
    double reachableWidth = kZoomReachableDesignWidth;
    double reachableHeight = kZoomReachableDesignHeight;
};

namespace detail {

/// One zoom-enabled editor opened headlessly behind `host`.
struct ZoomProbeEditor {
    Krate::Plugins::KrateVST3Editor* editor = nullptr;
    bool attached = false;

    ZoomProbeEditor(Steinberg::Vst::EditController& controller, const std::string& uidesc,
                    const EditorZoomExpectation& expect, StubPlugFrame& host)
        : editor(new Krate::Plugins::KrateVST3Editor(&controller, expect.templateName, uidesc.c_str())) {
        editor->enableZoom(expect.pluginName);
        Steinberg::IPlugView* view = editor;
        view->setFrame(&host);
        attached = view->attached(nullptr, nativePlatformType()) == Steinberg::kResultTrue;
    }
    ~ZoomProbeEditor() {
        Steinberg::IPlugView* view = editor;
        if (attached)
            view->removed();
        view->setFrame(nullptr);
        view->release();
    }
    ZoomProbeEditor(const ZoomProbeEditor&) = delete;
    ZoomProbeEditor& operator=(const ZoomProbeEditor&) = delete;
    ZoomProbeEditor(ZoomProbeEditor&&) = delete;
    ZoomProbeEditor& operator=(ZoomProbeEditor&&) = delete;

    [[nodiscard]] VSTGUI::CFrame* frame() const { return editor->getFrame(); }
    [[nodiscard]] double frameScale() const { return frame()->getTransform().m11; }

    /// The template root: the frame's first child (the frame also holds overlays a controller adds later).
    [[nodiscard]] VSTGUI::CView* root() const { return frame()->getView(0); }

    [[nodiscard]] std::vector<VSTGUI::CControl*> zoomControls() const {
        std::vector<VSTGUI::CControl*> controls;
        std::vector<Krate::Plugins::ZoomSegmentButton*> segments;
        std::vector<Krate::Plugins::ZoomOptionMenu*> menus;
        collectViews(frame(), segments);
        collectViews(frame(), menus);
        controls.insert(controls.end(), segments.begin(), segments.end());
        controls.insert(controls.end(), menus.begin(), menus.end());
        return controls;
    }
};

/// The step a zoom control shows.
[[nodiscard]] inline int shownStep(VSTGUI::CControl* control) {
    if (auto* segments = dynamic_cast<Krate::Plugins::ZoomSegmentButton*>(control))
        return static_cast<int>(segments->getSelectedSegment());
    if (auto* menu = dynamic_cast<Krate::Plugins::ZoomOptionMenu*>(control))
        return menu->getCurrentIndex();
    return -1;
}

/// A user pick of `step` in a zoom control, through the same calls a click or a menu pick makes.
inline void pick(VSTGUI::CControl* control, int step) {
    if (auto* segments = dynamic_cast<Krate::Plugins::ZoomSegmentButton*>(control)) {
        segments->setSelectedSegment(static_cast<std::uint32_t>(step));
        return;
    }
    control->beginEdit();
    control->setValue(static_cast<float>(step));
    control->valueChanged();
    control->endEdit();
}

/// `target`'s rectangle in frame (design) coordinates, found by walking down from `container`. A headless editor never
/// attaches its views, so they have no parent links and localToFrame cannot be used.
inline bool frameRectOf(VSTGUI::CViewContainer* container, const VSTGUI::CView* target, VSTGUI::CPoint origin,
                        VSTGUI::CRect& out) {
    bool found = false;
    container->forEachChild([&](VSTGUI::CView* child) {
        if (found)
            return;
        VSTGUI::CRect r = child->getViewSize();
        r.offset(origin.x, origin.y);
        if (child == target) {
            out = r;
            found = true;
        } else if (auto* sub = child->asViewContainer()) {
            found = frameRectOf(sub, target, r.getTopLeft(), out);
        }
    });
    return found;
}

[[nodiscard]] inline std::size_t entryCount(VSTGUI::CControl* control) {
    if (auto* segments = dynamic_cast<Krate::Plugins::ZoomSegmentButton*>(control))
        return segments->getSegments().size();
    if (auto* menu = dynamic_cast<Krate::Plugins::ZoomOptionMenu*>(control))
        return static_cast<std::size_t>(menu->getNbEntries());
    return 0;
}

}  // namespace detail

inline void exerciseEditorZoom(Steinberg::Vst::EditController& controller, const std::string& uidescAbsolutePath,
                               const EditorZoomExpectation& expect) {
    using Krate::Plugins::kEditorZoomSteps;
    REQUIRE(expect.pluginName != nullptr);
    REQUIRE(expect.templateName != nullptr);
    ensureVstguiInitialized();
    ScopedInMemoryEditorZoomStore memory;

    const Steinberg::int32 parameterCount = controller.getParameterCount();
    Steinberg::IPtr<Steinberg::Vst::IComponentHandler> previousHandler = controller.getComponentHandler();
    CountingComponentHandler handler;
    controller.setComponentHandler(&handler);

    StubPlugFrame host;
    {
        detail::ZoomProbeEditor ed(controller, uidescAbsolutePath, expect, host);
        REQUIRE(ed.attached);
        REQUIRE(ed.frame() != nullptr);
        REQUIRE(ed.frame()->getNbViews() > 0);
        CHECK(ed.editor->zoomEnabled());
        CHECK(ed.editor->zoomStep() == 0);
        CHECK_FALSE(ed.editor->offersContextZoomMenu());
        // The editor's area as it opened, which a zoom scales: the template's size, or the size the editor gave
        // itself in didOpen (Disrumpo, resizable, opens at 1000 x 600 from a 1000 x 830 template).
        const VSTGUI::CRect design = Krate::Plugins::frameDesignRect(*ed.frame());

        // 1. The controls.
        const std::vector<VSTGUI::CControl*> controls = ed.zoomControls();
        REQUIRE(static_cast<int>(controls.size()) == expect.controls);
        for (VSTGUI::CControl* control : controls) {
            CHECK(detail::entryCount(control) == kEditorZoomSteps.size());
            CHECK(control->getTag() == -1);
            CHECK(detail::shownStep(control) == 0);

            // 3. Reachable at 200 %: inside the design area R3 names.
            VSTGUI::CRect inFrame;
            REQUIRE(detail::frameRectOf(ed.frame(), control, {0, 0}, inFrame));
            CAPTURE(inFrame.left, inFrame.top, inFrame.right, inFrame.bottom);
            CHECK(inFrame.left >= 0.0);
            CHECK(inFrame.top >= 0.0);
            CHECK(inFrame.right <= expect.reachableWidth);
            CHECK(inFrame.bottom <= expect.reachableHeight);
        }

        // 2. Every step, picked in every control.
        handler.edits = 0;
        for (std::size_t c = 0; c < controls.size(); ++c) {
            for (const int step : {2, 4, 1, 3, 0}) {
                CAPTURE(c, step);
                detail::pick(controls[c], step);
                const double factor = kEditorZoomSteps[static_cast<std::size_t>(step)];
                CHECK(ed.editor->zoomStep() == step);
                CHECK(ed.editor->getZoomFactor() == factor);
                CHECK(ed.frameScale() == Catch::Approx(factor));
                CHECK(ed.frame()->getWidth() == Catch::Approx(design.getWidth() * factor));
                CHECK(ed.frame()->getHeight() == Catch::Approx(design.getHeight() * factor));
                CHECK(Krate::Plugins::frameDesignRect(*ed.frame()).getWidth() == Catch::Approx(design.getWidth()));
                for (VSTGUI::CControl* other : controls)
                    CHECK(detail::shownStep(other) == step);
                CHECK(Krate::Plugins::loadEditorZoomStep(expect.pluginName) == step);
            }
        }
        // 5. No edit reached the host.
        CHECK(handler.edits == 0);

        detail::pick(controls.front(), 3);  // leave 175 % stored for the reopen
    }

    // 4. A reopened editor starts at the stored step, at that size.
    {
        detail::ZoomProbeEditor ed(controller, uidescAbsolutePath, expect, host);
        REQUIRE(ed.attached);
        const VSTGUI::CRect design = ed.root()->getViewSize();  // width only: a resizable editor may set its height
        CHECK(ed.editor->zoomStep() == 3);
        CHECK(ed.frameScale() == Catch::Approx(kEditorZoomSteps[3]));
        CHECK(ed.frame()->getWidth() == Catch::Approx(design.getWidth() * kEditorZoomSteps[3]));
        for (VSTGUI::CControl* control : ed.zoomControls())
            CHECK(detail::shownStep(control) == 3);
    }

    // 6. A host that refuses the resize changes nothing. It accepts the open (as a host does: a frame whose first size
    // was refused stays 0 x 0, and zooming a 0 x 0 frame needs no resize) and refuses the zoom.
    {
        detail::ZoomProbeEditor ed(controller, uidescAbsolutePath, expect, host);
        REQUIRE(ed.attached);
        const std::vector<VSTGUI::CControl*> controls = ed.zoomControls();
        REQUIRE_FALSE(controls.empty());
        host.refuseResize = true;
        const int requestsBefore = host.resizeRequests;
        detail::pick(controls.front(), 0);
        CHECK(host.resizeRequests > requestsBefore);
        host.refuseResize = false;
        CHECK(ed.editor->zoomStep() == 3);
        CHECK(ed.editor->getZoomFactor() == kEditorZoomSteps[3]);
        CHECK(ed.frameScale() == Catch::Approx(kEditorZoomSteps[3]));
        for (VSTGUI::CControl* control : controls)
            CHECK(detail::shownStep(control) == 3);
        CHECK(Krate::Plugins::loadEditorZoomStep(expect.pluginName) == 3);
    }

    // 5. No parameter was added; the host handler goes back.
    CHECK(controller.getParameterCount() == parameterCount);
    CHECK(handler.edits == 0);
    controller.setComponentHandler(previousHandler);
}

}  // namespace Krate::TestSupport
